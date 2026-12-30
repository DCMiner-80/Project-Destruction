#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDThrowable.generated.h"

class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/** Secondary throwable kinds driven by UPDEquipmentComponent. */
UENUM(BlueprintType)
enum class EPDThrowableKind : uint8
{
	FragGrenade,
	StickyMine
};

/**
 * Thrown secondary weapon.
 * FragGrenade: ballistic arc, bounces on floor/walls, 2.6 s fuse, 650 cm / 180 damage explosion.
 * StickyMine: flies straight-ish, sticks to the first surface or pawn it hits, 6.0 s countdown with
 * a blinking red light, 750 cm / 280 damage explosion.
 * Flight is a manual tick (gravity + line trace sweep on PDChannels::WeaponTrace); fuses and the
 * mine blink run on timers. The actor destroys itself after the explosion.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDThrowable : public AActor
{
	GENERATED_BODY()

public:
	APDThrowable();

	/** Spawns and initializes a throwable. Velocity in cm/s. Returns nullptr when the world is null. */
	static APDThrowable* SpawnThrowable(UWorld* World, EPDThrowableKind InKind, const FVector& InLocation, const FVector& InVelocity, AActor* InThrower, AController* InInstigator);

	virtual void Tick(float DeltaSeconds) override;

	EPDThrowableKind GetKind() const { return Kind; }

	float GetFuseRemaining() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void BuildVisuals();
	void HandleImpact(const FHitResult& Hit);
	void StickTo(const FHitResult& Hit);
	void ArmFuse(float Delay);
	void HandleFuseExpired();
	void HandleBlink();
	void Explode();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CapMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LightMesh;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	EPDThrowableKind Kind = EPDThrowableKind::FragGrenade;
	FVector Velocity = FVector::ZeroVector;
	FVector AngularVelocity = FVector::ZeroVector;
	float HalfThickness = 5.5f;
	float FuseTime = 2.6f;
	float FuseStartTime = -1.f;
	float BlinkInterval = 0.22f;
	int32 BounceCount = 0;
	bool bStuck = false;
	bool bExploded = false;
	bool bBlinkOn = true;
	bool bVisualsBuilt = false;
	TWeakObjectPtr<AActor> Thrower;
	TWeakObjectPtr<AController> InstigatorController;
	FTimerHandle FuseTimerHandle;
	FTimerHandle BlinkTimerHandle;
};
