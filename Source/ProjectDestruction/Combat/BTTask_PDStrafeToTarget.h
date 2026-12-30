#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/Tasks/BTTask_BlackboardBase.h"
#include "BTTask_PDStrafeToTarget.generated.h"

/**
 * Issues a single AAIController::MoveToLocation toward the Vector Blackboard key.
 * The task returns immediately (instant task); path following runs on the controller.
 *
 * Blackboard key (BlackboardKey): the Vector key holding the destination (set it to "StrafePoint").
 * When left unset the task reads APDBotAIController::StrafePointKey ("StrafePoint").
 */
UCLASS()
class PROJECTDESTRUCTION_API UBTTask_PDStrafeToTarget : public UBTTask_BlackboardBase
{
	GENERATED_BODY()

public:
	UBTTask_PDStrafeToTarget();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

	/** Distance to the strafe point at which the move request counts as complete (cm). */
	UPROPERTY(EditAnywhere, Category = "PD|AI", meta = (ClampMin = "0.0"))
	float AcceptanceRadius = 50.f;

	/** Passed to AAIController::MoveToLocation bCanStrafe (experimental path-following strafe). */
	UPROPERTY(EditAnywhere, Category = "PD|AI")
	bool bCanStrafe = false;
};
