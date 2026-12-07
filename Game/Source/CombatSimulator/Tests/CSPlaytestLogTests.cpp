// The play-test's log watch and frame time stats (issues #144, #145)
// (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Playtest).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Playtest/CSPlaytestLogWatch.h"
#include "../Playtest/CSPlaytestRunner.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSPlaytestLogWatchTest, "CombatSimulator.CS.Playtest.LogWatchCollectsErrorsAndGameWarnings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSPlaytestLogWatchTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Any category's error"), FCSPlaytestLogWatch::Watches(TEXT("LogTemp"), ELogVerbosity::Error));
	TestTrue(TEXT("An ensure's line (LogOutputDevice, error)"), FCSPlaytestLogWatch::Watches(TEXT("LogOutputDevice"), ELogVerbosity::Error));
	TestTrue(TEXT("The game's warning"), FCSPlaytestLogWatch::Watches(TEXT("LogCombatSimulator"), ELogVerbosity::Warning));
	TestTrue(TEXT("A plugin category's warning"), FCSPlaytestLogWatch::Watches(TEXT("LogCSCharacter"), ELogVerbosity::Warning));
	TestFalse(TEXT("Not another category's warning"), FCSPlaytestLogWatch::Watches(TEXT("LogTemp"), ELogVerbosity::Warning));
	TestFalse(TEXT("Not the game's plain log line"), FCSPlaytestLogWatch::Watches(TEXT("LogCombatSimulator"), ELogVerbosity::Log));
	TestTrue(TEXT("Verbosity flags are ignored"), FCSPlaytestLogWatch::Watches(TEXT("LogTemp"), ELogVerbosity::Type(ELogVerbosity::Error | ELogVerbosity::SetColor)));

	FCSPlaytestLogWatch Watch;
	Watch.Serialize(TEXT("Ensure condition failed: false\nStack line 1\nStack line 2"), ELogVerbosity::Error, TEXT("LogOutputDevice"));
	Watch.Serialize(TEXT("ignored"), ELogVerbosity::Warning, TEXT("LogTemp"));
	Watch.Serialize(TEXT("=== Handled ensure: ==="), ELogVerbosity::Error, TEXT("LogOutputDevice"));
	Watch.Serialize(TEXT(""), ELogVerbosity::Error, TEXT("LogOutputDevice"));
	Watch.Serialize(TEXT("Stack:"), ELogVerbosity::Error, TEXT("LogOutputDevice"));
	Watch.Serialize(TEXT("[Callstack] 0x00007ff8412fcbb2 UnrealEditor-Engine.dll!UnknownFunction []"), ELogVerbosity::Error, TEXT("LogOutputDevice"));
	Watch.Serialize(*FString::ChrN(1000, TEXT('x')), ELogVerbosity::Warning, TEXT("LogCSCharacter"));
	TArray<FCSPlaytestLogLine> Lines = Watch.Drain();
	if (TestEqual(TEXT("Two lines collected"), Lines.Num(), 2))
	{
		TestEqual(TEXT("The first line only"), Lines[0].Text, FString(TEXT("Ensure condition failed: false")));
		TestEqual(TEXT("Its verbosity"), Lines[0].Verbosity, FString(TEXT("Error")));
		TestEqual(TEXT("Its category"), Lines[0].Category, FString(TEXT("LogOutputDevice")));
		TestEqual(TEXT("A long line is cut"), Lines[1].Text.Len(), FCSPlaytestLogWatch::MaxText);
		TestEqual(TEXT("A warning"), Lines[1].Verbosity, FString(TEXT("Warning")));
	}
	TestEqual(TEXT("Drained: nothing left"), Watch.Drain().Num(), 0);

	TArray<FString> Unknown;
	TestTrue(TEXT("logcheck can be asked for"), UCSPlaytestRunner::ParseScenarios(TEXT("logcheck"), Unknown).Contains(TEXT("logcheck")));
	TestFalse(TEXT("all leaves logcheck out"), UCSPlaytestRunner::ParseScenarios(TEXT("all"), Unknown).Contains(TEXT("logcheck")));
	TestEqual(TEXT("And nothing was unknown"), Unknown.Num(), 0);
	TestEqual(TEXT("logcheck has its step"), UCSPlaytestRunner::BuildScenario(TEXT("logcheck")).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSPlaytestFrameStatsTest, "CombatSimulator.CS.Playtest.FrameTimeStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCSPlaytestFrameStatsTest::RunTest(const FString& Parameters)
{
	TArray<float> Ms;
	for (int32 Index = 1; Index <= 100; ++Index)
	{
		Ms.Add(float(Index));
	}
	const FCSFrameTimeStats Stats = FCSFrameTimeStats::Of(Ms, 90.f);
	TestEqual(TEXT("100 frames"), Stats.Frames, 100);
	TestEqual(TEXT("Average of 1 to 100"), Stats.Average, 50.5f);
	TestEqual(TEXT("95th percentile, nearest rank"), Stats.P95, 95.f);
	TestEqual(TEXT("Worst"), Stats.Worst, 100.f);
	TestEqual(TEXT("Frames over 90 ms"), Stats.Hitches, 10);

	const FCSFrameTimeStats One = FCSFrameTimeStats::Of({7.f}, 33.f);
	TestEqual(TEXT("One frame is its own 95th percentile"), One.P95, 7.f);
	const FCSFrameTimeStats None = FCSFrameTimeStats::Of({}, 33.f);
	TestEqual(TEXT("No frames, no stats"), None.Frames, 0);
	TestEqual(TEXT("No frames, a 0 percentile"), None.P95, 0.f);
	return true;
}

#endif
