#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "PDPlayerController.generated.h"

class UPDHUDWidget;
struct FInputKeyParams;

/**
 * Player controller for Project Destruction.
 * Creates the HUD widget on the local client and binds it to the possessed APDCharacter.
 * Tick stays enabled for Enhanced Input processing only; game logic is event driven.
 *
 * Pause menu: Escape opens a menu (game paused, world frozen, mouse cursor visible) with Resume,
 * mouse sensitivity, invert-Y, field of view, master volume, render scale, FPS limit, game mode
 * (Kill Target / Survival / Hold Zone / Campaign), bot count, bot difficulty, developer mode (unlimited ammo and
 * equipment, no death, starts with the grenade launcher), controls (key bindings page), stats
 * page, restart match and quit game. Keyboard: Up/Down select, Left/Right change, Enter confirm,
 * Esc resume. Mouse: click a value row's left or right half to change it, click an action row to
 * run it. On the controls page Up/Down select a binding, Enter starts key capture and Esc goes
 * back. While the menu is open every key is consumed by InputKey, so Escape never reaches the
 * engine quit path. When a match has ended, R restarts the match.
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

	/** True while the start screen is open (shown on a map load with no URL options, or with ?Start=1). */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	bool IsStartMenuOpen() const { return bStartMenuOpen; }

	/** Title drawn above the menu rows: the game name on the start screen, "PAUSED" otherwise. */
	FString GetPauseMenuTitle() const;

	/** Number of pause menu rows. */
	static constexpr int32 PauseMenuRowCount = 18;

	/** Test hook for ?MapTest=1: selects the Map row index without saving, logs PDMapTest and restarts through the menu restart path (TravelOptions go to the next map load; empty = none). */
	void RestartWithMapForTest(int32 Index, const FString& TravelOptions);

	/** Number of rebindable actions (Vehicle, MOAB, Frag, Sticky, Prone, Dive, Slide, Reload). */
	static constexpr int32 KeyBindingCount = 8;

	/** True while the controls (key bindings) page is open on the pause menu. */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	bool IsControlsPageOpen() const { return bControlsPageOpen; }

	/** Highlighted row on the controls page. */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	int32 GetControlsPageIndex() const { return ControlsPageIndex; }

	/** True while the controls page waits for a key press to bind the selected row. */
	UFUNCTION(BlueprintPure, Category = "PD|UI")
	bool IsWaitingForKey() const { return bWaitingForKey; }

	/** Labels of the controls page rows (for example "Reload: R"). */
	const TArray<FString>& GetControlsPageLines() const { return ControlsPageLines; }

	/** Current key of a rebindable action. */
	UFUNCTION(BlueprintPure, Category = "PD|Input")
	FKey GetBoundKey(int32 Index) const;

	/** Key that enters and exits a vehicle (default F). */
	FKey GetVehicleKey() const;

	/** Key that calls MOAB air support (default B). */
	FKey GetMOABKey() const;

	/** One-line control hint text for the HUD, built from the current key bindings. */
	FString GetControlHintLine() const;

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

	/** Test hooks for ?UITest=1 and ?ReviewTest=1: open the pause menu, stats page or controls page, close the menu, restart from the menu, rebind a key. */
	void OpenPauseMenuForTest();
	void OpenStatsPageForTest();
	void OpenControlsPageForTest();
	void ClosePauseMenuForTest();
	void RestartFromMenuForTest();
	bool RebindKeyForTest(int32 Index, const FKey& NewKey);

	/** Keys: Escape opens the menu (or closes it), arrows/WASD move, Enter activates, R restarts an ended match. */
	virtual bool InputKey(const FInputKeyParams& Params) override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void AcknowledgePossession(APawn* P) override;

private:
	void LoadInputOptions();

	/** Opens the start screen (Play / Map / Game Mode / Settings / Quit) and pauses the game. */
	void OpenStartMenu();

	/** Closes the start screen and lets the match start. */
	void CloseStartMenu();

	/** Builds the start screen rows in PauseMenuLines. */
	void RebuildStartMenuLines();

	/** Resets all saved settings (input, video, game, key bindings) to their defaults and saves them. */
	void ResetAllSettings();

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

	/** One rebindable action: current key, default key, ini key name, menu label and Enhanced Input action name ("" for directly polled keys). */
	struct FPDKeyBinding
	{
		FKey Key;
		FKey DefaultKey;
		const TCHAR* ConfigKey = TEXT("");
		const TCHAR* Label = TEXT("");
		const TCHAR* ActionName = TEXT("");
	};

	/** Fills the 8 default key bindings (called from the constructor). */
	void InitKeyBindings();

	/** Loads saved keys from GameUserSettings.ini [PD.Input] Key_*. */
	void LoadKeyBindings();

	/** Saves one binding to GameUserSettings.ini [PD.Input]. */
	void SaveKeyBinding(int32 Index) const;

	/** Applies one binding to the character mapping context (or stores it for a directly polled key). */
	bool ApplyKeyBinding(int32 Index, const FKey& NewKey);

	/** Applies saved non-default Enhanced Input keys when a player pawn binds (safe with no character). */
	void ApplyKeyBindingsToPawn();

	/** Rebinds an action from the controls page: swaps keys when another action already uses NewKey, then saves. */
	void RebindKey(int32 Index, const FKey& NewKey);

	/** Rebuilds the controls page label lines from the current keys. */
	void RebuildControlsPageLines();

	/** Loads and applies the saved video settings (render scale, FPS limit). */
	void LoadVideoOptions();

	/** Applies RenderScalePercent and FpsCapIndex (r.ScreenPercentage, t.MaxFPS). */
	void ApplyVideoOptions() const;

	/** Saves the video settings to GameUserSettings.ini [PD.Video]. */
	void SaveVideoOptions() const;

	/** Loads the selected map index from GameUserSettings.ini [PD.Game] Map. */
	void LoadMapSelection();

	/** Saves the selected map index to GameUserSettings.ini [PD.Game] Map. */
	void SaveMapSelection() const;

	/** True for rows that act on Enter / click instead of changing a value. */
	bool IsPauseActionRow(int32 Row) const;

	/** Mouse click in the pause menu: selects and changes or activates the row under the cursor. */
	void HandlePauseMenuClick();

	float MouseSensitivity = 1.f;
	bool bInvertLookY = false;
	float FieldOfView = 90.f;
	float MasterVolume = 1.f;
	int32 RenderScalePercent = 100;
	int32 FpsCapIndex = 0;

	/** Map (next match) row: index into the map list in the .cpp file. */
	int32 SelectedMapIndex = 0;

	/** Level URL options for the next map load (only set by the map test hook). */
	FString PendingTravelOptions;

	/** Rebindable keys (8 entries, see KeyBindingCount). */
	TArray<FPDKeyBinding> KeyBindings;

	/** Pause menu state. bStartMenuOpen = the same menu is showing the start screen rows. */
	bool bStartMenuOpen = false;
	bool bPauseMenuOpen = false;
	bool bStatsPageOpen = false;
	bool bControlsPageOpen = false;
	bool bWaitingForKey = false;
	int32 ControlsPageIndex = 0;
	int32 PauseMenuItem = 0;
	TArray<FString> PauseMenuLines;
	TArray<FString> ControlsPageLines;
};
