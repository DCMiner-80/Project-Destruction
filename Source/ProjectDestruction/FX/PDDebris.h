#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDDebris.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * One physical debris chunk: a small cube with simple collision and physics simulate.
 * Explosions throw it out; it tumbles, bounces on the ground, rests there and is removed after
 * LifeSeconds. Never affects navigation and ignores pawns and the camera.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDDebris : public AActor
{
	GENERATED_BODY()

public:
	APDDebris();

	/** Sets size, colour, velocity and life, then starts physics and spin. */
	void InitializeDebris(const FVector& InVelocity, float SizeCm, const FLinearColor& Color, float LifeSeconds);

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MeshComp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID;
};
