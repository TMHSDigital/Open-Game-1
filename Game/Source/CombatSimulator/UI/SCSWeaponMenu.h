#pragma once

#include "CoreMinimal.h"
#include "CSWeaponMenuModel.h"
#include "Widgets/SCompoundWidget.h"

class ACSPlayerController;

/**
 * The weapon spawn menu (decision 0030): the player's weapons and Drop in one column, the
 * opponent's and Take away in the other. Click a row, or press its digit (Shift and the digit for
 * the opponent's column). The game keeps running underneath; what a row does is FCSWeaponMenuModel.
 */
class SCSWeaponMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCSWeaponMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ACSPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TSharedRef<SWidget> BuildColumn(ECSWeaponMenuTarget Target);
	void Pick(int32 RowIndex);
	FText StatusText() const;

	TWeakObjectPtr<ACSPlayerController> Owner;
	TArray<FCSWeaponMenuRow> Rows;
	FString LastResult;
};
