#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PDPlayerController.generated.h"

class UPDHUDWidget;

/**
 * Player controller for Project Destruction.
 * Creates the HUD widget on the local client and binds it to the possessed APDCharacter.
 * Tick stays enabled for Enhanced Input processing only; game logic is event driven.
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

	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void AcknowledgePossession(APawn* P) override;

private:
	void LoadInputOptions();

	float MouseSensitivity = 1.f;
	bool bInvertLookY = false;
};
