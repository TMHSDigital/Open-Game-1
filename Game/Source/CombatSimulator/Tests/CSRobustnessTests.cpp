// Robustness fixes from the game-module audit: references the garbage collector must see, a hit-stop
// that leaves other time dilation alone, run files written whole, run setup changes kept when the
// pause screen closes, and a play-test runner started twice
// (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Robustness).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../CSGameMode.h"
#include "../Feedback/CSHitFeedback.h"
#include "../Playtest/CSPlaytestRunner.h"
#include "../Run/CSRunHistory.h"
#include "../Run/CSRunStore.h"
#include "Camera/CameraActor.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

namespace CSRobustnessTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	FString TempPath(const TCHAR* Name)
	{
		return FPaths::Combine(FPaths::AutomationTransientDir(), TEXT("Robustness"), FGuid::NewGuid().ToString() + TEXT("_") + Name);
	}

	/** A test world that has begun play, with one plain actor to hang components on. */
	struct FWorldWithHost
	{
		FTestWorldWrapper World;
		AActor* Host = nullptr;

		bool Init(FAutomationTestBase& Test)
		{
			if (!World.CreateTestWorld(EWorldType::Game) || !World.BeginPlayInTestWorld())
			{
				World.ForwardErrorMessages(&Test);
				return false;
			}
			Host = World.GetTestWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity);
			return Test.TestNotNull(TEXT("A host actor"), Host);
		}

		~FWorldWithHost()
		{
			if (World.GetTestWorld())
			{
				World.DestroyTestWorld(false);
			}
		}

		template <typename T>
		T* AddComponent()
		{
			T* Component = NewObject<T>(Host);
			Component->RegisterComponent();
			return Component;
		}
	};
}

// Issue #102: the dummies a reset brings back keep their class and tuning loaded.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRobustnessResetDummiesHeldTest, "CombatSimulator.CS.Robustness.ResetDummiesAreSeenByTheGarbageCollector", CSRobustnessTests::TestFlags)
bool FCSRobustnessResetDummiesHeldTest::RunTest(const FString& Parameters)
{
	const UScriptStruct* Struct = FCSDummyRespawn::StaticStruct();
	const FClassProperty* Class = FindFProperty<FClassProperty>(Struct, TEXT("Class"));
	const FObjectProperty* Tuning = FindFProperty<FObjectProperty>(Struct, TEXT("Tuning"));
	TestNotNull(TEXT("The dummy's class is a reflected class reference"), Class);
	TestNotNull(TEXT("The dummy's tuning is a reflected (strong) object reference"), Tuning);
	for (const TCHAR* Name : {TEXT("MapDummies"), TEXT("PlaygroundDummies"), TEXT("PendingDummies")})
	{
		const FArrayProperty* Array = FindFProperty<FArrayProperty>(ACSGameMode::StaticClass(), Name);
		const FStructProperty* Inner = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
		TestTrue(FString::Printf(TEXT("ACSGameMode::%s is a UPROPERTY array of FCSDummyRespawn"), Name), Inner && Inner->Struct == Struct);
	}
	return true;
}

// Issue #103: ending a hit-stop leaves a time dilation someone else set meanwhile.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRobustnessHitStopDilationTest, "CombatSimulator.CS.Robustness.HitStopLeavesOtherTimeDilation", CSRobustnessTests::TestFlags)
bool FCSRobustnessHitStopDilationTest::RunTest(const FString& Parameters)
{
	CSRobustnessTests::FWorldWithHost Sim;
	if (!Sim.Init(*this))
	{
		return false;
	}
	UCSHitFeedback* Feedback = Sim.AddComponent<UCSHitFeedback>();
	AWorldSettings* Settings = Sim.World.GetTestWorld()->GetWorldSettings();
	if (!TestNotNull(TEXT("World settings"), Settings))
	{
		return false;
	}

	Settings->SetTimeDilation(1.f);
	TestTrue(TEXT("A hit-stop starts"), Feedback->BeginHitStop(10.f));
	TestTrue(TEXT("It slows the world"), Settings->TimeDilation < 0.5f);
	Feedback->EndHitStop();
	TestEqual(TEXT("A plain hit-stop puts the dilation back"), Settings->TimeDilation, 1.f);

	// A slow-motion play-test step ends during the hit-stop and sets 1; the hit-stop must not put 0.25 back.
	Settings->SetTimeDilation(0.25f);
	Feedback->BeginHitStop(10.f);
	Settings->SetTimeDilation(1.f);
	Feedback->EndHitStop();
	TestEqual(TEXT("A dilation set during the hit-stop stands"), Settings->TimeDilation, 1.f);
	TestFalse(TEXT("And the hit-stop is over"), Feedback->IsHitStopActive());

	TestFalse(TEXT("No hit-stop for zero seconds (Hit pause off)"), Feedback->BeginHitStop(0.f));
	return true;
}

// Issue #104: run files are written whole, and negative counts are not runs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRobustnessRunFilesTest, "CombatSimulator.CS.Robustness.RunFilesWrittenWhole", CSRobustnessTests::TestFlags)
bool FCSRobustnessRunFilesTest::RunTest(const FString& Parameters)
{
	const FString Path = CSRobustnessTests::TempPath(TEXT("History.jsonl"));
	const FString Temp = CSRunFiles::TempPathFor(Path);

	TestTrue(TEXT("A new file is written"), CSRunFiles::SaveTextAtomically(TEXT("first\n"), Path));
	TestTrue(TEXT("An existing one is replaced"), CSRunFiles::SaveTextAtomically(TEXT("second\n"), Path));
	FString Text;
	bool bExists = false;
	TestTrue(TEXT("It reads back"), CSRunFiles::LoadText(Path, Text, bExists));
	TestEqual(TEXT("With the newest text"), Text, FString(TEXT("second\n")));
	TestFalse(TEXT("No temporary file is left"), IFileManager::Get().FileExists(*Temp));

	// A save that stopped between writing and moving: the temporary file is what is there.
	IFileManager::Get().Delete(*Path);
	FFileHelper::SaveStringToFile(TEXT("left behind\n"), *Temp);
	TestTrue(TEXT("The left-behind text is read"), CSRunFiles::LoadText(Path, Text, bExists));
	TestEqual(TEXT("It is the temporary file's"), Text, FString(TEXT("left behind\n")));
	IFileManager::Get().Delete(*Temp);
	TestFalse(TEXT("Nothing there: not read"), CSRunFiles::LoadText(Path, Text, bExists));
	TestFalse(TEXT("And said to be missing"), bExists);

	// The history goes through the same path.
	FCSRunRecord Record;
	Record.When = TEXT("2026-12-05 10:00");
	Record.Setup = TEXT("L_Plane, 1 dummy");
	Record.End = TEXT("time up");
	Record.Dealt = 3;
	FCSRunHistory History;
	TestTrue(TEXT("The history is written"), History.Add(Record, Path));
	TestFalse(TEXT("Without a temporary file left"), IFileManager::Get().FileExists(*Temp));
	FCSRunHistory Back;
	TestEqual(TEXT("And reads back clean"), Back.Load(Path), FString());
	TestEqual(TEXT("With its run"), Back.Runs.Num(), 1);

	FCSRunRecord Parsed;
	FString Negative = Record.ToJson().Replace(TEXT("\"dealt\":3"), TEXT("\"dealt\":-3"));
	TestTrue(TEXT("The test line has the count to break"), Negative.Contains(TEXT("\"dealt\":-3")));
	TestFalse(TEXT("A negative count is not a run"), FCSRunRecord::FromJson(Negative, Parsed));
	TestTrue(TEXT("The line as written is"), FCSRunRecord::FromJson(Record.ToJson(), Parsed));

	IFileManager::Get().Delete(*Path);
	return true;
}

// Issue #105: a run setup change made without a commit is saved when the screen closes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRobustnessDraftUnsavedTest, "CombatSimulator.CS.Robustness.RunDraftSavedIfChanged", CSRobustnessTests::TestFlags)
bool FCSRobustnessDraftUnsavedTest::RunTest(const FString& Parameters)
{
	const bool bOldUseFile = UCSRunStore::bUseFile;
	UCSRunStore::bUseFile = false;
	// A game instance subsystem lives in a game instance (its class is Within it); not initialized, so nothing is read.
	UCSRunStore* Store = NewObject<UCSRunStore>(NewObject<UGameInstance>());
	TestFalse(TEXT("A fresh store has nothing unsaved"), Store->IsDraftUnsaved());
	Store->SetDraftValue(TEXT("Dummies"), 2.f, false);
	TestTrue(TEXT("A drag step is not saved yet"), Store->IsDraftUnsaved());
	Store->SaveDraftIfChanged();
	TestFalse(TEXT("Closing the screen saves it"), Store->IsDraftUnsaved());
	Store->SetDraftMap(TEXT("L_Plane"), false);
	TestTrue(TEXT("A map chosen without saving is unsaved"), Store->IsDraftUnsaved());
	Store->SetDraftValue(TEXT("Dummies"), 3.f, true);
	TestFalse(TEXT("A saved change leaves nothing unsaved"), Store->IsDraftUnsaved());
	UCSRunStore::bUseFile = bOldUseFile;
	return true;
}

// Issue #106: a second Begin replaces the first's camera and HUD binding.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRobustnessPlaytestBeginTwiceTest, "CombatSimulator.CS.Robustness.PlaytestBeginTwiceKeepsOneCamera", CSRobustnessTests::TestFlags)
bool FCSRobustnessPlaytestBeginTwiceTest::RunTest(const FString& Parameters)
{
	CSRobustnessTests::FWorldWithHost Sim;
	if (!Sim.Init(*this))
	{
		return false;
	}
	UWorld* World = Sim.World.GetTestWorld();
	auto CountCameras = [World]()
	{
		int32 Count = 0;
		for (TActorIterator<ACameraActor> It(World); It; ++It)
		{
			Count += It->IsActorBeingDestroyed() ? 0 : 1;
		}
		return Count;
	};
	const int32 Before = CountCameras();
	UCSPlaytestRunner* Runner = Sim.AddComponent<UCSPlaytestRunner>();
	Runner->Begin({TEXT("punch")}, FString(), false);
	const ACameraActor* First = Runner->GetReviewCamera();
	TestNotNull(TEXT("Begin makes a review camera"), First);
	Runner->Begin({TEXT("punch")}, FString(), false);
	TestEqual(TEXT("A second Begin leaves one review camera"), CountCameras(), Before + 1);
	TestTrue(TEXT("A new one"), Runner->GetReviewCamera() != First);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
