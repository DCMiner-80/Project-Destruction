#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_PDFireAtTarget.generated.h"

/** Result of one shot attempt inside a burst. */
enum class EPDFireShotResult : uint8
{
	Fired,
	Held,        // fire discipline denied the shot right now: keep the shot and retry next tick
	OutOfRange,  // target is beyond MaxRange: end this burst so the tree can pick a new strafe point
	Failed       // invalid setup, dead bot or dead target
};

/** Per-instance memory for the latent burst fire task (one block per Behavior Tree instance). */
struct FPDFireAtTargetMemory
{
	/** Seconds accumulated since the previous shot. */
	float TimeSinceLastShot = 0.f;

	/** Seconds spent reacting before this burst may start. */
	float ReactionElapsed = 0.f;

	/** Reaction time (seconds) chosen at task start for this burst. */
	float ReactionTime = 0.f;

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

	/** Shots per execution. The task stays InProgress for the reaction delay plus BurstShots * FireInterval seconds (a gated shot waits, it is not skipped). */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "1", ClampMax = "30"))
	int32 BurstShots = 3;

	/** Bullet range in cm. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "100.0"))
	float MaxRange = 5000.f;

	/** Base reaction delay (seconds) before the first shot of a burst; each burst uses 0.7x..1.3x of it. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float ReactionDelay = 1.1f;

	/** Vertical offset (cm) added to the target actor location when aiming. */
	UPROPERTY(EditAnywhere, Category = "PD|AI")
	float AimHeightOffset = 0.f;

private:
	/** Reads the TargetActor key from the Blackboard. */
	AActor* ResolveTarget(UBehaviorTreeComponent& OwnerComp) const;

	/** Tries to fire one travelling bullet toward the target; damage is applied when the bullet arrives. */
	EPDFireShotResult FireSingleShot(UBehaviorTreeComponent& OwnerComp) const;
};
