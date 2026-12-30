#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/Tasks/BTTask_BlackboardBase.h"
#include "BTTask_PDSelectStrafePoint.generated.h"

/**
 * Picks a nav-reachable point around the current target and writes it to a Vector Blackboard key.
 *
 * Blackboard key (BlackboardKey): the Vector key that receives the chosen point.
 * Set it to "StrafePoint" in the Behavior Tree asset. When left unset the task writes
 * APDBotAIController::StrafePointKey ("StrafePoint") directly.
 * The target is read from APDBotAIController::TargetActorKey ("TargetActor").
 */
UCLASS()
class PROJECTDESTRUCTION_API UBTTask_PDSelectStrafePoint : public UBTTask_BlackboardBase
{
	GENERATED_BODY()

public:
	UBTTask_PDSelectStrafePoint();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

	/** Distance from the target at which the strafe point ring is sampled (cm). */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "100.0"))
	float StrafeRadius = 350.f;

	/** Radius around a sampled ring point in which a reachable nav point is accepted (cm). */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "25.0"))
	float PointSearchRadius = 150.f;

	/** Chosen points closer than this to the bot are rejected and re-sampled (cm). */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "0.0"))
	float MinDistanceFromBot = 150.f;

	/** Number of sampling attempts before the task fails. */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "1", ClampMax = "32"))
	int32 MaxAttempts = 6;
};
