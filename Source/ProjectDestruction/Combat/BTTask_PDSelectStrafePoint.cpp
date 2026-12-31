#include "BTTask_PDSelectStrafePoint.h"
#include "PDBotAIController.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "NavigationSystem.h"
#include "PDCoreTypes.h"
#include "ProjectDestruction.h"

UBTTask_PDSelectStrafePoint::UBTTask_PDSelectStrafePoint()
{
	NodeName = TEXT("PD Select Strafe Point");
	BlackboardKey.AddVectorFilter(this, TEXT("BlackboardKey"));
}

EBTNodeResult::Type UBTTask_PDSelectStrafePoint::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	APawn* Pawn = AIController ? AIController->GetPawn() : nullptr;

	if (Blackboard == nullptr || Pawn == nullptr)
	{
		return EBTNodeResult::Failed;
	}

	// Dead bots stop choosing strafe points (no nav queries, no move requests).
	if (const UPDHealthComponent* PawnHealth = Pawn->FindComponentByClass<UPDHealthComponent>())
	{
		if (PawnHealth->IsDead())
		{
			return EBTNodeResult::Failed;
		}
	}

	// Match over: no more strafe point search or nav queries. Melee Rushers are steered by the controller.
	if (const APDBotAIController* PDController = Cast<APDBotAIController>(AIController))
	{
		if (PDController->IsMatchEnded() || PDController->IsMelee() || PDController->IsRetreating())
		{
			return EBTNodeResult::Failed;
		}
	}

	AActor* Target = Cast<AActor>(Blackboard->GetValueAsObject(APDBotAIController::TargetActorKey));
	if (!IsValid(Target))
	{
		return EBTNodeResult::Failed;
	}

	const FName ResultKey = BlackboardKey.SelectedKeyName.IsNone()
		? APDBotAIController::StrafePointKey
		: BlackboardKey.SelectedKeyName;

	APDBotAIController* PDController = Cast<APDBotAIController>(AIController);
	const FVector TargetLocation = Target->GetActorLocation();
	const FVector BotLocation = Pawn->GetActorLocation();
	float RingRadius = FMath::Max(StrafeRadius, 50.f);
	if (PDController != nullptr && PDController->IsSquadPushing())
	{
		// Squad push: close in together when the target is hurt or reloading.
		RingRadius *= 0.65f;
	}
	const float SearchRadius = FMath::Max(PointSearchRadius, 25.f);
	const float MinDistanceSq = FMath::Square(FMath::Max(MinDistanceFromBot, 0.f));
	const int32 Attempts = FMath::Max(MaxAttempts, 1);

	// Cover and flank: prefer points that the target cannot see, on the bot's own side of the target.
	const UWorld* CoverWorld = Pawn->GetWorld();
	const float FlankSide = PDController ? PDController->GetFlankSide() : 1.f;
	const FVector ToBot = BotLocation - TargetLocation;
	const float BotAngle = FMath::Atan2(ToBot.Y, ToBot.X);
	const FVector TargetEye = TargetLocation + FVector(0.f, 0.f, 60.f);
	auto IsHiddenFromTarget = [CoverWorld, &TargetEye, Pawn, Target](const FVector& Point)
	{
		if (CoverWorld == nullptr)
		{
			return false;
		}
		FCollisionQueryParams SightParams(SCENE_QUERY_STAT(PDStrafeCover), false, Pawn);
		SightParams.AddIgnoredActor(Target);
		FHitResult SightHit;
		return CoverWorld->LineTraceSingleByChannel(SightHit, TargetEye, Point + FVector(0.f, 0.f, 100.f), PDChannels::WeaponTrace, SightParams);
	};

	bool bFound = false;
	FVector ChosenPoint = BotLocation;
	FVector FallbackPoint = FVector::ZeroVector;
	bool bHasFallbackPoint = false;
	const TCHAR* PointKind = TEXT("geometric");

	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		// Flank: sample the ring on the bot's side of the target instead of a random direction.
		const float Angle = BotAngle + FlankSide * FMath::FRandRange(-0.35f, 0.95f);
		const FVector RingDirection(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const FVector DesiredPoint = TargetLocation + RingDirection * RingRadius;

		FVector Candidate = FVector::ZeroVector;
		bool bValid = UNavigationSystemV1::K2_GetRandomReachablePointInRadius(&OwnerComp, DesiredPoint, Candidate, SearchRadius);

		if (!bValid)
		{
			// Fallback: any reachable point within StrafeRadius of the target.
			bValid = UNavigationSystemV1::K2_GetRandomReachablePointInRadius(&OwnerComp, TargetLocation, Candidate, RingRadius);
		}

		if (!bValid)
		{
			continue;
		}

		if (FVector::DistSquared2D(Candidate, BotLocation) < MinDistanceSq)
		{
			continue;
		}
		if (PDController != nullptr && PDController->IsStrafePointTaken(Candidate, 180.f))
		{
			// Another bot already claimed this spot: do not stack on the same point.
			continue;
		}

		if (!bHasFallbackPoint)
		{
			FallbackPoint = Candidate;
			bHasFallbackPoint = true;
		}
		if (IsHiddenFromTarget(Candidate))
		{
			// Cover point: the target has no straight line of sight to it.
			ChosenPoint = Candidate;
			bFound = true;
			PointKind = TEXT("cover");
			break;
		}
	}

	if (!bFound && bHasFallbackPoint)
	{
		// No cover point found: use the first valid flank point.
		ChosenPoint = FallbackPoint;
		bFound = true;
		PointKind = TEXT("flank");
	}

	if (!bFound)
	{
		// No reachable nav point yet (for example while the runtime navmesh builds):
		// fall back to a geometric point on the ring around the target at bot floor height.
		// Validate the point: the pawn capsule must fit there and the straight line from the
		// bot must be clear, so the fallback never picks a point inside cover or behind a wall.
		const UWorld* World = Pawn->GetWorld();
		float PawnRadius = 0.f;
		float PawnHalfHeight = 0.f;
		Pawn->GetSimpleCollisionCylinder(PawnRadius, PawnHalfHeight);
		const float FeetZ = BotLocation.Z - PawnHalfHeight;
		const FVector PawnCenter = Pawn->GetActorLocation();
		const FCollisionShape CapsuleShape = FCollisionShape::MakeCapsule(FMath::Max(PawnRadius, 20.f) * 0.9f, FMath::Max(PawnHalfHeight, 40.f) * 0.9f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDStrafePointFallback), false, Pawn);

		if (World != nullptr)
		{
			for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
			{
				const float Angle = FMath::FRandRange(0.f, 2.f * PI);
				const FVector RingDirection(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
				const FVector Candidate = FVector(TargetLocation.X, TargetLocation.Y, FeetZ + 2.f) + RingDirection * RingRadius;
				const FVector CandidateCenter = Candidate + FVector(0.f, 0.f, PawnHalfHeight);

				if (FVector::DistSquared2D(Candidate, BotLocation) < MinDistanceSq)
				{
					continue;
				}
				if (PDController != nullptr && PDController->IsStrafePointTaken(Candidate, 180.f))
				{
					continue;
				}
				if (World->OverlapBlockingTestByChannel(CandidateCenter, FQuat::Identity, ECC_Pawn, CapsuleShape, Params))
				{
					continue;
				}
				FHitResult BlockHit;
				if (World->LineTraceSingleByChannel(BlockHit, PawnCenter, CandidateCenter, ECC_Pawn, Params))
				{
					continue;
				}

				ChosenPoint = Candidate;
				bFound = true;
				break;
			}
		}

		if (!bFound)
		{
			UE_LOG(LogPD, Verbose, TEXT("BTTask_PDSelectStrafePoint: %s found no reachable or clear strafe point."), *Pawn->GetName());
			return EBTNodeResult::Failed;
		}
	}

	if (PDController != nullptr)
	{
		PDController->ClaimStrafePoint(ChosenPoint);
	}
	Blackboard->SetValueAsVector(ResultKey, ChosenPoint);
	UE_LOG(LogPD, Verbose, TEXT("BTTask_PDSelectStrafePoint: %s at %s -> %s kind=%s"),
		*Pawn->GetName(), *BotLocation.ToCompactString(), *ChosenPoint.ToCompactString(), PointKind);
	return EBTNodeResult::Succeeded;
}
