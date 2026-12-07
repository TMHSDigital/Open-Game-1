// An opponent that fights back, the block and the dodge (decision 0019)
// (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Defence).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CSGameMode.h"
#include "../CSTargetDummy.h"
#include "../Opponent/CSOpponentController.h"
#include "../Playtest/CSPlaytestRunner.h"
#include "../Run/CSRunDirector.h"
#include "../Run/CSRunSetup.h"
#include "../Run/CSRunStats.h"
#include "../Run/CSRunStore.h"
#include "CSAnimInstance.h"
#include "CSGuardComponent.h"
#include "CSMovementTuning.h"
#include "CSTuningRanges.h"
#include "CSPhysicsBodyComponent.h"
#include "CSPlayTestRig.h"
#include "CSStrikeComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace CSDefenceTests
{
	using namespace CSPlayRig;

	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FStage
	{
		int32 Stage = 0;
		double StageStart = 0.0;
		FVector Start = FVector::ZeroVector;

		void Next()
		{
			++Stage;
			StageStart = FPlatformTime::Seconds();
		}
		double Waited() const { return FPlatformTime::Seconds() - StageStart; }
	};

	void RestoreStoreFile()
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]()
		{
			UCSRunStore::bUseFile = true;
			return true;
		}));
	}

	/** The number at the start of Text after Key ("3 thrown, 1 landed": Key "landed" gives 1). */
	int32 CountBefore(const FString& Text, const TCHAR* Key)
	{
		const int32 At = Text.Find(Key);
		if (At == INDEX_NONE)
		{
			return -1;
		}
		FString Left = Text.Left(At).TrimEnd();
		int32 Space = INDEX_NONE;
		Left.FindLastChar(TEXT(' '), Space);
		return FCString::Atoi(*Left.RightChop(Space + 1));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSDefenceRulesTest, "CombatSimulator.CS.Defence.GuardRunSetupAndStats", CSDefenceTests::TestFlags)
bool FCSDefenceRulesTest::RunTest(const FString& Parameters)
{
	// The guard covers what is in front.
	const FVector Ahead(1.f, 0.f, 0.f);
	TestTrue(TEXT("Straight ahead is covered"), UCSGuardComponent::IsInFront(Ahead, FVector(100.f, 0.f, 50.f), 70.f));
	TestTrue(TEXT("60 degrees off is covered at 70"), UCSGuardComponent::IsInFront(Ahead, FVector(50.f, 86.6f, 0.f), 70.f));
	TestFalse(TEXT("90 degrees off is not"), UCSGuardComponent::IsInFront(Ahead, FVector(0.f, 100.f, 0.f), 70.f));
	TestFalse(TEXT("Behind is not"), UCSGuardComponent::IsInFront(Ahead, FVector(-100.f, 0.f, 0.f), 70.f));
	TestTrue(TEXT("Right on top: taken by the guard"), UCSGuardComponent::IsInFront(Ahead, FVector(0.f, 0.f, 30.f), 70.f));

	// Off its height a guard takes a share that falls from Near at the split to Far (decision 0026).
	TestEqual(TEXT("At the split, the near share"), UCSGuardComponent::OffHeightShare(0.f, 0.7f, 0.25f, 35.f), 0.7f, 1.e-4f);
	TestEqual(TEXT("Halfway, halfway between"), UCSGuardComponent::OffHeightShare(17.5f, 0.7f, 0.25f, 35.f), 0.475f, 1.e-4f);
	TestEqual(TEXT("At the falloff and past it, the far share"), UCSGuardComponent::OffHeightShare(80.f, 0.7f, 0.25f, 35.f), 0.25f, 1.e-4f);
	TestEqual(TEXT("No falloff: the far share at once"), UCSGuardComponent::OffHeightShare(1.f, 0.7f, 0.25f, 0.f), 0.25f, 1.e-4f);

	// Against a crouched target it kicks, and the pattern waits (issue #88).
	{
		const TArray<FCSOpponentAttack> Pattern = ACSOpponentController::DefaultPattern();
		FCSOpponentAttack Low;
		Low.Moves = {ECSStrikeMove::Kick};
		bool bFromPattern = false;
		const FCSOpponentAttack& Standing = ACSOpponentController::ChooseAttack(Pattern, 1, Low, false, bFromPattern);
		TestTrue(TEXT("Standing: the pattern's attack"), bFromPattern && Standing.Moves == Pattern[1].Moves);
		const FCSOpponentAttack& Crouched = ACSOpponentController::ChooseAttack(Pattern, 1, Low, true, bFromPattern);
		TestTrue(TEXT("Crouched: a kick, not from the pattern"), !bFromPattern && Crouched.Moves.Num() == 1 && Crouched.Moves[0] == ECSStrikeMove::Kick);
		const FCSOpponentAttack& NoLow = ACSOpponentController::ChooseAttack(Pattern, 7, FCSOpponentAttack(), true, bFromPattern);
		TestTrue(TEXT("No low attack set: the pattern, wrapped round"), bFromPattern && NoLow.Moves == Pattern[7 % Pattern.Num()].Moves);
		const FCSOpponentAttack& Empty = ACSOpponentController::ChooseAttack({}, 3, FCSOpponentAttack(), false, bFromPattern);
		TestTrue(TEXT("An empty pattern: a jab"), Empty.Moves.Num() == 1 && Empty.Moves[0] == ECSStrikeMove::Jab);
	}

	// The run setup: whether the dummies fight back, and their wind-up.
	FCSRunSetup Setup;
	TestEqual(TEXT("Dummies stand still by default"), Setup.Opponents, ECSRunOpponents::StandStill);
	TestFalse(TEXT("And the description says nothing of fighting"), Setup.Describe().Contains(TEXT("fighting")));
	TestTrue(TEXT("Fight back can be set"), Setup.SetValue(TEXT("Opponents"), 1.f));
	TestTrue(TEXT("The wind-up can be set"), Setup.SetValue(TEXT("OpponentWindup"), 0.43f));
	TestEqual(TEXT("It is rounded to its step"), Setup.OpponentWindup, 0.45f, 1.e-4f);
	TestEqual(TEXT("And read with its fraction"), Setup.DescribeValue(TEXT("OpponentWindup")), FString(TEXT("0.45 s")));
	TestEqual(TEXT("The choice reads as a word"), Setup.DescribeValue(TEXT("Opponents")), FString(TEXT("Fight back")));
	TestTrue(TEXT("The description says so"), Setup.Describe().Contains(TEXT("fighting back (wind-up 0.45 s)")));
	FCSRunSetup Loaded;
	TArray<FString> Notes;
	TestTrue(TEXT("It saves and loads"), FCSRunSetup::FromJson(Setup.ToJson(), Loaded, Notes) && Loaded == Setup);
	FCSRunSetup Old;
	TestTrue(TEXT("A setup saved before these fields loads with them at their defaults"),
		FCSRunSetup::FromJson(TEXT("{\"version\": 1, \"map\": \"L_Plane\", \"values\": {\"Dummies\": 2}}"), Old, Notes)
		&& Old.Opponents == ECSRunOpponents::StandStill && FMath::IsNearlyEqual(Old.OpponentWindup, 0.7f));

	// The stats: blocked hits, and the opponents' punches.
	FCSRunStats Stats;
	FCSContactRecord Hit;
	Hit.Bone = TEXT("hand_l");
	Hit.VelocityChange = 40.f;
	Hit.Result = ECSContactResult::Blocked;
	Stats.RecordHit(ECSRunHitSide::Taken, Hit);
	Hit.Result = ECSContactResult::Stagger;
	Stats.RecordHit(ECSRunHitSide::Taken, Hit);
	TestEqual(TEXT("A blocked hit is counted as blocked"), Stats.Taken.Blocked, 1);
	TestEqual(TEXT("Not as a stagger or no effect"), Stats.Taken.Staggers + Stats.Taken.NoEffect, 1);
	TestTrue(TEXT("The HUD counts what got through and what was blocked"), Stats.HudLine(0.f, 0).EndsWith(TEXT("taken 1   blocked 1")));
	Stats.RecordOpponentPunch();
	Stats.RecordOpponentPunch();
	Stats.RecordOpponentPunch();
	Stats.RecordOpponentPunchResult(ECSContactResult::Stagger);
	Stats.RecordOpponentPunchResult(ECSContactResult::Blocked);
	Stats.RecordDodge();
	const FString Summary = FString::Join(Stats.SummaryLines(), TEXT("\n"));
	TestTrue(TEXT("The results list their punches"), Summary.Contains(TEXT("Their strikes: 3 thrown, 1 landed, 1 blocked, 1 missed")));
	TestTrue(TEXT("And the dodges"), Summary.Contains(TEXT("Dodges: 1")));
	TestTrue(TEXT("And the blocked hits taken"), Summary.Contains(TEXT("1 blocked)")));

	// The new tuning has ranges, so the tuning tab shows it.
	for (const TCHAR* Field : {TEXT("BlockAbsorb"), TEXT("BlockAngle"), TEXT("BlockOffHeightAbsorb"), TEXT("BlockOffHeightAbsorbFar"), TEXT("BlockOffHeightFalloff"), TEXT("BlockSpeedScale"), TEXT("DodgeSpeed"), TEXT("DodgeSeconds"), TEXT("DodgeCooldownSeconds")})
	{
		TestNotNull(FString::Printf(TEXT("%s has a tuning range"), Field), CSTuning::FindRow(Field));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSDefenceBlockAndDodgeTest, "CombatSimulator.CS.Defence.BlockTakesTheHitAndTheDodgeSteps", CSDefenceTests::TestFlags)
bool FCSDefenceBlockAndDodgeTest::RunTest(const FString& Parameters)
{
	using namespace CSDefenceTests;
	StartPlay(this, PlaneMap, 1.5f);
	TSharedRef<FStage> Run = MakeShared<FStage>();
	Run->StageStart = FPlatformTime::Seconds();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Run]()
	{
		UWorld* World = PlayWorld();
		ACSCharacter* Player = PlayerCharacter(World);
		UCSGuardComponent* Guard = Player ? Player->GetGuard() : nullptr;
		UCSPhysicsBodyComponent* Body = Player ? Player->GetPhysicsBody() : nullptr;
		if (!Guard || !Body || Run->Waited() > 20.0)
		{
			AddError(FString::Printf(TEXT("Stage %d did not finish (player, guard and body: %d)"), Run->Stage, Guard && Body ? 1 : 0));
			return true;
		}
		const UCSMovementTuning& T = Player->GetActiveTuning();
		const FVector Chest = Player->GetMesh()->GetSocketLocation(TEXT("spine_03"));
		const FVector Head = Player->GetMesh()->GetSocketLocation(TEXT("head"));
		const FVector Ahead = Player->GetActorForwardVector();
		// A punch-sized hit: 14 kg at 600 cm/s from 40 cm away, to the chest (below the guard split) or the head.
		auto HitAt = [&](const FVector& Point, FName Bone, const FVector& From)
		{
			return Body->ReceiveContact(nullptr, Bone, (Point - From).GetSafeNormal() * 600.f, 14.f, From, Point, 1.f, true);
		};
		auto Hit = [&](const FVector& From, AActor*)
		{
			return HitAt(Chest, TEXT("spine_03"), From);
		};
		switch (Run->Stage)
		{
		case 0:
		{
			TestFalse(TEXT("The guard is down until the block is held"), Guard->IsGuardUp());
			Guard->SetBlockHeld(true);
			TestTrue(TEXT("Held, it is up"), Guard->IsGuardUp());
			TestEqual(TEXT("Standing, it is the high guard"), Guard->GetGuardHeight(), ECSGuardHeight::High);
			TestTrue(TEXT("The head is above the split, the chest below"), Head.Z > Guard->GetSplitHeight() && Chest.Z < Guard->GetSplitHeight());
			const ECSContactResult Front = HitAt(Head, TEXT("head"), Head + Ahead * 40.f);
			TestEqual(TEXT("A head hit from in front is blocked by the high guard"), Front, ECSContactResult::Blocked);
			TestEqual(TEXT("The guard counted it"), Guard->GetBlockedCount(), 1);
			Run->Next();
			return false;
		}
		case 1:
		{
			if (Run->Waited() < 1.0)
			{
				return false; // settle from the last hit
			}
			const ECSContactResult Body1 = Hit(Chest + Ahead * 40.f, nullptr);
			TestEqual(TEXT("A body hit from in front lands through the high guard (decision 0026)"), Body1, ECSContactResult::Stagger);
			TestEqual(TEXT("And is not counted as blocked"), Guard->GetBlockedCount(), 1);
			Run->Start.Y = Body->GetLastContact().VelocityChange;
			Player->SetGait(ECSGait::Crouch);
			Run->Next();
			return false;
		}
		case 2:
		{
			if (Run->Waited() < 1.0)
			{
				return false;
			}
			TestEqual(TEXT("Crouched with the block held, it is the body guard"), Guard->GetGuardHeight(), ECSGuardHeight::Body);
			const ECSContactResult Front = Hit(Chest + Ahead * 40.f, nullptr);
			TestEqual(TEXT("A body hit from in front is blocked by the body guard"), Front, ECSContactResult::Blocked);
			Run->Start.X = Body->GetLastContact().VelocityChange;
			Player->SetGait(ECSGait::Jog);
			Run->Next();
			return false;
		}
		case 3:
		{
			if (Run->Waited() < 1.0)
			{
				return false;
			}
			TestEqual(TEXT("Standing again, the high guard"), Guard->GetGuardHeight(), ECSGuardHeight::High);
			const ECSContactResult Back = Hit(Chest - Ahead * 40.f, nullptr);
			TestEqual(TEXT("A hit from behind gets through the guard"), Back, ECSContactResult::Stagger);
			const float Full = Body->GetLastContact().VelocityChange;
			AddInfo(FString::Printf(TEXT("Blocked %.0f cm/s, through the high guard %.0f cm/s, from behind %.0f cm/s"), Run->Start.X, Run->Start.Y, Full));
			TestTrue(TEXT("The body guard took about BlockAbsorb of it"), FMath::IsNearlyEqual(Run->Start.X, Full * (1.f - T.BlockAbsorb), Full * 0.1f));
			TestTrue(TEXT("The high guard took some of a body hit, less than a block"), Run->Start.Y > Run->Start.X * 1.1f && Run->Start.Y < Full * 0.95f);
			Guard->SetBlockHeld(false);
			TestFalse(TEXT("Let go, the guard is down"), Guard->IsGuardUp());
			Run->Next();
			return false;
		}
		case 4:
		{
			if (Run->Waited() < 1.0)
			{
				return false;
			}
			TestEqual(TEXT("Without the guard a hit from in front staggers"), Hit(Chest + Ahead * 40.f, nullptr), ECSContactResult::Stagger);
			Run->Next();
			return false;
		}
		case 5:
		{
			if (Run->Waited() < 1.2)
			{
				return false;
			}
			Run->Start = Player->GetActorLocation();
			TestTrue(TEXT("A dodge starts"), Player->DodgeStep());
			TestTrue(TEXT("It is under way"), Guard->IsDodging());
			TestFalse(TEXT("A second cannot start at once"), Player->DodgeStep());
			Run->Next();
			return false;
		}
		default:
		{
			if (Run->Waited() < T.DodgeSeconds + 0.3)
			{
				return false;
			}
			const FVector Moved = Player->GetActorLocation() - Run->Start;
			const float Back = -float(FVector::DotProduct(Moved, Ahead));
			AddInfo(FString::Printf(TEXT("A dodge from standing moved %.0f cm back"), Back));
			TestTrue(TEXT("Standing still, a dodge steps straight back, most of DodgeSpeed * DodgeSeconds"), Back >= 0.7f * T.DodgeSpeed * T.DodgeSeconds);
			TestFalse(TEXT("It is over"), Guard->IsDodging());
			TestEqual(TEXT("And counted once"), Guard->GetDodgeCount(), 1);
			return true;
		}
		}
	}));
	EndPlay();
	return true;
}

// With the block held, a clip strike's recovery eases the arms back to the guard's share of the
// animation override and hands it over at that share: the override never dips below it from the
// start of the recovery until after the strike, whichever of the two components ticks last (issue #136).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSDefenceStrikeHandsOverrideToGuardTest, "CombatSimulator.CS.Defence.StrikeRecoveryHandsTheArmsToTheGuard", CSDefenceTests::TestFlags)
bool FCSDefenceStrikeHandsOverrideToGuardTest::RunTest(const FString& Parameters)
{
	using namespace CSDefenceTests;
	StartPlay(this, PlaneMap, 1.5f);
	struct FRun
	{
		int32 Stage = 0;
		double WallStart = FPlatformTime::Seconds();
		double GameStart = -1.0;
		float MinOverride = 1.f;
		int32 Frames = 0;
	};
	TSharedRef<FRun> Run = MakeShared<FRun>();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Run]()
	{
		UWorld* World = PlayWorld();
		ACSCharacter* Player = PlayerCharacter(World);
		UCSGuardComponent* Guard = Player ? Player->GetGuard() : nullptr;
		UCSPhysicsBodyComponent* Body = Player ? Player->GetPhysicsBody() : nullptr;
		UCSStrikeComponent* Strike = Player ? Player->GetStrike() : nullptr;
		if (FPlatformTime::Seconds() - Run->WallStart > 30.0)
		{
			AddError(FString::Printf(TEXT("Stage %d did not finish"), Run->Stage));
			return true;
		}
		if (!Guard || !Body || !Strike)
		{
			return false;
		}
		if (Run->GameStart < 0.0)
		{
			Run->GameStart = World->GetTimeSeconds();
		}
		const double Waited = World->GetTimeSeconds() - Run->GameStart;
		auto Next = [&]() { ++Run->Stage; Run->GameStart = World->GetTimeSeconds(); };
		switch (Run->Stage)
		{
		case 0:
			Guard->SetBlockHeld(true);
			Next();
			return false;
		case 1:
		{
			if (Waited < 1.0)
			{
				return false;
			}
			const UCSAnimInstance* Anim = Cast<UCSAnimInstance>(Player->GetMesh()->GetAnimInstance());
			if (!TestTrue(TEXT("Held a second, the block clip shows"), Anim && Anim->IsBlockShown()))
			{
				return true;
			}
			TestEqual(TEXT("The guard asks for BlockClipWeight"), Guard->GetAnimationOverrideShare(), Guard->BlockClipWeight);
			TestEqual(TEXT("And the body shows it by that much"), Body->GetAnimationOverride(), Guard->BlockClipWeight);
			TestTrue(TEXT("A jab starts with the block held"), Player->StrikeWith(ECSStrikeMove::Jab));
			TestTrue(TEXT("It plays a clip"), Strike->IsPlayingClip());
			Next();
			return false;
		}
		case 2:
		{
			// Watch every frame from the start of the recovery to 0.3 s after the strike.
			const bool bRecovering = Strike->GetPhase() == ECSStrikePhase::Recover;
			if (bRecovering || (Strike->GetPhase() == ECSStrikePhase::None && Run->Frames > 0))
			{
				Run->MinOverride = FMath::Min(Run->MinOverride, Body->GetAnimationOverride());
				++Run->Frames;
			}
			if (Strike->GetPhase() == ECSStrikePhase::None && Run->Frames > 0)
			{
				Next();
			}
			return Waited > 5.0 ? (AddError(TEXT("The jab did not end within 5 s")), true) : false;
		}
		default:
		{
			Run->MinOverride = FMath::Min(Run->MinOverride, Body->GetAnimationOverride());
			if (Waited < 0.3)
			{
				return false;
			}
			AddInfo(FString::Printf(TEXT("Lowest override from the recovery on: %.3f over %d frames"), Run->MinOverride, Run->Frames));
			TestTrue(TEXT("The recovery and the hand-over never drop the arms below the guard's share"),
				Run->MinOverride >= Guard->BlockClipWeight - 0.01f);
			TestEqual(TEXT("After the strike the guard's share shows"), Body->GetAnimationOverride(), Guard->BlockClipWeight);
			Guard->SetBlockHeld(false);
			return true;
		}
		}
	}));
	EndPlay();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSDefenceFightScenarioTest, "CombatSimulator.CS.Defence.PlaytestFightScenarioRuns", CSDefenceTests::TestFlags)
bool FCSDefenceFightScenarioTest::RunTest(const FString& Parameters)
{
	using namespace CSDefenceTests;
	UCSRunStore::bUseFile = false;
	StartPlay(this, PlaneMap, 1.f);
	TSharedRef<FStage> Run = MakeShared<FStage>();
	Run->StageStart = FPlatformTime::Seconds();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Run]()
	{
		UWorld* World = PlayWorld();
		ACSGameMode* Mode = World ? Cast<ACSGameMode>(World->GetAuthGameMode()) : nullptr;
		UCSPlaytestRunner* Runner = Mode ? Mode->GetPlaytestRunner() : nullptr;
		if (!TestNotNull(TEXT("The game mode has a play-test runner"), Runner))
		{
			return true;
		}
		if (Run->Stage == 0)
		{
			Runner->Begin({TEXT("fight")}, FString(), false);
			TestTrue(TEXT("The fight scenario plays"), Runner->IsRunning());
			Run->Next();
			return false;
		}
		if (Runner->IsRunning())
		{
			if (Run->Waited() > 120.0)
			{
				AddError(TEXT("The fight scenario did not finish in 120 s"));
				return true;
			}
			return false;
		}
		TMap<FString, TSharedPtr<FJsonObject>> Results;
		for (const FString& Line : Runner->GetLogLines())
		{
			TSharedPtr<FJsonObject> Object;
			const TSharedPtr<FJsonObject>* Data = nullptr;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) && Object.IsValid()
				&& Object->GetStringField(TEXT("event")) == TEXT("result") && Object->TryGetObjectField(TEXT("data"), Data))
			{
				Results.Add(Object->GetStringField(TEXT("label")), *Data);
				AddInfo(Object->GetStringField(TEXT("label")) + TEXT(": ") + Line.Mid(Line.Find(TEXT("\"data\""))));
			}
		}
		auto Field = [&Results](const TCHAR* Label, const TCHAR* Key)
		{
			const TSharedPtr<FJsonObject>* Found = Results.Find(Label);
			FString Value;
			return Found && (*Found)->TryGetStringField(Key, Value) ? Value : FString();
		};
		const FString Stand = Field(TEXT("it closes in and punches; the player stands"), TEXT("their punches"));
		TestTrue(TEXT("Standing: it threw punches"), CountBefore(Stand, TEXT("thrown")) >= 1);
		TestTrue(TEXT("Standing: at least one landed"), CountBefore(Stand, TEXT("landed")) >= 1);
		const FString Block = Field(TEXT("the player holds the block"), TEXT("their punches"));
		TestTrue(TEXT("Blocking: at least one was blocked"), CountBefore(Block, TEXT("blocked")) >= 1);
		// Under the high guard's height a strike lands, reduced (decision 0026): none gets past it untouched.
		const float UnderGuard = FCString::Atof(*Field(TEXT("the player holds the block"), TEXT("under the guard")));
		TestTrue(TEXT("Blocking: every strike that landed went under the guard"), float(CountBefore(Block, TEXT("landed"))) <= UnderGuard);
		// Crouched behind the body guard, it kicks: a crouch is no longer a free dodge (issue #88).
		const FString Crouched = Field(TEXT("the player holds the body guard, crouched"), TEXT("their punches"));
		AddInfo(TEXT("Crouched: ") + Crouched);
		TestTrue(TEXT("Crouched: its strikes reached the player (landed or blocked)"), CountBefore(Crouched, TEXT("landed")) + CountBefore(Crouched, TEXT("blocked")) >= 1);
		const FString Dodge = Field(TEXT("the player dodges back on the tell"), TEXT("their punches"));
		TestTrue(TEXT("Dodging: the player dodged"), FCString::Atoi(*Field(TEXT("the player dodges back on the tell"), TEXT("dodges"))) >= 1);
		TestTrue(TEXT("Dodging: at least one of its punches missed"), CountBefore(Dodge, TEXT("missed")) >= 1);
		const FString Trade = Field(TEXT("block, and punch back while it recovers"), TEXT("punches"));
		TestTrue(TEXT("Trading: the player's punches landed"), FCString::Atoi(*Trade) >= 1);
		TestEqual(TEXT("Down: it waited"), Field(TEXT("the player is down: it waits"), TEXT("it waited")), FString(TEXT("yes")));
		TestEqual(TEXT("Down: it did not hit the player"), FCString::Atof(*Field(TEXT("the player is down: it waits"), TEXT("their punches landed while down"))), 0.f);
		TestEqual(TEXT("Down: the player got back up"), Field(TEXT("the player is down: it waits"), TEXT("back up")), FString(TEXT("yes")));
		const TCHAR* NoStamina = TEXT("blocking with no stamina: the guard gives way");
		TestEqual(TEXT("No stamina: the guard was down"), Field(NoStamina, TEXT("guard was up")), FString(TEXT("no")));
		TestTrue(TEXT("No stamina: its strikes got through"), CountBefore(Field(NoStamina, TEXT("their punches")), TEXT("landed")) >= 1);
		TestEqual(TEXT("The run ended: it stopped"), Field(TEXT("the run ends: it stops"), TEXT("it stopped")), FString(TEXT("yes")));
		return true;
	}));
	EndPlay();
	RestoreStoreFile();
	return true;
}

#endif
