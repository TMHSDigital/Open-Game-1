#include "CSPlayerController.h"

#include "AudioDevice.h"
#include "CSCameraRig.h"
#include "CSDamageComponent.h"
#include "CSStrikeComponent.h"
#include "Engine/Canvas.h"
#include "GameFramework/HUD.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "CSCharacter.h"
#include "CSDevTools.h"
#include "CSGameSettings.h"
#include "CombatSimulator.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EnhancedInputComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Run/CSRunStore.h"
#include "UI/SCSPauseScreen.h"
#include "UI/SCSWeaponMenu.h"
#include "Widgets/SWeakWidget.h"

void ACSPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SettingsChangedHandle = UCSGameSettings::Get()->OnChanged.AddUObject(this, &ACSPlayerController::ApplySettings);
	ApplySettings();
	if (IsLocalController())
	{
		HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &ACSPlayerController::DrawReticle);
		if (FSlateApplication::IsInitialized())
		{
			ActivationHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &ACSPlayerController::HandleActivationChanged);
		}
	}
}

void ACSPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UCSGameSettings::Get()->OnChanged.Remove(SettingsChangedHandle);
	SettingsChangedHandle.Reset();
	AHUD::OnHUDPostRender.Remove(HudHandle);
	HudHandle.Reset();
	if (ActivationHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(ActivationHandle);
	}
	ActivationHandle.Reset();
	// Leaving the map with the screen open: take the widget down with the world it belongs to, and
	// give the game its input back, as closing the screen would.
	if (bPauseScreenOpen)
	{
		SetPauseScreenOpen(false);
	}
	ShowPauseScreen(false);
	if (bWeaponMenuOpen)
	{
		SetWeaponMenuOpen(false);
	}
	ShowWeaponMenu(false);
	Super::EndPlay(EndPlayReason);
}

void ACSPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ApplySettings();
}

void ACSPlayerController::ApplySettings()
{
	const UCSGameSettings* Settings = UCSGameSettings::Get();
	if (GEngine && IsLocalController())
	{
		if (FAudioDeviceHandle Audio = GEngine->GetMainAudioDevice())
		{
			Audio->SetTransientPrimaryVolume(Settings->MasterVolume);
		}
	}
	UCSDamageComponent::SetBruisesShown(Settings->bShowBruises);
	ACSCharacter* Possessed = Cast<ACSCharacter>(GetPawn());
	if (!Possessed)
	{
		return;
	}
	if (UCSCameraRig* Rig = Possessed->GetCameraRig())
	{
		Rig->SetFieldOfViewOffset(Settings->FieldOfView - UCSGameSettings::BaseFieldOfView);
	}
	Possessed->SetToggleInputs(Settings->bToggleBlock, Settings->bToggleSprint);
	const float Pitch = Settings->bInvertY ? -1.f : 1.f;
	Possessed->SetLookScale(
		FVector2D(Settings->MouseSensitivity, Settings->MouseSensitivity * Pitch),
		FVector2D(Settings->StickSensitivity, Settings->StickSensitivity * Pitch));
}

void ACSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input)
	{
		UE_LOG(LogCombatSimulator, Error, TEXT("%s: the input component is not a UEnhancedInputComponent (set DefaultInputComponentClass); the pause key will do nothing."), *GetName());
		return;
	}
	if (UInputAction* Action = PauseAction.LoadSynchronous())
	{
		Input->BindAction(Action, ETriggerEvent::Started, this, &ACSPlayerController::TogglePauseScreen);
	}
	else
	{
		UE_LOG(LogCombatSimulator, Warning, TEXT("%s: PauseAction is not set (config section [/Script/CombatSimulator.CSPlayerController]); the pause key does nothing."), *GetName());
	}
	if (UInputAction* Action = WeaponMenuAction.LoadSynchronous())
	{
		Input->BindAction(Action, ETriggerEvent::Started, this, &ACSPlayerController::ToggleWeaponMenu);
	}
	else
	{
		UE_LOG(LogCombatSimulator, Warning, TEXT("%s: WeaponMenuAction is not set (config section [/Script/CombatSimulator.CSPlayerController]); the weapon menu key does nothing."), *GetName());
	}
}

void ACSPlayerController::ToggleWeaponMenu()
{
	SetWeaponMenuOpen(!bWeaponMenuOpen);
}

void ACSPlayerController::SetWeaponMenuOpen(bool bOpen)
{
	if (bOpen == bWeaponMenuOpen || (bOpen && (bPauseScreenOpen || IsPaused())))
	{
		return;
	}
	bWeaponMenuOpen = bOpen;
	ShowWeaponMenu(bOpen);
	SetShowMouseCursor(bOpen);
	if (bOpen)
	{
		// Not paused: the game keeps running and takes every key the menu does not (moving, the menu key).
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		if (WeaponMenu.IsValid())
		{
			Mode.SetWidgetToFocus(WeaponMenu);
		}
		SetInputMode(Mode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void ACSPlayerController::ShowWeaponMenu(bool bShow)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (WeaponMenuHost.IsValid())
	{
		if (Viewport)
		{
			Viewport->RemoveViewportWidgetContent(WeaponMenuHost.ToSharedRef());
		}
		WeaponMenuHost.Reset();
		WeaponMenu.Reset();
	}
	if (!bShow || !Viewport || !FSlateApplication::IsInitialized() || !IsLocalController())
	{
		return;
	}
	WeaponMenu = SNew(SCSWeaponMenu).Owner(this);
	WeaponMenuHost = SNew(SWeakWidget).PossiblyNullContent(WeaponMenu);
	// Below the pause screen (100), above the HUD.
	Viewport->AddViewportWidgetContent(WeaponMenuHost.ToSharedRef(), 50);
}

void ACSPlayerController::TogglePauseScreen()
{
	// The pause key closes the weapon menu first, as Escape closes any open panel.
	if (bWeaponMenuOpen && !bPauseScreenOpen)
	{
		SetWeaponMenuOpen(false);
		return;
	}
	RequestedTab.Reset();
	SetPauseScreenOpen(!bPauseScreenOpen);
}

void ACSPlayerController::OpenPauseScreenOnTab(ECSPauseTab Tab)
{
	RequestedTab = Tab;
	if (!bPauseScreenOpen)
	{
		SetPauseScreenOpen(true);
	}
	else if (PauseScreen.IsValid() && PauseScreen->GetTab() != Tab)
	{
		PauseScreen->SetTab(Tab);
	}
}

void ACSPlayerController::SetPauseScreenOpen(bool bOpen)
{
	if (bOpen == bPauseScreenOpen)
	{
		return;
	}
	// The engine's pause: time stops for the world, the screen and this controller's input keep running.
	// A pause the game mode refuses (CanBePaused) opens nothing: a pause screen over a running fight
	// would be worse than no screen.
	if (bOpen && bWeaponMenuOpen)
	{
		SetWeaponMenuOpen(false);
	}
	if (!SetPause(bOpen) && bOpen)
	{
		UE_LOG(LogTemp, Warning, TEXT("The pause screen did not open: the game refused to pause."));
		return;
	}
	bPauseScreenOpen = bOpen;
	if (!bOpen)
	{
		UCSGameSettings::Get()->SaveIfChanged();
		// A run setup change the screen did not commit (closed mid-drag) is kept too (issue #105).
		if (UCSRunStore* Store = UCSRunStore::Get(this))
		{
			Store->SaveDraftIfChanged();
		}
	}
	SetShowMouseCursor(bOpen);
	ShowPauseScreen(bOpen);
	if (bOpen)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		if (PauseScreen.IsValid())
		{
			Mode.SetWidgetToFocus(PauseScreen);
		}
		SetInputMode(Mode);
		if (PauseScreen.IsValid())
		{
			PauseScreen->FocusFirstControl();
		}
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void ACSPlayerController::ClosePauseScreenFromKey(const FKey& Key)
{
	PauseKeyGuard.Arm(Key, FPlatformTime::Seconds());
	SetPauseScreenOpen(false);
}

bool ACSPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (PauseKeyGuard.ShouldSwallow(Params.Key, Params.Event == IE_Released, FPlatformTime::Seconds()))
	{
		return true;
	}
	return Super::InputKey(Params);
}

void ACSPlayerController::QuitToDesktop()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

bool ACSPlayerController::AreDevToolsOn() const
{
	const ACSCharacter* Possessed = Cast<ACSCharacter>(GetPawn());
	const UCSDevTools* DevTools = Possessed ? Possessed->GetDevTools() : nullptr;
	return DevTools && DevTools->IsReloadAllowed();
}

bool ACSPlayerController::ShouldDrawReticle(bool bSetting, bool bPaused, bool bOwnView, bool bRagdolled)
{
	return bSetting && !bPaused && bOwnView && !bRagdolled;
}

bool ACSPlayerController::ShouldPauseOnFocusLoss(bool bSetting, bool bActive, bool bScreenOpen, bool bScriptedOrEditor)
{
	return bSetting && !bActive && !bScreenOpen && !bScriptedOrEditor;
}

bool ACSPlayerController::IsReticleLit() const
{
	const ACSCharacter* Possessed = Cast<ACSCharacter>(GetPawn());
	const UCSStrikeComponent* Strike = Possessed ? Possessed->GetStrike() : nullptr;
	return Strike && Strike->FindTarget() != nullptr;
}

void ACSPlayerController::DrawReticle(AHUD* HUD, UCanvas* Canvas)
{
	if (!HUD || !Canvas || HUD->GetOwningPlayerController() != this)
	{
		return;
	}
	const ACSCharacter* Possessed = Cast<ACSCharacter>(GetPawn());
	const bool bOwnView = Possessed && PlayerCameraManager && PlayerCameraManager->GetViewTarget() == Possessed;
	if (!ShouldDrawReticle(UCSGameSettings::Get()->bShowReticle, bPauseScreenOpen || IsPaused(), bOwnView,
		Possessed && Possessed->IsRagdolled()))
	{
		return;
	}
	// A dot with a dark rim, so it reads on the sky and on the floor; warm when a strike would land on someone.
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 720.f);
	const float Dot = 6.f * Scale;
	const float Rim = Dot + 3.f * Scale;
	const FVector2D Middle(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const FLinearColor Color = IsReticleLit() ? FLinearColor(1.f, 0.38f, 0.2f, 0.95f) : FLinearColor(1.f, 1.f, 1.f, 0.8f);
	FCanvasTileItem Back(Middle - FVector2D(Rim, Rim) * 0.5f, FVector2D(Rim, Rim), FLinearColor(0.f, 0.f, 0.f, 0.5f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	FCanvasTileItem Front(Middle - FVector2D(Dot, Dot) * 0.5f, FVector2D(Dot, Dot), Color);
	Front.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Front);
}

void ACSPlayerController::HandleActivationChanged(const bool bActive)
{
	// Never in the editor (it would pause play whenever another panel takes focus) or in a scripted
	// run (a play-test or the release start check runs unattended).
	const bool bScripted = GIsEditor || FParse::Param(FCommandLine::Get(), TEXT("CSNoFocusPause"))
		|| FCString::Strifind(FCommandLine::Get(), TEXT("CSPlaytest=")) || FCString::Strifind(FCommandLine::Get(), TEXT("CSSmokeTest="));
	if (ShouldPauseOnFocusLoss(UCSGameSettings::Get()->bPauseOnFocusLoss, bActive, bPauseScreenOpen, bScripted))
	{
		SetPauseScreenOpen(true);
	}
}

void ACSPlayerController::ShowPauseScreen(bool bShow)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (PauseScreenHost.IsValid())
	{
		if (Viewport)
		{
			Viewport->RemoveViewportWidgetContent(PauseScreenHost.ToSharedRef());
		}
		PauseScreenHost.Reset();
		PauseScreen.Reset();
	}
	// No viewport, or no Slate (a headless run): pausing still works, there is just nothing to draw.
	if (!bShow || !Viewport || !FSlateApplication::IsInitialized() || !IsLocalController())
	{
		return;
	}
	PauseScreen = SNew(SCSPauseScreen).Owner(this).InitialTab(RequestedTab);
	PauseScreenHost = SNew(SWeakWidget).PossiblyNullContent(PauseScreen);
	// Above the HUD and any other viewport content.
	Viewport->AddViewportWidgetContent(PauseScreenHost.ToSharedRef(), 100);
}
