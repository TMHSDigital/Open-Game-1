#pragma once

#include "CoreMinimal.h"
#include "Misc/OutputDevice.h"

/** One log line the play-test fails on unless it is allowed (tools/ue/playtest-log-allow.txt). */
struct FCSPlaytestLogLine
{
	FString Category;
	/** "Fatal", "Error" or "Warning". */
	FString Verbosity;
	FString Text;
};

/**
 * Collects the log lines a play-test must not pass over (issue #145): every error (an ensure that
 * fails logs one), and warnings from the game's own categories (LogCombatSimulator, LogCS*). The
 * runner adds it to GLog for the run and writes what it collected to the play-test's events, where
 * tools/ue/playtest.ps1 lists them and fails the run on any it does not allow.
 *
 * Lines can arrive on any thread; Drain is called on the game thread. A Shipping game logs nothing,
 * so there it collects nothing.
 */
class COMBATSIMULATOR_API FCSPlaytestLogWatch : public FOutputDevice
{
public:
	/** Whether a line of this category and verbosity is collected. */
	static bool Watches(const FName& Category, ELogVerbosity::Type Verbosity);

	/** A line of an ensure's report that says nothing by itself: blank, the banner, "Stack:" or a call stack line. */
	static bool IsReportNoise(const FString& Text);

	/** Longest text kept of one line (the rest is cut; a call stack is not needed in the summary). */
	static constexpr int32 MaxText = 300;

	virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override;
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

	/** The lines collected since the last Drain. */
	TArray<FCSPlaytestLogLine> Drain();

private:
	FCriticalSection Lock;
	TArray<FCSPlaytestLogLine> Lines;
};

/** Frame time over a stretch of frames, in milliseconds (issue #144). */
struct COMBATSIMULATOR_API FCSFrameTimeStats
{
	int32 Frames = 0;
	float Average = 0.f;
	float P95 = 0.f;
	float Worst = 0.f;
	/** Frames over the hitch threshold. */
	int32 Hitches = 0;

	/** The stats of these frame times; the 95th percentile is the nearest rank. */
	static FCSFrameTimeStats Of(TArray<float> Milliseconds, float HitchMs);
};
