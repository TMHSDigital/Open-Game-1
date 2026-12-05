#include "SCSWeaponMenu.h"

#include "../CSPlayerController.h"
#include "CSCharacter.h"
#include "CSWeapon.h"
#include "CSWeaponComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace CSWeaponMenuStyle
{
	const FLinearColor PanelColor(0.02f, 0.02f, 0.025f, 0.85f);
	const FLinearColor FaintColor(0.7f, 0.7f, 0.72f, 1.f);

	FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	FString CarriedName(const ACSCharacter* Fighter)
	{
		const UCSWeaponComponent* Weapons = Fighter ? Fighter->GetWeapons() : nullptr;
		const ACSWeapon* Weapon = Weapons ? Weapons->GetWeapon() : nullptr;
		if (!Weapon)
		{
			return TEXT("bare hands");
		}
		const FCSWeaponData* Data = FCSWeaponData::Find(Weapon->WeaponId);
		const FString Name = Data ? Data->DisplayName.ToString() : Weapon->WeaponId.ToString();
		return Weapons->GetHeldWeapon() ? Name : Name + TEXT(" (put away)");
	}

	int32 DigitOf(const FKey& Key)
	{
		static const FKey Digits[] = {EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
			EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
		static const FKey Pad[] = {EKeys::NumPadZero, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree,
			EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine};
		for (int32 i = 0; i < 10; ++i)
		{
			if (Key == Digits[i] || Key == Pad[i])
			{
				return i;
			}
		}
		return INDEX_NONE;
	}
}

void SCSWeaponMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Rows = FCSWeaponMenuModel::Rows();

	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Center)
	.Padding(FMargin(40.f, 0.f, 0.f, 0.f))
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(CSWeaponMenuStyle::PanelColor)
		.Padding(16.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(STextBlock).Font(CSWeaponMenuStyle::Font(14, true)).Text(FText::FromString(TEXT("Weapons")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(STextBlock).Font(CSWeaponMenuStyle::Font(10)).ColorAndOpacity(CSWeaponMenuStyle::FaintColor)
				.Text(FText::FromString(TEXT("Click, or press the number (Shift and the number for the opponent). B closes. The game keeps running.")))
				.WrapTextAt(520.f)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 24.f, 0.f)[BuildColumn(ECSWeaponMenuTarget::Player)]
				+ SHorizontalBox::Slot().AutoWidth()[BuildColumn(ECSWeaponMenuTarget::Opponent)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(STextBlock).Font(CSWeaponMenuStyle::Font(10)).ColorAndOpacity(CSWeaponMenuStyle::FaintColor).Text(this, &SCSWeaponMenu::StatusText)
			]
		]
	];
}

TSharedRef<SWidget> SCSWeaponMenu::BuildColumn(ECSWeaponMenuTarget Target)
{
	const bool bOpponent = Target == ECSWeaponMenuTarget::Opponent;
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Font(CSWeaponMenuStyle::Font(12, true)).Text(FText::FromString(bOpponent ? TEXT("Opponent") : TEXT("You")))
		];
	int32 InColumn = 0;
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		if (Rows[i].Target != Target)
		{
			continue;
		}
		const FString Hotkey = FCSWeaponMenuModel::HotkeyLabel(InColumn++);
		const FString Label = Hotkey.IsEmpty() ? Rows[i].Label
			: FString::Printf(TEXT("%s%s   %s"), bOpponent ? TEXT("Shift+") : TEXT(""), *Hotkey, *Rows[i].Label);
		Column->AddSlot().AutoHeight().Padding(0.f, 1.f)
		[
			SNew(SBox).MinDesiredWidth(220.f)
			[
				SNew(SButton)
				.IsFocusable(false)
				.OnClicked_Lambda([this, i]
				{
					Pick(i);
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Font(CSWeaponMenuStyle::Font(11)).Text(FText::FromString(Label))
				]
			]
		];
	}
	return Column;
}

FReply SCSWeaponMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const int32 Digit = CSWeaponMenuStyle::DigitOf(InKeyEvent.GetKey());
	if (Digit != INDEX_NONE)
	{
		const int32 Row = FCSWeaponMenuModel::RowForDigit(Rows, Digit, InKeyEvent.IsShiftDown());
		if (Row != INDEX_NONE)
		{
			Pick(Row);
		}
		return FReply::Handled();
	}
	// Everything else (moving, the menu key, the pause key) goes on to the game.
	return FReply::Unhandled();
}

void SCSWeaponMenu::Pick(int32 RowIndex)
{
	ACSPlayerController* Controller = Owner.Get();
	if (!Controller || !Rows.IsValidIndex(RowIndex))
	{
		return;
	}
	ACSCharacter* Player = Cast<ACSCharacter>(Controller->GetPawn());
	ACSCharacter* Opponent = FCSWeaponMenuModel::FindOpponent(Player);
	const FCSWeaponMenuRow& Row = Rows[RowIndex];
	if (Row.Target == ECSWeaponMenuTarget::Opponent && !Opponent)
	{
		LastResult = TEXT("No opponent in this map.");
		return;
	}
	LastResult = FCSWeaponMenuModel::Apply(Row, Player, Opponent)
		? FString::Printf(TEXT("Done: %s%s."), Row.Target == ECSWeaponMenuTarget::Opponent ? TEXT("opponent, ") : TEXT(""), *Row.Label)
		: TEXT("Not now: not while striking or down, or nothing to drop.");
}

FText SCSWeaponMenu::StatusText() const
{
	const ACSPlayerController* Controller = Owner.Get();
	const ACSCharacter* Player = Controller ? Cast<ACSCharacter>(Controller->GetPawn()) : nullptr;
	const ACSCharacter* Opponent = FCSWeaponMenuModel::FindOpponent(Player);
	FString Text = FString::Printf(TEXT("You: %s.   Opponent: %s."), *CSWeaponMenuStyle::CarriedName(Player),
		Opponent ? *CSWeaponMenuStyle::CarriedName(Opponent) : TEXT("none"));
	if (!LastResult.IsEmpty())
	{
		Text += TEXT("\n") + LastResult;
	}
	return FText::FromString(Text);
}
