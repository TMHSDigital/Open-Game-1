#pragma once

#include "CoreMinimal.h"

class ACSCharacter;

/** Who a weapon menu row acts on. */
enum class ECSWeaponMenuTarget : uint8
{
	Player,
	Opponent,
};

/** What a weapon menu row does. */
enum class ECSWeaponMenuAction : uint8
{
	/** Spawn the row's weapon straight into the target's hand, dropping any weapon it carries. */
	Give,
	/** The player: drop the carried weapon. The opponent: take its weapon away (destroyed). */
	Remove,
};

/** One row of the weapon spawn menu. */
struct FCSWeaponMenuRow
{
	ECSWeaponMenuTarget Target = ECSWeaponMenuTarget::Player;
	ECSWeaponMenuAction Action = ECSWeaponMenuAction::Give;
	/** For Give: the weapon, as a run setup's choice (1 + an index into FCSWeaponData::All()). */
	int32 Choice = 0;
	FString Label;
};

/**
 * The weapon spawn menu (decision 0030), without Slate: the rows it shows and what picking one does.
 * The menu opens on its own key and does not pause; a pick puts the weapon straight in the hand.
 */
struct COMBATSIMULATOR_API FCSWeaponMenuModel
{
	/** Every weapon for the player, then Drop; every weapon for the opponent, then Take away. */
	static TArray<FCSWeaponMenuRow> Rows();

	/**
	 * Does Row. Give spawns the weapon into the target's hand (UCSRunDirector::GiveWeapon); a weapon it
	 * carried is dropped, and an opponent's is destroyed instead, so taken-away weapons do not pile
	 * up at its feet. Remove drops the player's weapon or destroys the opponent's. False when there is
	 * no target, the weapon could not be made, or the change was refused (a player mid-strike or down).
	 */
	static bool Apply(const FCSWeaponMenuRow& Row, ACSCharacter* Player, ACSCharacter* Opponent);

	/** The nearest other living ACSCharacter in Player's world, or null. */
	static ACSCharacter* FindOpponent(const ACSCharacter* Player);

	/** The digit key (1 to 9, then 0) that picks row Index in its target's column, or empty past ten. */
	static FString HotkeyLabel(int32 IndexInColumn);

	/** The row a digit key picks: Digit 1 to 9 then 0 (as 10), in the player's column, or with bOpponent the opponent's. */
	static int32 RowForDigit(const TArray<FCSWeaponMenuRow>& Rows, int32 Digit, bool bOpponent);
};
