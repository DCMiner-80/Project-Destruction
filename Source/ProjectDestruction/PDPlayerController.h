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
 * Pause menu: Escape opens a keyboard menu (game paused, world frozen) with Resume, mouse
 * sensitivity, invert-Y, bot count, bot difficulty, developer mode (unlimited ammo and equipment,
 * no death, starts with the grenade launcher), restart match and quit game. While the menu is open every key is consumed by InputKey, so
 * Escape never reaches the engine quit path.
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

	float MouseSensitivity = 1.f;
	bool bInvertLookY = false;

	/** Pause menu state. */
	bool bPauseMenuOpen = false;
	int32 PauseMenuItem = 0;
	TArray<FString> PauseMenuLines;
};
