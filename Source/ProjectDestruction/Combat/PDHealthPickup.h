#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDHealthPickup.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Health pickup dropped where a bot died. The player walks over it (120 cm) to heal 40 HP.
 * The pickup spins and bobs, lives 25 s and is ignored while the player is at full health.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDHealthPickup : public AActor
{
	GENERATED_BODY()

public:
	APDHealthPickup();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Health restored on pickup. */
	static constexpr float HealAmount = 40.f;

	/** Distance (cm) in which the player collects the pickup. */
	static constexpr float PickupRadius = 120.f;

	/** Seconds before an uncollected pickup disappears. */
	static constexpr float PickupLifeTime = 25.f;

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Light;

	float Age = 0.f;
	float BaseZ = 0.f;
};
