// Weapons: the table, holding, putting away, picking up and dropping (decisions 0028, 0029).
// Run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Weapons

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CSGameMode.h"
#include "../CSTargetDummy.h"
#include "../Opponent/CSOpponentController.h"
#include "../Playtest/CSPlaytestRunner.h"
#include "../Run/CSRunDirector.h"
#include "../Run/CSRunSetup.h"
#include "../Run/CSRunStore.h"
#include "CSPhysicsBodyComponent.h"
#include "CSPlayTestRig.h"
#include "CSGuardComponent.h"
#include "CSMovementTuning.h"
#include "CSStaminaComponent.h"
#include "CSStrikeComponent.h"
#include "CSStrikeMove.h"
#include "CSWeapon.h"
#include "CSWeaponComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Settings/ProjectPackagingSettings.h"

namespace CSWeaponTests
{
	using namespace CSPlayRig;
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/**
	 * The stage a latent test is at. Waits within a stage are in game time, so a stage gets the same
	 * number of game seconds (physics settling, a get-up, a strike) however slowly a loaded machine
	 * draws frames (issue #150); the time-out is on the wall clock.
	 */
	struct FStage
	{
		int32 Stage = 0;
		double StageStart = FPlatformTime::Seconds();
		double GameStart = -1.0;
		TWeakObjectPtr<ACSWeapon> A, B, C;
		void Next()
		{
			++Stage;
			StageStart = FPlatformTime::Seconds();
			const UWorld* World = PlayWorld();
			GameStart = World ? World->GetTimeSeconds() : -1.0;
		}
		/** Game seconds since the stage began (counted from the first frame with a play world). */
		double Waited()
		{
			const UWorld* World = PlayWorld();
			if (!World)
			{
				return 0.0;
			}
			if (GameStart < 0.0)
			{
				GameStart = World->GetTimeSeconds();
			}
			return World->GetTimeSeconds() - GameStart;
		}
		/** Wall-clock seconds since the stage began: for time-outs only. */
		double WallWaited() const { return FPlatformTime::Seconds() - StageStart; }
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

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, S]()
	{
		UWorld* World = PlayWorld();
		ACSGameMode* Mode = World ? Cast<ACSGameMode>(World->GetAuthGameMode()) : nullptr;
		UCSRunDirector* Director = Mode ? Mode->GetRunDirector() : nullptr;
		if (!Director || S->WallWaited() > 30.0)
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
			ACSWeapon* A = S->A.Get();
			ACSWeapon* B = S->B.Get();
			// The new weapons drop to the floor: wait until both lie still (at most 3 s).
			const auto Resting = [](const ACSWeapon* W) { return !W || W->GetMeshComponent()->GetPhysicsLinearVelocity().Size() < 5.f; };
			if (S->Waited() < 0.6 || (S->Waited() < 3.0 && (!Resting(B) || !Resting(S->C.Get()))))
			{
				return false;
			}
			// Say what the player saw when a check below fails, since a full-suite failure cannot be rerun.
			ACSWeapon* Found = Weapons->FindPickup();
			const FVector ToB = B ? B->GetMeshComponent()->Bounds.Origin - Player->GetActorLocation() : FVector::ZeroVector;
			const FString Seen = FString::Printf(TEXT(" (found %s; hammer %.0f cm away at %.0f deg; ragdolled %d, getting up %d, strike phase %d)"),
				Found ? *Found->GetName() : TEXT("none"), ToB.Size2D(),
				FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(ToB.GetSafeNormal2D(), Player->GetActorForwardVector().GetSafeNormal2D()))),
				int32(Player->IsRagdolled()), int32(Player->GetPhysicsBody()->IsGettingUp()), int32(Player->GetStrike()->GetPhase()));
			TestEqual(TEXT("The pickup in reach in front is the hammer") + Seen, Found, B);
			TestTrue(TEXT("Interact picks it up") + Seen, Weapons->Interact());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsMovesTableTest, "CombatSimulator.CS.Weapons.MovesNeedAWeapon", CSWeaponTests::TestFlags)
bool FCSWeaponsMovesTableTest::RunTest(const FString& Parameters)
{
	const TArray<FCSStrikeMoveData> Rows = FCSStrikeMoveData::Defaults();
	for (const ECSStrikeMove Move : {ECSStrikeMove::WeaponForehand, ECSStrikeMove::WeaponBackhand})
	{
		const FCSStrikeMoveData& Row = Rows[int32(Move)];
		TestEqual(TEXT("Rows are in move order"), Row.Move, Move);
		TestTrue(FString::Printf(TEXT("The %s is a weapon move"), *FCSStrikeMoveData::Describe(Move)), Row.bWeapon);
		TestTrue(TEXT("Swung with the right hand"), Row.bRightSide);
		TestFalse(TEXT("Not a kick"), Row.bLeg);
	}
	TestEqual(TEXT("forehand swing"), FCSStrikeMoveData::Describe(ECSStrikeMove::WeaponForehand), FString(TEXT("forehand swing")));
	TestEqual(TEXT("backhand swing"), FCSStrikeMoveData::Describe(ECSStrikeMove::WeaponBackhand), FString(TEXT("backhand swing")));
	for (int32 i = 0; i <= int32(ECSStrikeMove::Kick); ++i)
	{
		TestFalse(TEXT("The bare-handed moves are not weapon moves"), Rows[i].bWeapon);
	}
	// The forehand hits harder and reaches further than the straight.
	TestTrue(TEXT("Forehand heavier than the straight"), Rows[int32(ECSStrikeMove::WeaponForehand)].MassScale > Rows[int32(ECSStrikeMove::Straight)].MassScale);
	TestTrue(TEXT("Forehand reaches further than the straight"), Rows[int32(ECSStrikeMove::WeaponForehand)].ReachScale > Rows[int32(ECSStrikeMove::Straight)].ReachScale);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsSwingingTest, "CombatSimulator.CS.Weapons.Swinging", CSWeaponTests::TestFlags)
bool FCSWeaponsSwingingTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponTests;
	UCSRunStore::bUseFile = false;
	StartPlay(this, PlaneMap, 1.5f);
	TSharedRef<FStage> S = MakeShared<FStage>();
	TSharedRef<float> StraightStamina = MakeShared<float>(0.f);
	TSharedRef<float> StraightChange = MakeShared<float>(0.f);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, S, StraightStamina, StraightChange]()
	{
		UWorld* World = PlayWorld();
		ACSGameMode* Mode = World ? Cast<ACSGameMode>(World->GetAuthGameMode()) : nullptr;
		UCSRunDirector* Director = Mode ? Mode->GetRunDirector() : nullptr;
		if (!Director || S->WallWaited() > 30.0)
		{
			AddError(FString::Printf(TEXT("Stage %d did not finish"), S->Stage));
			return true;
		}
		FCSPlaytestContext C;
		C.World = World;
		C.Mode = Mode;
		C.Controller = World->GetFirstPlayerController();
		ACSCharacter* Player = C.Player();
		ACSTargetDummy* Dummy = C.Dummy();
		UCSStrikeComponent* Strike = Player ? Player->GetStrike() : nullptr;
		UCSWeaponComponent* Weapons = Player ? Player->GetWeapons() : nullptr;
		const bool bIdle = Strike && Strike->GetPhase() == ECSStrikePhase::None;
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
			Setup.SetValue(TEXT("Distance"), 300.f);
			Setup.SetValue(TEXT("TimeLimit"), 0.f);
			FString Reason;
			TestTrue(TEXT("The run starts"), Director->StartRun(Setup, Reason));
			S->Next();
			return false;
		}
		case 1:
		{
			if (Mode->IsResetPending() || !Dummy || !Weapons || S->Waited() < 1.0)
			{
				return false;
			}
			TestFalse(TEXT("No forehand without a weapon"), Strike->StartMove(ECSStrikeMove::WeaponForehand));
			// The straight on a standing dummy, for comparison.
			C.PlaceAtDummy(80.f, 0.f);
			Player->GetStamina()->Refill();
			S->Next();
			return false;
		}
		case 2:
		{
			if (S->Waited() < 0.6)
			{
				return false;
			}
			const float Before = Player->GetStamina()->GetCurrent();
			TestTrue(TEXT("A straight starts"), Player->StrikeWith(ECSStrikeMove::Straight));
			*StraightStamina = Before - Player->GetStamina()->GetCurrent();
			S->Next();
			return false;
		}
		case 3:
		{
			if (!bIdle)
			{
				return false;
			}
			TestTrue(TEXT("The straight landed"), Strike->HasLanded());
			*StraightChange = Dummy->GetPhysicsBody()->GetLastContact().VelocityChange;
			Mode->ResetPlayground();
			S->Next();
			return false;
		}
		case 4:
		{
			if (Mode->IsResetPending() || !Dummy || !Player || S->Waited() < 1.0)
			{
				return false;
			}
			// Armed: the attack key swings.
			S->A = SpawnAt(*Player, Pipe(), 0.f, 30.f);
			TestTrue(TEXT("Given the pipe"), Weapons->Give(S->A.Get(), true));
			C.PlaceAtDummy(80.f, 0.f);
			Player->GetStamina()->Refill();
			S->Next();
			return false;
		}
		case 5:
		{
			if (S->Waited() < 0.6)
			{
				return false;
			}
			const float Before = Player->GetStamina()->GetCurrent();
			TestTrue(TEXT("The attack key starts a strike"), Player->Attack());
			TestEqual(TEXT("Armed, the attack is a forehand"), Strike->GetMove(), ECSStrikeMove::WeaponForehand);
			TestTrue(TEXT("The forehand plays its clip"), Strike->IsPlayingClip());
			const UCSMovementTuning& T = Player->GetActiveTuning();
			const FCSWeaponData& P = Pipe();
			const FCSStrikeMoveData& Row = Strike->GetMoveData(ECSStrikeMove::WeaponForehand);
			TestEqual(TEXT("The forehand costs its stamina times the pipe's"), Before - Player->GetStamina()->GetCurrent(),
				Row.StaminaCost * P.StaminaScale, 0.5f);
			TestEqual(TEXT("Its hit mass is the move's times the pipe's"), Strike->GetStrikeMass(), T.PunchMass * Row.MassScale * P.EffectiveMassScale, 0.01f);
			TestEqual(TEXT("Its hit speed is the move's times the pipe's"), Strike->GetStrikeSpeed(), T.PunchSpeed * Row.SpeedScale * P.SpeedScale, 0.01f);
			S->Next();
			return false;
		}
		case 6:
		{
			if (!bIdle)
			{
				return false;
			}
			TestTrue(TEXT("The forehand landed"), Strike->HasLanded());
			TestTrue(FString::Printf(TEXT("The forehand hit harder than the straight (%.0f against %.0f)"),
				Dummy->GetPhysicsBody()->GetLastContact().VelocityChange, *StraightChange),
				Dummy->GetPhysicsBody()->GetLastContact().VelocityChange > *StraightChange);
			TestTrue(TEXT("Pressed again: a strike"), Player->Attack());
			TestEqual(TEXT("Right after a forehand, the backhand"), Strike->GetMove(), ECSStrikeMove::WeaponBackhand);
			S->Next();
			return false;
		}
		case 7:
		{
			if (!bIdle)
			{
				return false;
			}
			TestTrue(TEXT("Put away"), Weapons->ToggleDraw());
			S->Next();
			return false;
		}
		case 8:
		{
			if (S->Waited() < 1.5)
			{
				return false;
			}
			TestTrue(TEXT("Put away, the attack key"), Player->Attack());
			TestEqual(TEXT("Put away, the attack is a jab"), Strike->GetMove(), ECSStrikeMove::Jab);
			S->Next();
			return false;
		}
		case 9:
		{
			if (!bIdle)
			{
				return false;
			}
			// On a guard: the dummy holds a high guard; a forehand at chest height is blocked and costs
			// the dummy more stamina than a straight's block.
			Mode->ResetPlayground();
			S->Next();
			return false;
		}
		case 10:
		{
			if (Mode->IsResetPending() || !Dummy || !Player || S->Waited() < 1.0)
			{
				return false;
			}
			S->A = SpawnAt(*Player, Pipe(), 0.f, 30.f);
			Weapons->Give(S->A.Get(), true);
			Dummy->GetGuard()->SetBlockHeld(true);
			Dummy->GetStamina()->Refill();
			C.PlaceAtDummy(80.f, 0.f);
			S->Next();
			return false;
		}
		case 11:
		{
			if (S->Waited() < 0.8)
			{
				return false;
			}
			*StraightStamina = Dummy->GetStamina()->GetCurrent();
			TestTrue(TEXT("A forehand into the guard"), Player->Attack());
			S->Next();
			return false;
		}
		case 12:
		{
			if (!bIdle)
			{
				return false;
			}
			TestTrue(TEXT("The forehand was taken on the guard"), Strike->WasBlocked());
			TestTrue(TEXT("Blocking it cost the dummy stamina"), Dummy->GetStamina()->GetCurrent() < *StraightStamina);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsKeyTest, "CombatSimulator.CS.Weapons.TapAndHold", CSWeaponTests::TestFlags)
bool FCSWeaponsKeyTest::RunTest(const FString& Parameters)
{
	using ECSKey = ECSWeaponKeyResult;
	// A tap acts on release; a hold drops once at HoldSeconds and the release then does nothing.
	TestTrue(TEXT("Pressing does nothing yet"), UCSWeaponComponent::ResolveKey(true, false, 0.0) == ECSKey::None);
	TestTrue(TEXT("Released quickly: a tap"), UCSWeaponComponent::ResolveKey(false, false, 0.2) == ECSKey::Interact);
	TestTrue(TEXT("Still held before the hold time: nothing"), UCSWeaponComponent::ResolveKey(true, false, 0.3) == ECSKey::None);
	TestTrue(TEXT("Held to the hold time: drop"), UCSWeaponComponent::ResolveKey(true, false, UCSWeaponComponent::HoldSeconds) == ECSKey::Drop);
	TestTrue(TEXT("Held on after the drop: nothing more"), UCSWeaponComponent::ResolveKey(true, true, 1.0) == ECSKey::None);
	TestTrue(TEXT("Released after the drop: no tap"), UCSWeaponComponent::ResolveKey(false, true, 1.0) == ECSKey::None);
	TestTrue(TEXT("Released slowly without a drop (the tick missed it): no tap"), UCSWeaponComponent::ResolveKey(false, false, 0.8) == ECSKey::Drop);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsRunSetupTest, "CombatSimulator.CS.Weapons.RunSetupRows", CSWeaponTests::TestFlags)
bool FCSWeaponsRunSetupTest::RunTest(const FString& Parameters)
{
	FCSRunSetup Setup;
	TestEqual(TEXT("Run setups are version 2"), FCSRunSetup::Version, 2);
	for (const TCHAR* Key : {TEXT("PlayerWeapon"), TEXT("OpponentWeapon"), TEXT("FloorWeapons")})
	{
		const FCSRunRow* Row = FCSRunSetup::FindRow(Key);
		if (TestNotNull(FString::Printf(TEXT("%s is a row"), Key), Row))
		{
			TestEqual(FString::Printf(TEXT("%s defaults to none"), Key), Setup.GetValue(Key), 0.f);
		}
	}
	const FCSRunRow* Player = FCSRunSetup::FindRow(TEXT("PlayerWeapon"));
	if (Player)
	{
		TestEqual(TEXT("None and the six weapons"), Player->Choices.Num(), 7);
		TestEqual(TEXT("First choice is none"), Player->Choices[0], FString(TEXT("None")));
		TestEqual(TEXT("Then the pipe"), Player->Choices[1], FString(TEXT("Rusty pipe")));
	}
	TestTrue(TEXT("Your weapon: the hammer"), Setup.SetValue(TEXT("PlayerWeapon"), 3.f));
	TestEqual(TEXT("Read back"), Setup.PlayerWeapon, 3);
	TestEqual(TEXT("Described by name"), Setup.DescribeValue(TEXT("PlayerWeapon")), FString(TEXT("Hammer")));
	TestTrue(TEXT("The setup names it"), Setup.Describe().Contains(TEXT("Hammer")));
	Setup.SetValue(TEXT("FloorWeapons"), 9.f);
	TestEqual(TEXT("At most six on the floor"), Setup.FloorWeapons, 6);

	// Round trip, and a version 1 setup (before weapons) reads as no weapons, with no notes.
	FCSRunSetup Back;
	TArray<FString> Notes;
	TestTrue(TEXT("Version 2 reads back"), FCSRunSetup::FromJson(Setup.ToJson(), Back, Notes));
	TestTrue(TEXT("Same setup"), Back == Setup);
	const FString V1 = TEXT("{\"version\":1,\"map\":\"L_Plane\",\"values\":{\"Dummies\":2,\"Distance\":400,\"TimeLimit\":30}}");
	Notes.Reset();
	FCSRunSetup Old;
	TestTrue(TEXT("A version 1 setup is read"), FCSRunSetup::FromJson(V1, Old, Notes));
	TestEqual(TEXT("With no notes"), Notes.Num(), 0);
	TestEqual(TEXT("Its dummies kept"), Old.Dummies, 2);
	TestEqual(TEXT("No weapon for the player"), Old.PlayerWeapon, 0);
	TestEqual(TEXT("None for the opponents"), Old.OpponentWeapon, 0);
	TestEqual(TEXT("None on the floor"), Old.FloorWeapons, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsRunHandsOutTest, "CombatSimulator.CS.Weapons.RunHandsOut", CSWeaponTests::TestFlags)
bool FCSWeaponsRunHandsOutTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponTests;
	UCSRunStore::bUseFile = false;
	StartPlay(this, PlaneMap, 1.5f);
	TSharedRef<FStage> S = MakeShared<FStage>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, S]()
	{
		UWorld* World = PlayWorld();
		ACSGameMode* Mode = World ? Cast<ACSGameMode>(World->GetAuthGameMode()) : nullptr;
		UCSRunDirector* Director = Mode ? Mode->GetRunDirector() : nullptr;
		if (!Director || S->WallWaited() > 30.0)
		{
			AddError(FString::Printf(TEXT("Stage %d did not finish"), S->Stage));
			return true;
		}
		FCSPlaytestContext C;
		C.World = World;
		C.Mode = Mode;
		C.Controller = World->GetFirstPlayerController();
		ACSCharacter* Player = C.Player();
		if (S->Stage == 0)
		{
			if (!Player)
			{
				return false;
			}
			FCSRunSetup Setup;
			Setup.SetValue(TEXT("Dummies"), 2.f);
			Setup.SetValue(TEXT("Opponents"), 1.f);
			Setup.SetValue(TEXT("PlayerWeapon"), 1.f);
			Setup.SetValue(TEXT("OpponentWeapon"), 2.f);
			Setup.SetValue(TEXT("FloorWeapons"), 3.f);
			Setup.SetValue(TEXT("TimeLimit"), 0.f);
			FString Reason;
			TestTrue(TEXT("The run starts"), Director->StartRun(Setup, Reason));
			S->Next();
			return false;
		}
		if (S->Stage == 1)
		{
			if (Mode->IsResetPending() || !Player || !C.Dummy() || S->Waited() < 1.0)
			{
				return false;
			}
			ACSWeapon* Mine = Player->GetWeapons()->GetHeldWeapon();
			TestTrue(TEXT("The player holds the pipe"), Mine && Mine->WeaponId == FName(TEXT("rusty_pipe")));
			int32 Armed = 0, Loose = 0;
			for (TActorIterator<ACSTargetDummy> It(World); It; ++It)
			{
				const ACSWeapon* W = It->GetWeapons()->GetHeldWeapon();
				Armed += W && W->WeaponId == FName(TEXT("nail_bat")) ? 1 : 0;
			}
			for (TActorIterator<ACSWeapon> It(World); It; ++It)
			{
				Loose += It->GetState() == ECSWeaponState::Loose ? 1 : 0;
			}
			TestEqual(TEXT("Both fighting dummies hold the nail bat"), Armed, 2);
			TestEqual(TEXT("Three weapons lie on the floor"), Loose, 3);
			Director->LeaveRun();
			S->Next();
			return false;
		}
		if (Mode->IsResetPending() || S->Waited() < 1.0)
		{
			return false;
		}
		TestEqual(TEXT("Leaving the run: no weapons left"), CountWeapons(World, false), 0);
		return true;
	}));
	EndPlay();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]() { UCSRunStore::bUseFile = true; return true; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsArmedMoveTest, "CombatSimulator.CS.Weapons.ArmedOpponentMoves", CSWeaponTests::TestFlags)
bool FCSWeaponsArmedMoveTest::RunTest(const FString& Parameters)
{
	using M = ECSStrikeMove;
	TestTrue(TEXT("Armed, a jab is a forehand"), ACSOpponentController::ArmedMove(M::Jab, true) == M::WeaponForehand);
	TestTrue(TEXT("Armed, a straight is a backhand"), ACSOpponentController::ArmedMove(M::Straight, true) == M::WeaponBackhand);
	for (const M Move : {M::HookLeft, M::HookRight, M::Kick})
	{
		TestTrue(FString::Printf(TEXT("Armed, the %s stays"), *FCSStrikeMoveData::Describe(Move)), ACSOpponentController::ArmedMove(Move, true) == Move);
	}
	for (const M Move : {M::Jab, M::Straight, M::HookLeft, M::HookRight, M::Kick})
	{
		TestTrue(FString::Printf(TEXT("Bare-handed, the %s stays"), *FCSStrikeMoveData::Describe(Move)), ACSOpponentController::ArmedMove(Move, false) == Move);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsArmedOpponentTest, "CombatSimulator.CS.Weapons.ArmedOpponentSwings", CSWeaponTests::TestFlags)
bool FCSWeaponsArmedOpponentTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponTests;
	UCSRunStore::bUseFile = false;
	StartPlay(this, PlaneMap, 1.5f);
	TSharedRef<FStage> S = MakeShared<FStage>();
	TSharedRef<bool> bSwung = MakeShared<bool>(false);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, S, bSwung]()
	{
		UWorld* World = PlayWorld();
		ACSGameMode* Mode = World ? Cast<ACSGameMode>(World->GetAuthGameMode()) : nullptr;
		UCSRunDirector* Director = Mode ? Mode->GetRunDirector() : nullptr;
		if (!Director || S->WallWaited() > 40.0)
		{
			AddError(FString::Printf(TEXT("Stage %d did not finish (no swing seen)"), S->Stage));
			return true;
		}
		FCSPlaytestContext C;
		C.World = World;
		C.Mode = Mode;
		C.Controller = World->GetFirstPlayerController();
		if (S->Stage == 0)
		{
			if (!C.Player())
			{
				return false;
			}
			FCSRunSetup Setup;
			Setup.SetValue(TEXT("Dummies"), 1.f);
			Setup.SetValue(TEXT("Distance"), 250.f);
			Setup.SetValue(TEXT("Opponents"), 1.f);
			Setup.SetValue(TEXT("OpponentWeapon"), 1.f);
			Setup.SetValue(TEXT("TimeLimit"), 0.f);
			FString Reason;
			TestTrue(TEXT("The run starts"), Director->StartRun(Setup, Reason));
			S->Next();
			return false;
		}
		ACSTargetDummy* Dummy = C.Dummy();
		if (Mode->IsResetPending() || !Dummy || S->Waited() < 0.5)
		{
			return false;
		}
		const UCSStrikeComponent* Strike = Dummy->GetStrike();
		if (Strike && Strike->GetPhase() != ECSStrikePhase::None)
		{
			const ECSStrikeMove Move = Strike->GetMove();
			if (Move == ECSStrikeMove::Jab || Move == ECSStrikeMove::Straight)
			{
				AddError(TEXT("An armed dummy threw a bare-handed jab or straight"));
				return true;
			}
			if (Move == ECSStrikeMove::WeaponForehand)
			{
				TestTrue(TEXT("The armed dummy swings its pipe"), Strike->GetSwingWeapon() != nullptr);
				return true;
			}
		}
		return false;
	}));
	EndPlay();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]() { UCSRunStore::bUseFile = true; return true; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsScenarioTest, "CombatSimulator.CS.Weapons.PlaytestScenario", CSWeaponTests::TestFlags)
bool FCSWeaponsScenarioTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("There is a weapon play-test scenario"), UCSPlaytestRunner::ScenarioNames().Contains(TEXT("weapon")));
	const TArray<FCSPlaytestStep> Steps = UCSPlaytestRunner::BuildScenario(TEXT("weapon"));
	TestTrue(TEXT("It has its steps"), Steps.Num() >= 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponsCookedTest, "CombatSimulator.CS.Weapons.MeshesAreCooked", CSWeaponTests::TestFlags)
bool FCSWeaponsCookedTest::RunTest(const FString& Parameters)
{
	// The weapons' meshes are soft paths built in code (FCSWeaponData::All): only a folder in
	// DirectoriesToAlwaysCook puts them in a packaged build.
	const TArray<FDirectoryPath>& AlwaysCooked = GetDefault<UProjectPackagingSettings>()->DirectoriesToAlwaysCook;
	for (const FCSWeaponData& W : FCSWeaponData::All())
	{
		const FString Package = W.Mesh.GetLongPackageName();
		const bool bCooked = AlwaysCooked.ContainsByPredicate([&Package](const FDirectoryPath& Dir)
		{
			return Package.StartsWith(Dir.Path.EndsWith(TEXT("/")) ? Dir.Path : Dir.Path + TEXT("/"));
		});
		TestTrue(FString::Printf(TEXT("%s is in a DirectoriesToAlwaysCook folder (DefaultGame.ini)"), *Package), bCooked);
	}
	return true;
}

#endif
