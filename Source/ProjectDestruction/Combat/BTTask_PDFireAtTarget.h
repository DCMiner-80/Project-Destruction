#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_PDFireAtTarget.generated.h"

/** Per-instance memory for the latent burst fire task (one block per Behavior Tree instance). */
struct FPDFireAtTargetMemory
{
	/** Seconds accumulated since the previous shot. */
	float TimeSinceLastShot = 0.f;

	/** Shots still to fire in this burst. */
	int32 ShotsRemaining = 0;
};

/**
 * Latent task: fires a burst of BurstShots travelling APDBullet rounds at the Blackboard "TargetActor" key.
 * Shots are spaced by FireInterval; each round is the same visible tracer actor the player fires
 * (no owning weapon, no HUD). Damage is applied on arrival so the target's health component
 * resolves head / torso / limb multipliers. Bots never hurt other bots. This task does not depend on the Weapons layer.
 */
UCLASS()
class PROJECTDESTRUCTION_API UBTTask_PDFireAtTarget : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_PDFireAtTarget();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual uint16 GetInstanceMemorySize() const override { return static_cast<uint16>(sizeof(FPDFireAtTargetMemory)); }

	/** Damage applied per shot before hit-zone multipliers. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "0.0"))
	float FireDamage = 20.f;

	/** Seconds between shots inside one burst. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "0.01"))
	float FireInterval = 0.12f;

	/** Shots per execution. The task stays InProgress for BurstShots * FireInterval seconds. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "1", ClampMax = "30"))
	int32 BurstShots = 3;

	/** Bullet range in cm. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "100.0"))
	float MaxRange = 5000.f;

	/** Vertical offset (cm) added to the target actor location when aiming. */
	UPROPERTY(EditAnywhere, Category = "PD|AI")
	float AimHeightOffset = 0.f;

private:
	/** Reads the TargetActor key from the Blackboard. */
	AActor* ResolveTarget(UBehaviorTreeComponent& OwnerComp) const;

	/** Spawns one travelling bullet toward the target; damage is applied when the bullet arrives. */
	bool FireSingleShot(UBehaviorTreeComponent& OwnerComp) const;
};
