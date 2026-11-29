// The history of finished runs (Issue #70): one line per run, capped, a broken file never fatal, and
// the best run per setup (run with: pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.RunHistory).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Run/CSRunHistory.h"
#include "../Run/CSRunSetup.h"
#include "../Run/CSRunStats.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace CSRunHistoryTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	FCSRunRecord Record(const TCHAR* Setup, int32 Knockdowns, int32 Dealt, int32 Taken, float Seconds)
	{
		FCSRunRecord R;
		R.When = TEXT("2026-11-27 12:00");
		R.Build = TEXT("0.1.11");
		R.Setup = Setup;
		R.End = TEXT("time up");
		R.Knockdowns = Knockdowns;
		R.Dealt = Dealt;
		R.Taken = Taken;
		R.Seconds = Seconds;
		R.StrikesThrown = Dealt + 2;
		R.StrikesLanded = Dealt;
		return R;
	}

	FString TempPath()
	{
		return FPaths::Combine(FPaths::AutomationTransientDir(), TEXT("RunHistory"), FGuid::NewGuid().ToString() + TEXT(".jsonl"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRunHistoryRoundTripTest, "CombatSimulator.CS.RunHistory.RoundTripAndCap", CSRunHistoryTests::TestFlags)
bool FCSRunHistoryRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace CSRunHistoryTests;
	const FString Path = TempPath();
	FCSRunHistory History;
	for (int32 i = 0; i < FCSRunHistory::MaxRuns + 5; ++i)
	{
		TestTrue(TEXT("The file is written"), History.Add(Record(TEXT("L_Plane, 1 dummy"), 0, i, 0, 30.f), i + 1 == FCSRunHistory::MaxRuns + 5 ? Path : FString()));
	}
	TestEqual(TEXT("Capped in memory"), History.Runs.Num(), FCSRunHistory::MaxRuns);
	TestEqual(TEXT("The oldest went first"), History.Runs[0].Dealt, 5);

	FCSRunHistory Back;
	TestEqual(TEXT("A clean file: no note"), Back.Load(Path), FString());
	TestEqual(TEXT("Every run comes back"), Back.Runs.Num(), FCSRunHistory::MaxRuns);
	TestEqual(TEXT("With its fields"), Back.Runs.Last().ToJson(), History.Runs.Last().ToJson());
	TestEqual(TEXT("Newest first in Recent"), Back.Recent(2)[0].Dealt, FCSRunHistory::MaxRuns + 4);

	FCSRunHistory None;
	TestEqual(TEXT("No file: no note, no runs"), None.Load(Path + TEXT(".missing")), FString());
	TestEqual(TEXT("No runs"), None.Runs.Num(), 0);
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRunHistoryBrokenLinesTest, "CombatSimulator.CS.RunHistory.BrokenLinesAreSkipped", CSRunHistoryTests::TestFlags)
bool FCSRunHistoryBrokenLinesTest::RunTest(const FString& Parameters)
{
	using namespace CSRunHistoryTests;
	const FString Good = Record(TEXT("L_Plane, 1 dummy"), 1, 4, 2, 45.f).ToJson();
	const FString Text = Good + TEXT("\n{\"when\":\"x\"\nnot json at all\n") + TEXT("{\"when\":\"a\",\"setup\":\"s\",\"end\":\"e\",\"seconds\":-3,\"dealt\":1,\"knockdowns\":0,\"taken\":0,\"strikesThrown\":1,\"strikesLanded\":1}\n\n") + Good + TEXT("\n");
	const FString Path = TempPath();
	TestTrue(TEXT("The fixture is written"), FFileHelper::SaveStringToFile(Text, *Path));
	FCSRunHistory History;
	const FString Note = History.Load(Path);
	TestTrue(FString::Printf(TEXT("The note counts the skipped lines: %s"), *Note), Note.StartsWith(TEXT("3 line(s)")));
	TestEqual(TEXT("The good lines are kept"), History.Runs.Num(), 2);
	IFileManager::Get().Delete(*Path);
	return true;
}

// Issue #93: a line this build does not understand (another build's record, a cut-off line) stays in
// the file when the next run is written, and a file that could not be read is not written over.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRunHistoryKeepsUnreadTest, "CombatSimulator.CS.RunHistory.UnreadLinesAreKept", CSRunHistoryTests::TestFlags)
bool FCSRunHistoryKeepsUnreadTest::RunTest(const FString& Parameters)
{
	using namespace CSRunHistoryTests;
	const FString Good = Record(TEXT("L_Plane, 1 dummy"), 1, 4, 2, 45.f).ToJson();
	const FString Renamed = TEXT("{\"when\":\"2026-11-20 10:00\",\"setup\":\"s\",\"end\":\"e\",\"seconds\":30,\"dealt\":1,\"knockdowns\":0,\"taken\":0,\"strikesThrownRenamed\":1,\"strikesLanded\":1}");
	const FString Path = TempPath();
	TestTrue(TEXT("The fixture is written"), FFileHelper::SaveStringToFile(Renamed + TEXT("\n") + Good + TEXT("\n"), *Path));

	FCSRunHistory History;
	TestTrue(TEXT("The note counts the line"), History.Load(Path).StartsWith(TEXT("1 line(s)")));
	TestTrue(TEXT("The next run is written"), History.Add(Record(TEXT("L_Plane, 1 dummy"), 0, 2, 1, 60.f), Path));
	FString After;
	FFileHelper::LoadFileToString(After, *Path);
	TestTrue(TEXT("The line not understood is still in the file, unchanged"), After.Contains(Renamed));
	TArray<FString> Lines;
	After.ParseIntoArrayLines(Lines);
	TestEqual(TEXT("Old line, old run and new run"), Lines.Num(), 3);

	// Unread lines count toward the cap and go first.
	FCSRunHistory Full;
	Full.Unread = { Renamed };
	for (int32 i = 0; i < FCSRunHistory::MaxRuns; ++i)
	{
		Full.Add(Record(TEXT("A"), 0, i, 0, 30.f));
	}
	TestEqual(TEXT("The unread line made room first"), Full.Unread.Num(), 0);
	TestEqual(TEXT("No run was dropped for it"), Full.Runs.Num(), FCSRunHistory::MaxRuns);

	// A file that could not be read keeps its bytes.
	const FString Before = TEXT("written by a build that is still running\n");
	TestTrue(TEXT("The second fixture is written"), FFileHelper::SaveStringToFile(Before, *Path));
	FCSRunHistory Unreadable;
	Unreadable.bReadFailed = true;
	TestFalse(TEXT("Add reports that nothing was written"), Unreadable.Add(Record(TEXT("A"), 0, 1, 0, 30.f), Path));
	TestEqual(TEXT("The run is kept in memory"), Unreadable.Runs.Num(), 1);
	FString Kept;
	FFileHelper::LoadFileToString(Kept, *Path);
	TestEqual(TEXT("The file is not replaced"), Kept, Before);

#if PLATFORM_WINDOWS
	// The real case: the file is held open without read sharing while the game starts.
	{
		TUniquePtr<FArchive> Lock(IFileManager::Get().CreateFileWriter(*Path, FILEWRITE_Append));
		if (TestNotNull(TEXT("The file is held open"), Lock.Get()))
		{
			FCSRunHistory Locked;
			const FString Note = Locked.Load(Path);
			TestTrue(FString::Printf(TEXT("Load says it could not read: %s"), *Note), Locked.bReadFailed && Note.Contains(TEXT("could not be read")));
		}
	}
#endif
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCSRunHistoryBestTest, "CombatSimulator.CS.RunHistory.BestPerSetup", CSRunHistoryTests::TestFlags)
bool FCSRunHistoryBestTest::RunTest(const FString& Parameters)
{
	using namespace CSRunHistoryTests;
	FCSRunHistory History;
	History.Add(Record(TEXT("A"), 1, 5, 3, 60.f));
	History.Add(Record(TEXT("A"), 2, 3, 3, 60.f));  // more knockdowns wins
	History.Add(Record(TEXT("A"), 2, 3, 1, 60.f));  // then fewer taken
	History.Add(Record(TEXT("A"), 2, 3, 1, 50.f));  // then a shorter time
	History.Add(Record(TEXT("B"), 9, 9, 0, 10.f));  // another setup does not count
	const FCSRunRecord* Best = History.Best(TEXT("A"));
	if (!TestNotNull(TEXT("A has a best run"), Best))
	{
		return false;
	}
	TestEqual(TEXT("Knockdowns, then hits, then taken, then time"), Best->Seconds, 50.f);
	TestEqual(TEXT("The best of A is from A"), Best->Setup, FString(TEXT("A")));
	TestNull(TEXT("No run with an unknown setup"), History.Best(TEXT("C")));

	// Made from a real run's statistics.
	FCSRunStats Stats;
	Stats.Seconds = 65.f;
	Stats.Dealt.Hits = 6;
	Stats.Dealt.Knockdowns = 2;
	Stats.Taken.Hits = 1;
	Stats.PunchesThrown = 9;
	Stats.PunchesLanded = 6;
	FCSRunSetup Setup;
	Setup.Map = TEXT("L_Plane");
	const FCSRunRecord Made = FCSRunRecord::Make(Setup, Stats, ECSRunEnd::TimeLimit, FDateTime(2026, 11, 27, 14, 5));
	TestEqual(TEXT("When"), Made.When, FString(TEXT("2026-11-27 14:05")));
	TestEqual(TEXT("The setup text"), Made.Setup, Setup.Describe());
	TestTrue(FString::Printf(TEXT("A readable line: %s"), *Made.Describe()), Made.Describe().Contains(TEXT("1:05  6 hits, 2 knockdowns, 1 taken, strikes 6/9")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
