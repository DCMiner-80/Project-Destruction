#include "BTTask_PDStrafeToTarget.h"
#include "PDBotAIController.h"
#include "ProjectDestruction.h"
#include "AIController.h"
#include "AITypes.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/PDHealthComponent.h"
#include "GameFramework/Pawn.h"
#include "Navigation/PathFollowingComponent.h"

UBTTask_PDStrafeToTarget::UBTTask_PDStrafeToTarget()
{
	NodeName = TEXT("PD Strafe To Target");
	BlackboardKey.AddVectorFilter(this, TEXT("BlackboardKey"));
}

EBTNodeResult::Type UBTTask_PDStrafeToTarget::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();

	if (AIController == nullptr || Blackboard == nullptr)
	{
		return EBTNodeResult::Failed;
	}

	APawn* ControlledPawn = AIController->GetPawn();
	APDBotAIController* PDController = Cast<APDBotAIController>(AIController);
	const UPDHealthComponent* PawnHealth = ControlledPawn ? ControlledPawn->FindComponentByClass<UPDHealthComponent>() : nullptr;
	if (ControlledPawn == nullptr || (PawnHealth != nullptr && PawnHealth->IsDead()))
	{
		// Dead bots must not request moves. Stop steering and the nav path, then fail the task.
		if (PDController != nullptr)
		{
			PDController->StopDirectMove();
			PDController->StopMovement();
		}
		return EBTNodeResult::Failed;
	}

	if (PDController != nullptr && (PDController->IsMatchEnded() || PDController->IsMelee() || PDController->IsRetreating()))
	{
		// Match over: no more strafing. Melee Rushers are steered by the controller. Stop and fail the task.
		PDController->StopDirectMove();
		PDController->StopMovement();
		return EBTNodeResult::Failed;
	}

	const FName PointKey = BlackboardKey.SelectedKeyName.IsNone()
		? APDBotAIController::StrafePointKey
		: BlackboardKey.SelectedKeyName;
	const FVector StrafePoint = Blackboard->GetValueAsVector(PointKey);

	const EPathFollowingRequestResult::Type MoveResult = AIController->MoveToLocation(
		StrafePoint,
		AcceptanceRadius,
		false,      // bStopOnOverlap
		true,       // bUsePathfinding
		true,       // bProjectDestinationToNavigation
		bCanStrafe, // bCanStrafe
		nullptr,    // FilterClass
		true        // bAllowPartialPath
	);

	UE_LOG(LogPD, Verbose, TEXT("BTTask_PDStrafeToTarget: %s MoveToLocation(%s) result=%d"),
		*AIController->GetName(), *StrafePoint.ToCompactString(), static_cast<int32>(MoveResult));

	if (MoveResult == EPathFollowingRequestResult::Failed)
	{
		// No nav path available (for example before the runtime navmesh is ready):
		// steer straight toward the strafe point only when the straight path is clear.
		// A rejected fallback lets the tree's fire-in-place branch run until the next pick.
		if (PDController != nullptr && PDController->StartDirectMove(StrafePoint, AcceptanceRadius))
		{
			return EBTNodeResult::Succeeded;
		}
		return EBTNodeResult::Failed;
	}

	if (PDController != nullptr)
	{
		PDController->StopDirectMove();
	}

	return EBTNodeResult::Succeeded;
}
