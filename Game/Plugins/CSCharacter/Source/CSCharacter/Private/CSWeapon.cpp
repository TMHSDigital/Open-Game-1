#include "CSWeapon.h"

#include "CSCharacter.h"
#include "CSWeaponComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "EngineUtils.h"

namespace
{
	FCSWeaponData Row(const TCHAR* Id, const TCHAR* Name, const TCHAR* Asset, float Start, float End, float Radius, float Kg,
		float Speed, float Mass, float Stamina)
	{
		FCSWeaponData Out;
		Out.Id = Id;
		Out.DisplayName = FText::FromString(Name);
		Out.Mesh = FSoftObjectPath(FString::Printf(TEXT("/Game/ThirdParty/MeleeWeaponsPack/%s/SM_Weapon_%s.SM_Weapon_%s"), Asset, Asset, Asset));
		Out.StrikeStart = Start;
		Out.StrikeEnd = End;
		Out.StrikeRadius = Radius;
		Out.MassKg = Kg;
		Out.SpeedScale = Speed;
		Out.EffectiveMassScale = Mass;
		Out.StaminaScale = Stamina;
		return Out;
	}
}

const TArray<FCSWeaponData>& FCSWeaponData::All()
{
	// Lengths from weapons.json. The nail bat's and the baton's measured radius takes in the nails and
	// the side handle; the part that hits is the barrel, so it is set by hand. Starting scales, tuned
	// in play: heavier hits slower and costs more.
	static const TArray<FCSWeaponData> Table = {
		//                id               name             asset          start  end   radius kg    speed  mass  stamina
		Row(TEXT("rusty_pipe"),   TEXT("Rusty pipe"),   TEXT("RustyPipe"),   25.9f, 47.1f, 4.8f, 1.5f, 1.0f,  1.5f, 1.2f),
		Row(TEXT("nail_bat"),     TEXT("Nail bat"),     TEXT("NailBat"),     42.8f, 77.8f, 6.0f, 1.0f, 1.05f, 1.2f, 1.1f),
		Row(TEXT("hammer"),       TEXT("Hammer"),       TEXT("Hammer"),      8.5f,  18.5f, 4.2f, 0.7f, 1.1f,  0.9f, 1.0f),
		Row(TEXT("crowbar"),      TEXT("Crowbar"),      TEXT("Crowbar"),     29.5f, 53.7f, 5.1f, 1.5f, 1.0f,  1.5f, 1.2f),
		Row(TEXT("tire_iron"),    TEXT("Tire iron"),    TEXT("TireIron"),    20.9f, 30.9f, 6.2f, 1.0f, 1.05f, 1.1f, 1.0f),
		Row(TEXT("police_baton"), TEXT("Police baton"), TEXT("PoliceBaton"), 28.5f, 51.8f, 4.0f, 0.5f, 1.15f, 0.8f, 0.9f),
	};
	return Table;
}

const FCSWeaponData* FCSWeaponData::Find(FName Id)
{
	return All().FindByPredicate([Id](const FCSWeaponData& W) { return W.Id == Id; });
}

const FCSWeaponData* FCSWeaponData::FromChoice(int32 Choice)
{
	return All().IsValidIndex(Choice - 1) ? &All()[Choice - 1] : nullptr;
}

ACSWeapon::ACSWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the holder's animation and physics have posed the hand.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = MeshComponent;
	MeshComponent->SetMobility(EComponentMobility::Movable);
	MeshComponent->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	MeshComponent->SetSimulatePhysics(true);
}

const FCSWeaponData& ACSWeapon::GetData() const
{
	const FCSWeaponData* Found = FCSWeaponData::Find(WeaponId);
	return Found ? *Found : FCSWeaponData::All()[0];
}

ACSWeapon* ACSWeapon::Spawn(UWorld* World, const FCSWeaponData& Data, const FTransform& Transform)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	ACSWeapon* Weapon = World->SpawnActor<ACSWeapon>(ACSWeapon::StaticClass(), Transform, Params);
	if (!Weapon)
	{
		return nullptr;
	}
	Weapon->WeaponId = Data.Id;
	Weapon->bSpawned = true;
	Weapon->FinishSpawning(Transform);
	if (!Weapon->MeshComponent->GetStaticMesh())
	{
		// No mesh: nothing to hold or see. Not left in the world as an invisible physics body (#134).
		Weapon->Destroy();
		return nullptr;
	}
	return Weapon;
}

void ACSWeapon::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMesh();
}

void ACSWeapon::ApplyMesh()
{
	UStaticMesh* Mesh = Cast<UStaticMesh>(GetData().Mesh.TryLoad());
	MeshComponent->SetStaticMesh(Mesh);
	if (Mesh)
	{
		MeshComponent->SetMassOverrideInKg(NAME_None, GetData().MassKg, true);
	}
}

void ACSWeapon::BeginPlay()
{
	Super::BeginPlay();
	Home = GetActorTransform();
	// A weapon placed in a map keeps the mesh saved with it; make sure it is this weapon's.
	if (MeshComponent->GetStaticMesh() == nullptr || MeshComponent->GetStaticMesh()->GetPathName() != GetData().Mesh.ToString())
	{
		ApplyMesh();
	}
	// Simulation set in the constructor does not take before the mesh is there.
	if (State == ECSWeaponState::Loose)
	{
		SetLoose(FVector::ZeroVector);
	}
}

int32 ACSWeapon::ResetAll(UWorld* World)
{
	if (!World)
	{
		return 0;
	}
	TArray<ACSWeapon*> Weapons;
	for (TActorIterator<ACSWeapon> It(World); It; ++It)
	{
		if (!It->IsActorBeingDestroyed())
		{
			Weapons.Add(*It);
		}
	}
	int32 Destroyed = 0;
	for (ACSWeapon* Weapon : Weapons)
	{
		if (ACSCharacter* Holder = Weapon->GetHolder())
		{
			if (UCSWeaponComponent* Owner = Holder->GetWeapons())
			{
				Owner->Release();
			}
		}
		if (Weapon->bSpawned)
		{
			Weapon->Destroy();
			++Destroyed;
			continue;
		}
		Weapon->SetLoose(FVector::ZeroVector);
		Weapon->SetActorTransform(Weapon->Home, false, nullptr, ETeleportType::ResetPhysics);
		Weapon->MeshComponent->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Weapon->MeshComponent->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	return Destroyed;
}

void ACSWeapon::GetStrikeSegment(FVector& OutStart, FVector& OutEnd) const
{
	const FTransform T = GetActorTransform();
	OutStart = T.TransformPosition(FVector(GetData().StrikeStart, 0.f, 0.f));
	OutEnd = T.TransformPosition(FVector(GetData().StrikeEnd, 0.f, 0.f));
}

FTransform ACSWeapon::ComputeGrip(const USkeletalMeshComponent& Mesh)
{
	static const FName Index(TEXT("index_01_r")), Pinky(TEXT("pinky_01_r")), Middle(TEXT("middle_01_r")), Hand(TEXT("hand_r")),
		Tip(TEXT("middle_03_r"));
	for (const FName Bone : {Index, Pinky, Middle, Hand, Tip})
	{
		if (Mesh.GetBoneIndex(Bone) == INDEX_NONE)
		{
			return FTransform::Identity;
		}
	}
	const FVector I = Mesh.GetSocketLocation(Index), P = Mesh.GetSocketLocation(Pinky), M = Mesh.GetSocketLocation(Middle);
	const FVector H = Mesh.GetSocketLocation(Hand), T = Mesh.GetSocketLocation(Tip);
	FVector X = (I - P).GetSafeNormal();
	const FVector Knuckle = (M - H).GetSafeNormal();
	FVector Palmward = T - M;
	Palmward = (Palmward - X * FVector::DotProduct(Palmward, X)).GetSafeNormal();
	FVector Y = (Knuckle - X * FVector::DotProduct(Knuckle, X)).GetSafeNormal();
	const float Tilt = FMath::DegreesToRadians(GripTiltDeg);
	const FVector TiltedX = (X * FMath::Cos(Tilt) + Y * FMath::Sin(Tilt)).GetSafeNormal();
	const FVector TiltedY = (Y * FMath::Cos(Tilt) - X * FMath::Sin(Tilt)).GetSafeNormal();
	const FVector Grip = (I + P) * 0.5f + Palmward * GripPalmwardCm;
	// The mesh came from Blender with its +Y flipped into Unreal's -Y (the FBX axis conversion), so the
	// Blender frame's Y (toward the knuckles) is the mesh's -Y here.
	return FTransform(FRotationMatrix::MakeFromXY(TiltedX, -TiltedY).Rotator(), Grip);
}

FTransform ACSWeapon::ComputeStow(const USkeletalMeshComponent& Mesh)
{
	static const FName Thigh(TEXT("thigh_r")), Calf(TEXT("calf_r")), Pelvis(TEXT("pelvis"));
	if (Mesh.GetBoneIndex(Thigh) == INDEX_NONE || Mesh.GetBoneIndex(Calf) == INDEX_NONE || Mesh.GetBoneIndex(Pelvis) == INDEX_NONE)
	{
		return FTransform::Identity;
	}
	const FVector Hip = Mesh.GetSocketLocation(Thigh);
	const FVector Down = (Mesh.GetSocketLocation(Calf) - Hip).GetSafeNormal();
	FVector Out = Hip - Mesh.GetSocketLocation(Pelvis);
	Out = (Out - Down * FVector::DotProduct(Out, Down)).GetSafeNormal();
	// Grip just below the hip and outside the thigh, the head hanging down along it.
	const FVector Grip = Hip + Out * 12.f + Down * 5.f;
	return FTransform(FRotationMatrix::MakeFromXY(Down, Out).Rotator(), Grip);
}

void ACSWeapon::SetHeld(ACSCharacter* InHolder)
{
	State = ECSWeaponState::Held;
	Holder = InHolder;
	MeshComponent->SetSimulatePhysics(false);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorTickEnabled(true);
	if (InHolder && InHolder->GetMesh())
	{
		AddTickPrerequisiteComponent(InHolder->GetMesh());
	}
	FollowHolder();
}

void ACSWeapon::SetStowed(ACSCharacter* InHolder)
{
	SetHeld(InHolder);
	State = ECSWeaponState::Stowed;
	FollowHolder();
}

void ACSWeapon::SetLoose(const FVector& Velocity)
{
	if (ACSCharacter* Old = Holder.Get())
	{
		if (Old->GetMesh())
		{
			RemoveTickPrerequisiteComponent(Old->GetMesh());
		}
	}
	ACSCharacter* From = Holder.Get();
	State = ECSWeaponState::Loose;
	Holder = nullptr;
	SetActorTickEnabled(false);
	MeshComponent->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(ClearHolderTimer);
	}
	if (From && World)
	{
		// Out of a hand it starts inside the hand, arm and legs: pass through bodies until it is clear.
		MeshComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		MeshComponent->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		ClearingFrom = From;
		ClearingSince = World->GetTimeSeconds();
		World->GetTimerManager().SetTimer(ClearHolderTimer, this, &ACSWeapon::CheckClearOfHolder, ClearHolderCheckSeconds, true);
	}
	MeshComponent->SetSimulatePhysics(true);
	MeshComponent->SetPhysicsLinearVelocity(Velocity);
}

bool ACSWeapon::IsClearOf(const FBox& Box, const FVector& CapsuleCentre, float Radius, float HalfHeight, float Margin)
{
	const FVector Closest = Box.GetClosestPointTo(CapsuleCentre);
	const float Z = FMath::Clamp<float>(Closest.Z, CapsuleCentre.Z - HalfHeight + Radius, CapsuleCentre.Z + HalfHeight - Radius);
	const FVector Axis(CapsuleCentre.X, CapsuleCentre.Y, Z);
	// Clear when the box's nearest point to the capsule's axis is outside the capsule by Margin.
	return FVector::Dist(Box.GetClosestPointTo(Axis), Axis) > Radius + Margin;
}

void ACSWeapon::CheckClearOfHolder()
{
	const UWorld* World = GetWorld();
	const ACSCharacter* From = ClearingFrom.Get();
	const UCapsuleComponent* Capsule = From ? From->GetCapsuleComponent() : nullptr;
	const bool bTimedOut = !World || World->GetTimeSeconds() - ClearingSince > ClearHolderMaxSeconds;
	const FBox Box = MeshComponent->Bounds.GetBox();
	// Clear of the capsule and of the posed body (a wide stance puts the feet outside the capsule).
	const USkeletalMeshComponent* Body = From ? From->GetMesh() : nullptr;
	const bool bClearOfBody = !Body || !Box.ExpandBy(5.f).Intersect(Body->Bounds.GetBox());
	if (State != ECSWeaponState::Loose || !Capsule || bTimedOut
		|| (bClearOfBody && IsClearOf(Box, Capsule->GetComponentLocation(), Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(), 10.f)))
	{
		RestoreBodyCollision();
	}
}

void ACSWeapon::RestoreBodyCollision()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClearHolderTimer);
	}
	ClearHolderTimer.Invalidate();
	ClearingFrom = nullptr;
	if (State == ECSWeaponState::Loose)
	{
		MeshComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		MeshComponent->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	}
}

void ACSWeapon::FollowHolder()
{
	const ACSCharacter* H = Holder.Get();
	const USkeletalMeshComponent* Mesh = H ? H->GetMesh() : nullptr;
	if (!Mesh || State == ECSWeaponState::Loose)
	{
		return;
	}
	const FTransform T = State == ECSWeaponState::Held ? ComputeGrip(*Mesh) : ComputeStow(*Mesh);
	SetActorTransform(T, false, nullptr, ETeleportType::TeleportPhysics);
}

void ACSWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State != ECSWeaponState::Loose && !Holder.IsValid())
	{
		// The holder went away without letting go (destroyed): fall where it is.
		SetLoose(FVector::ZeroVector);
		return;
	}
	FollowHolder();
}
