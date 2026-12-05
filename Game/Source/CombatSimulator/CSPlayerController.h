#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UI/CSPauseMenuModel.h"
#include "CSPlayerController.generated.h"

class AHUD;
class SCSPauseScreen;
class SCSWeaponMenu;
class UCanvas;
class UInputAction;

/**
 * The game's player controller (ACSGameMode::PlayerControllerClass).
 *
 * Settings: pushes the player's look settings (UCSGameSettings) onto the character it possesses, when
 * it possesses one and whenever a setting changes, so a respawned character or one in a newly opened
 * map looks the same as the last.
 *
 * Pause: the pause key (PauseAction: Escape, gamepad Start, and Tab because Escape ends Play in the
 * editor) opens and closes the pause screen. While it is open the game is paused with the engine's
 * pause (never time scale), the cursor is shown and input goes to the screen. The action is in the
 * character's mapping context (IMC_Character) and triggers while paused. With the setting on, the
 * screen also opens when the game window loses focus (not in the editor or a scripted run).
 *
 * Reticle: a dot at the middle of the screen while the player looks through its own camera, lit
 * when a strike would go for someone (UCSStrikeComponent::FindTarget). Off in the settings.
 */
UCLASS(Config = Game)
class COMBATSIMULATOR_API ACSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Opens and closes the pause screen. Set in DefaultGame.ini ([/Script/CombatSimulator.CSPlayerController]). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CS|Input")
	TSoftObjectPtr<UInputAction> PauseAction;

	/** Opens and closes the weapon spawn menu (decision 0030). Set in DefaultGame.ini, like PauseAction. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CS|Input")
	TSoftObjectPtr<UInputAction> WeaponMenuAction;

	/**
	 * Shows or hides the weapon spawn menu. The game is not paused: the cursor is shown and the menu
	 * takes the digit keys, while moving and the other keys still reach the character. Not while the
	 * pause screen is open.
	 */
	UFUNCTION(BlueprintCallable, Category = "CS|Weapon")
	void SetWeaponMenuOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "CS|Weapon")
	bool IsWeaponMenuOpen() const { return bWeaponMenuOpen; }

	/** What the weapon menu key does: opens the menu, or closes it. */
	UFUNCTION(BlueprintCallable, Category = "CS|Weapon")
	void ToggleWeaponMenu();

	/** Pushes the look settings onto the possessed ACSCharacter. Called on possession and when a setting changes. */
	UFUNCTION(BlueprintCallable, Category = "CS|Settings")
	void ApplySettings();

	/** Pauses or resumes the game and shows or hides the pause screen, the cursor and UI input. */
	UFUNCTION(BlueprintCallable, Category = "CS|Pause")
	void SetPauseScreenOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "CS|Pause")
	bool IsPauseScreenOpen() const { return bPauseScreenOpen; }

	/**
	 * Opens the pause screen on Tab (pausing the game), or switches an open screen to it. A tab the
	 * screen does not have (Tuning with dev tools off) leaves it on its first tab.
	 */
	void OpenPauseScreenOnTab(ECSPauseTab Tab);

	/** The tab the screen was last asked to open on, if any; the screen's first tab otherwise. */
	TOptional<ECSPauseTab> GetRequestedTab() const { return RequestedTab; }

	/** What the pause key does: opens the screen, or closes it. */
	UFUNCTION(BlueprintCallable, Category = "CS|Pause")
	void TogglePauseScreen();

	/**
	 * Closes the pause screen because Key was pressed on it. The key is then ignored by the game
	 * until it is released (FCSPauseKeyGuard), so holding it does not open the screen again.
	 */
	void ClosePauseScreenFromKey(const FKey& Key);

	/** Leaves the game. */
	UFUNCTION(BlueprintCallable, Category = "CS|Pause")
	void QuitToDesktop();

	/** True when the possessed character's dev tools are on: the pause screen then has its Tuning tab. */
	bool AreDevToolsOn() const;

	/** Whether the reticle shows: the setting on, the game not paused, the view the player's own, the body standing. */
	static bool ShouldDrawReticle(bool bSetting, bool bPaused, bool bOwnView, bool bRagdolled);

	/** Whether losing focus opens the pause screen: the setting on, the window inactive, the screen closed, a normal run. */
	static bool ShouldPauseOnFocusLoss(bool bSetting, bool bActive, bool bScreenOpen, bool bScriptedOrEditor);

	/** The reticle is lit: a strike now would go for someone. */
	bool IsReticleLit() const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void SetupInputComponent() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

protected:
	/** Adds the pause screen to the game viewport or removes it. Does nothing without a viewport (headless runs). */
	virtual void ShowPauseScreen(bool bShow);

	/** Adds the weapon menu to the game viewport or removes it. Does nothing without a viewport (headless runs). */
	virtual void ShowWeaponMenu(bool bShow);

private:
	bool bPauseScreenOpen = false;
	TOptional<ECSPauseTab> RequestedTab;
	FCSPauseKeyGuard PauseKeyGuard;
	FDelegateHandle SettingsChangedHandle;
	FDelegateHandle HudHandle;
	FDelegateHandle ActivationHandle;
	void DrawReticle(AHUD* HUD, UCanvas* Canvas);
	void HandleActivationChanged(const bool bActive);
	TSharedPtr<SCSPauseScreen> PauseScreen;
	/** The viewport content that holds PauseScreen, kept so it can be removed. */
	TSharedPtr<SWidget> PauseScreenHost;
	bool bWeaponMenuOpen = false;
	TSharedPtr<SCSWeaponMenu> WeaponMenu;
	TSharedPtr<SWidget> WeaponMenuHost;
};
