#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PDPlayerController.generated.h"

class UPDHUDWidget;
struct FInputKeyParams;

/**
 * Player controller for Project Destruction.
 * Creates the HUD widget on the local client and binds it to the possessed APDCharacter.
 * Tick stays enabled for Enhanced Input processing only; game logic is event driven.
 *
 * Pause menu: Escape opens a menu (game paused, world frozen, mouse cursor visible) with Resume,
 * mouse sensitivity, invert-Y, field of view, master volume, game mode (Kill Target / Survival),
 * bot count, bot difficulty, developer mode (unlimited ammo and equipment, no death, starts with
 * the grenade launcher), stats page, restart match and quit game. Keyboard: Up/Down select,
 * Left/Right change, Enter confirm, Esc resume. Mouse: click a value row's left or right half to
 * change it, click an action row to run it. While the menu is open every key is consumed by
 * InputKey, so Escape never reaches the engine quit path.
 * When a match has ended, R restarts the match.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APDPlayerController();

	/** HUD Widget Blueprint class (derived from UPDHUDWidget). Assign in the BP subclass or GameMode defaults. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|HUD")
	TSubclassOf<UPDHUDWidget> HUDWidgetClass;

	/** Live HUD widget instance (local client only). */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "PD|HUD")
	TObjectPtr<UPDHUDWidget> HUDWidget;

	UFUNCTION(BlueprintPure, Category = "PD|HUD")
	UPDHUDWidget* GetHUDWidget() const { return HUDWidget; }

	/** Creates the HUD (once) and binds it to the current pawn. Safe to call repeatedly. */
	UFUNCTION(BlueprintCallable, Category = "PD|HUD")
	void CreateAndBindHUD();

	/** Mouse look sensitivity multiplier (0.1 .. 5). Loaded from GameUserSettings.ini [PD.Input]. */
	UFUNCTION(BlueprintPure, Category = "PD|Input")
	float GetLookSensitivity() const;

	/** True when mouse Y look is inverted. Loaded from GameUserSettings.ini [PD.Input]. */
	UFUNCTION(BlueprintPure, Category = "PD|Input")
	bool IsLookYInverted() const;

	/** Console command: PDSensitivity <0.1..5> sets the mouse look sensitivity and saves it. */
	UFUNCTION(Exec)
	void PDSensitivity(float NewValue);

	/** Console command: PDInvertY toggles inverted mouse Y look and saves it. */
	UFUNCTION(Exec)
	void PDInvertY();

	/** Hip field of view in degrees (70..120). Loaded from GameUserSettings.ini [PD.Input]. */
	UFUNCTION(BlueprintPure, Category = "PD|Input")
	float GetFieldOfView() const;

	/** Master audio volume (0..1). Loaded from GameUserSettings.ini [PD.Input]. */
	UFUNCTION(BlueprintPure, Category = "PD|Input")
	float GetMasterVolume() const;

	/** Console command: PDFOV <70..120> sets the field of view and saves it. */
	UFUNCTION(Exec)
	void PDFOV(float NewValue);

	/** True while the pause menu stats page is open. */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	bool IsStatsPageOpen() const { return bStatsPageOpen; }

	/** Number of pause menu rows. */
	static constexpr int32 PauseMenuRowCount = 12;

	/** Screen-space rectangle of one pause menu row (shared by the HUD drawing and the mouse click test). */
	void GetPauseMenuRowRect(const FVector2D& ViewportSize, int32 Row, FVector2D& OutMin, FVector2D& OutMax) const;

	/** True while the pause / settings menu is open. */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	bool IsPauseMenuOpen() const { return bPauseMenuOpen; }

	/** Highlighted pause menu row (0 = Resume). */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	int32 GetPauseMenuItem() const { return PauseMenuItem; }

	/** Display strings of the pause menu rows; the selected row is highlighted by the HUD. */
	const TArray<FString>& GetPauseMenuLines() const { return PauseMenuLines; }

	/** Repaints the HUD after pause menu state changed (world timers do not run while paused). */
	void NotifyPauseMenuChanged();

	/** Test hooks for ?UITest=1: open the pause menu, open the stats page on it, close the menu. */
	void OpenPauseMenuForTest();
	void OpenStatsPageForTest();
	void ClosePauseMenuForTest();

	/** Keys: Escape opens the menu (or closes it), arrows/WASD move, Enter activates, R restarts an ended match. */
	virtual bool InputKey(const FInputKeyParams& Params) override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void AcknowledgePossession(APawn* P) override;

private:
	void LoadInputOptions();

	/** Opens the pause menu: pauses the game and builds the current menu labels. */
	void OpenPauseMenu();

	/** Closes the pause menu and unpauses the game. */
	void ClosePauseMenu();

	/** Rebuilds the menu labels from the current settings and the game mode. */
	void RebuildPauseMenuLines();

	/** Moves the highlight up (-1) or down (+1), wrapping around. */
	void MovePauseSelection(int32 Direction);

	/** Left (-1) or right (+1) on the highlighted row: changes its value. */
	void ChangePauseValue(int32 Direction);

	/** Enter on the highlighted row: activates Resume, Restart Match or Quit Game. */
	void ActivatePauseItem();

	/** Closes the menu, unpauses, restarts the match and rebinds the HUD. */
	void RestartMatch();

	/** Difficulty index 0..2 from the game mode (Normal when there is no game mode). */
	int32 GetDifficultyIndex() const;

	/** Applies FieldOfView to the current character camera and weapon (safe with no character). */
	void ApplyFieldOfView();

	/** Applies MasterVolume to the audio device (safe with no world). */
	void ApplyMasterVolume();

	/** True for rows that act on Enter / click instead of changing a value. */
	bool IsPauseActionRow(int32 Row) const;

	/** Mouse click in the pause menu: selects and changes or activates the row under the cursor. */
	void HandlePauseMenuClick();

	float MouseSensitivity = 1.f;
	bool bInvertLookY = false;
	float FieldOfView = 90.f;
	float MasterVolume = 1.f;

	/** Pause menu state. */
	bool bPauseMenuOpen = false;
	bool bStatsPageOpen = false;
	int32 PauseMenuItem = 0;
	TArray<FString> PauseMenuLines;
};
