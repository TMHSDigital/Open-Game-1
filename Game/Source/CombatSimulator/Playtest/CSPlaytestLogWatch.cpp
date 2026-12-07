#include "CSPlaytestLogWatch.h"

#include "Misc/ScopeLock.h"

bool FCSPlaytestLogWatch::Watches(const FName& Category, ELogVerbosity::Type Verbosity)
{
	const ELogVerbosity::Type Level = ELogVerbosity::Type(Verbosity & ELogVerbosity::VerbosityMask);
	if (Level == ELogVerbosity::Fatal || Level == ELogVerbosity::Error)
	{
		return true;
	}
	if (Level != ELogVerbosity::Warning)
	{
		return false;
	}
	const FString Name = Category.ToString();
	return Name == TEXT("LogCombatSimulator") || Name.StartsWith(TEXT("LogCS"));
}

bool FCSPlaytestLogWatch::IsReportNoise(const FString& Text)
{
	return Text.IsEmpty() || Text.StartsWith(TEXT("[Callstack]")) || Text == TEXT("Stack:") || Text.StartsWith(TEXT("=== Handled ensure"));
}

void FCSPlaytestLogWatch::Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category)
{
	if (!V || !Watches(Category, Verbosity))
	{
		return;
	}
	const ELogVerbosity::Type Level = ELogVerbosity::Type(Verbosity & ELogVerbosity::VerbosityMask);
	FCSPlaytestLogLine Line;
	Line.Category = Category.ToString();
	Line.Verbosity = Level == ELogVerbosity::Fatal ? TEXT("Fatal") : Level == ELogVerbosity::Error ? TEXT("Error") : TEXT("Warning");
	// The first line only: an ensure's call stack follows on the next lines.
	FString Text(V);
	int32 Break = INDEX_NONE;
	if (Text.FindChar(TEXT('\n'), Break))
	{
		Text.LeftInline(Break);
	}
	Text.TrimStartAndEndInline();
	// An ensure logs its report one line at a time: keep "Ensure condition failed: ..." and its
	// message, not the banner, the empty lines and the call stack.
	if (IsReportNoise(Text))
	{
		return;
	}
	Line.Text = Text.Left(MaxText);
	FScopeLock Scope(&Lock);
	Lines.Add(MoveTemp(Line));
}

TArray<FCSPlaytestLogLine> FCSPlaytestLogWatch::Drain()
{
	FScopeLock Scope(&Lock);
	return MoveTemp(Lines);
}

FCSFrameTimeStats FCSFrameTimeStats::Of(TArray<float> Milliseconds, float HitchMs)
{
	FCSFrameTimeStats Stats;
	Stats.Frames = Milliseconds.Num();
	if (Milliseconds.IsEmpty())
	{
		return Stats;
	}
	Milliseconds.Sort();
	double Sum = 0.0;
	for (const float Ms : Milliseconds)
	{
		Sum += Ms;
		Stats.Hitches += Ms > HitchMs ? 1 : 0;
	}
	Stats.Average = float(Sum / Milliseconds.Num());
	Stats.Worst = Milliseconds.Last();
	// Nearest rank: the smallest value with at least 95% of the frames at or below it.
	const int32 Rank = FMath::Clamp(FMath::CeilToInt(0.95 * Milliseconds.Num()), 1, Milliseconds.Num());
	Stats.P95 = Milliseconds[Rank - 1];
	return Stats;
}
