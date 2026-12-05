// The weapon spawn menu (decision 0030): its rows, its keys and what a pick does.
// Run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.WeaponMenu
//
// The Slate panel is thin and checked by hand; everything it shows or does goes through
// FCSWeaponMenuModel, tested here.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CSGameMode.h"
#include "../CSPlayerController.h"
#include "../CSTargetDummy.h"
#include "../Playtest/CSPlaytestRunner.h"
#include "../Run/CSRunDirector.h"
#include "../Run/CSRunSetup.h"
#include "../Run/CSRunStore.h"
#include "../UI/CSWeaponMenuModel.h"
#include "CSPlayTestRig.h"
#include "CSWeapon.h"
#include "CSWeaponComponent.h"
#include "EngineUtils.h"
#include "InputAction.h"
#include "InputMappingContext.h"

namespace CSWeaponMenuTests
{
	using namespace CSPlayRig;
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FStage
	{
		int32 Stage = 0;
		double StageStart = 0.0;
		TWeakObjectPtr<ACSWeapon> Dropped;
		FVector DroppedFrom = FVector::ZeroVector;
		void Next()
		{
			++Stage;
			StageStart = FPlatformTime::Seconds();
		}
		double Waited() const { return FPlatformTime::Seconds() - StageStart; }
	};

	int32 CountWeapons(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<ACSWeapon> It(World); It; ++It)
		{
			Count += It->IsActorBeingDestroyed() ? 0 : 1;
		}
		return Count;
	}

	FName CarriedId(const ACSCharacter* Fighter)
	{
		const ACSWeapon* W = Fighter && Fighter->GetWeapons() ? Fighter->GetWeapons()->GetHeldWeapon() : nullptr;
		return W ? W->WeaponId : NAME_None;
	}

	int32 RowOf(const TArray<FCSWeaponMenuRow>& Rows, ECSWeaponMenuTarget Target, ECSWeaponMenuAction Action, FName Id = NAME_None)
	{
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			const FCSWeaponData* Data = FCSWeaponData::FromChoice(Rows[i].Choice);
			if (Rows[i].Target == Target && Rows[i].Action == Action && (Id.IsNone() || (Data && Data->Id == Id)))
			{
				return i;
			}
		}
		return INDEX_NONE;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponMenuRowsTest, "CombatSimulator.CS.WeaponMenu.Rows", CSWeaponMenuTests::TestFlags)
bool FCSWeaponMenuRowsTest::RunTest(const FString& Parameters)
{
	const TArray<FCSWeaponMenuRow> Rows = FCSWeaponMenuModel::Rows();
	const int32 Weapons = FCSWeaponData::All().Num();
	TestEqual(TEXT("Every weapon and a remove row, for each side"), Rows.Num(), 2 * (Weapons + 1));
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const ECSWeaponMenuTarget Target = Side == 0 ? ECSWeaponMenuTarget::Player : ECSWeaponMenuTarget::Opponent;
		for (int32 i = 0; i < Weapons; ++i)
		{
			const FCSWeaponMenuRow& Row = Rows[Side * (Weapons + 1) + i];
			TestEqual(TEXT("Grouped by side"), Row.Target, Target);
			TestEqual(TEXT("A weapon row gives"), Row.Action, ECSWeaponMenuAction::Give);
			TestEqual(TEXT("In the table's order"), Row.Choice, i + 1);
			TestEqual(TEXT("Labelled with the weapon's name"), Row.Label, FCSWeaponData::All()[i].DisplayName.ToString());
		}
		const FCSWeaponMenuRow& Last = Rows[Side * (Weapons + 1) + Weapons];
		TestEqual(TEXT("The side ends with its remove row"), Last.Action, ECSWeaponMenuAction::Remove);
		TestEqual(TEXT("The remove row's side"), Last.Target, Target);
	}

	// Digits: 1 to 9 then 0, per column.
	TestEqual(TEXT("1 picks the player's first weapon"), FCSWeaponMenuModel::RowForDigit(Rows, 1, false), 0);
	TestEqual(TEXT("Shift+1 picks the opponent's first weapon"), FCSWeaponMenuModel::RowForDigit(Rows, 1, true), Weapons + 1);
	TestEqual(TEXT("7 is the player's drop row"), FCSWeaponMenuModel::RowForDigit(Rows, Weapons + 1, false), Weapons);
	TestEqual(TEXT("A digit past the column picks nothing"), FCSWeaponMenuModel::RowForDigit(Rows, 9, false), INDEX_NONE);
	TestEqual(TEXT("Out of range"), FCSWeaponMenuModel::RowForDigit(Rows, 11, false), INDEX_NONE);
	TestEqual(TEXT("Hotkey of the first row"), FCSWeaponMenuModel::HotkeyLabel(0), FString(TEXT("1")));
	TestEqual(TEXT("Hotkey of the tenth row is 0"), FCSWeaponMenuModel::HotkeyLabel(9), FString(TEXT("0")));
	TestTrue(TEXT("No hotkey past ten"), FCSWeaponMenuModel::HotkeyLabel(10).IsEmpty());

	// A weapon let go from a hand collides with bodies again once its bounds are clear of the capsule.
	const FVector Centre(0.f, 0.f, 90.f);
	TestFalse(TEXT("A weapon at the hand is not clear"), ACSWeapon::IsClearOf(FBox(FVector(10.f, 10.f, 140.f), FVector(15.f, 60.f, 145.f)), Centre, 35.f, 90.f, 10.f));
	TestFalse(TEXT("A weapon at the feet is not clear"), ACSWeapon::IsClearOf(FBox(FVector(10.f, -20.f, 0.f), FVector(15.f, 30.f, 5.f)), Centre, 35.f, 90.f, 10.f));
	TestTrue(TEXT("A weapon a metre away is clear"), ACSWeapon::IsClearOf(FBox(FVector(100.f, -20.f, 0.f), FVector(105.f, 30.f, 5.f)), Centre, 35.f, 90.f, 10.f));
	TestFalse(TEXT("Within the margin is not clear"), ACSWeapon::IsClearOf(FBox(FVector(40.f, -5.f, 80.f), FVector(42.f, 5.f, 90.f)), Centre, 35.f, 90.f, 10.f));
	TestTrue(TEXT("Above the head is clear"), ACSWeapon::IsClearOf(FBox(FVector(-5.f, -5.f, 200.f), FVector(5.f, 5.f, 205.f)), Centre, 35.f, 90.f, 10.f));

	// Nothing to act on.
	TestFalse(TEXT("No player, nothing happens"), FCSWeaponMenuModel::Apply(Rows[0], nullptr, nullptr));
	TestNull(TEXT("No player, no opponent"), FCSWeaponMenuModel::FindOpponent(nullptr));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponMenuKeyTest, "CombatSimulator.CS.WeaponMenu.Key", CSWeaponMenuTests::TestFlags)
bool FCSWeaponMenuKeyTest::RunTest(const FString& Parameters)
{
	const TCHAR* Path = TEXT("/Game/Input/IA_WeaponMenu.IA_WeaponMenu");
	const TCHAR* Regenerate = TEXT(" (missing or stale: run Game/Content/Python/create_input_assets.py, see its docstring)");
	const UInputAction* Action = LoadObject<UInputAction>(nullptr, Path);
	const UInputMappingContext* Context = LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/Input/IMC_Character.IMC_Character"));
	if (!TestNotNull(FString(TEXT("IA_WeaponMenu exists")) + Regenerate, Action) || !TestNotNull(TEXT("IMC_Character exists"), Context))
	{
		return false;
	}
	TestEqual(TEXT("The player controller uses IA_WeaponMenu (DefaultGame.ini)"),
		GetDefault<ACSPlayerController>()->WeaponMenuAction.ToSoftObjectPath(), FSoftObjectPath(Path));
	TestFalse(TEXT("The menu key does not work while paused"), Action->bTriggerWhenPaused);
	TArray<FKey> Keys;
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		if (Mapping.Action == Action)
		{
			Keys.Add(Mapping.Key);
		}
	}
	TestEqual(TEXT("One key"), Keys.Num(), 1);
	TestTrue(TEXT("B"), Keys.Contains(EKeys::B));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSWeaponMenuPicksTest, "CombatSimulator.CS.WeaponMenu.Picks", CSWeaponMenuTests::TestFlags)
bool FCSWeaponMenuPicksTest::RunTest(const FString& Parameters)
{
	using namespace CSWeaponMenuTests;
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
		const TArray<FCSWeaponMenuRow> Rows = FCSWeaponMenuModel::Rows();
		switch (S->Stage)
		{
		case 0:
		{
			if (!Player || !Player->GetWeapons())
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
			ACSCharacter* Dummy = C.Dummy();
			if (Mode->IsResetPending() || !Dummy || S->Waited() < 1.0)
			{
				return false;
			}
			ACSCharacter* Opponent = FCSWeaponMenuModel::FindOpponent(Player);
			TestTrue(TEXT("The opponent is the run's fighter"), Opponent == Dummy);
			const int32 Before = CountWeapons(World);

			// The player: a pipe into the hand, then a hammer (the pipe drops loose), then drop.
			const int32 Pipe = RowOf(Rows, ECSWeaponMenuTarget::Player, ECSWeaponMenuAction::Give, TEXT("rusty_pipe"));
			const int32 Hammer = RowOf(Rows, ECSWeaponMenuTarget::Player, ECSWeaponMenuAction::Give, TEXT("hammer"));
			if (!TestTrue(TEXT("The pipe and hammer rows exist"), Pipe != INDEX_NONE && Hammer != INDEX_NONE))
			{
				return true;
			}
			TestTrue(TEXT("The pipe spawns into the player's hand"), FCSWeaponMenuModel::Apply(Rows[Pipe], Player, Opponent));
			TestEqual(TEXT("The player holds the pipe"), CarriedId(Player), FName(TEXT("rusty_pipe")));
			S->Dropped = Player->GetWeapons()->GetHeldWeapon();
			S->DroppedFrom = Player->GetActorLocation();
			TestTrue(TEXT("The hammer spawns into the player's hand"), FCSWeaponMenuModel::Apply(Rows[Hammer], Player, Opponent));
			TestEqual(TEXT("The player holds the hammer"), CarriedId(Player), FName(TEXT("hammer")));
			TestEqual(TEXT("The pipe was dropped, not destroyed"), CountWeapons(World), Before + 2);
			TestTrue(TEXT("The dropped pipe passes through bodies for a moment"), S->Dropped.IsValid() && S->Dropped->IsClearingHolder());
			TestTrue(TEXT("Drop"), FCSWeaponMenuModel::Apply(Rows[RowOf(Rows, ECSWeaponMenuTarget::Player, ECSWeaponMenuAction::Remove)], Player, Opponent));
			TestNull(TEXT("The player carries nothing"), Player->GetWeapons()->GetWeapon());
			TestFalse(TEXT("Nothing more to drop"), FCSWeaponMenuModel::Apply(Rows[RowOf(Rows, ECSWeaponMenuTarget::Player, ECSWeaponMenuAction::Remove)], Player, Opponent));

			// The opponent: a bat, then a baton (the bat is destroyed), then taken away.
			const int32 InWorld = CountWeapons(World);
			const int32 Bat = RowOf(Rows, ECSWeaponMenuTarget::Opponent, ECSWeaponMenuAction::Give, TEXT("nail_bat"));
			const int32 Baton = RowOf(Rows, ECSWeaponMenuTarget::Opponent, ECSWeaponMenuAction::Give, TEXT("police_baton"));
			if (!TestTrue(TEXT("The bat and baton rows exist"), Bat != INDEX_NONE && Baton != INDEX_NONE))
			{
				return true;
			}
			TestTrue(TEXT("The bat spawns into the opponent's hand"), FCSWeaponMenuModel::Apply(Rows[Bat], Player, Opponent));
			TestEqual(TEXT("The opponent holds the bat"), CarriedId(Opponent), FName(TEXT("nail_bat")));
			TestTrue(TEXT("The baton spawns into the opponent's hand"), FCSWeaponMenuModel::Apply(Rows[Baton], Player, Opponent));
			TestEqual(TEXT("The opponent holds the baton"), CarriedId(Opponent), FName(TEXT("police_baton")));
			TestEqual(TEXT("The bat went, it did not drop"), CountWeapons(World), InWorld + 1);
			TestTrue(TEXT("Take away"), FCSWeaponMenuModel::Apply(Rows[RowOf(Rows, ECSWeaponMenuTarget::Opponent, ECSWeaponMenuAction::Remove)], Player, Opponent));
			TestNull(TEXT("The opponent carries nothing"), Opponent->GetWeapons()->GetWeapon());
			TestEqual(TEXT("Taken away is gone"), CountWeapons(World), InWorld);
			TestFalse(TEXT("An opponent row with no opponent does nothing"), FCSWeaponMenuModel::Apply(Rows[Bat], Player, nullptr));
			S->Next();
			return false;
		}
		case 2:
		{
			// The swapped-out pipe falls at the player's feet; it is not thrown out of the arm (it
			// started inside the hand, and the physics used to push it out metres away).
			if (S->Waited() < 1.5)
			{
				return false;
			}
			const ACSWeapon* Pipe = S->Dropped.Get();
			if (TestNotNull(TEXT("The dropped pipe is still there"), Pipe))
			{
				const FVector At = Pipe->GetActorLocation();
				const double Away = FVector::Dist2D(At, S->DroppedFrom);
				TestTrue(FString::Printf(TEXT("The pipe lands near the player (%.0f cm away)"), Away), Away < 150.0);
				TestTrue(FString::Printf(TEXT("The pipe is on the ground (%.0f cm up)"), At.Z), At.Z < 40.0);
			}
			S->Next();
			return false;
		}
		case 3:
		{
			// The menu opens without pausing, closes on its key, and the pause screen closes it.
			ACSPlayerController* PC = Cast<ACSPlayerController>(C.Controller);
			if (!TestNotNull(TEXT("The game's player controller"), PC))
			{
				return true;
			}
			PC->ToggleWeaponMenu();
			TestTrue(TEXT("The menu opens"), PC->IsWeaponMenuOpen());
			TestFalse(TEXT("The game keeps running"), PC->IsPaused());
			PC->ToggleWeaponMenu();
			TestFalse(TEXT("The menu key closes it"), PC->IsWeaponMenuOpen());
			PC->ToggleWeaponMenu();
			PC->TogglePauseScreen();
			TestFalse(TEXT("The pause key closes the menu first"), PC->IsWeaponMenuOpen());
			TestFalse(TEXT("and does not pause"), PC->IsPauseScreenOpen());
			PC->ToggleWeaponMenu();
			PC->SetPauseScreenOpen(true);
			TestFalse(TEXT("Opening the pause screen closes the menu"), PC->IsWeaponMenuOpen());
			PC->ToggleWeaponMenu();
			TestFalse(TEXT("The menu does not open over the pause screen"), PC->IsWeaponMenuOpen());
			PC->SetPauseScreenOpen(false);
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

#endif // WITH_DEV_AUTOMATION_TESTS
