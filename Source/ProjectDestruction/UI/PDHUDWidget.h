#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/TimerHandle.h"
#include "Math/RandomStream.h"
#include "Styling/SlateBrush.h"
#include "PDCoreTypes.h"
#include "PDHUDWidget.generated.h"

class APDCharacter;
class APDGameMode;
class APDPlayerController;
class UPDWeaponComponent;
class UPDHealthComponent;
class UPDEquipmentComponent;
class UTexture2D;

/** One recent hit for the directional damage arcs (plain C++ data, not reflected). */
struct FPDDamageArc
{
	/** World time (seconds) when the hit arrived. */
	double TriggerTime = 0.0;
	/** Yaw of the attacker relative to the camera view: 0 = straight ahead, +90 = right. */
	float RelativeYaw = 0.f;
};

/**
 * C++ base class for the in-game HUD Widget Blueprint.
 *
 * Data flows from gameplay delegates into BlueprintImplementableEvents and into a native HUD
 * drawn by NativePaint (crosshair with spread, hit marker, health bar, ammo counter, reload,
 * kill counter, MOAB cooldown, developer-mode badge and death text). The native HUD works on an empty Widget Blueprint;
 * NativeTick is not overridden: a light 0.25 s timer repaints the kill / cooldown readout.
 * Bind with BindToCharacter (the PlayerController calls it).
 */
UCLASS(Blueprintable, BlueprintType)
class PROJECTDESTRUCTION_API UPDHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Binds to the character's weapon, health and equipment delegates and pushes the current state. */
	UFUNCTION(BlueprintCallable, Category = "PD|HUD")
	void BindToCharacter(APDCharacter* InCharacter);

	/** Removes all delegate bindings and clears the bound character. Safe to call at any time. */
	UFUNCTION(BlueprintCallable, Category = "PD|HUD")
	void UnbindFromCharacter();

	/** Returns the bound character, or nullptr. */
	UFUNCTION(BlueprintPure, Category = "PD|HUD")
	APDCharacter* GetBoundCharacter() const;

	/** Forces one HUD repaint (used by the pause menu, whose world timers are stopped while paused). */
	void RequestRepaint();

	/** Short hit marker for the tank cannon (white = hit, red = killed). */
	void ShowVehicleHitMarker(bool bKilled);

	// ---- Blueprint events (implement in Widget Blueprint; no tick) ----

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateAmmo(int32 CurrentAmmo, int32 ReserveAmmo);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateWeaponName(const FString& WeaponName, int32 SlotIndex, int32 SlotCount);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateHealth(float NewHealth, float MaxHealth);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateCrosshairSpread(float SpreadDegrees);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateReloadState(bool bIsReloading);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateAdsState(bool bIsAiming);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void UpdateEquipment(EPDEquipmentType Type, EPDEquipmentState State, int32 ChargesLeft);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void ShowHitMarker(bool bHeadshot, bool bKilled);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void ShowDamageIndicator(FVector SourceLocation);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|HUD")
	void ShowDeath();

protected:
	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

	/** Draws the native HUD on top of the Widget Blueprint content. */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	// ---- Delegate handlers (signatures match the dynamic multicast delegates) ----

	UFUNCTION()
	void HandleAmmoChanged(int32 InCurrentAmmo, int32 InReserveAmmo);

	UFUNCTION()
	void HandleSpreadChanged(float SpreadDegrees);

	UFUNCTION()
	void HandleReloadStateChanged(bool bIsReloading);

	UFUNCTION()
	void HandleAdsStateChanged(bool bIsAiming);

	UFUNCTION()
	void HandleWeaponChanged(FName WeaponId, int32 InCurrentAmmo, int32 InReserveAmmo);

	UFUNCTION()
	void HandleHitConfirmed(bool bHeadshot, bool bKilled, FVector ImpactPoint);

	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float InMaxHealth);

	UFUNCTION()
	void HandleDamaged(float DamageAmount, FVector SourceLocation, bool bLethal);

	UFUNCTION()
	void HandleDeath(AActor* Killer);

	UFUNCTION()
	void HandleEquipmentChanged(EPDEquipmentType Type, EPDEquipmentState State, int32 ChargesLeft);

	/** Clears the hit marker after its short display time. */
	void ClearHitMarker();

	/** 0.25 s refresh tick: repaints only when a time-dependent value (kills, timer, MOAB seconds, flash) changed. */
	void RefreshTimedHUD();

	/** 0.05 s fast repaint tick while a damage arc, a score popup or the combo bar is visible: drops expired arcs and repaints. */
	void UpdateDamageArcs();

	/** Builds the tileable procedural noise texture used for the screen grain overlay (once). */
	void BuildGrainTexture();

	/** Moves the grain offset to a new random position and repaints the HUD. Runs on the grain timer. */
	void AdvanceGrain();

	/** Clears the onboarding checklist (new match or new bound character). */
	void ResetTutorialState();

	/** True when every onboarding checklist item is done. */
	bool IsTutorialComplete() const;

	/** Updates the onboarding checklist flags from player state (runs on the 0.25 s refresh timer). */
	void UpdateTutorialState(const APDGameMode* GameMode, const APDPlayerController* PDController);

	/** Adds dynamic delegate bindings to the cached weak component pointers. */
	void BindDelegates();

	/** Removes dynamic delegate bindings from the cached weak component pointers. */
	void UnbindDelegates();

	/** Pushes current ammo, health, spread, reload, ADS and equipment charges to the Blueprint events. */
	void PushInitialState();

	/** Native HUD state, updated from the gameplay delegates (read by NativePaint). */
	int32 HUDAmmo = 0;
	int32 HUDReserveAmmo = 0;
	float HUDHealth = 0.f;
	float HUDMaxHealth = 1.f;
	float HUDSpreadDegrees = 0.f;
	bool bHUDReloading = false;
	bool bHUDAiming = false;
	bool bHUDDead = false;
	FString HUDWeaponName;
	int32 HUDWeaponSlot = 0;
	int32 HUDWeaponCount = 1;
	int32 HUDTacticalCharges = 0;
	int32 HUDLethalCharges = 0;
	bool bHUDHitMarker = false;
	bool bHUDHitMarkerHeadshot = false;
	bool bHUDHitMarkerKilled = false;

	/** Short weapon-switch flash text (drawn bottom-centre until HUDWeaponFlashUntil world time). */
	FString HUDWeaponFlashText;
	double HUDWeaponFlashUntil = 0.0;

	/** Recent hits shown as red directional arcs around the crosshair (max 4). */
	TArray<FPDDamageArc> DamageArcs;

	/** Fast timer (0.05 s) that runs only while a damage arc, a score popup or the combo bar is visible. */
	FTimerHandle DamageArcTimerHandle;

	/** Last signature of time-dependent HUD values; a repaint happens only when it changes. */
	FString LastRefreshSignature;
	bool bHasRefreshSignature = false;

	/** One-shot timer that removes the hit marker. */
	FTimerHandle HitMarkerTimerHandle;

	/** Repeating timer that moves the procedural screen grain and repaints the HUD. */
	FTimerHandle GrainTimerHandle;

	/** Runtime procedural noise texture for the screen grain overlay (no asset). */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GrainTexture;

	/** Slate brush that draws GrainTexture as full-screen grain tiles. */
	FSlateBrush GrainBrush;

	/** Onboarding checklist state (first TutorialSeconds of a live match). */
	bool bTutorialMove = false;
	bool bTutorialFire = false;
	bool bTutorialReload = false;
	bool bTutorialThrowable = false;
	bool bTutorialMOAB = false;
	bool bTutorialVehicle = false;
	bool bTutorialStateValid = false;
	int32 TutorialLastAmmo = -1;
	FName TutorialLastWeaponId;
	float TutorialLastMatchElapsed = 0.f;

	/** Current grain tile offset in Slate units (0..grain tile size). */
	FVector2f GrainOffset = FVector2f::ZeroVector;

	/** Random stream for the grain tile offset. */
	FRandomStream GrainStream;

	/** Repeating 0.25 s timer that repaints the HUD (MOAB cooldown countdown). */
	FTimerHandle RefreshTimerHandle;

	/** Writes one verbose log line on the first native paint (confirms the HUD draws). */
	mutable bool bLoggedFirstPaint = false;

	/** Non-owning reference to the bound character. */
	TWeakObjectPtr<APDCharacter> BoundCharacter;

	/** Non-owning cached component pointers of the bound character. */
	TWeakObjectPtr<UPDWeaponComponent> BoundWeapon;
	TWeakObjectPtr<UPDHealthComponent> BoundHealth;
	TWeakObjectPtr<UPDEquipmentComponent> BoundEquipment;
};
