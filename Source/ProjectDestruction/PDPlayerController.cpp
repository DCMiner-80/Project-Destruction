#include "PDPlayerController.h"

#include "AudioDevice.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/PDHUDWidget.h"
#include "Vehicles/PDVehicle.h"
#include "Weapons/PDWeaponCatalog.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	const TCHAR* PDInputSection = TEXT("PD.Input");
	const TCHAR* PDSensitivityKey = TEXT("MouseSensitivity");
	const TCHAR* PDInvertYKey = TEXT("InvertLookY");
	const TCHAR* PDFieldOfViewKey = TEXT("FieldOfView");
	const TCHAR* PDVolumeKey = TEXT("Volume");
	const TCHAR* PDVideoSection = TEXT("PD.Video");
	const TCHAR* PDRenderScaleKey = TEXT("RenderScale");
	const TCHAR* PDFpsLimitKey = TEXT("FPSLimit");
	const TCHAR* PDGameSection = TEXT("PD.Game");
	const TCHAR* PDMapKey = TEXT("Map");
	constexpr int32 PDMinRenderScale = 50;
	constexpr int32 PDMaxRenderScale = 100;
	constexpr int32 PDRenderScaleStep = 10;
	/** FPS limit choices; 0 = no limit. */
	const int32 PDFpsCapOptions[] = { 0, 30, 60, 90, 120, 144, 240 };
	constexpr int32 PDFpsCapOptionCount = UE_ARRAY_COUNT(PDFpsCapOptions);
	constexpr float PDMinLookSensitivity = 0.1f;
	constexpr float PDMaxLookSensitivity = 5.f;
	constexpr float PDSensitivityStep = 0.1f;
	constexpr float PDMinFieldOfView = 70.f;
	constexpr float PDMaxFieldOfView = 120.f;
	constexpr float PDFieldOfViewStep = 5.f;
	constexpr float PDVolumeStep = 0.1f;
	constexpr float PauseTitleOffset = 74.f;
	constexpr float PauseRowHeight = 40.f;
	constexpr float PauseRowWidth = 760.f;
	constexpr int32 PDBotCountMin = 1;
	constexpr int32 PDBotCountMax = 8;
	constexpr int32 PDBotCountDefault = 4;

	/** Pause menu row indices. */
	enum EPDPauseRow : int32
	{
		PDRowResume = 0,
		PDRowSensitivity = 1,
		PDRowInvertY = 2,
		PDRowFOV = 3,
		PDRowVolume = 4,
		PDRowRenderScale = 5,
		PDRowFpsCap = 6,
		PDRowGameMode = 7,
		PDRowMap = 8,
		PDRowBots = 9,
		PDRowDifficulty = 10,
		PDRowStartWeapon = 11,
		PDRowDeveloperMode = 12,
		PDRowControls = 13,
		PDRowStats = 14,
		PDRowReset = 15,
		PDRowRestart = 16,
		PDRowQuit = 17,
		PDRowCount = 18
	};

	/** Start screen row indices (stored in PauseMenuLines while bStartMenuOpen is true). */
	enum EPDStartRow : int32
	{
		PDStartPlay = 0,
		PDStartMap = 1,
		PDStartGameMode = 2,
		PDStartSettings = 3,
		PDStartQuit = 4,
		PDStartCount = 5
	};


	/** Playable maps for the Map (next match) row: asset name and menu label. */
	struct FPDMapChoice
	{
		const TCHAR* AssetName;
		const TCHAR* Label;
	};
	const FPDMapChoice PDMapChoices[] = {
		{ TEXT("PD_BattleMap"), TEXT("Battle Street") },
		{ TEXT("PD_ManhattanNight"), TEXT("Manhattan Night") },
		{ TEXT("PD_HarborNight"), TEXT("Harbor Night") }
	};
	constexpr int32 PDMapChoiceCount = UE_ARRAY_COUNT(PDMapChoices);

	/** Number of Game Mode row choices (Kill Target, Survival, Hold Zone, Campaign). */
	constexpr int32 PDGameModeOptionCount = 4;

	/** Wraps a Map row index into 0..PDMapChoiceCount-1. */
	int32 WrapMapIndex(int32 Index)
	{
		return ((Index % PDMapChoiceCount) + PDMapChoiceCount) % PDMapChoiceCount;
	}

	/** Rebindable action indices (order matches APDPlayerController::KeyBindings). */
	enum EPDKeyBinding : int32
	{
		PDKeyVehicle = 0,
		PDKeyMOAB = 1,
		PDKeyFrag = 2,
		PDKeySticky = 3,
		PDKeyProne = 4,
		PDKeyDive = 5,
		PDKeySlide = 6,
		PDKeyReload = 7,
		PDKeyCount = 8
	};

	const TCHAR* PDGetDifficultyName(int32 Index)
	{
		switch (Index)
		{
		case 0: return TEXT("Easy");
		case 1: return TEXT("Normal");
		case 2: return TEXT("Hard");
		default: return TEXT("Normal");
		}
	}

	const TCHAR* PDGetDifficultyPauseHint(int32 Index)
	{
		switch (Index)
		{
		case 0: return TEXT("Easy: slower, less accurate, less damage");
		case 1: return TEXT("Normal: as tuned");
		default: return TEXT("Hard: faster, more accurate, more damage");
		}
	}
}

APDPlayerController::APDPlayerController()
{
	// Keep the PlayerController tick on: APlayerController::TickActor -> PlayerTick -> TickPlayerInput
	// evaluates Enhanced Input. With tick off, no mapped key or mouse action ever fires.
	PrimaryActorTick.bCanEverTick = true;
	// The pause menu is handled in InputKey, but full ticking while paused keeps input state fresh.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShouldPerformFullTickWhenPaused = true;
	bShowMouseCursor = false;
	InitKeyBindings();

	static ConstructorHelpers::FClassFinder<UPDHUDWidget> HudBlueprint(TEXT("/Game/PD/UI/WBP_PD_HUD.WBP_PD_HUD_C"));
	if (HudBlueprint.Succeeded())
	{
		HUDWidgetClass = HudBlueprint.Class;
	}
}

void APDPlayerController::BeginPlay()
{
	Super::BeginPlay();
	LoadInputOptions();
	LoadKeyBindings();
	LoadVideoOptions();
	LoadMapSelection();
	ApplyMasterVolume();

	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
		CreateAndBindHUD();
		// A map load with no URL options (or ?Start=1) shows the start screen first.
		if (const UWorld* World = GetWorld())
		{
			if (const APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
			{
				if (GameMode->WantsStartMenu())
				{
					OpenStartMenu();
				}
			}
		}
	}
}

void APDPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Never leave the world paused when the controller goes away (map travel, quit).
	if (bPauseMenuOpen)
	{
		bPauseMenuOpen = false;
		UGameplayStatics::SetGamePaused(this, false);
	}
	Super::EndPlay(EndPlayReason);
}

void APDPlayerController::LoadInputOptions()
{
	float LoadedSensitivity = 1.f;
	if (GConfig && GConfig->GetFloat(PDInputSection, PDSensitivityKey, LoadedSensitivity, GGameUserSettingsIni))
	{
		MouseSensitivity = FMath::Clamp(LoadedSensitivity, PDMinLookSensitivity, PDMaxLookSensitivity);
	}
	bool LoadedInvert = false;
	if (GConfig && GConfig->GetBool(PDInputSection, PDInvertYKey, LoadedInvert, GGameUserSettingsIni))
	{
		bInvertLookY = LoadedInvert;
	}
	float LoadedFOV = FieldOfView;
	if (GConfig && GConfig->GetFloat(PDInputSection, PDFieldOfViewKey, LoadedFOV, GGameUserSettingsIni))
	{
		FieldOfView = FMath::Clamp(LoadedFOV, PDMinFieldOfView, PDMaxFieldOfView);
	}
	float LoadedVolume = MasterVolume;
	if (GConfig && GConfig->GetFloat(PDInputSection, PDVolumeKey, LoadedVolume, GGameUserSettingsIni))
	{
		MasterVolume = FMath::Clamp(LoadedVolume, 0.f, 1.f);
	}
}

float APDPlayerController::GetLookSensitivity() const
{
	return FMath::Clamp(MouseSensitivity, PDMinLookSensitivity, PDMaxLookSensitivity);
}

bool APDPlayerController::IsLookYInverted() const
{
	return bInvertLookY;
}

void APDPlayerController::PDSensitivity(float NewValue)
{
	if (!FMath::IsFinite(NewValue))
	{
		return;
	}
	MouseSensitivity = FMath::Clamp(NewValue, PDMinLookSensitivity, PDMaxLookSensitivity);
	if (GConfig)
	{
		GConfig->SetFloat(PDInputSection, PDSensitivityKey, MouseSensitivity, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDInput: MouseSensitivity=%.2f"), MouseSensitivity);
}

void APDPlayerController::PDInvertY()
{
	bInvertLookY = !bInvertLookY;
	if (GConfig)
	{
		GConfig->SetBool(PDInputSection, PDInvertYKey, bInvertLookY, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDInput: InvertLookY=%d"), bInvertLookY ? 1 : 0);
}

float APDPlayerController::GetFieldOfView() const
{
	return FMath::Clamp(FieldOfView, PDMinFieldOfView, PDMaxFieldOfView);
}

float APDPlayerController::GetMasterVolume() const
{
	return FMath::Clamp(MasterVolume, 0.f, 1.f);
}

void APDPlayerController::PDFOV(float NewValue)
{
	if (!FMath::IsFinite(NewValue))
	{
		return;
	}
	FieldOfView = FMath::Clamp(NewValue, PDMinFieldOfView, PDMaxFieldOfView);
	if (GConfig)
	{
		GConfig->SetFloat(PDInputSection, PDFieldOfViewKey, FieldOfView, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	ApplyFieldOfView();
	UE_LOG(LogPD, Log, TEXT("PDInput: FieldOfView=%.0f"), FieldOfView);
}

void APDPlayerController::ApplyFieldOfView()
{
	APDCharacter* Char = Cast<APDCharacter>(GetPawn());
	if (Char == nullptr)
	{
		return;
	}
	if (UCameraComponent* Camera = Char->GetFirstPersonCamera())
	{
		Camera->SetFieldOfView(GetFieldOfView());
	}
	if (UPDWeaponComponent* Weapon = Char->GetWeaponComponent())
	{
		Weapon->SetHipFieldOfView(GetFieldOfView());
	}
}

void APDPlayerController::ApplyMasterVolume()
{
	UWorld* World = GetWorld();
	FAudioDevice* AudioDevice = World ? World->GetAudioDeviceRaw() : nullptr;
	if (AudioDevice != nullptr)
	{
		AudioDevice->SetTransientPrimaryVolume(GetMasterVolume());
	}
}

// ------------------------------------------------------------------ Video options (render scale, FPS limit)

void APDPlayerController::LoadVideoOptions()
{
	int32 LoadedScale = RenderScalePercent;
	if (GConfig && GConfig->GetInt(PDVideoSection, PDRenderScaleKey, LoadedScale, GGameUserSettingsIni))
	{
		RenderScalePercent = FMath::Clamp(LoadedScale, PDMinRenderScale, PDMaxRenderScale);
	}
	int32 LoadedFps = PDFpsCapOptions[0];
	if (GConfig && GConfig->GetInt(PDVideoSection, PDFpsLimitKey, LoadedFps, GGameUserSettingsIni))
	{
		FpsCapIndex = 0;
		for (int32 Index = 0; Index < PDFpsCapOptionCount; ++Index)
		{
			if (PDFpsCapOptions[Index] == LoadedFps)
			{
				FpsCapIndex = Index;
				break;
			}
		}
	}
	ApplyVideoOptions();
	UE_LOG(LogPD, Log, TEXT("PDInput: video RenderScale=%d FPSLimit=%d."), RenderScalePercent, PDFpsCapOptions[FpsCapIndex]);
}

void APDPlayerController::ApplyVideoOptions() const
{
	if (IConsoleVariable* ScreenVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		ScreenVar->Set(FMath::Clamp(RenderScalePercent, PDMinRenderScale, PDMaxRenderScale), ECVF_SetByGameSetting);
	}
	if (IConsoleVariable* FpsVar = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
	{
		const int32 Cap = PDFpsCapOptions[FMath::Clamp(FpsCapIndex, 0, PDFpsCapOptionCount - 1)];
		FpsVar->Set(static_cast<float>(Cap), ECVF_SetByGameSetting);
	}
}

void APDPlayerController::SaveVideoOptions() const
{
	if (GConfig)
	{
		GConfig->SetInt(PDVideoSection, PDRenderScaleKey, RenderScalePercent, GGameUserSettingsIni);
		GConfig->SetInt(PDVideoSection, PDFpsLimitKey, PDFpsCapOptions[FMath::Clamp(FpsCapIndex, 0, PDFpsCapOptionCount - 1)], GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
}

// ------------------------------------------------------------------ Map (next match)

void APDPlayerController::LoadMapSelection()
{
	SelectedMapIndex = 0;
	int32 LoadedIndex = 0;
	if (GConfig && GConfig->GetInt(PDGameSection, PDMapKey, LoadedIndex, GGameUserSettingsIni))
	{
		SelectedMapIndex = WrapMapIndex(LoadedIndex);
	}
	UE_LOG(LogPD, Log, TEXT("PDInput: map selected %s."), PDMapChoices[SelectedMapIndex].AssetName);
}

void APDPlayerController::SaveMapSelection() const
{
	if (GConfig)
	{
		GConfig->SetInt(PDGameSection, PDMapKey, SelectedMapIndex, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
}

void APDPlayerController::RestartWithMapForTest(int32 Index, const FString& TravelOptions)
{
	SelectedMapIndex = WrapMapIndex(Index);
	PendingTravelOptions = TravelOptions;
	UE_LOG(LogPD, Log, TEXT("PDMapTest: map selection %d (%s), restart requested."), SelectedMapIndex, PDMapChoices[SelectedMapIndex].Label);
	RestartMatch();
}

// ------------------------------------------------------------------ Key bindings

void APDPlayerController::InitKeyBindings()
{
	KeyBindings.Reset();
	auto Add = [this](const FKey& DefaultKey, const TCHAR* ConfigKey, const TCHAR* Label, const TCHAR* ActionName)
	{
		FPDKeyBinding Binding;
		Binding.Key = DefaultKey;
		Binding.DefaultKey = DefaultKey;
		Binding.ConfigKey = ConfigKey;
		Binding.Label = Label;
		Binding.ActionName = ActionName;
		KeyBindings.Add(Binding);
	};
	Add(EKeys::F, TEXT("Key_Vehicle"), TEXT("Enter / exit vehicle"), TEXT(""));
	Add(EKeys::B, TEXT("Key_MOAB"), TEXT("MOAB air support"), TEXT(""));
	Add(EKeys::G, TEXT("Key_Frag"), TEXT("Frag grenade"), TEXT("Lethal"));
	Add(EKeys::Q, TEXT("Key_Sticky"), TEXT("Sticky mine"), TEXT("Tactical"));
	Add(EKeys::Z, TEXT("Key_Prone"), TEXT("Prone"), TEXT("Prone"));
	Add(EKeys::C, TEXT("Key_Dive"), TEXT("Dive"), TEXT("Dive"));
	Add(EKeys::LeftControl, TEXT("Key_Slide"), TEXT("Slide"), TEXT("Slide"));
	Add(EKeys::R, TEXT("Key_Reload"), TEXT("Reload"), TEXT("Reload"));
}

void APDPlayerController::LoadKeyBindings()
{
	for (FPDKeyBinding& Binding : KeyBindings)
	{
		FString Loaded;
		if (GConfig && Binding.ConfigKey && GConfig->GetString(PDInputSection, Binding.ConfigKey, Loaded, GGameUserSettingsIni))
		{
			const FKey LoadedKey(*Loaded);
			if (LoadedKey.IsValid())
			{
				Binding.Key = LoadedKey;
			}
		}
	}
}

void APDPlayerController::SaveKeyBinding(int32 Index) const
{
	if (GConfig && KeyBindings.IsValidIndex(Index) && KeyBindings[Index].ConfigKey)
	{
		GConfig->SetString(PDInputSection, KeyBindings[Index].ConfigKey, *KeyBindings[Index].Key.GetFName().ToString(), GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
}

bool APDPlayerController::ApplyKeyBinding(int32 Index, const FKey& NewKey)
{
	if (!KeyBindings.IsValidIndex(Index) || !NewKey.IsValid())
	{
		return false;
	}
	const FPDKeyBinding& Binding = KeyBindings[Index];
	if (Binding.ActionName == nullptr || Binding.ActionName[0] == '\0')
	{
		// Directly polled key (vehicle, MOAB): the player controller keeps it.
		KeyBindings[Index].Key = NewKey;
		return true;
	}
	APDCharacter* Char = Cast<APDCharacter>(GetPawn());
	if (Char == nullptr)
	{
		if (const APDVehicle* Vehicle = Cast<APDVehicle>(GetPawn()))
		{
			Char = Vehicle->GetDriverCharacter();
		}
	}
	if (Char == nullptr || !Char->RebindInputKey(FName(Binding.ActionName), Binding.Key, NewKey))
	{
		return false;
	}
	KeyBindings[Index].Key = NewKey;
	return true;
}

void APDPlayerController::ApplyKeyBindingsToPawn()
{
	APDCharacter* Char = Cast<APDCharacter>(GetPawn());
	if (Char == nullptr)
	{
		return;
	}
	for (const FPDKeyBinding& Binding : KeyBindings)
	{
		if (Binding.ActionName != nullptr && Binding.ActionName[0] != '\0' && Binding.Key != Binding.DefaultKey)
		{
			Char->RebindInputKey(FName(Binding.ActionName), Binding.DefaultKey, Binding.Key);
		}
	}
}

void APDPlayerController::RebindKey(int32 Index, const FKey& NewKey)
{
	if (!KeyBindings.IsValidIndex(Index) || !NewKey.IsValid())
	{
		return;
	}
	const FKey OldKey = KeyBindings[Index].Key;
	if (NewKey == OldKey)
	{
		UE_LOG(LogPD, Log, TEXT("PDInput: %s stays %s."), KeyBindings[Index].Label, *NewKey.GetDisplayName().ToString());
		return;
	}
	// Swap: an action that already uses NewKey takes OldKey.
	for (int32 Other = 0; Other < KeyBindings.Num(); ++Other)
	{
		if (Other != Index && KeyBindings[Other].Key == NewKey)
		{
			if (ApplyKeyBinding(Other, OldKey))
			{
				SaveKeyBinding(Other);
				UE_LOG(LogPD, Log, TEXT("PDInput: bound %s to %s (swapped)."), KeyBindings[Other].Label, *OldKey.GetDisplayName().ToString());
			}
		}
	}
	if (ApplyKeyBinding(Index, NewKey))
	{
		SaveKeyBinding(Index);
		UE_LOG(LogPD, Log, TEXT("PDInput: bound %s to %s."), KeyBindings[Index].Label, *NewKey.GetDisplayName().ToString());
	}
	else
	{
		UE_LOG(LogPD, Warning, TEXT("PDInput: could not bind %s to %s (no player character or input asset)."), KeyBindings[Index].Label, *NewKey.GetDisplayName().ToString());
	}
}

void APDPlayerController::RebuildControlsPageLines()
{
	ControlsPageLines.Reset();
	for (const FPDKeyBinding& Binding : KeyBindings)
	{
		ControlsPageLines.Add(FString::Printf(TEXT("%s:  %s"), Binding.Label, *Binding.Key.GetDisplayName().ToString()));
	}
}

FKey APDPlayerController::GetBoundKey(int32 Index) const
{
	return KeyBindings.IsValidIndex(Index) ? KeyBindings[Index].Key : FKey();
}

FKey APDPlayerController::GetVehicleKey() const
{
	return GetBoundKey(PDKeyVehicle);
}

FKey APDPlayerController::GetMOABKey() const
{
	return GetBoundKey(PDKeyMOAB);
}

FString APDPlayerController::GetControlHintLine() const
{
	auto KeyName = [this](int32 Index)
	{
		const FKey Key = GetBoundKey(Index);
		return Key.IsValid() ? Key.GetDisplayName().ToString() : FString(TEXT("?"));
	};
	return FString::Printf(TEXT("%s ENTER VEHICLE    %s MOAB    %s FRAG   %s STICKY    %s PRONE   %s DIVE    SHIFT SPRINT   %s SLIDE    ESC MENU"),
		*KeyName(PDKeyVehicle), *KeyName(PDKeyMOAB), *KeyName(PDKeyFrag), *KeyName(PDKeySticky), *KeyName(PDKeyProne), *KeyName(PDKeyDive), *KeyName(PDKeySlide));
}

void APDPlayerController::GetPauseMenuRowRect(const FVector2D& ViewportSize, int32 Row, FVector2D& OutMin, FVector2D& OutMax) const
{
	const float UIScale = FMath::Clamp(static_cast<float>(ViewportSize.Y) / 1080.f, 0.6f, 2.5f);
	const float RowHeight = PauseRowHeight * UIScale;
	const float RowWidth = PauseRowWidth * UIScale;
	const float Top = static_cast<float>(ViewportSize.Y) * 0.17f + PauseTitleOffset * UIScale + Row * RowHeight;
	const float Left = static_cast<float>(ViewportSize.X) * 0.5f - RowWidth * 0.5f;
	OutMin = FVector2D(Left, Top);
	OutMax = FVector2D(Left + RowWidth, Top + RowHeight);
}

bool APDPlayerController::IsPauseActionRow(int32 Row) const
{
	if (bStartMenuOpen)
	{
		return Row == PDStartPlay || Row == PDStartSettings || Row == PDStartQuit;
	}
	return Row == PDRowResume || Row == PDRowControls || Row == PDRowStats || Row == PDRowReset || Row == PDRowRestart || Row == PDRowQuit;
}

FString APDPlayerController::GetPauseMenuTitle() const
{
	return bStartMenuOpen ? FString(TEXT("PROJECT DESTRUCTION")) : FString(TEXT("PAUSED"));
}

void APDPlayerController::RebuildStartMenuLines()
{
	const UWorld* World = GetWorld();
	const APDGameMode* GameMode = Cast<APDGameMode>(World ? World->GetAuthGameMode() : nullptr);
	PauseMenuLines.Reset();
	PauseMenuLines.Add(TEXT("Play"));
	PauseMenuLines.Add(FString::Printf(TEXT("Map: %s"), PDMapChoices[WrapMapIndex(SelectedMapIndex)].Label));
	PauseMenuLines.Add(FString::Printf(TEXT("Game Mode: %s"), GameMode ? PDGetGameModeLabel(GameMode->GetGameModeType()) : TEXT("Kill Target")));
	PauseMenuLines.Add(TEXT("Settings"));
	PauseMenuLines.Add(TEXT("Quit Game"));
}

void APDPlayerController::OpenStartMenu()
{
	if (bPauseMenuOpen)
	{
		return;
	}
	bPauseMenuOpen = true;
	bStartMenuOpen = true;
	bStatsPageOpen = false;
	bControlsPageOpen = false;
	bWaitingForKey = false;
	ControlsPageIndex = 0;
	PauseMenuItem = PDStartPlay;
	FlushPressedKeys();
	RebuildStartMenuLines();
	bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	UGameplayStatics::SetGamePaused(this, true);
	NotifyPauseMenuChanged();
	UE_LOG(LogPD, Log, TEXT("PDStartMenu: start screen open rows=%d."), PauseMenuLines.Num());
}

void APDPlayerController::CloseStartMenu()
{
	bStartMenuOpen = false;
	ClosePauseMenu();
	UE_LOG(LogPD, Log, TEXT("PDStartMenu: start screen closed."));
}

void APDPlayerController::ResetAllSettings()
{
	MouseSensitivity = 1.f;
	bInvertLookY = false;
	FieldOfView = 90.f;
	MasterVolume = 1.f;
	RenderScalePercent = 100;
	FpsCapIndex = 0;
	SelectedMapIndex = 0;
	if (GConfig)
	{
		GConfig->SetFloat(PDInputSection, PDSensitivityKey, MouseSensitivity, GGameUserSettingsIni);
		GConfig->SetBool(PDInputSection, PDInvertYKey, bInvertLookY, GGameUserSettingsIni);
		GConfig->SetFloat(PDInputSection, PDFieldOfViewKey, FieldOfView, GGameUserSettingsIni);
		GConfig->SetFloat(PDInputSection, PDVolumeKey, MasterVolume, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	SaveVideoOptions();
	SaveMapSelection();
	for (int32 Index = 0; Index < KeyBindings.Num(); ++Index)
	{
		if (KeyBindings[Index].Key != KeyBindings[Index].DefaultKey)
		{
			if (!ApplyKeyBinding(Index, KeyBindings[Index].DefaultKey))
			{
				KeyBindings[Index].Key = KeyBindings[Index].DefaultKey;
			}
			SaveKeyBinding(Index);
		}
	}
	ApplyFieldOfView();
	ApplyMasterVolume();
	if (UWorld* World = GetWorld())
	{
		if (APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
		{
			GameMode->ResetGameSettings();
		}
	}
	UE_LOG(LogPD, Log, TEXT("PDInput: settings reset to defaults."));
}

// ------------------------------------------------------------------ Pause / settings menu

bool APDPlayerController::InputKey(const FInputKeyParams& Params)
{
	const bool bPressed = Params.Event == IE_Pressed;
	const bool bRepeat = Params.Event == IE_Repeat;
	const FKey Key = Params.Key;

	if (bPauseMenuOpen)
	{
		// Controls page (key bindings): Up/Down select, Enter capture a key, Esc back.
		if (bControlsPageOpen)
		{
			const bool bMouseKey = Key == EKeys::MouseX || Key == EKeys::MouseY || Key == EKeys::Mouse2D
				|| Key == EKeys::LeftMouseButton || Key == EKeys::RightMouseButton || Key == EKeys::MiddleMouseButton;
			if (bWaitingForKey)
			{
				if (bPressed && !bMouseKey)
				{
					if (Key == EKeys::Escape)
					{
						bWaitingForKey = false;
						UE_LOG(LogPD, Log, TEXT("PDInput: key capture cancelled."));
					}
					else
					{
						bWaitingForKey = false;
						RebindKey(ControlsPageIndex, Key);
					}
					RebuildControlsPageLines();
					NotifyPauseMenuChanged();
				}
				return true;
			}
			if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
			{
				if (bPressed)
				{
					bControlsPageOpen = false;
					bWaitingForKey = false;
					RebuildPauseMenuLines();
					NotifyPauseMenuChanged();
					UE_LOG(LogPD, Log, TEXT("PDInput: controls page closed."));
				}
				return true;
			}
			if (bPressed || bRepeat)
			{
				if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up)
				{
					if (bPressed)
					{
						ControlsPageIndex = (ControlsPageIndex - 1 + PDKeyCount) % PDKeyCount;
						RebuildControlsPageLines();
						NotifyPauseMenuChanged();
					}
					return true;
				}
				if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down)
				{
					if (bPressed)
					{
						ControlsPageIndex = (ControlsPageIndex + 1) % PDKeyCount;
						RebuildControlsPageLines();
						NotifyPauseMenuChanged();
					}
					return true;
				}
				if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom)
				{
					if (bPressed)
					{
						bWaitingForKey = true;
						RebuildControlsPageLines();
						NotifyPauseMenuChanged();
						UE_LOG(LogPD, Log, TEXT("PDInput: waiting for key for row %d."), ControlsPageIndex);
					}
					return true;
				}
			}
			return true;
		}
		// Stats page: any key or click closes it and returns to the menu. (Log lines below trace how the menu closes.)
		if (bStatsPageOpen)
		{
			if (bPressed && Key != EKeys::MouseX && Key != EKeys::MouseY && Key != EKeys::Mouse2D)
			{
				bStatsPageOpen = false;
				RebuildPauseMenuLines();
				NotifyPauseMenuChanged();
			}
			return true;
		}
		if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
		{
			if (bPressed)
			{
				UE_LOG(LogPD, Log, TEXT("PDPause: Escape close."));
				if (bStartMenuOpen)
				{
					CloseStartMenu();
				}
				else
				{
					ClosePauseMenu();
				}
			}
			return true;
		}
		if (Key == EKeys::LeftMouseButton)
		{
			if (bPressed)
			{
				HandlePauseMenuClick();
			}
			return true;
		}
		if (bPressed || bRepeat)
		{
			if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up)
			{
				if (bPressed)
				{
					MovePauseSelection(-1);
				}
				return true;
			}
			if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down)
			{
				if (bPressed)
				{
					MovePauseSelection(1);
				}
				return true;
			}
			if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left)
			{
				if (bPressed)
				{
					ChangePauseValue(-1);
				}
				return true;
			}
			if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right)
			{
				if (bPressed)
				{
					ChangePauseValue(1);
				}
				return true;
			}
			if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom)
			{
				if (bPressed)
				{
					ActivatePauseItem();
				}
				return true;
			}
		}
		// Swallow every other key so the game behind the menu gets no input.
		return true;
	}

	if (bPressed && Key == EKeys::Escape)
	{
		// Consume Escape here so it never reaches the engine's default quit-on-Escape path.
		OpenPauseMenu();
		return true;
	}

	if (bPressed && Key == EKeys::R)
	{
		if (const UWorld* World = GetWorld())
		{
			if (const APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
			{
				if (GameMode->GetMatchPhase() == EPDMatchPhase::Ended)
				{
					RestartMatch();
					return true;
				}
			}
		}
	}

	return Super::InputKey(Params);
}

void APDPlayerController::OpenPauseMenu()
{
	if (bPauseMenuOpen)
	{
		return;
	}
	bPauseMenuOpen = true;
	bStartMenuOpen = false;
	bStatsPageOpen = false;
	bControlsPageOpen = false;
	bWaitingForKey = false;
	ControlsPageIndex = 0;
	PauseMenuItem = PDRowResume;
	FlushPressedKeys();
	RebuildPauseMenuLines();
	// Show the mouse so rows can be clicked (left half = value down, right half = value up).
	bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	UGameplayStatics::SetGamePaused(this, true);
	NotifyPauseMenuChanged();
	UE_LOG(LogPD, Log, TEXT("PDPause: menu opened"));
}

void APDPlayerController::ClosePauseMenu()
{
	if (!bPauseMenuOpen)
	{
		return;
	}
	bPauseMenuOpen = false;
	bStartMenuOpen = false;
	bStatsPageOpen = false;
	bControlsPageOpen = false;
	bWaitingForKey = false;
	bShowMouseCursor = false;
	SetInputMode(FInputModeGameOnly());
	UGameplayStatics::SetGamePaused(this, false);
	NotifyPauseMenuChanged();
	UE_LOG(LogPD, Log, TEXT("PDPause: menu closed"));
}

void APDPlayerController::OpenPauseMenuForTest()
{
	OpenPauseMenu();
}

void APDPlayerController::OpenStatsPageForTest()
{
	if (!bPauseMenuOpen)
	{
		return;
	}
	bStatsPageOpen = true;
	RebuildPauseMenuLines();
	NotifyPauseMenuChanged();
	UE_LOG(LogPD, Log, TEXT("PDUITest: stats page open."));
}

void APDPlayerController::OpenControlsPageForTest()
{
	if (!bPauseMenuOpen)
	{
		OpenPauseMenu();
	}
	bControlsPageOpen = true;
	bWaitingForKey = false;
	ControlsPageIndex = 0;
	RebuildControlsPageLines();
	NotifyPauseMenuChanged();
	UE_LOG(LogPD, Log, TEXT("PDUITest: controls page open."));
}

void APDPlayerController::ClosePauseMenuForTest()
{
	bStatsPageOpen = false;
	bControlsPageOpen = false;
	bWaitingForKey = false;
	ClosePauseMenu();
}

void APDPlayerController::RestartFromMenuForTest()
{
	if (!bPauseMenuOpen)
	{
		OpenPauseMenu();
	}
	// Also open the stats page: the restart must reset it together with the menu, the cursor and the pause.
	bStatsPageOpen = true;
	// The saved Map (next match) setting may point at another map. The self-test needs the same world
	// so the remaining test phases keep running: restart on the current map without saving.
	if (const UWorld* World = GetWorld())
	{
		const FString CurrentMap = World->GetMapName();
		for (int32 Index = 0; Index < PDMapChoiceCount; ++Index)
		{
			if (CurrentMap.EndsWith(PDMapChoices[Index].AssetName))
			{
				SelectedMapIndex = Index;
				break;
			}
		}
	}
	RestartMatch();
}

bool APDPlayerController::RebindKeyForTest(int32 Index, const FKey& NewKey)
{
	RebindKey(Index, NewKey);
	return GetBoundKey(Index) == NewKey;
}

void APDPlayerController::HandlePauseMenuClick()
{
	if (bControlsPageOpen)
	{
		return;
	}
	int32 ViewX = 0;
	int32 ViewY = 0;
	GetViewportSize(ViewX, ViewY);
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (!GetMousePosition(MouseX, MouseY))
	{
		return;
	}
	UE_LOG(LogPD, Log, TEXT("PDPause: click at (%.0f,%.0f) viewport %dx%d."), MouseX, MouseY, ViewX, ViewY);
	const FVector2D ViewSize(static_cast<float>(ViewX), static_cast<float>(ViewY));
	for (int32 Row = 0; Row < PauseMenuLines.Num(); ++Row)
	{
		FVector2D Min;
		FVector2D Max;
		GetPauseMenuRowRect(ViewSize, Row, Min, Max);
		if (MouseX >= Min.X && MouseX <= Max.X && MouseY >= Min.Y && MouseY <= Max.Y)
		{
			PauseMenuItem = Row;
			if (IsPauseActionRow(Row))
			{
				ActivatePauseItem();
			}
			else
			{
				ChangePauseValue(MouseX < static_cast<float>(ViewX) * 0.5f ? -1 : 1);
			}
			return;
		}
	}
}

void APDPlayerController::NotifyPauseMenuChanged()
{
	if (HUDWidget)
	{
		HUDWidget->RequestRepaint();
	}
}

int32 APDPlayerController::GetDifficultyIndex() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
		{
			return FMath::Clamp(static_cast<int32>(GameMode->GetDifficulty()), 0, 2);
		}
	}
	return 1;
}

void APDPlayerController::RebuildPauseMenuLines()
{
	const UWorld* World = GetWorld();
	const APDGameMode* GameMode = Cast<APDGameMode>(World ? World->GetAuthGameMode() : nullptr);
	const int32 BotCount = GameMode ? FMath::Clamp(GameMode->GetRequestedBotCount(), PDBotCountMin, PDBotCountMax) : PDBotCountDefault;
	const int32 DifficultyIndex = GetDifficultyIndex();

	PauseMenuLines.Reset();
	PauseMenuLines.Add(TEXT("Resume"));
	PauseMenuLines.Add(FString::Printf(TEXT("Mouse Sensitivity: %.1f"), GetLookSensitivity()));
	PauseMenuLines.Add(FString::Printf(TEXT("Invert Y: %s"), bInvertLookY ? TEXT("On") : TEXT("Off")));
	PauseMenuLines.Add(FString::Printf(TEXT("Field of View: %.0f"), GetFieldOfView()));
	PauseMenuLines.Add(FString::Printf(TEXT("Volume: %.0f%%"), GetMasterVolume() * 100.f));
	PauseMenuLines.Add(FString::Printf(TEXT("Render Scale: %d%%"), RenderScalePercent));
	{
		const int32 FpsCap = PDFpsCapOptions[FMath::Clamp(FpsCapIndex, 0, PDFpsCapOptionCount - 1)];
		PauseMenuLines.Add(FpsCap > 0 ? FString::Printf(TEXT("FPS Limit: %d"), FpsCap) : FString(TEXT("FPS Limit: Off")));
	}
	PauseMenuLines.Add(FString::Printf(TEXT("Game Mode (next match): %s"), GameMode ? PDGetGameModeLabel(GameMode->GetGameModeType()) : TEXT("Kill Target")));
	PauseMenuLines.Add(FString::Printf(TEXT("Map (next match): %s"), PDMapChoices[WrapMapIndex(SelectedMapIndex)].Label));
	PauseMenuLines.Add(FString::Printf(TEXT("Bots (next match): %d"), BotCount));
	PauseMenuLines.Add(FString::Printf(TEXT("Difficulty: %s"), PDGetDifficultyName(DifficultyIndex)));
	{
		TArray<FPDWeaponConfig> Catalog;
		PDWeaponCatalog::BuildDefaultLoadout(Catalog);
		const int32 Unlocked = GameMode ? GameMode->GetUnlockedWeaponCount() : 3;
		const int32 WeaponIndex = GameMode ? FMath::Clamp(GameMode->GetStartWeaponIndex(), 0, FMath::Max(0, Unlocked - 1)) : 0;
		const FString WeaponName = Catalog.IsValidIndex(WeaponIndex) ? Catalog[WeaponIndex].DisplayName : FString(TEXT("M4A1 Assault Rifle"));
		PauseMenuLines.Add(FString::Printf(TEXT("Start Weapon: %s  (%d/%d unlocked)"), *WeaponName, Unlocked, Catalog.Num()));
	}
	PauseMenuLines.Add(FString::Printf(TEXT("Developer Mode: %s"), (GameMode && GameMode->IsDeveloperMode()) ? TEXT("On (player takes no damage)") : TEXT("Off")));
	PauseMenuLines.Add(TEXT("Controls (Key Bindings)"));
	PauseMenuLines.Add(TEXT("Show Stats"));
	PauseMenuLines.Add(TEXT("Reset Settings"));
	PauseMenuLines.Add(TEXT("Restart Match"));
	PauseMenuLines.Add(TEXT("Quit Game"));
}

void APDPlayerController::MovePauseSelection(int32 Direction)
{
	if (PauseMenuLines.Num() == 0)
	{
		return;
	}
	const int32 Count = FMath::Max(1, PauseMenuLines.Num());
	PauseMenuItem = (PauseMenuItem + Direction + Count) % Count;
	NotifyPauseMenuChanged();
}

void APDPlayerController::ChangePauseValue(int32 Direction)
{
	const UWorld* World = GetWorld();
	APDGameMode* GameMode = Cast<APDGameMode>(World ? World->GetAuthGameMode() : nullptr);
	if (bStartMenuOpen)
	{
		switch (PauseMenuItem)
		{
		case PDStartMap:
			if (Direction != 0)
			{
				SelectedMapIndex = WrapMapIndex(SelectedMapIndex + Direction);
				SaveMapSelection();
				UE_LOG(LogPD, Log, TEXT("PDInput: Map=%s"), PDMapChoices[SelectedMapIndex].AssetName);
			}
			break;
		case PDStartGameMode:
			if (GameMode && Direction != 0)
			{
				const int32 Next = ((static_cast<int32>(GameMode->GetGameModeType()) + Direction) % PDGameModeOptionCount + PDGameModeOptionCount) % PDGameModeOptionCount;
				GameMode->SetGameModeType(static_cast<EPDGameModeType>(Next));
			}
			break;
		default:
			break;
		}
		RebuildStartMenuLines();
		NotifyPauseMenuChanged();
		return;
	}
	switch (PauseMenuItem)
	{
	case PDRowSensitivity:
	{
		const float NewValue = FMath::RoundToFloat((GetLookSensitivity() + PDSensitivityStep * Direction) * 10.f) / 10.f;
		PDSensitivity(FMath::Clamp(NewValue, PDMinLookSensitivity, PDMaxLookSensitivity));
		break;
	}
	case PDRowInvertY:
		if (Direction != 0)
		{
			PDInvertY();
		}
		break;
	case PDRowFOV:
		if (Direction != 0)
		{
			const float NewFOV = FMath::Clamp(FMath::RoundToFloat((GetFieldOfView() + PDFieldOfViewStep * Direction) / PDFieldOfViewStep) * PDFieldOfViewStep, PDMinFieldOfView, PDMaxFieldOfView);
			PDFOV(NewFOV);
		}
		break;
	case PDRowVolume:
		if (Direction != 0)
		{
			MasterVolume = FMath::Clamp(FMath::RoundToFloat((GetMasterVolume() + PDVolumeStep * Direction) * 10.f) / 10.f, 0.f, 1.f);
			if (GConfig)
			{
				GConfig->SetFloat(PDInputSection, PDVolumeKey, MasterVolume, GGameUserSettingsIni);
				GConfig->Flush(false, *GGameUserSettingsIni);
			}
			ApplyMasterVolume();
			UE_LOG(LogPD, Log, TEXT("PDInput: Volume=%.2f"), MasterVolume);
		}
		break;
	case PDRowRenderScale:
		if (Direction != 0)
		{
			RenderScalePercent = FMath::Clamp(RenderScalePercent + PDRenderScaleStep * Direction, PDMinRenderScale, PDMaxRenderScale);
			ApplyVideoOptions();
			SaveVideoOptions();
			UE_LOG(LogPD, Log, TEXT("PDInput: RenderScale=%d"), RenderScalePercent);
		}
		break;
	case PDRowFpsCap:
		if (Direction != 0)
		{
			FpsCapIndex = FMath::Clamp(FpsCapIndex + Direction, 0, PDFpsCapOptionCount - 1);
			ApplyVideoOptions();
			SaveVideoOptions();
			UE_LOG(LogPD, Log, TEXT("PDInput: FPSLimit=%d"), PDFpsCapOptions[FpsCapIndex]);
		}
		break;
	case PDRowGameMode:
		if (GameMode && Direction != 0)
		{
			const int32 Next = ((static_cast<int32>(GameMode->GetGameModeType()) + Direction) % PDGameModeOptionCount + PDGameModeOptionCount) % PDGameModeOptionCount;
			GameMode->SetGameModeType(static_cast<EPDGameModeType>(Next));
		}
		break;
	case PDRowMap:
		if (Direction != 0)
		{
			SelectedMapIndex = WrapMapIndex(SelectedMapIndex + Direction);
			SaveMapSelection();
			UE_LOG(LogPD, Log, TEXT("PDInput: Map=%s"), PDMapChoices[SelectedMapIndex].AssetName);
		}
		break;
	case PDRowBots:
		if (GameMode)
		{
			const int32 Current = FMath::Clamp(GameMode->GetRequestedBotCount(), PDBotCountMin, PDBotCountMax);
			GameMode->SetRequestedBotCount(FMath::Clamp(Current + Direction, PDBotCountMin, PDBotCountMax));
		}
		break;
	case PDRowDifficulty:
		if (GameMode)
		{
			const int32 Current = GetDifficultyIndex();
			const int32 Next = ((Current + Direction) % 3 + 3) % 3;
			GameMode->SetDifficulty(static_cast<EPDDifficulty>(Next));
			UE_LOG(LogPD, Log, TEXT("PDPause: difficulty hint: %s"), PDGetDifficultyPauseHint(Next));
		}
		break;
	case PDRowStartWeapon:
		if (GameMode && Direction != 0)
		{
			GameMode->SetStartWeaponIndex(GameMode->GetStartWeaponIndex() + Direction);
		}
		break;
	case PDRowDeveloperMode:
		if (GameMode && Direction != 0)
		{
			// SetDeveloperMode saves the setting and applies it to the current player pawn.
			GameMode->SetDeveloperMode(!GameMode->IsDeveloperMode());
		}
		break;
	default:
		break;
	}
	RebuildPauseMenuLines();
	NotifyPauseMenuChanged();
}

void APDPlayerController::ActivatePauseItem()
{
	UE_LOG(LogPD, Log, TEXT("PDPause: activate row %d (%s)."), PauseMenuItem, PauseMenuLines.IsValidIndex(PauseMenuItem) ? *PauseMenuLines[PauseMenuItem] : TEXT("?"));
	if (bStartMenuOpen)
	{
		switch (PauseMenuItem)
		{
		case PDStartPlay:
			CloseStartMenu();
			break;
		case PDStartSettings:
			bStartMenuOpen = false;
			PauseMenuItem = PDRowResume;
			RebuildPauseMenuLines();
			NotifyPauseMenuChanged();
			UE_LOG(LogPD, Log, TEXT("PDStartMenu: settings page open."));
			break;
		case PDStartQuit:
			UE_LOG(LogPD, Log, TEXT("PDPause: quit game requested"));
			UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
			break;
		default:
			break;
		}
		return;
	}
	switch (PauseMenuItem)
	{
	case PDRowResume:
		ClosePauseMenu();
		break;
	case PDRowControls:
		bControlsPageOpen = true;
		bWaitingForKey = false;
		ControlsPageIndex = 0;
		RebuildControlsPageLines();
		NotifyPauseMenuChanged();
		UE_LOG(LogPD, Log, TEXT("PDInput: controls page open."));
		break;
	case PDRowStats:
		bStatsPageOpen = !bStatsPageOpen;
		RebuildPauseMenuLines();
		NotifyPauseMenuChanged();
		break;
	case PDRowReset:
		ResetAllSettings();
		RebuildPauseMenuLines();
		NotifyPauseMenuChanged();
		break;
	case PDRowRestart:
		RestartMatch();
		break;
	case PDRowQuit:
		UE_LOG(LogPD, Log, TEXT("PDPause: quit game requested"));
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		break;
	default:
		break;
	}
}

void APDPlayerController::RestartMatch()
{
	if (bPauseMenuOpen)
	{
		// Full close: also hides the cursor, drops the stats page and restores the game-only input mode.
		ClosePauseMenu();
	}
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Map (next match) row: load the selected map when it differs from the current map.
	const FString CurrentMap = World->GetMapName();
	const FString SelectedMap(PDMapChoices[FMath::Clamp(SelectedMapIndex, 0, PDMapChoiceCount - 1)].AssetName);
	if (!CurrentMap.EndsWith(SelectedMap))
	{
		const FString MapPath = FString::Printf(TEXT("/Game/PD/Maps/%s"), *SelectedMap);
		FString TravelOptions = PendingTravelOptions;
		PendingTravelOptions.Reset();
		// The new map starts playing at once: Start=0 suppresses the start screen on the map load.
		if (!TravelOptions.Contains(TEXT("Start=")))
		{
			TravelOptions += TravelOptions.IsEmpty() ? TEXT("Start=0") : TEXT("?Start=0");
		}
		UE_LOG(LogPD, Log, TEXT("PDMatch: loading map %s (was %s)."), *SelectedMap, *CurrentMap);
		UGameplayStatics::OpenLevel(this, FName(*MapPath), true, TravelOptions);
		return;
	}
	PendingTravelOptions.Reset();
	if (APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
	{
		GameMode->RestartMatch();
	}
	CreateAndBindHUD();
	NotifyPauseMenuChanged();
	UE_LOG(LogPD, Log, TEXT("PDMatch: restart requested by player"));
}

// ------------------------------------------------------------------ HUD binding

void APDPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	CreateAndBindHUD();
}

void APDPlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	CreateAndBindHUD();
}

void APDPlayerController::CreateAndBindHUD()
{
	if (!IsLocalController())
	{
		return;
	}

	if (!HUDWidget && HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UPDHUDWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
		}
		else
		{
			UE_LOG(LogPD, Warning, TEXT("APDPlayerController: CreateWidget failed for HUDWidgetClass."));
		}
	}

	// When the player drives a vehicle the pawn is not a character: keep the existing HUD binding
	// (it stays attached to the driver character and rebinds on respawn or on exit if needed).
	APDCharacter* Char = Cast<APDCharacter>(GetPawn());
	if (HUDWidget && Char)
	{
		HUDWidget->BindToCharacter(Char);
	}
	ApplyFieldOfView();
	ApplyKeyBindingsToPawn();

	// Developer mode (unlimited ammo, no death) follows every new player pawn. Safe for vehicles / missing pawns.
	if (const UWorld* World = GetWorld())
	{
		if (APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
		{
			GameMode->ApplyDeveloperModeToPlayer();
			GameMode->ApplyStartWeaponToPlayer();
		}
	}
}
