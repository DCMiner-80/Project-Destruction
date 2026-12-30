#include "BTTask_PDFireAtTarget.h"
#include "ProjectDestruction.h"
#include "PDBotAIController.h"
#include "PDCoreTypes.h"
#include "Combat/PDHealthComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Engine/World.h"
#include "FX/PDBullet.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

UBTTask_PDFireAtTarget::UBTTask_PDFireAtTarget()
{
	NodeName = TEXT("PD Fire At Target");
	bNotifyTick = true;
}

AActor* UBTTask_PDFireAtTarget::ResolveTarget(UBehaviorTreeComponent& OwnerComp) const
{
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	return Blackboard ? Cast<AActor>(Blackboard->GetValueAsObject(APDBotAIController::TargetActorKey)) : nullptr;
}

EBTNodeResult::Type UBTTask_PDFireAtTarget::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	FPDFireAtTargetMemory* Memory = CastInstanceNodeMemory<FPDFireAtTargetMemory>(NodeMemory);
	AAIController* AIController = OwnerComp.GetAIOwner();

	const bool bValidSetup = Memory != nullptr
		&& AIController != nullptr
		&& AIController->GetPawn() != nullptr
		&& IsValid(ResolveTarget(OwnerComp));

	if (!bValidSetup)
	{
		return EBTNodeResult::Failed;
	}

	// Fail fast for a dead bot or a dead target (the corpse stays until the respawn delay ends).
	const APawn* Pawn = AIController->GetPawn();
	const UPDHealthComponent* PawnHealth = Pawn ? Pawn->FindComponentByClass<UPDHealthComponent>() : nullptr;
	if (PawnHealth != nullptr && PawnHealth->IsDead())
	{
		return EBTNodeResult::Failed;
	}
	const AActor* Target = ResolveTarget(OwnerComp);
	const UPDHealthComponent* TargetHealth = Target ? Target->FindComponentByClass<UPDHealthComponent>() : nullptr;
	if (TargetHealth != nullptr && TargetHealth->IsDead())
	{
		return EBTNodeResult::Failed;
	}

	Memory->ShotsRemaining = FMath::Max(BurstShots, 1);
	Memory->TimeSinceLastShot = FMath::Max(FireInterval, 0.01f); // first shot fires on the first tick
	return EBTNodeResult::InProgress;
}

void UBTTask_PDFireAtTarget::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	FPDFireAtTargetMemory* Memory = CastInstanceNodeMemory<FPDFireAtTargetMemory>(NodeMemory);
	if (Memory == nullptr || Memory->ShotsRemaining <= 0)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	const float Interval = FMath::Max(FireInterval, 0.01f);
	Memory->TimeSinceLastShot += DeltaSeconds;

	// A long frame can cover more than one interval; fire each shot that is due.
	while (Memory->TimeSinceLastShot >= Interval && Memory->ShotsRemaining > 0)
	{
		if (!IsValid(ResolveTarget(OwnerComp)))
		{
			Memory->ShotsRemaining = 0;
			FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
			return;
		}

		if (!FireSingleShot(OwnerComp))
		{
			Memory->ShotsRemaining = 0;
			FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
			return;
		}
		Memory->TimeSinceLastShot -= Interval;
		--Memory->ShotsRemaining;
	}

	if (Memory->ShotsRemaining <= 0)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

bool UBTTask_PDFireAtTarget::FireSingleShot(UBehaviorTreeComponent& OwnerComp) const
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* Pawn = AIController ? AIController->GetPawn() : nullptr;
	AActor* Target = ResolveTarget(OwnerComp);
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;

	if (Pawn == nullptr || World == nullptr || !IsValid(Target))
	{
		return false;
	}

	// Dead bots stop firing (HandleDeath disables movement, but the behavior tree stays alive).
	if (const UPDHealthComponent* Health = Pawn->FindComponentByClass<UPDHealthComponent>())
	{
		if (Health->IsDead())
		{
			return false;
		}
	}

	// A dead target is not a valid target (the corpse stays until the respawn delay ends).
	if (const UPDHealthComponent* TargetHealth = Target->FindComponentByClass<UPDHealthComponent>())
	{
		if (TargetHealth->IsDead())
		{
			return false;
		}
	}

	const FVector Start = Pawn->GetPawnViewLocation();
	const FVector AimPoint = Target->GetActorLocation() + FVector(0.f, 0.f, AimHeightOffset);
	FVector ShotDirection = (AimPoint - Start).GetSafeNormal();

	// Per-archetype aim spread: bots are not perfect shots; the cone half-angle comes from the controller.
	if (const APDBotAIController* BotAI = Cast<APDBotAIController>(AIController))
	{
		const float SpreadDegrees = BotAI->GetBotAimSpreadDegrees();
		if (SpreadDegrees > 0.f)
		{
			ShotDirection = FMath::VRandCone(ShotDirection, FMath::DegreesToRadians(SpreadDegrees));
		}
	}

	// Visible travelling bullet: same APDBullet the player fires. Owning weapon is null (bots have no HUD).
	FPDBulletParams BulletParams;
	BulletParams.Damage = FireDamage;
	BulletParams.Speed = 38000.f;
	BulletParams.MaxRange = MaxRange;
	BulletParams.TracerScale = 0.85f;
	BulletParams.TracerColor = FLinearColor(1.f, 0.45f, 0.2f, 1.f);
	BulletParams.ImpactColor = FLinearColor(1.f, 0.5f, 0.2f, 1.f);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APDBullet* Bullet = World->SpawnActor<APDBullet>(APDBullet::StaticClass(), Start, ShotDirection.Rotation(), SpawnParams))
	{
		Bullet->InitializeBullet(BulletParams, ShotDirection, Pawn, AIController, nullptr);
	}

	UE_LOG(LogPD, Verbose, TEXT("BTTask_PDFireAtTarget: %s fired a bullet toward %s"), *Pawn->GetName(), *Target->GetName());

	return true;
}
