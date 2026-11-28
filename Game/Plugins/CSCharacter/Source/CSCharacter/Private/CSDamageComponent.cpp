#include "CSDamageComponent.h"

#include "CSCharacter.h"
#include "CSCharacterLog.h"
#include "CSMovementTuning.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/UObjectIterator.h"

bool UCSDamageComponent::bBruisesShown = true;

UCSDamageComponent::UCSDamageComponent()
{
	// Ticks only for the frame after a hit, to write the bruises once however many hits landed.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

const UCSMovementTuning& UCSDamageComponent::GetTuning() const
{
	const ACSCharacter* Character = Cast<ACSCharacter>(GetOwner());
	return Character ? Character->GetActiveTuning() : *GetDefault<UCSMovementTuning>();
}

USkinnedMeshComponent* UCSDamageComponent::GetBodyMesh() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character ? Character->GetMesh() : nullptr;
}

float UCSDamageComponent::DamageForHit(float VelocityChange, float BruiseFullSpeed)
{
	return FMath::Clamp(VelocityChange / FMath::Max(BruiseFullSpeed, 1.f), 0.f, 1.f);
}

void UCSDamageComponent::AddHit(FName BodyBone, float VelocityChange)
{
	if (BodyBone.IsNone() || VelocityChange <= 0.f)
	{
		return;
	}
	float& Value = Damage.FindOrAdd(BodyBone);
	Value = FMath::Min(1.f, Value + DamageForHit(VelocityChange, GetTuning().BruiseFullSpeed));
	++Hits.FindOrAdd(BodyBone);
	SetComponentTickEnabled(true);
}

float UCSDamageComponent::GetDamage(FName BodyBone) const
{
	const float* Value = Damage.Find(BodyBone);
	return Value ? *Value : 0.f;
}

int32 UCSDamageComponent::GetHitCount(FName BodyBone) const
{
	const int32* Count = Hits.Find(BodyBone);
	return Count ? *Count : 0;
}

void UCSDamageComponent::ResetDamage()
{
	Damage.Reset();
	Hits.Reset();
	Refresh();
}

void UCSDamageComponent::SetBruisesShown(bool bShown)
{
	if (bBruisesShown == bShown)
	{
		return;
	}
	bBruisesShown = bShown;
	for (TObjectIterator<UCSDamageComponent> It; It; ++It)
	{
		if (!It->IsTemplate() && It->GetWorld() && !It->Damage.IsEmpty())
		{
			It->Refresh();
		}
	}
}

void UCSDamageComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Refresh();
	SetComponentTickEnabled(false);
}

void UCSDamageComponent::BuildMaps() const
{
	if (bMapsBuilt)
	{
		return;
	}
	bMapsBuilt = true;
	Bodies.Reset();
	LodMaps.Reset();
	const USkinnedMeshComponent* Mesh = GetBodyMesh();
	const USkinnedAsset* Asset = Mesh ? Mesh->GetSkinnedAsset() : nullptr;
	const UPhysicsAsset* Physics = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	const FSkeletalMeshRenderData* RenderData = Mesh ? Mesh->GetSkeletalMeshRenderData() : nullptr;
	if (!Asset || !Physics || !RenderData)
	{
		return;
	}
	for (const USkeletalBodySetup* Setup : Physics->SkeletalBodySetups)
	{
		if (Setup)
		{
			Bodies.AddUnique(Setup->BoneName);
		}
	}
	if (Bodies.IsEmpty() || Bodies.Num() > 255)
	{
		Bodies.Reset();
		return;
	}
	// Each bone belongs to its own body, or to its nearest ancestor that has one (fingers to the
	// hand, the neck to the head); bones above the pelvis belong to none and never bruise.
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	TArray<int32> BoneBody;
	BoneBody.Init(INDEX_NONE, Ref.GetNum());
	for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
	{
		for (int32 Up = Bone; Up != INDEX_NONE; Up = Ref.GetParentIndex(Up))
		{
			const int32 Index = Bodies.IndexOfByKey(Ref.GetBoneName(Up));
			if (Index != INDEX_NONE)
			{
				BoneBody[Bone] = Index;
				break;
			}
		}
	}

	for (const FSkeletalMeshLODRenderData& Lod : RenderData->LODRenderData)
	{
		FLodMap& Map = LodMaps.AddDefaulted_GetRef();
		const FSkinWeightVertexBuffer* Weights = Lod.GetSkinWeightVertexBuffer();
		const uint32 NumVertices = Lod.GetNumVertices();
		if (!Weights || NumVertices == 0 || Weights->GetNumVertices() != NumVertices || !Weights->GetDataVertexBuffer()
			|| !Weights->GetDataVertexBuffer()->GetWeightData())
		{
			continue; // that LOD's weights stayed on the GPU: no bruises on it
		}
		Map.Vertices.SetNum(NumVertices);
		const uint32 Influences = Weights->GetMaxBoneInfluences();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			const uint32 End = FMath::Min(Section.BaseVertexIndex + Section.NumVertices, NumVertices);
			for (uint32 Vertex = Section.BaseVertexIndex; Vertex < End; ++Vertex)
			{
				// Sum the weights by body; a share on a bone with no body counts as unhurt.
				TArray<TPair<int32, float>, TInlineAllocator<8>> PerBody;
				float Total = 0.f;
				for (uint32 Influence = 0; Influence < Influences; ++Influence)
				{
					const float Weight = float(Weights->GetBoneWeight(Vertex, Influence));
					if (Weight <= 0.f)
					{
						continue;
					}
					Total += Weight;
					const uint32 Local = Weights->GetBoneIndex(Vertex, Influence);
					const int32 Bone = Section.BoneMap.IsValidIndex(Local) ? int32(Section.BoneMap[Local]) : INDEX_NONE;
					const int32 Body = BoneBody.IsValidIndex(Bone) ? BoneBody[Bone] : INDEX_NONE;
					if (Body == INDEX_NONE)
					{
						continue;
					}
					if (TPair<int32, float>* Found = PerBody.FindByPredicate([Body](const TPair<int32, float>& P) { return P.Key == Body; }))
					{
						Found->Value += Weight;
					}
					else
					{
						PerBody.Emplace(Body, Weight);
					}
				}
				if (Total <= 0.f)
				{
					continue;
				}
				PerBody.Sort([](const TPair<int32, float>& A, const TPair<int32, float>& B) { return A.Value > B.Value; });
				FVertexBodies& Out = Map.Vertices[Vertex];
				for (int32 Slot = 0; Slot < FMath::Min(PerBody.Num(), 4); ++Slot)
				{
					Out.Body[Slot] = uint8(PerBody[Slot].Key);
					Out.Weight[Slot] = uint8(FMath::Clamp(FMath::RoundToInt(PerBody[Slot].Value / Total * 255.f), 0, 255));
				}
			}
		}
	}
	if (LodMaps.IsEmpty() || LodMaps[0].Vertices.IsEmpty())
	{
		LodMaps.Reset();
		if (!bWarnedNoWeights)
		{
			bWarnedNoWeights = true;
			UE_LOG(LogCSCharacter, Warning, TEXT("%s: bruises cannot show: the skin weights of %s cannot be read (turn on Allow CPU Access for LOD 0)."),
				*GetNameSafe(GetOwner()), *GetNameSafe(Asset));
		}
	}
}

bool UCSDamageComponent::CanShowBruises() const
{
	BuildMaps();
	return !LodMaps.IsEmpty();
}

float UCSDamageComponent::ValueFor(const FVertexBodies& V) const
{
	float Bruise = 0.f;
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		if (V.Weight[Slot] > 0 && Bodies.IsValidIndex(V.Body[Slot]))
		{
			Bruise += float(V.Weight[Slot]) / 255.f * GetDamage(Bodies[V.Body[Slot]]);
		}
	}
	return 1.f - FMath::Clamp(Bruise, 0.f, 1.f);
}

float UCSDamageComponent::GetVertexValue(int32 Vertex) const
{
	BuildMaps();
	if (LodMaps.IsEmpty() || !LodMaps[0].Vertices.IsValidIndex(Vertex))
	{
		return 1.f;
	}
	return ValueFor(LodMaps[0].Vertices[Vertex]);
}

int32 UCSDamageComponent::FindVertexMostOn(FName BodyBone) const
{
	BuildMaps();
	const int32 Body = Bodies.IndexOfByKey(BodyBone);
	if (LodMaps.IsEmpty() || Body == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	int32 Best = INDEX_NONE;
	uint8 BestWeight = 0;
	const TArray<FVertexBodies>& Vertices = LodMaps[0].Vertices;
	for (int32 Vertex = 0; Vertex < Vertices.Num(); ++Vertex)
	{
		for (int32 Slot = 0; Slot < 4; ++Slot)
		{
			if (Vertices[Vertex].Body[Slot] == Body && Vertices[Vertex].Weight[Slot] > BestWeight)
			{
				Best = Vertex;
				BestWeight = Vertices[Vertex].Weight[Slot];
			}
		}
	}
	return Best;
}

void UCSDamageComponent::Refresh()
{
	AActor* Owner = GetOwner();
	const USkinnedMeshComponent* BodyMesh = GetBodyMesh();
	if (!Owner || !BodyMesh || !BodyMesh->GetSkinnedAsset())
	{
		return;
	}
	bool bAny = false;
	for (const TPair<FName, float>& Part : Damage)
	{
		bAny |= Part.Value > 0.f;
	}
	const bool bShow = bAny && bBruisesShown && CanShowBruises();

	// The colours of each LOD, made once and written to every mesh that uses the body's asset.
	TArray<TArray<FColor>> Colors;
	if (bShow)
	{
		Colors.SetNum(LodMaps.Num());
		for (int32 Lod = 0; Lod < LodMaps.Num(); ++Lod)
		{
			const TArray<FVertexBodies>& Vertices = LodMaps[Lod].Vertices;
			Colors[Lod].SetNumUninitialized(Vertices.Num());
			for (int32 Vertex = 0; Vertex < Vertices.Num(); ++Vertex)
			{
				const uint8 Value = uint8(FMath::Clamp(FMath::RoundToInt(ValueFor(Vertices[Vertex]) * 255.f), 0, 255));
				Colors[Lod][Vertex] = FColor(Value, 255, 255, 255);
			}
		}
	}
	TInlineComponentArray<USkinnedMeshComponent*> Meshes(Owner);
	for (USkinnedMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetSkinnedAsset() != BodyMesh->GetSkinnedAsset())
		{
			continue;
		}
		for (int32 Lod = 0; Lod < Mesh->GetNumLODs(); ++Lod)
		{
			if (Colors.IsValidIndex(Lod) && !Colors[Lod].IsEmpty())
			{
				Mesh->SetVertexColorOverride(Lod, Colors[Lod]);
			}
			else
			{
				Mesh->ClearVertexColorOverride(Lod);
			}
		}
	}
}
