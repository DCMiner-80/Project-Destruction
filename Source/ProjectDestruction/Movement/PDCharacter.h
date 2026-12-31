#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Engine/TimerHandle.h"
#include "InputActionValue.h"
#include "PDCoreTypes.h"
#include "PDCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UPDAudioManagerComponent;
class UPDCharacterMovementComponent;
class UPDEquipmentComponent;
class UPDHealthComponent;
class UPDWeaponComponent;
class UPDWeaponViewModel;
struct FKey;

/**
 * Player and bot pawn.
 *
 * Owns the omnimovement component, first-person camera, weapon, health, equipment and audio
 * components. All player input goes through Enhanced Input and is forwarded to those components.
 * Tick is enabled, but it only applies the movement component's procedural camera roll / pitch
 * offset and keeps the camera at eye height for the current capsule (no gameplay logic, no allocation).
 */
UCLASS()
class PROJECTDESTRUCTION_API APDCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APDCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** Component names used for CreateDefaultSubobject and FindComponentByClass lookups. */
	static const FName WeaponComponentName;
	static const FName HealthComponentName;
	static const FName EquipmentComponentName;
	static const FName AudioManagerComponentName;
	static const FName CameraComponentName;

	// ------------------------------------------------------------------ Component accessors

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	UPDCharacterMovementComponent* GetPDMovement() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	UPDWeaponComponent* GetWeaponComponent() const;

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	UPDHealthComponent* GetHealthComponent() const;

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	UPDEquipmentComponent* GetEquipmentComponent() const;

	UFUNCTION(BlueprintPure, Category = "PD|Audio")
	UPDAudioManagerComponent* GetAudioManager() const;

	UFUNCTION(BlueprintPure, Category = "PD|Camera")
	UCameraComponent* GetFirstPersonCamera() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	UPDWeaponViewModel* GetWeaponViewModel() const;

	UFUNCTION(BlueprintPure, Category = "PD|Camera")
	FVector GetFirstPersonCameraLocation() const;

	UFUNCTION(BlueprintPure, Category = "PD|Camera")
	FRotator GetFirstPersonCameraRotation() const;

	/** Adds a short camera shake to the local player view (Strength in degrees, decays over Duration). */
	UFUNCTION(BlueprintCallable, Category = "PD|Camera")
	void AddCameraShake(float Strength, float Duration);

	/** Rebinds one Enhanced Input action in the default mapping context (ActionName: Lethal, Tactical, Prone, Dive, Slide, Reload). Returns true when the action and mapping context exist. */
	bool RebindInputKey(const FName& ActionName, const FKey& OldKey, const FKey& NewKey);

	// ------------------------------------------------------------------ State getters (AnimBP reads these)

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	EPDMovementState GetMovementState() const;

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsSliding() const;

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsDiving() const;

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsMantling() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	bool IsAiming() const;

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	bool IsDead() const;

	// ------------------------------------------------------------------ Blueprint cosmetic hooks

	/** Called once when the health component reports death. */
	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Combat", meta = (DisplayName = "On Character Died"))
	void OnCharacterDied(AActor* Killer);

	/** Called when the character lands. ImpactSpeed is the fall speed in cm/s (use it for camera shake / VFX). */
	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Movement", meta = (DisplayName = "On Character Landed"))
	void OnCharacterLanded(float ImpactSpeed);

	// ------------------------------------------------------------------ AActor / APawn overrides

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void NotifyControllerChanged() override;

	/** Routes point damage through the health component so hit-zone multipliers apply. */
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;

protected:
	// ------------------------------------------------------------------ Components

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	/** First-person gun model attached to the camera (only shown for the locally controlled player). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Weapons")
	TObjectPtr<UPDWeaponViewModel> WeaponViewModel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Weapons")
	TObjectPtr<UPDWeaponComponent> WeaponComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Combat")
	TObjectPtr<UPDHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Combat")
	TObjectPtr<UPDEquipmentComponent> EquipmentComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Audio")
	TObjectPtr<UPDAudioManagerComponent> AudioManagerComponent;

	// ------------------------------------------------------------------ Enhanced Input assets (set in BP_PDPlayer)

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	int32 DefaultMappingPriority = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Move;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Look;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Jump;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Sprint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Slide;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Dive;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Prone;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Fire;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Aim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Reload;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Tactical;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_Lethal;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Input")
	TObjectPtr<UInputAction> IA_SwapWeapon;

	/** Camera Z offset below the capsule top (eye height = capsule half height - this value). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Camera", meta = (ClampMin = "0.0"))
	float EyeOffsetFromTop = 24.f;

private:
	// ------------------------------------------------------------------ Input handlers

	void Input_Move(const FInputActionValue& Value);
	void Input_MoveCompleted(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_JumpStarted(const FInputActionValue& Value);
	void Input_JumpCompleted(const FInputActionValue& Value);
	void Input_SprintStarted(const FInputActionValue& Value);
	void Input_SprintCompleted(const FInputActionValue& Value);
	void Input_Slide(const FInputActionValue& Value);
	void Input_Dive(const FInputActionValue& Value);
	void Input_Prone(const FInputActionValue& Value);
	void Input_FireStarted(const FInputActionValue& Value);
	void Input_FireCompleted(const FInputActionValue& Value);
	void Input_AimStarted(const FInputActionValue& Value);
	void Input_AimCompleted(const FInputActionValue& Value);
	void Input_Reload(const FInputActionValue& Value);
	void Input_Tactical(const FInputActionValue& Value);
	void Input_Lethal(const FInputActionValue& Value);
	void Input_SwapWeapon(const FInputActionValue& Value);
	void Input_MOABStarted(const FInputActionValue& Value);

	// ------------------------------------------------------------------ Component delegate handlers

	UFUNCTION()
	void HandleMovementStateChanged(EPDMovementState NewState);

	UFUNCTION()
	void HandleFootstep();

	UFUNCTION()
	void HandleLand(float ImpactSpeed);

	UFUNCTION()
	void HandleDeath(AActor* Killer);

	/** Spawns a fresh pawn for the player controller after the respawn delay. */
	void HandleRespawn();

	/** Pushes the movement flags that modify weapon spread. */
	void NotifyWeaponMovementState(EPDMovementState State);

	/** Lets the weapon view model build its parts (player pawn) or stay hidden (AI bot). */
	void RefreshWeaponViewModel();

	/** Adds the runtime gamepad mapping context (left stick move, right stick look, triggers fire/aim, face buttons, D-pad). */
	void AddGamepadMappingContext();

	/** Runtime gamepad mapping context built in C++ (no extra asset). */
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> GamepadMappingContext;

	bool bIsDead = false;

	/** Respawn timer for the player pawn after death. */
	FTimerHandle RespawnTimerHandle;

	/** Last capsule half height written to the camera (avoids per-frame transform writes). */
	float LastCameraHalfHeight = -1.f;

	// Explosion camera shake (degrees). Decays linearly to zero over ShakeDuration.
	float ShakeTimeLeft = 0.f;
	float ShakeDuration = 0.75f;
	float ShakeStrength = 0.f;
};
