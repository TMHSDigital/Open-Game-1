// Weapons: the table, holding, putting away, picking up and dropping (decisions 0028, 0029).
// Run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Weapons

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CSGameMode.h"
#include "../CSTargetDummy.h"
#include "../Playtest/CSPlaytestRunner.h"
#include "../Run/CSRunDirector.h"
#include "../Run/CSRunSetup.h"
#include "../Run/CSRunStore.h"
#include "CSPhysicsBodyComponent.h"
#include "CSPlayTestRig.h"
#include "CSStrikeComponent.h"
#include "CSWeapon.h"
#include "CSWeaponComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"

namespace CSWeaponTests
{
	using namespace CSPlayRig;
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FStage
	{
		int32 Stage = 0;
		double StageStart = 0.0;
		TWeakObjectPtr<ACSWeapon> A, B, C;
		void Next()
		{
			++Stage;
			StageStart = FPlatformTime::Seconds();
		}
		double Waited() const { return FPlatformTime::Seconds() - StageStart; }
	};

	const FCSWeaponData& Pipe() { return *FCSWeaponData::Find(TEXT("rusty_pipe")); }

	ACSWeapon* SpawnAt(ACSCharacter& Near, const FCSWeaponData& Data, float Forward, float Side)
	{
		const FVector At = Near.GetActorLocation() + Near.GetActorForwardVector() * Forward + Near.GetActorRightVector() * Side
			- FVector(0.f, 0.f, 70.f);
		return ACSWeapon::Spawn(Near.GetWorld(), Data, FTransform(At));
	}

	int32 CountWeapons(UWorld* World, bool bHeldOnly)
	{
		int32 Count = 0;
		for (TActorIterator<ACSWeapon> It(World); It; ++It)
		{
			if (!It->IsActorBeingDestroyed() && (!bHeldOnly || It->GetHolder()))
			{
				++Count;
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsTableTest, "CombatSimulator.CS.Weapons.TableHasSix", CSWeaponTests::TestFlags)
bool FCSWeaponsTableTest::RunTest(const FString& Parameters)
{
	const TArray<FCSWeaponData>& All = FCSWeaponData::All();
	TestEqual(TEXT("Six weapons"), All.Num(), 6);
	TSet<FName> Ids;
	for (const FCSWeaponData& W : All)
	{
		TestFalse(FString::Printf(TEXT("%s: id unique"), *W.Id.ToString()), Ids.Contains(W.Id));
		Ids.Add(W.Id);
		TestTrue(FString::Printf(TEXT("%s: striking part runs out along the weapon"), *W.Id.ToString()), W.StrikeEnd > W.StrikeStart && W.StrikeStart >= 0.f);
		TestTrue(FString::Printf(TEXT("%s: has a weight"), *W.Id.ToString()), W.MassKg > 0.f);
		TestNotNull(FString::Printf(TEXT("%s: mesh loads (%s)"), *W.Id.ToString(), *W.Mesh.ToString()), Cast<UStaticMesh>(W.Mesh.TryLoad()));
		TestEqual(FString::Printf(TEXT("%s: found by id"), *W.Id.ToString()), FCSWeaponData::Find(W.Id), &W);
	}
	TestEqual(TEXT("The pipe is first"), All[0].Id, FName(TEXT("rusty_pipe")));
	TestNull(TEXT("An unknown id is not found"), FCSWeaponData::Find(TEXT("sword")));
	TestEqual(TEXT("Index 0 is none"), FCSWeaponData::FromChoice(0), static_cast<const FCSWeaponData*>(nullptr));
	TestEqual(TEXT("Choice 1 is the pipe"), FCSWeaponData::FromChoice(1), &All[0]);
	TestEqual(TEXT("Past the table is none"), FCSWeaponData::FromChoice(7), static_cast<const FCSWeaponData*>(nullptr));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsHoldingTest, "CombatSimulator.CS.Weapons.Holding", CSWeaponTests::TestFlags)
bool FCSWeaponsHoldingTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponTests;
	UCSRunStore::bUseFile = false;
	StartPlay(this, PlaneMap, 1.5f);
	TSharedRef<FStage> S = MakeShared<FStage>();
	S->StageStart = FPlatformTime::Seconds();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, S]()
	{
		UWorld* World = PlayWorld();
		ACSGameMode* Mode = World ? Cast<ACSGameMode>(World->GetAuthGameMode()) : nullptr;
		UCSRunDirector* Director = Mode ? Mode->GetRunDirector() : nullptr;
		if (!Director || S->Waited() > 30.0)
		{
			AddError(FString::Printf(TEXT("Stage %d did not finish"), S->Stage));
			return true;
		}
		FCSPlaytestContext C;
		C.World = World;
		C.Mode = Mode;
		C.Controller = World->GetFirstPlayerController();
		ACSCharacter* Player = C.Player();
		UCSWeaponComponent* Weapons = Player ? Player->GetWeapons() : nullptr;
		switch (S->Stage)
		{
		case 0:
		{
			if (!Weapons)
			{
				return false;
			}
			FCSRunSetup Setup;
			Setup.SetValue(TEXT("Dummies"), 1.f);
			Setup.SetValue(TEXT("Distance"), 400.f);
			Setup.SetValue(TEXT("TimeLimit"), 0.f);
			FString Reason;
			TestTrue(TEXT("The run starts"), Director->StartRun(Setup, Reason));
			S->Next();
			return false;
		}
		case 1:
		{
			if (Mode->IsResetPending() || !C.Dummy() || !Weapons || S->Waited() < 1.0)
			{
				return false;
			}
			TestNull(TEXT("A fighter starts with no weapon"), Weapons->GetWeapon());
			// A: the pipe, loose in front. Give it to the hand.
			S->A = SpawnAt(*Player, Pipe(), 80.f, 0.f);
			ACSWeapon* A = S->A.Get();
			if (!TestNotNull(TEXT("A weapon spawns"), A))
			{
				return true;
			}
			TestEqual(TEXT("A spawned weapon is loose"), A->GetState(), ECSWeaponState::Loose);
			S->Next();
			return false;
		}
		case 2:
		{
			// The physics state of a new component is made over the next frames.
			if (S->Waited() < 0.2)
			{
				return false;
			}
			ACSWeapon* A = S->A.Get();
			TestTrue(TEXT("A loose weapon simulates"), A->GetMeshComponent()->IsSimulatingPhysics());
			TestTrue(TEXT("Give takes it"), Weapons->Give(A, true));
			TestEqual(TEXT("Given to the hand: held"), A->GetState(), ECSWeaponState::Held);
			TestEqual(TEXT("Its holder is the player"), A->GetHolder(), Player);
			TestEqual(TEXT("The component reports it held"), Weapons->GetHeldWeapon(), A);
			TestFalse(TEXT("A held weapon does not simulate"), A->GetMeshComponent()->IsSimulatingPhysics());
			TestEqual(TEXT("A held weapon has no collision"), A->GetMeshComponent()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
			S->Next();
			return false;
		}
		case 3:
		{
			if (S->Waited() < 0.2)
			{
				return false;
			}
			ACSWeapon* A = S->A.Get();
			const FVector Hand = Player->GetMesh()->GetSocketLocation(TEXT("hand_r"));
			TestTrue(FString::Printf(TEXT("A held weapon is at the hand (%.1f cm)"), FVector::Dist(A->GetActorLocation(), Hand)),
				FVector::Dist(A->GetActorLocation(), Hand) < 15.f);
			// Put away: at the right hip.
			TestTrue(TEXT("Put away"), Weapons->ToggleDraw());
			TestEqual(TEXT("Put away: stowed"), A->GetState(), ECSWeaponState::Stowed);
			TestNull(TEXT("Stowed is not held"), Weapons->GetHeldWeapon());
			TestEqual(TEXT("Stowed is still carried"), Weapons->GetWeapon(), A);
			S->Next();
			return false;
		}
		case 4:
		{
			if (S->Waited() < 0.2)
			{
				return false;
			}
			ACSWeapon* A = S->A.Get();
			const FVector Hip = Player->GetMesh()->GetSocketLocation(TEXT("thigh_r"));
			TestTrue(FString::Printf(TEXT("A stowed weapon is at the right hip (%.1f cm)"), FVector::Dist(A->GetActorLocation(), Hip)),
				FVector::Dist(A->GetActorLocation(), Hip) < 30.f);
			TestTrue(TEXT("Drawn again"), Weapons->ToggleDraw());
			TestEqual(TEXT("Drawn: held"), A->GetState(), ECSWeaponState::Held);
			// Refused mid-strike.
			TestTrue(TEXT("A jab starts"), Player->StrikeWith(ECSStrikeMove::Jab));
			TestFalse(TEXT("No putting away mid-strike"), Weapons->ToggleDraw());
			TestFalse(TEXT("No dropping mid-strike"), Weapons->Drop());
			TestFalse(TEXT("No pickup or draw mid-strike"), Weapons->Interact());
			TestEqual(TEXT("Still held after the refusals"), A->GetState(), ECSWeaponState::Held);
			S->Next();
			return false;
		}
		case 5:
		{
			if (Player->GetStrike()->GetPhase() != ECSStrikePhase::None)
			{
				return false;
			}
			// Ragdoll with the weapon in hand: it stays held, refused while down.
			Player->GetPhysicsBody()->EnterRagdoll();
			S->Next();
			return false;
		}
		case 6:
		{
			if (S->Waited() < 0.5)
			{
				return false;
			}
			ACSWeapon* A = S->A.Get();
			TestTrue(TEXT("The player is down"), Player->IsRagdolled());
			TestEqual(TEXT("A knockdown keeps the weapon in hand"), A->GetState(), ECSWeaponState::Held);
			TestEqual(TEXT("And with no collision"), A->GetMeshComponent()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
			TestFalse(TEXT("No dropping while down"), Weapons->Drop());
			TestFalse(TEXT("No putting away while down"), Weapons->ToggleDraw());
			const FVector Hand = Player->GetMesh()->GetSocketLocation(TEXT("hand_r"));
			TestTrue(TEXT("Down, the weapon is still at the hand"), FVector::Dist(A->GetActorLocation(), Hand) < 15.f);
			S->Next();
			return false;
		}
		case 7:
		{
			// Back up (or as good as: wait out the get-up).
			if (Player->IsRagdolled() || Player->GetPhysicsBody()->IsGettingUp())
			{
				return false;
			}
			ACSWeapon* A = S->A.Get();
			TestEqual(TEXT("Up again, still held"), A->GetState(), ECSWeaponState::Held);
			// Pickup choice: B ahead, C behind; the nearest one in front is taken and A is dropped for it.
			S->B = SpawnAt(*Player, *FCSWeaponData::Find(TEXT("hammer")), 70.f, 0.f);
			S->C = SpawnAt(*Player, *FCSWeaponData::Find(TEXT("crowbar")), -50.f, 0.f);
			S->Next();
			return false;
		}
		case 8:
		{
			if (S->Waited() < 0.6)
			{
				return false;
			}
			ACSWeapon* A = S->A.Get();
			ACSWeapon* B = S->B.Get();
			TestEqual(TEXT("The pickup in reach in front is the hammer"), Weapons->FindPickup(), B);
			TestTrue(TEXT("Interact picks it up"), Weapons->Interact());
			TestEqual(TEXT("The hammer is held"), Weapons->GetHeldWeapon(), B);
			TestEqual(TEXT("The pipe was dropped for it"), A->GetState(), ECSWeaponState::Loose);
			TestNull(TEXT("The dropped pipe has no holder"), A->GetHolder());
			TestTrue(TEXT("The dropped pipe simulates"), A->GetMeshComponent()->IsSimulatingPhysics());
			// A weapon someone holds is never a pickup.
			ACSTargetDummy* Dummy = C.Dummy();
			TestTrue(TEXT("The dummy takes the crowbar"), Dummy->GetWeapons()->Give(S->C.Get(), true));
			C.PlaceAtDummy(60.f, 0.f);
			S->Next();
			return false;
		}
		case 9:
		{
			if (S->Waited() < 0.3)
			{
				return false;
			}
			TestTrue(TEXT("The dummy's crowbar is not a pickup"), Weapons->FindPickup() != S->C.Get());
			TestTrue(TEXT("Drop"), Weapons->Drop());
			TestNull(TEXT("Dropped: nothing carried"), Weapons->GetWeapon());
			TestFalse(TEXT("Nothing to put away"), Weapons->ToggleDraw());
			Mode->ResetPlayground();
			S->Next();
			return false;
		}
		case 10:
		{
			if (Mode->IsResetPending() || !Player || S->Waited() < 0.5)
			{
				return false;
			}
			TestEqual(TEXT("After a reset nobody holds a weapon"), CountWeapons(World, true), 0);
			TestEqual(TEXT("And the spawned weapons are gone"), CountWeapons(World, false), 0);
			return true;
		}
		default:
			return true;
		}
	}));
	EndPlay();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]() { UCSRunStore::bUseFile = true; return true; }));
	return true;
}

#endif
