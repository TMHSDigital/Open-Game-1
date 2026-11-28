// Damage per body part and its bruises (decision 0027): landed hits add to the body part they
// struck, two hits bruise more than one, other parts stay clean, the bruise reaches the mesh's
// vertex colours (body and first-person body), and hiding bruises or resetting clears them.
// (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Damage).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CSTargetDummy.h"
#include "CSDamageComponent.h"
#include "CSMovementTuning.h"
#include "CSPhysicsBodyComponent.h"
#include "CSPlayTestRig.h"
#include "Components/SkinnedMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSDamageForHitTest, "CombatSimulator.CS.Damage.ForHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSDamageForHitTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("A hit of BruiseFullSpeed fully bruises"), UCSDamageComponent::DamageForHit(600.f, 600.f), 1.f);
	TestEqual(TEXT("Half of it, half"), UCSDamageComponent::DamageForHit(300.f, 600.f), 0.5f);
	TestEqual(TEXT("More than it is still 1"), UCSDamageComponent::DamageForHit(5000.f, 600.f), 1.f);
	TestEqual(TEXT("Nothing for nothing"), UCSDamageComponent::DamageForHit(0.f, 600.f), 0.f);
	TestTrue(TEXT("A zero BruiseFullSpeed does not divide by zero"), FMath::IsFinite(UCSDamageComponent::DamageForHit(10.f, 0.f)));
	return true;
}

namespace CSDamageTests
{
	using namespace CSPlayRig;

	const FName Struck(TEXT("lowerarm_l"));

	struct FRun
	{
		int32 Stage = 0;
		double StageStart = 0.0;
		int32 Vertex = INDEX_NONE;
		float FirstDamage = 0.f;
		float FirstValue = 1.f;
		TWeakObjectPtr<ACSTargetDummy> Dummy;
	};

	/** A punch-sized contact on the forearm, from in front. */
	void Punch(ACSTargetDummy* Dummy)
	{
		const FVector Point = Dummy->GetMesh()->GetSocketLocation(Struck);
		const FVector From = Point + Dummy->GetActorForwardVector() * 40.f;
		Dummy->GetPhysicsBody()->ReceiveContact(nullptr, Struck, (Point - From).GetSafeNormal() * 500.f, 6.f, From, Point, 1.f, true);
	}

	/** Skinned meshes of the dummy that use its body mesh, and how many of them carry a vertex colour override on LOD 0. */
	int32 CountOverrides(ACSTargetDummy* Dummy, int32& OutMeshes)
	{
		TInlineComponentArray<USkinnedMeshComponent*> Meshes(Dummy);
		int32 With = 0;
		OutMeshes = 0;
		for (const USkinnedMeshComponent* Mesh : Meshes)
		{
			if (Mesh->GetSkinnedAsset() == Dummy->GetMesh()->GetSkinnedAsset())
			{
				++OutMeshes;
				With += Mesh->LODInfo.IsValidIndex(0) && Mesh->LODInfo[0].OverrideVertexColors != nullptr ? 1 : 0;
			}
		}
		return With;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSDamageBruisesTest, "CombatSimulator.CS.Damage.Bruises",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSDamageBruisesTest::RunTest(const FString& Parameters)
{
	using namespace CSDamageTests;
	StartPlay(this, PlaneMap, 1.f);
	TSharedRef<FRun> Run = MakeShared<FRun>();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Run]()
	{
		UWorld* World = PlayWorld();
		if (!World)
		{
			AddError(TEXT("No play world"));
			return true;
		}
		const double Now = World->GetTimeSeconds();
		ACSTargetDummy* Dummy = Run->Dummy.Get();
		UCSDamageComponent* Damage = Dummy ? Dummy->GetDamage() : nullptr;
		if (Run->Stage > 0 && !Damage)
		{
			AddError(TEXT("The dummy or its damage component is gone"));
			return true;
		}
		int32 Meshes = 0;
		switch (Run->Stage)
		{
		case 0:
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Run->Dummy = World->SpawnActor<ACSTargetDummy>(ACSTargetDummy::StaticClass(), FTransform(FVector(-1500.f, 0.f, 100.f)), Params);
			Run->Stage = 1;
			Run->StageStart = Now;
			return false;
		}
		case 1:
			if (Now - Run->StageStart < 1.0)
			{
				return false; // settle on its feet
			}
			TestTrue(TEXT("The skin weights can be read, so bruises can show"), Damage->CanShowBruises());
			Run->Vertex = Damage->FindVertexMostOn(Struck);
			TestTrue(TEXT("A vertex belongs to the forearm"), Run->Vertex != INDEX_NONE);
			TestEqual(TEXT("Unhurt: its vertex value is 1"), Damage->GetVertexValue(Run->Vertex), 1.f);
			TestEqual(TEXT("Unhurt: no override on the mesh"), CountOverrides(Dummy, Meshes), 0);
			Punch(Dummy);
			Run->FirstDamage = Damage->GetDamage(Struck);
			Run->FirstValue = Damage->GetVertexValue(Run->Vertex);
			AddInfo(FString::Printf(TEXT("One punch-sized hit: forearm damage %.3f, vertex value %.3f"), Run->FirstDamage, Run->FirstValue));
			TestEqual(TEXT("One hit counted on the forearm"), Damage->GetHitCount(Struck), 1);
			TestTrue(TEXT("The hit bruised the forearm"), Run->FirstDamage > 0.f && Run->FirstDamage < 1.f);
			TestTrue(TEXT("Its vertex darkened"), Run->FirstValue < 1.f);
			TestEqual(TEXT("The other forearm is clean"), Damage->GetDamage(TEXT("lowerarm_r")), 0.f);
			TestEqual(TEXT("The head is clean"), Damage->GetDamage(TEXT("head")), 0.f);
			Run->Stage = 2;
			return false;
		case 2:
		{
			// The bruises are written the frame after the hit.
			const int32 With = CountOverrides(Dummy, Meshes);
			AddInfo(FString::Printf(TEXT("%d of %d meshes using the body mesh carry the bruises"), With, Meshes));
			TestTrue(TEXT("The body and the first-person body both use the body mesh"), Meshes >= 2);
			TestEqual(TEXT("Every one of them carries the bruises"), With, Meshes);
			Punch(Dummy);
			const float Second = Damage->GetDamage(Struck);
			AddInfo(FString::Printf(TEXT("Two hits: forearm damage %.3f, vertex value %.3f"), Second, Damage->GetVertexValue(Run->Vertex)));
			TestEqual(TEXT("Two hits counted"), Damage->GetHitCount(Struck), 2);
			TestTrue(TEXT("Hit twice is more bruised than hit once"), Second > Run->FirstDamage);
			TestTrue(TEXT("... and its vertex darker"), Damage->GetVertexValue(Run->Vertex) < Run->FirstValue);
			Run->Stage = 3;
			return false;
		}
		case 3:
		{
			const float Kept = Damage->GetDamage(Struck);
			UCSDamageComponent::SetBruisesShown(false);
			TestEqual(TEXT("Hidden: no mesh carries the bruises"), CountOverrides(Dummy, Meshes), 0);
			TestEqual(TEXT("Hidden: the damage is kept"), Damage->GetDamage(Struck), Kept);
			UCSDamageComponent::SetBruisesShown(true);
			TestEqual(TEXT("Shown again: back on every mesh"), CountOverrides(Dummy, Meshes), Meshes);
			Damage->ResetDamage();
			TestEqual(TEXT("Reset: no damage"), Damage->GetDamage(Struck), 0.f);
			TestEqual(TEXT("Reset: no hits counted"), Damage->GetHitCount(Struck), 0);
			TestEqual(TEXT("Reset: no mesh carries bruises"), CountOverrides(Dummy, Meshes), 0);
			Dummy->Destroy();
			return true;
		}
		default:
			return true;
		}
	}));
	EndPlay();
	return true;
}

#endif
