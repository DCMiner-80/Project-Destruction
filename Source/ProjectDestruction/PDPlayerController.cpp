#include "PDPlayerController.h"

#include "AudioDevice.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/PDHUDWidget.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	const TCHAR* PDInputSection = TEXT("PD.Input");
	const TCHAR* PDSensitivityKey = TEXT("MouseSensitivity");
	const TCHAR* PDInvertYKey = TEXT("InvertLookY");
	const TCHAR* PDFieldOfViewKey = TEXT("FieldOfView");
	const TCHAR* PDVolumeKey = TEXT("Volume");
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
		PDRowGameMode = 5,
		PDRowBots = 6,
		PDRowDifficulty = 7,
		PDRowDeveloperMode = 8,
		PDRowStats = 9,
		PDRowRestart = 10,
		PDRowQuit = 11,
		PDRowCount = 12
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
	ApplyMasterVolume();

	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
		CreateAndBindHUD();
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
	return Row == PDRowResume || Row == PDRowStats || Row == PDRowRestart || Row == PDRowQuit;
}

// ------------------------------------------------------------------ Pause / settings menu

bool APDPlayerController::InputKey(const FInputKeyParams& Params)
{
	const bool bPressed = Params.Event == IE_Pressed;
	const bool bRepeat = Params.Event == IE_Repeat;
	const FKey Key = Params.Key;

	if (bPauseMenuOpen)
	{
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
		if (Key == EKeys::Escape)
		{
			if (bPressed)
			{
				UE_LOG(LogPD, Log, TEXT("PDPause: Escape close."));
				ClosePauseMenu();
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
			if (Key == EKeys::Up || Key == EKeys::W)
			{
				if (bPressed)
				{
					MovePauseSelection(-1);
				}
				return true;
			}
			if (Key == EKeys::Down || Key == EKeys::S)
			{
				if (bPressed)
				{
					MovePauseSelection(1);
				}
				return true;
			}
			if (Key == EKeys::Left || Key == EKeys::A)
			{
				if (bPressed)
				{
					ChangePauseValue(-1);
				}
				return true;
			}
			if (Key == EKeys::Right || Key == EKeys::D)
			{
				if (bPressed)
				{
					ChangePauseValue(1);
				}
				return true;
			}
			if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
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
	bStatsPageOpen = false;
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
	bStatsPageOpen = false;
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

void APDPlayerController::ClosePauseMenuForTest()
{
	bStatsPageOpen = false;
	ClosePauseMenu();
}

void APDPlayerController::HandlePauseMenuClick()
{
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
	for (int32 Row = 0; Row < PDRowCount && Row < PauseMenuLines.Num(); ++Row)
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
	PauseMenuLines.Add(FString::Printf(TEXT("Game Mode (next match): %s"), (GameMode && GameMode->IsSurvival()) ? TEXT("Survival") : TEXT("Kill Target")));
	PauseMenuLines.Add(FString::Printf(TEXT("Bots (next match): %d"), BotCount));
	PauseMenuLines.Add(FString::Printf(TEXT("Difficulty: %s"), PDGetDifficultyName(DifficultyIndex)));
	PauseMenuLines.Add(FString::Printf(TEXT("Developer Mode: %s"), (GameMode && GameMode->IsDeveloperMode()) ? TEXT("On") : TEXT("Off")));
	PauseMenuLines.Add(TEXT("Show Stats"));
	PauseMenuLines.Add(TEXT("Restart Match"));
	PauseMenuLines.Add(TEXT("Quit Game"));
}

void APDPlayerController::MovePauseSelection(int32 Direction)
{
	if (PauseMenuLines.Num() == 0)
	{
		return;
	}
	PauseMenuItem = (PauseMenuItem + Direction + PDRowCount) % PDRowCount;
	NotifyPauseMenuChanged();
}

void APDPlayerController::ChangePauseValue(int32 Direction)
{
	const UWorld* World = GetWorld();
	APDGameMode* GameMode = Cast<APDGameMode>(World ? World->GetAuthGameMode() : nullptr);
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
	case PDRowGameMode:
		if (GameMode && Direction != 0)
		{
			GameMode->SetGameModeType(GameMode->IsSurvival() ? EPDGameModeType::KillTarget : EPDGameModeType::Survival);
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
	switch (PauseMenuItem)
	{
	case PDRowResume:
		ClosePauseMenu();
		break;
	case PDRowStats:
		bStatsPageOpen = !bStatsPageOpen;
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
	if (UWorld* World = GetWorld())
	{
		if (APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
		{
			GameMode->RestartMatch();
		}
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

	// Developer mode (unlimited ammo, no death) follows every new player pawn. Safe for vehicles / missing pawns.
	if (const UWorld* World = GetWorld())
	{
		if (APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
		{
			GameMode->ApplyDeveloperModeToPlayer();
		}
	}
}
