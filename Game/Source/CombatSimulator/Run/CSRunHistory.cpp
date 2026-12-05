#include "CSRunHistory.h"

#include "CSRunSetup.h"
#include "CSRunStats.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FString CSRunFiles::TempPathFor(const FString& Path)
{
	return Path + TEXT(".tmp");
}

bool CSRunFiles::SaveTextAtomically(const FString& Text, const FString& Path)
{
	const FString Temp = TempPathFor(Path);
	if (!FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		IFileManager::Get().Delete(*Temp, false, true, true);
		return false;
	}
	if (!IFileManager::Get().Move(*Path, *Temp, /*bReplace*/ true, /*bEvenIfReadOnly*/ true))
	{
		IFileManager::Get().Delete(*Temp, false, true, true);
		return false;
	}
	return true;
}

bool CSRunFiles::LoadText(const FString& Path, FString& OutText, bool& bOutExists)
{
	OutText.Reset();
	const FString Temp = TempPathFor(Path);
	const FString& Source = IFileManager::Get().FileExists(*Path) ? Path : Temp;
	bOutExists = IFileManager::Get().FileExists(*Source);
	return bOutExists && FFileHelper::LoadFileToString(OutText, *Source);
}

FCSRunRecord FCSRunRecord::Make(const FCSRunSetup& Setup, const FCSRunStats& Stats, ECSRunEnd End, const FDateTime& When)
{
	FCSRunRecord Record;
	Record.When = When.ToString(TEXT("%Y-%m-%d %H:%M"));
	if (GConfig)
	{
		GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Record.Build, GGameIni);
	}
	Record.Setup = Setup.Describe();
	Record.End = FCSRunStats::DescribeEnd(End);
	Record.Seconds = Stats.Seconds;
	Record.Dealt = Stats.Dealt.Hits;
	Record.Knockdowns = Stats.Dealt.Knockdowns;
	Record.Taken = Stats.Taken.Hits;
	Record.StrikesThrown = Stats.PunchesThrown;
	Record.StrikesLanded = Stats.PunchesLanded;
	return Record;
}

FString FCSRunRecord::ToJson() const
{
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("when"), When);
	Writer->WriteValue(TEXT("build"), Build);
	Writer->WriteValue(TEXT("setup"), Setup);
	Writer->WriteValue(TEXT("end"), End);
	Writer->WriteValue(TEXT("seconds"), Seconds);
	Writer->WriteValue(TEXT("dealt"), Dealt);
	Writer->WriteValue(TEXT("knockdowns"), Knockdowns);
	Writer->WriteValue(TEXT("taken"), Taken);
	Writer->WriteValue(TEXT("strikesThrown"), StrikesThrown);
	Writer->WriteValue(TEXT("strikesLanded"), StrikesLanded);
	Writer->WriteObjectEnd();
	Writer->Close();
	return Out;
}

bool FCSRunRecord::FromJson(const FString& Line, FCSRunRecord& Out)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Root) || !Root.IsValid())
	{
		return false;
	}
	FCSRunRecord Record;
	double Seconds = 0.0;
	const bool bOk = Root->TryGetStringField(TEXT("when"), Record.When)
		&& Root->TryGetStringField(TEXT("setup"), Record.Setup)
		&& Root->TryGetStringField(TEXT("end"), Record.End)
		&& Root->TryGetNumberField(TEXT("seconds"), Seconds)
		&& Root->TryGetNumberField(TEXT("dealt"), Record.Dealt)
		&& Root->TryGetNumberField(TEXT("knockdowns"), Record.Knockdowns)
		&& Root->TryGetNumberField(TEXT("taken"), Record.Taken)
		&& Root->TryGetNumberField(TEXT("strikesThrown"), Record.StrikesThrown)
		&& Root->TryGetNumberField(TEXT("strikesLanded"), Record.StrikesLanded);
	// Counts below zero come only from a hand-edited file; they would rank as runs in Best.
	const bool bCountsOk = Record.Dealt >= 0 && Record.Knockdowns >= 0 && Record.Taken >= 0 && Record.StrikesThrown >= 0 && Record.StrikesLanded >= 0;
	if (!bOk || !bCountsOk || !FMath::IsFinite(Seconds) || Seconds < 0.0)
	{
		return false;
	}
	Root->TryGetStringField(TEXT("build"), Record.Build);  // optional
	Record.Seconds = float(Seconds);
	Out = MoveTemp(Record);
	return true;
}

FString FCSRunRecord::Describe() const
{
	return FString::Printf(TEXT("%s  %s  %d hits, %d knockdowns, %d taken, strikes %d/%d (%s)"), *When, *FCSRunStats::FormatTime(Seconds),
		Dealt, Knockdowns, Taken, StrikesLanded, StrikesThrown, *End);
}

bool FCSRunRecord::IsBetterThan(const FCSRunRecord& Other) const
{
	if (Knockdowns != Other.Knockdowns)
	{
		return Knockdowns > Other.Knockdowns;
	}
	if (Dealt != Other.Dealt)
	{
		return Dealt > Other.Dealt;
	}
	if (Taken != Other.Taken)
	{
		return Taken < Other.Taken;
	}
	return Seconds < Other.Seconds;
}

FString FCSRunHistory::GetFilePath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Runs"), TEXT("History.jsonl"));
}

int32 FCSRunHistory::Parse(const FString& Text)
{
	Runs.Reset();
	Unread.Reset();
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		if (Line.TrimStartAndEnd().IsEmpty())
		{
			continue;
		}
		FCSRunRecord Record;
		if (FCSRunRecord::FromJson(Line, Record))
		{
			Runs.Add(MoveTemp(Record));
		}
		else
		{
			Unread.Add(Line);
		}
	}
	const int32 NotUnderstood = Unread.Num();
	Trim();
	return NotUnderstood;
}

void FCSRunHistory::Trim()
{
	const int32 Over = Unread.Num() + Runs.Num() - MaxRuns;
	if (Over <= 0)
	{
		return;
	}
	const int32 FromUnread = FMath::Min(Over, Unread.Num());
	Unread.RemoveAt(0, FromUnread);
	if (Over > FromUnread)
	{
		Runs.RemoveAt(0, Over - FromUnread);
	}
}

FString FCSRunHistory::Load(const FString& Path)
{
	Runs.Reset();
	Unread.Reset();
	bReadFailed = false;
	FString Text;
	bool bExists = false;
	if (!CSRunFiles::LoadText(Path, Text, bExists))
	{
		if (!bExists)
		{
			return FString();
		}
		bReadFailed = true;
		return TEXT("the run history could not be read; this session's runs are kept in memory only, and the file is left as it is");
	}
	const int32 NotUnderstood = Parse(Text);
	return NotUnderstood > 0 ? FString::Printf(TEXT("%d line(s) of the run history could not be read; they are kept in the file unchanged"), NotUnderstood) : FString();
}

bool FCSRunHistory::Add(const FCSRunRecord& Record, const FString& Path)
{
	Runs.Add(Record);
	Trim();
	if (Path.IsEmpty())
	{
		return true;
	}
	if (bReadFailed)
	{
		return false;  // never replace a file whose contents were not seen
	}
	FString Text;
	for (const FString& Line : Unread)
	{
		Text += Line;
		Text += TEXT("\n");
	}
	for (const FCSRunRecord& Run : Runs)
	{
		Text += Run.ToJson();
		Text += TEXT("\n");
	}
	return CSRunFiles::SaveTextAtomically(Text, Path);
}

TArray<FCSRunRecord> FCSRunHistory::Recent(int32 Count) const
{
	TArray<FCSRunRecord> Out;
	for (int32 i = Runs.Num() - 1; i >= 0 && Out.Num() < Count; --i)
	{
		Out.Add(Runs[i]);
	}
	return Out;
}

const FCSRunRecord* FCSRunHistory::Best(const FString& Setup) const
{
	const FCSRunRecord* Best = nullptr;
	for (const FCSRunRecord& Run : Runs)
	{
		if (Run.Setup == Setup && (!Best || Run.IsBetterThan(*Best)))
		{
			Best = &Run;
		}
	}
	return Best;
}
