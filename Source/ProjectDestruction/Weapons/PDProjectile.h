#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDProjectile.generated.h"

class AController;
class USphereComponent;
class UProjectileMovementComponent;
class UPDWeaponComponent;

/**
 * Simple projectile path for hybrid ballistics.
 * Movement is kinematic (UProjectileMovementComponent, no physics collision); hits are resolved
 * by a per-frame line trace on PDChannels::WeaponTrace from the last position to the new one.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDProjectile : public AActor
{
	GENERATED_BODY()

public:
	APDProjectile();

	/** Call right after spawning. Sets velocity, damage, range and lifetime. */
	void InitializeProjectile(float InDamage, const FVector& InDirection, float InSpeed, float InMaxRange, AActor* InShooter, AController* InInstigator, UPDWeaponComponent* InOwningWeapon);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Weapons|Projectile")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PD|Weapons|Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Weapons|Projectile")
	float CollisionRadius = 4.f;

private:
	/** Traces From -> To on PDChannels::WeaponTrace. Returns true when it hit (projectile is then destroyed). */
	bool ProcessSweep(const FVector& From, const FVector& To);

	float Damage = 0.f;
	float MaxRange = 15000.f;
	float TravelledDistance = 0.f;
	FVector LastTracedLocation = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Shooter;
	TWeakObjectPtr<AController> InstigatorController;
	TWeakObjectPtr<UPDWeaponComponent> OwningWeapon;
};
