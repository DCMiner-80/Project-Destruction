#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDCoreTypes.h"
#include "PDHealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPDOnHealthChanged, float, NewHealth, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnDamaged, float, DamageAmount, FVector, SourceLocation, bool, bLethal);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnDeath, AActor*, Killer);

/**
 * Health, hit-zone damage multipliers and delayed regeneration.
 *
 * Standard pipeline: bind to the owner's OnTakeAnyDamage (done in BeginPlay) receives plain
 * damage with no hit zone. To get head / torso / limb multipliers on ApplyPointDamage hits,
 * the owning actor forwards its FPointDamageEvent to HandlePointDamage() from TakeDamage.
 * ApplyDirectDamage() is the direct C++ entry point and always applies zone multipliers.
 */
UCLASS(ClassGroup = (ProjectDestruction), meta = (BlueprintSpawnableComponent))
class PROJECTDESTRUCTION_API UPDHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDHealthComponent();

	//~ Begin UActorComponent
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End UActorComponent

	/** Current health. */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	float GetHealth() const { return Health; }

	/** Maximum health. */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	float GetMaxHealth() const { return MaxHealth; }

	/** True after health reached zero, until ResetHealth() is called. */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	bool IsDead() const { return bDead; }

	/** Sets runtime invulnerability (developer mode). While true the component ignores all damage. */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void SetInvulnerable(bool bNewInvulnerable);

	/** True while the component ignores all damage. */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	bool IsInvulnerable() const { return bInvulnerable; }

	/** Health as 0..1, for HUD bars. */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	float GetHealthPercent() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }

	/** Restores health, clamped to MaxHealth. Does nothing when dead. */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void Heal(float Amount);

	/** Restores full health and clears the dead state. Does not broadcast OnDeath. */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void ResetHealth();

	/**
	 * Applies damage directly (does not go through AActor::TakeDamage).
	 * BoneName selects the hit-zone multiplier; NAME_None uses the torso multiplier.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void ApplyDirectDamage(float Amount, FVector HitLocation, AActor* Causer, FName BoneName = NAME_None);

	/**
	 * Handles a point-damage event with its hit bone / impact location and applies the zone multiplier.
	 * Call from an owner actor's TakeDamage override and return early when this returns true,
	 * so the OnTakeAnyDamage broadcast is not applied a second time.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	bool HandlePointDamage(float Damage, FVector HitLocation, AActor* DamageCauser, FName BoneName);

	/**
	 * Classifies a hit into a body zone. A named skeleton bone wins (head / spine / limb bones).
	 * Without a bone (procedural shape characters) the impact height on the character capsule decides:
	 * top 24 % of the capsule is Head, bottom 38 % is Limb, the rest is Torso.
	 */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	static EPDHitZone ClassifyHitZone(FName BoneName, FVector HitLocation, const AActor* HitActor);

	/**
	 * Maps a skeleton bone name to a zone multiplier.
	 * head -> Head; spine / pelvis / clavicle / neck -> Torso; arm / leg bones -> Limb;
	 * unknown or empty bone -> Torso.
	 */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	static float GetZoneMultiplierForBone(FName BoneName, float HeadMultiplier, float TorsoMultiplier, float LimbMultiplier);

	/** Broadcast after every health change (damage, heal, regeneration, reset). */
	UPROPERTY(BlueprintAssignable, Category = "PD|Combat")
	FPDOnHealthChanged OnHealthChanged;

	/** Broadcast after damage was applied. SourceLocation is the attacker location, or the hit location when no attacker exists. */
	UPROPERTY(BlueprintAssignable, Category = "PD|Combat")
	FPDOnDamaged OnDamaged;

	/** Broadcast once when health reaches zero. Killer is the damage causer, or null. */
	UPROPERTY(BlueprintAssignable, Category = "PD|Combat")
	FPDOnDeath OnDeath;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health", meta = (ClampMin = "0.0"))
	float HeadMultiplier = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health", meta = (ClampMin = "0.0"))
	float TorsoMultiplier = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health", meta = (ClampMin = "0.0"))
	float LimbMultiplier = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health")
	bool bEnableRegen = true;

	/** Seconds without taking damage before regeneration starts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health", meta = (ClampMin = "0.0", EditCondition = "bEnableRegen"))
	float RegenDelay = 5.f;

	/** Health restored per second while regenerating. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health", meta = (ClampMin = "0.0", EditCondition = "bEnableRegen"))
	float RegenRate = 20.f;

	/** While true the component ignores all damage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Health")
	bool bInvulnerable = false;

private:
	/** Owner's OnTakeAnyDamage handler (generic damage, no hit zone). */
	UFUNCTION()
	void HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const class UDamageType* DamageType, class AController* InstigatedBy, AActor* DamageCauser);

	/** Applies final (already multiplied) damage and broadcasts all delegates in order. */
	void ApplyDamageInternal(float FinalDamage, const FVector& SourceLocation, AActor* Causer);

	/** Arms the regeneration delay timer. Tick stays off while waiting. */
	void ArmRegenDelay();

	/** Timer callback: regeneration delay elapsed, enable tick. */
	void BeginRegen();

	/** Clears the regeneration timer and disables tick. */
	void StopRegen();

	float Health = 100.f;
	bool bDead = false;
	/** Health value of the last regeneration OnHealthChanged broadcast (throttles HUD updates). */
	float LastRegenBroadcastHealth = 0.f;
	FTimerHandle RegenTimerHandle;
};
