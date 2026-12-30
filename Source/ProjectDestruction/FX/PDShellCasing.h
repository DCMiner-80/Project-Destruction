#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "FX/PDFX.h"
#include "PDShellCasing.generated.h"

class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/**
 * One ejected shell casing. Lightweight ballistic simulation: gravity, line-trace bounces with
 * restitution and tangential damping, tumbling rotation. Settles on the floor after a couple of
 * bounces and returns to a small per-world pool after 4.5 seconds (hidden and inert), so sustained
 * fire does not spawn and destroy one actor per shot. Visual only: no collision, no shadows, no nav.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDShellCasing : public AActor
{
	GENERATED_BODY()

public:
	APDShellCasing();

	/** Gets a free casing from the pool (or spawns a new one) and launches it. */
	static APDShellCasing* Acquire(UWorld* World, const FVector& Location, const FVector& InVelocity, const FPDCasingParams& InParams);

	/** Hides the casing and puts it back into the pool. Pool overflow destroys the actor. */
	void ReleaseToPool();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Resets and relaunches a casing (fresh casing or a pooled one). */
	void Launch(const FVector& InVelocity, const FPDCasingParams& InParams);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MeshComp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID;

	FVector Velocity = FVector::ZeroVector;
	FVector AngularVelocity = FVector::ZeroVector;
	float Radius = 0.95f;
	int32 BounceCount = 0;
	bool bSettled = false;
	bool bInPool = false;
	FTimerHandle LifeTimerHandle;
};
