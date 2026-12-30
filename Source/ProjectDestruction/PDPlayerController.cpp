#include "PDPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Misc/ConfigCacheIni.h"
#include "Movement/PDCharacter.h"
#include "ProjectDestruction.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/PDHUDWidget.h"

namespace
{
	const TCHAR* InputOptionsSection = TEXT("PD.Input");
	const TCHAR* SensitivityKey = TEXT("MouseSensitivity");
	const TCHAR* InvertYKey = TEXT("InvertLookY");
	constexpr float MinLookSensitivity = 0.1f;
	constexpr float MaxLookSensitivity = 5.f;
}

APDPlayerController::APDPlayerController()
{
	// Keep the PlayerController tick on: APlayerController::TickActor -> PlayerTick -> TickPlayerInput
	// evaluates Enhanced Input. With tick off, no mapped key or mouse action ever fires.
	PrimaryActorTick.bCanEverTick = true;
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

	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
		CreateAndBindHUD();
	}
}

void APDPlayerController::LoadInputOptions()
{
	float LoadedSensitivity = 1.f;
	if (GConfig && GConfig->GetFloat(InputOptionsSection, SensitivityKey, LoadedSensitivity, GGameUserSettingsIni))
	{
		MouseSensitivity = FMath::Clamp(LoadedSensitivity, MinLookSensitivity, MaxLookSensitivity);
	}
	bool LoadedInvert = false;
	if (GConfig && GConfig->GetBool(InputOptionsSection, InvertYKey, LoadedInvert, GGameUserSettingsIni))
	{
		bInvertLookY = LoadedInvert;
	}
}

float APDPlayerController::GetLookSensitivity() const
{
	return FMath::Clamp(MouseSensitivity, MinLookSensitivity, MaxLookSensitivity);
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
	MouseSensitivity = FMath::Clamp(NewValue, MinLookSensitivity, MaxLookSensitivity);
	if (GConfig)
	{
		GConfig->SetFloat(InputOptionsSection, SensitivityKey, MouseSensitivity, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDInput: MouseSensitivity=%.2f"), MouseSensitivity);
}

void APDPlayerController::PDInvertY()
{
	bInvertLookY = !bInvertLookY;
	if (GConfig)
	{
		GConfig->SetBool(InputOptionsSection, InvertYKey, bInvertLookY, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDInput: InvertLookY=%d"), bInvertLookY ? 1 : 0);
}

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
}
