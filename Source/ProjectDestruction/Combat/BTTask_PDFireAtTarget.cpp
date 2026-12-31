#include "BTTask_PDFireAtTarget.h"
#include "ProjectDestruction.h"
#include "Audio/PDAudioManagerComponent.h"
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
#include "Vehicles/PDVehicle.h"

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

	// Pick up the current difficulty and match state at the start of every burst, so a pause-menu
	// difficulty change applies without a respawn.
	APDBotAIController* BotAI = Cast<APDBotAIController>(AIController);
	if (BotAI != nullptr)
	{
		BotAI->RefreshDifficulty();
		if (BotAI->IsMatchEnded())
		{
			// Match is over: hold fire and go straight to the pause node.
			return EBTNodeResult::Succeeded;
		}
		if (BotAI->IsRetreating())
		{
			// Low health: hold fire while the controller moves to cover.
			return EBTNodeResult::Succeeded;
		}
		if (BotAI->IsMelee())
		{
			// Melee Rushers never fire: the controller steers them and applies the close-range hit.
			return EBTNodeResult::Succeeded;
		}
	}

	Memory->ShotsRemaining = FMath::Max(BurstShots, 1);
	// Realistic reaction time: the bot needs a moment before the first shot of this burst.
	const float SafeDelay = FMath::Max(ReactionDelay, 0.f);
	Memory->ReactionTime = (SafeDelay > 0.f) ? FMath::FRandRange(SafeDelay * 0.7f, SafeDelay * 1.3f) : 0.f;
	Memory->ReactionElapsed = 0.f;
	Memory->TimeSinceLastShot = 0.f;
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

	// Match ended mid-burst (or while reacting): stop firing at once.
	const APDBotAIController* BotAI = Cast<APDBotAIController>(OwnerComp.GetAIOwner());
	if (BotAI != nullptr && BotAI->IsMatchEnded())
	{
		Memory->ShotsRemaining = 0;
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	// Low health retreat: stop the burst at once (the controller holds fire anyway).
	if (BotAI != nullptr && BotAI->IsRetreating())
	{
		Memory->ShotsRemaining = 0;
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	const float Interval = FMath::Max(FireInterval, 0.01f);

	// Reaction phase: no shots until the reaction timer has elapsed.
	if (Memory->ReactionElapsed < Memory->ReactionTime)
	{
		Memory->ReactionElapsed += DeltaSeconds;
		if (Memory->ReactionElapsed < Memory->ReactionTime)
		{
			return;
		}
		Memory->TimeSinceLastShot = Interval; // first shot is due right after the reaction
	}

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

		const EPDFireShotResult ShotResult = FireSingleShot(OwnerComp);
		if (ShotResult == EPDFireShotResult::Failed)
		{
			Memory->ShotsRemaining = 0;
			FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
			return;
		}
		if (ShotResult == EPDFireShotResult::Held)
		{
			// Fire discipline: wait for a slot without spending a shot from this burst.
			Memory->TimeSinceLastShot = Interval;
			return;
		}
		if (ShotResult == EPDFireShotResult::OutOfRange)
		{
			// Target is beyond MaxRange: end the burst so the tree can pick a new strafe point.
			Memory->ShotsRemaining = 0;
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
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

EPDFireShotResult UBTTask_PDFireAtTarget::FireSingleShot(UBehaviorTreeComponent& OwnerComp) const
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* Pawn = AIController ? AIController->GetPawn() : nullptr;
	AActor* Target = ResolveTarget(OwnerComp);
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;

	if (Pawn == nullptr || World == nullptr || !IsValid(Target))
	{
		return EPDFireShotResult::Failed;
	}

	// Dead bots stop firing (HandleDeath disables movement, but the behavior tree stays alive).
	if (const UPDHealthComponent* Health = Pawn->FindComponentByClass<UPDHealthComponent>())
	{
		if (Health->IsDead())
		{
			return EPDFireShotResult::Failed;
		}
	}

	// A dead target is not a valid target (the corpse stays until the respawn delay ends).
	if (const UPDHealthComponent* TargetHealth = Target->FindComponentByClass<UPDHealthComponent>())
	{
		if (TargetHealth->IsDead())
		{
			return EPDFireShotResult::Failed;
		}
	}

	// The hidden player character is inside a vehicle: shoot the vehicle pawn instead.
	if (Target->IsHidden())
	{
		return EPDFireShotResult::Failed;
	}

	const FVector Start = Pawn->GetPawnViewLocation();
	FVector AimPoint = Target->GetActorLocation() + FVector(0.f, 0.f, AimHeightOffset);
	if (Cast<APDVehicle>(Target) != nullptr)
	{
		// Vehicle root sits on the road: aim at the hull centre, not the wheels.
		AimPoint.Z += 55.f;
	}

	// Too far away: this burst ends quietly (the bullet would expire before it could reach the target anyway).
	if (FVector::Dist(Start, AimPoint) > MaxRange)
	{
		return EPDFireShotResult::OutOfRange;
	}

	APDBotAIController* BotAI = Cast<APDBotAIController>(AIController);

	// Match over: no new shots even if the task is already in flight.
	if (BotAI != nullptr && BotAI->IsMatchEnded())
	{
		return EPDFireShotResult::Failed;
	}

	if (BotAI != nullptr && BotAI->IsRetreating())
	{
		return EPDFireShotResult::Failed;
	}

	// Fire discipline: only a few bots may shoot at the same time (game thread only).
	if (BotAI != nullptr && !BotAI->CanOpenFireNow(World->GetTimeSeconds()))
	{
		return EPDFireShotResult::Held;
	}

	FVector ShotDirection = (AimPoint - Start).GetSafeNormal();

	// Per-archetype aim spread: bots are not perfect shots; the cone half-angle comes from the controller.
	if (BotAI != nullptr)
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
	// Rifle-type falloff for bot fire: smaller drop than player rifles because MaxRange is 50 m.
	BulletParams.FalloffStart = 1500.f;
	BulletParams.FalloffEnd = MaxRange;
	BulletParams.MinDamageFraction = 0.55f;
	BulletParams.TracerScale = 0.85f;
	BulletParams.TracerColor = FLinearColor(1.f, 0.45f, 0.2f, 1.f);
	BulletParams.ImpactColor = FLinearColor(1.f, 0.5f, 0.2f, 1.f);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APDBullet* Bullet = World->SpawnActor<APDBullet>(APDBullet::StaticClass(), Start, ShotDirection.Rotation(), SpawnParams))
	{
		Bullet->InitializeBullet(BulletParams, ShotDirection, Pawn, AIController, nullptr);
	}

	// Gunshot sound: spatial, through the bot's own audio manager (every character has one).
	if (UPDAudioManagerComponent* Audio = Pawn->FindComponentByClass<UPDAudioManagerComponent>())
	{
		Audio->PlayGunfire(Start, false, EPDWeaponSoundClass::Rifle);
	}

	UE_LOG(LogPD, Verbose, TEXT("BTTask_PDFireAtTarget: %s fired a bullet toward %s"), *Pawn->GetName(), *Target->GetName());

	return EPDFireShotResult::Fired;
}
