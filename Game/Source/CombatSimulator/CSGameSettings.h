#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "CSGameSettings.generated.h"

/** One setting as the settings tab shows it: a number with a range, or a switch. */
struct FCSSettingRow
{
	/** Stable id: what Update and GetValue take. */
	FName Key;
	FString Label;
	FName Group;
	bool bIsBool = false;
	float Min = 0.f;
	float Max = 1.f;
	float Step = 0.1f;
	float Default = 0.f;
};

/**
 * The player's settings, kept per machine in the user's GameUserSettings.ini.
 *
 * One record with typed, clamped fields. Update is the only way a value changes: it clamps, stores,
 * saves and tells the listeners, so a value cannot be saved without being applied. The settings tab
 * is built from Rows, so a new setting is one field, one row and one consumer.
 *
 * A missing ini means the defaults; a value that is out of range or not a number (a hand-edited ini)
 * is put back to its default by Sanitize when the settings are first read.
 *
 * Applied by ACSPlayerController::ApplySettings (look scale and field of view on the character, the
 * volume, the reticle, the focus pause, whether bruises show, and hold or toggle for block and sprint); the camera shake and the hit pause are read
 * by UCSHitFeedback.
 */
UCLASS(Config = GameUserSettings)
class COMBATSIMULATOR_API UCSGameSettings : public UObject
{
	GENERATED_BODY()

public:
	/** The settings in use (the class default object, read from the ini and sanitized on first use). */
	static UCSGameSettings* Get();

	/** Every setting, in the order the settings tab lists them. */
	static const TArray<FCSSettingRow>& Rows();

	/** The row for a key, or null. */
	static const FCSSettingRow* FindRow(FName Key);

	/** Current value; a switch reads as 0 or 1. 0 for an unknown key. */
	float GetValue(FName Key) const;

	/**
	 * Sets a value: clamped to its row and rounded to its step, and announced through OnChanged when
	 * it differs from the old value. Saved at once, unless bSave is false (a slider step in a drag):
	 * then it is saved by the next SaveIfChanged. False for an unknown key.
	 */
	bool Update(FName Key, float Value, bool bSave = true);

	/** Writes the ini if a change made with Update(..., false) is not saved yet. */
	void SaveIfChanged();

	/** How many times the settings were written (also counted while bPersist is false: tests). */
	int32 GetSaveCount() const { return SaveCount; }

	/** Every setting back to its default; saved and announced once if anything changed. */
	void ResetAll();

	/** Checks every field against its row: a value outside the range, or not a finite number, becomes the default. */
	void Sanitize();

	/** A value changed. */
	FSimpleMulticastDelegate OnChanged;

	/** False: Update and ResetAll do not write the ini (tests). */
	bool bPersist = true;

private:
	void Save();

	bool bUnsaved = false;
	int32 SaveCount = 0;

public:

	/** Version of the stored fields, for migrations when a setting is renamed or changes meaning. */
	UPROPERTY(Config)
	int32 SettingsVersion = 1;

	/** Multiplies mouse look. 1 is the tested base speed (create_input_assets.py MOUSE_DEG_PER_COUNT). */
	UPROPERTY(Config)
	float MouseSensitivity = 1.f;

	/** Multiplies right stick look. 1 is the tested base speed (STICK_DEG_PER_SECOND). */
	UPROPERTY(Config)
	float StickSensitivity = 1.f;

	/** Pushing the mouse or stick up looks down. */
	UPROPERTY(Config)
	bool bInvertY = false;

	/** The third-person field of view, degrees (first person stays this much wider than the tuning has it). */
	UPROPERTY(Config)
	float FieldOfView = 75.f;

	/** A dot at the middle of the screen, lit when a strike would go for someone. */
	UPROPERTY(Config)
	bool bShowReticle = true;

	/** How hard hits shake the camera, 0 (none) to 1 (as tuned). */
	UPROPERTY(Config)
	float CameraShake = 1.f;

	/** How long the world freezes on a landed hit, 0 (no freeze) to 1 (as tuned): times UCSHitFeedback's hit-stop (Issue #95). */
	UPROPERTY(Config)
	float HitPause = 1.f;

	/** Bruises on hit body parts (decision 0027); off hides them, the damage is still kept. */
	UPROPERTY(Config)
	bool bShowBruises = true;

	/** The game's master volume, 0 to 1. */
	UPROPERTY(Config)
	float MasterVolume = 1.f;

	/** Opens the pause screen when the game window loses focus (alt-tab). */
	UPROPERTY(Config)
	bool bPauseOnFocusLoss = true;

	/** The block key raises and lowers the guard with each press instead of while held (Issue #92). */
	UPROPERTY(Config)
	bool bToggleBlock = false;

	/** The sprint key starts and stops the sprint with each press instead of while held (Issue #92). */
	UPROPERTY(Config)
	bool bToggleSprint = false;

	/** The field of view the tuning's ThirdPersonFOV is measured from: FieldOfView minus this is added to the camera. */
	static constexpr float BaseFieldOfView = 75.f;

private:
	bool SetField(FName Key, float Value);
};
