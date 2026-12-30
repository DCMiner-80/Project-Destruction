#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Math/RandomStream.h"
#include "Weapons/PDWeaponTypes.h"
#include "PDWeaponComponent.generated.h"

class UCameraComponent;
class UPDHealthComponent;
class UPDAudioManagerComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPDOnAmmoChanged, int32, CurrentAmmo, int32, ReserveAmmo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnHitConfirmed, bool, bHeadshot, bool, bKilled, FVector, ImpactPoint);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnSpreadChanged, float, SpreadDegrees);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnReloadStateChanged, bool, bIsReloading);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnAdsStateChanged, bool, bIsAiming);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnWeaponChanged, FName, WeaponId, int32, CurrentAmmo, int32, ReserveAmmo);

/**
 * Modular weapon component: fire modes, hybrid hitscan/projectile ballistics,
 * deterministic recoil, spring-damper sway, ADS FOV transition and reload FSM.
 *
 * Tick policy: the component ticks (one lightweight float-only tick) because the sway spring,
 * ADS FOV interpolation and recoil recovery need frame-rate independent DeltaTime stepping.
 * It allocates nothing in TickComponent and does no Blueprint work unless a delegate is bound.
 */
UCLASS(ClassGroup = (ProjectDestruction), meta = (BlueprintSpawnableComponent))
class PROJECTDESTRUCTION_API UPDWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDWeaponComponent();

	// ------------------------------------------------------------------ Input-driven API

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void StartFire();

	/** Sets the hip (no-ADS) field of view in degrees (50..130); the weapon tick lerps the camera to it. */
	void SetHipFieldOfView(float NewHipFOV);

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void StopFire();

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void StartAim();

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void StopAim();

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void Reload();

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void NextWeapon();

	/** Equips the weapon in SlotIndex (0-based). Out-of-range slots and the current slot are ignored. */
	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void SelectWeaponSlot(int32 SlotIndex);

	/** Equips the weapon with the given id (for example GL_PD_M32). Returns true when that weapon exists and is now equipped. */
	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	bool SelectWeaponById(FName WeaponId);

	/** Refills the reserve ammo of every weapon to its configured value (kill reward). */
	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void RefillAllAmmo();

	/** Developer mode: while true shots do not consume ammo and reloading is skipped. Enabling refills every magazine. */
	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void SetInfiniteAmmo(bool bNewInfinite);

	/** True while shots do not consume ammo (developer mode). */
	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	bool IsInfiniteAmmo() const;

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void SetHolstered(bool bInHolstered);

	UFUNCTION(BlueprintCallable, Category = "PD|Weapons")
	void NotifyMovementStateChanged(bool bInSprinting, bool bInSliding, bool bIsInAir);

	// ------------------------------------------------------------------ Getters

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	bool IsReloading() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	bool IsAiming() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	bool IsHolstered() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	int32 GetCurrentAmmo() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	int32 GetReserveAmmo() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	int32 GetMagazineSize() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	float GetCurrentSpread() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	FName GetCurrentWeaponId() const;

	/** Display name of the equipped weapon (HUD). */
	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	FString GetCurrentWeaponName() const;

	/** Current weapon slot index (0-based) and number of slots in the loadout. */
	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	int32 GetWeaponSlotIndex() const;

	UFUNCTION(BlueprintPure, Category = "PD|Weapons")
	int32 GetWeaponCount() const;

	/** Current first-person weapon sway offset in degrees. X = yaw (right positive), Y = pitch (up positive). */
	UFUNCTION(BlueprintPure, Category = "PD|Weapons|Feel")
	FVector2D GetSwayOffset() const;

	/** 0 = hip FOV, 1 = fully aimed. */
	UFUNCTION(BlueprintPure, Category = "PD|Weapons|Feel")
	float GetAdsAlpha() const;

	/** True when a bone name starts with "head" (case-insensitive). */
	static bool IsHeadshotBoneName(const FName& BoneName);

	/** Internal callback from APDProjectile. Broadcasts hit confirmation for projectile hits. */
	void NotifyProjectileHit(bool bHeadshot, bool bKilled, FVector ImpactPoint);

	// ------------------------------------------------------------------ Delegates

	UPROPERTY(BlueprintAssignable, Category = "PD|Weapons")
	FPDOnAmmoChanged OnAmmoChanged;

	UPROPERTY(BlueprintAssignable, Category = "PD|Weapons")
	FPDOnHitConfirmed OnHitConfirmed;

	UPROPERTY(BlueprintAssignable, Category = "PD|Weapons")
	FPDOnSpreadChanged OnSpreadChanged;

	UPROPERTY(BlueprintAssignable, Category = "PD|Weapons")
	FPDOnReloadStateChanged OnReloadStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "PD|Weapons")
	FPDOnAdsStateChanged OnAdsStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "PD|Weapons")
	FPDOnWeaponChanged OnWeaponChanged;

	// ------------------------------------------------------------------ Blueprint hooks (cosmetic)

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Weapons", meta = (DisplayName = "On Weapon Fired"))
	void OnWeaponFired(FVector MuzzleLocation);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Weapons", meta = (DisplayName = "On Reload Started"))
	void OnReloadStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Weapons", meta = (DisplayName = "On Reload Finished"))
	void OnReloadFinished();

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Weapons", meta = (DisplayName = "On Weapon Equipped"))
	void OnWeaponEquipped(FName WeaponId);

	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Weapons", meta = (DisplayName = "On Shot Impact"))
	void OnShotImpact(FVector ImpactPoint, FVector ImpactNormal, bool bHeadshot);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FPDWeaponRuntimeState
	{
		int32 CurrentAmmo = 0;
		int32 ReserveAmmo = 0;
	};

	const FPDWeaponConfig& GetConfig() const;
	FPDWeaponRuntimeState* GetRuntimeState();
	void InitRuntimeStates();
	void BuildDefaultLoadout();
	void EnsureCachedRefs();

	APawn* GetOwnerPawn() const;
	AController* GetOwnerController() const;
	bool IsOwnerDead() const;
	void GetViewPoint(FVector& OutLocation, FRotator& OutRotation) const;
	FVector GetMuzzleLocation() const;

	void BeginFireCycle();
	void FireShot();
	void HandleFireTimer();
	bool CanFireNow() const;
	void ClearFireTimer();

	/** Spawns one travelling bullet (tracer + damage on arrival). bPellet = single shotgun pellet. */
	void SpawnBulletShot(const FPDWeaponConfig& Cfg, const FVector& MuzzleLocation, const FVector& Direction, bool bPellet);
	/** Ejects one shell casing and spawns the muzzle flash for a shot. */
	void SpawnShotFX(const FPDWeaponConfig& Cfg, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& MuzzleLocation, const FVector& ShotDirection);

	bool StartReloadInternal();
	void HandleReloadFinished();
	void CancelReload();

	/** Shared switch flow: cancels reload/fire, resets spread, equips NewIndex and broadcasts. */
	void EquipWeapon(int32 NewIndex);

	void RecomputeSpreadAndBroadcast();

	void UpdateCameraADS(float DeltaTime, const FPDWeaponConfig& Cfg);
	void UpdateRecoil(float DeltaTime, const FPDWeaponConfig& Cfg);
	void UpdateSway(float DeltaTime, const FPDWeaponConfig& Cfg);

	// ------------------------------------------------------------------ Config

	UPROPERTY(EditDefaultsOnly, Category = "PD|Weapons", meta = (TitleProperty = "WeaponId"))
	TArray<FPDWeaponConfig> Weapons;

	/** Not reflected; used only if Weapons is somehow empty. */
	FPDWeaponConfig FallbackConfig;

	/** Pre-sized at BeginPlay; never resized while playing (no per-swap allocation). */
	TArray<FPDWeaponRuntimeState> RuntimeStates;

	// ------------------------------------------------------------------ Runtime state

	int32 CurrentWeaponIndex = 0;
	bool bTriggerHeld = false;
	bool bInfiniteAmmo = false;
	bool bAiming = false;
	bool bHolstered = false;
	bool bIsReloading = false;
	int32 BurstRemaining = 0;

	// Movement state mirrored from APDCharacter for spread.
	bool bSprinting = false;
	bool bSliding = false;
	bool bInAir = false;

	// Fire / recoil timing.
	float LastFireTime = -1000.f;
	float LastRecoilTime = -1000.f;
	int32 ShotIndex = 0;

	// Recoil offsets in degrees (pitch, yaw).
	float RecoilTargetPitch = 0.f;
	float RecoilTargetYaw = 0.f;
	float RecoilCurrentPitch = 0.f;
	float RecoilCurrentYaw = 0.f;
	float AppliedRecoilPitch = 0.f;
	float AppliedRecoilYaw = 0.f;

	// Spread.
	float CurrentBloom = 0.f;
	float LastBroadcastSpread = -1.f;

	// ADS FOV.
	float HipFieldOfView = 90.f;
	float CurrentFOV = 90.f;

	// Sway spring-damper (X = yaw, Y = pitch).
	FVector2D SwayOffset = FVector2D::ZeroVector;
	FVector2D SwayVelocity = FVector2D::ZeroVector;
	FVector2D SwayTarget = FVector2D::ZeroVector;
	bool bHasLookBaseline = false;
	float LastLookPitch = 0.f;
	float LastLookYaw = 0.f;

	FRandomStream SpreadStream;

	TWeakObjectPtr<UCameraComponent> CachedCamera;
	TWeakObjectPtr<UPDHealthComponent> CachedHealth;
	TWeakObjectPtr<UPDAudioManagerComponent> CachedAudio;

	FTimerHandle FireTimerHandle;
	FTimerHandle ReloadTimerHandle;
};
