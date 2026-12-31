#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDBullet.generated.h"

class AController;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;
class UPDWeaponComponent;

/** Everything one fired round needs. Tracer colour / impact colour are linear RGB. */
struct FPDBulletParams
{
	float Damage = 24.f;

	/** > 0: exploding round (rocket, grenade launcher). Uses ExplosionDamage and skips direct point damage. */
	float ExplosionRadius = 0.f;

	float ExplosionDamage = 0.f;

	/** Travel speed in cm/s. */
	float Speed = 42000.f;

	/** Maximum travel distance in cm. */
	float MaxRange = 15000.f;

	/** Full damage up to this distance (cm); then damage falls linearly to MinDamageFraction at FalloffEnd. */
	float FalloffStart = 3000.f;
	float FalloffEnd = 12000.f;
	float MinDamageFraction = 0.55f;

	/** 1 = full gravity (grenade launcher), 0 = flat trajectory. */
	float GravityScale = 0.f;

	/** Tracer length / thickness multiplier. */
	float TracerScale = 1.f;

	/** Hit effect size multiplier (sparks and dust). 1 = standard rifle hit. */
	float ImpactScale = 1.f;

	FLinearColor TracerColor = FLinearColor(1.f, 0.72f, 0.30f, 1.f);
	FLinearColor ImpactColor = FLinearColor(1.f, 0.65f, 0.25f, 1.f);
};

/**
 * A real travelling bullet with a visible emissive tracer.
 * The actor moves in its own Tick, traces the travel segment on PDChannels::WeaponTrace and applies
 * damage on arrival (point damage for bullets, radial damage + explosion for explosive rounds).
 * OwningWeapon may be null (bot fire): weapon hit-confirm callbacks are skipped then.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDBullet : public AActor
{
	GENERATED_BODY()

public:
	APDBullet();

	/** Call right after spawning (actor spawned at the muzzle, facing the shot direction). */
	void InitializeBullet(const FPDBulletParams& InParams, const FVector& InDirection, AActor* InShooter, AController* InInstigator, UPDWeaponComponent* InOwningWeapon);

	virtual void Tick(float DeltaSeconds) override;

private:
	void HandleHit(const FHitResult& Hit);
	void HandleExplosiveHit(const FHitResult& Hit);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> TracerComp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> TracerMID;

	FPDBulletParams Params;
	FVector Velocity = FVector::ZeroVector;
	FVector StartLocation = FVector::ZeroVector;
	float Travelled = 0.f;
	float StartTime = 0.f;
	TWeakObjectPtr<AActor> Shooter;
	TWeakObjectPtr<AController> InstigatorController;
	TWeakObjectPtr<UPDWeaponComponent> OwningWeapon;
};
