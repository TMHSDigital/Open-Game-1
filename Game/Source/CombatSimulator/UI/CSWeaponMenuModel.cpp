#include "CSWeaponMenuModel.h"

#include "../Run/CSRunDirector.h"
#include "CSCharacter.h"
#include "CSWeapon.h"
#include "CSWeaponComponent.h"
#include "EngineUtils.h"

namespace
{
	/** Takes the carried weapon off Fighter and destroys it. True when there was one. */
	bool DestroyCarried(ACSCharacter* Fighter)
	{
		UCSWeaponComponent* Weapons = Fighter ? Fighter->GetWeapons() : nullptr;
		ACSWeapon* Weapon = Weapons ? Weapons->GetWeapon() : nullptr;
		if (!Weapon)
		{
			return false;
		}
		Weapons->Release();
		Weapon->Destroy();
		return true;
	}
}

TArray<FCSWeaponMenuRow> FCSWeaponMenuModel::Rows()
{
	TArray<FCSWeaponMenuRow> Out;
	const TArray<FCSWeaponData>& All = FCSWeaponData::All();
	for (const ECSWeaponMenuTarget Target : {ECSWeaponMenuTarget::Player, ECSWeaponMenuTarget::Opponent})
	{
		for (int32 i = 0; i < All.Num(); ++i)
		{
			FCSWeaponMenuRow Row;
			Row.Target = Target;
			Row.Action = ECSWeaponMenuAction::Give;
			Row.Choice = i + 1;
			Row.Label = All[i].DisplayName.ToString();
			Out.Add(Row);
		}
		FCSWeaponMenuRow Remove;
		Remove.Target = Target;
		Remove.Action = ECSWeaponMenuAction::Remove;
		Remove.Label = Target == ECSWeaponMenuTarget::Player ? TEXT("Drop weapon") : TEXT("Take weapon away");
		Out.Add(Remove);
	}
	return Out;
}

bool FCSWeaponMenuModel::Apply(const FCSWeaponMenuRow& Row, ACSCharacter* Player, ACSCharacter* Opponent)
{
	const bool bOpponent = Row.Target == ECSWeaponMenuTarget::Opponent;
	ACSCharacter* Target = bOpponent ? Opponent : Player;
	UCSWeaponComponent* Weapons = Target ? Target->GetWeapons() : nullptr;
	if (!Weapons)
	{
		return false;
	}
	if (Row.Action == ECSWeaponMenuAction::Remove)
	{
		return bOpponent ? DestroyCarried(Target) : Weapons->Drop();
	}
	if (!FCSWeaponData::FromChoice(Row.Choice))
	{
		return false;
	}
	if (bOpponent)
	{
		// The opponent cannot pick a dropped weapon up again, so its old one goes, not to the floor.
		DestroyCarried(Target);
	}
	return UCSRunDirector::GiveWeapon(Target, Row.Choice) != nullptr;
}

ACSCharacter* FCSWeaponMenuModel::FindOpponent(const ACSCharacter* Player)
{
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	ACSCharacter* Best = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	for (TActorIterator<ACSCharacter> It(World); It; ++It)
	{
		ACSCharacter* Other = *It;
		if (Other == Player || !IsValid(Other) || Other->IsActorBeingDestroyed())
		{
			continue;
		}
		const double DistSq = FVector::DistSquared(Other->GetActorLocation(), Player->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Other;
		}
	}
	return Best;
}

FString FCSWeaponMenuModel::HotkeyLabel(int32 IndexInColumn)
{
	if (IndexInColumn < 0 || IndexInColumn > 9)
	{
		return FString();
	}
	return FString::FromInt((IndexInColumn + 1) % 10);
}

int32 FCSWeaponMenuModel::RowForDigit(const TArray<FCSWeaponMenuRow>& Rows, int32 Digit, bool bOpponent)
{
	if (Digit < 0 || Digit > 9)
	{
		return INDEX_NONE;
	}
	const int32 Wanted = Digit == 0 ? 9 : Digit - 1;
	const ECSWeaponMenuTarget Target = bOpponent ? ECSWeaponMenuTarget::Opponent : ECSWeaponMenuTarget::Player;
	int32 InColumn = 0;
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		if (Rows[i].Target == Target)
		{
			if (InColumn == Wanted)
			{
				return i;
			}
			++InColumn;
		}
	}
	return INDEX_NONE;
}
