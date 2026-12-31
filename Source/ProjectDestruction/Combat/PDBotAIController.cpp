#include "PDBotAIController.h"
#include "ProjectDestruction.h"
#include "Air/PDMOAB.h"
#include "Air/PDAirSupport.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/BTCompositeNode.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "BTTask_PDFireAtTarget.h"
#include "PDGameMode.h"
#include "Movement/PDCharacter.h"
#include "NavigationSystem.h"
#include "PDCoreTypes.h"
#include "Weapons/PDWeaponComponent.h"
#include "PDHealthComponent.h"
#include "BTTask_PDSelectStrafePoint.h"
#include "BTTask_PDStrafeToTarget.h"
#include "Combat/PDThrowable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"
#include "UObject/ConstructorHelpers.h"
#include "Vehicles/PDVehicle.h"

const FName APDBotAIController::TargetActorKey(TEXT("TargetActor"));
const FName APDBotAIController::StrafePointKey(TEXT("StrafePoint"));
const FName APDBotAIController::LastKnownLocationKey(TEXT("LastKnownLocation"));

namespace
{
	// Fire discipline: at most 2 bots may shoot in any 1.2 s window, per world (game thread only).
	struct FPDFireGateEntry
	{
		TWeakObjectPtr<APDBotAIController> Controller;
		TWeakObjectPtr<const UWorld> World;
		double Time = 0.0;
	};
	TArray<FPDFireGateEntry> GPDRecentShooters;
	constexpr int32 PDBotMaxConcurrentShooters = 2;
	constexpr double PDBotFireWindowSeconds = 1.2;

	// Base (Normal difficulty) fire and pause numbers; difficulty multipliers scale these copies.
	constexpr float PDBotBaseReactionDelay = 1.1f;
	constexpr float PDBotBasePauseWait = 1.5f;
	constexpr float PDBotBasePauseDeviation = 0.6f;

	// Squad behaviour: low health retreat, squad push on a hurt or reloading target, strafe point spacing.
	constexpr float PDBotLowHealthFraction = 0.3f;
	constexpr float PDBotPushHealthFraction = 0.4f;
	constexpr float PDBotRetreatMoveInterval = 2.5f;
	constexpr float PDBotRetreatSearchRadius = 800.f;
	constexpr float PDBotStrafeSpacingCm = 180.f;
	constexpr double PDStrafeClaimLifeSeconds = 5.0;

	// In-flight strafe point claims per world, so bots do not stack on the same spot (game thread only).
	struct FPDStrafeClaimEntry
	{
		TWeakObjectPtr<APDBotAIController> Controller;
		TWeakObjectPtr<const UWorld> World;
		FVector Point = FVector::ZeroVector;
		double Time = 0.0;
	};
	TArray<FPDStrafeClaimEntry> GPDStrafeClaims;
}

APDBotAIController::APDBotAIController()
{
	// Sight sense. All pawns are registered as stimuli sources by default (bAutoRegisterAllPawnsAsSources).
	// Bots have no team interface, so they perceive the player as "neutral": enable bDetectNeutrals.
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 2500.f;
	SightConfig->LoseSightRadius = 3000.f;
	SightConfig->PeripheralVisionAngleDegrees = 75.f;
	SightConfig->AutoSuccessRangeFromLastSeenLocation = 600.f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = false;

	UAIPerceptionComponent* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("PDPerceptionComponent"));
	SetPerceptionComponent(*Perception);
	Perception->ConfigureSense(*SightConfig);
	Perception->SetDominantSense(SightConfig->GetSenseImplementation());

	static ConstructorHelpers::FObjectFinder<UBehaviorTree> TreeFinder(TEXT("/Game/PD/AI/BT_PDBot.BT_PDBot"));
	if (TreeFinder.Succeeded())
	{
		BehaviorTreeAsset = TreeFinder.Object;
	}
}

void APDBotAIController::BeginPlay()
{
	Super::BeginPlay();

	// Bind in BeginPlay, not the constructor: constructor bindings land on the CDO, not on instances.
	if (UAIPerceptionComponent* Perception = GetPerceptionComponent())
	{
		Perception->OnTargetPerceptionUpdated.AddDynamic(this, &APDBotAIController::HandleTargetPerceptionUpdated);
	}
}

void APDBotAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// Fresh reaction state for the new pawn.
	ThreatScanCooldown = 0.f;
	LastFleeTime = -1000.f;
	LastDodgeTime = -1000.f;
	bDodgeToRight = true;
	bRetreating = false;
	bSquadPushing = false;
	RetreatPathRetry = 0.f;
	SquadScanCooldown = 0.f;
	LastSquadLogTime = -1000.f;
	ApplyArchetypeMovement();

	// Bind the damage delegate of the new pawn's health component (unbind a previous one first).
	UPDHealthComponent* NewHealth = InPawn ? InPawn->FindComponentByClass<UPDHealthComponent>() : nullptr;
	if (UPDHealthComponent* OldHealth = BoundHealth.Get())
	{
		if (OldHealth != NewHealth)
		{
			OldHealth->OnDamaged.RemoveDynamic(this, &APDBotAIController::HandleOwnerDamaged);
		}
	}
	if (NewHealth != nullptr && BoundHealth.Get() != NewHealth)
	{
		NewHealth->OnDamaged.AddDynamic(this, &APDBotAIController::HandleOwnerDamaged);
	}
	BoundHealth = NewHealth;

	if (BehaviorTreeAsset == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("APDBotAIController: BehaviorTreeAsset is not set on %s."), *GetNameSafe(this));
		return;
	}

	// The generated BT asset stores no graph nodes. Build the runtime nodes on a transient copy
	// owned by this controller, never on the shared loaded BT_PDBot asset.
	UBehaviorTree* TreeToRun = BehaviorTreeAsset;
	if (BehaviorTreeAsset->RootNode == nullptr)
	{
		if (RuntimeBehaviorTree == nullptr)
		{
			RuntimeBehaviorTree = DuplicateObject<UBehaviorTree>(BehaviorTreeAsset, this);
			if (RuntimeBehaviorTree == nullptr)
			{
				UE_LOG(LogPD, Warning, TEXT("APDBotAIController: could not copy BT_PDBot on %s."), *GetNameSafe(this));
				return;
			}
			RuntimeBehaviorTree->SetFlags(RF_Transient);
			BuildRuntimeBehaviorTree(RuntimeBehaviorTree);
		}
		TreeToRun = RuntimeBehaviorTree;
	}

	if (TreeToRun == nullptr || !RunBehaviorTree(TreeToRun))
	{
		UE_LOG(LogPD, Warning, TEXT("APDBotAIController: RunBehaviorTree failed on %s."), *GetNameSafe(this));
		return;
	}

	if (UBlackboardComponent* BlackboardComp = GetBlackboardComponent())
	{
		const FVector PawnLocation = InPawn ? InPawn->GetActorLocation() : FVector::ZeroVector;
		BlackboardComp->SetValueAsObject(TargetActorKey, nullptr);
		BlackboardComp->SetValueAsVector(StrafePointKey, PawnLocation);
		BlackboardComp->SetValueAsVector(LastKnownLocationKey, PawnLocation);
	}
}

bool APDBotAIController::IsPawnDead() const
{
	const APawn* ControlledPawn = GetPawn();
	if (ControlledPawn == nullptr)
	{
		return true;
	}
	const UPDHealthComponent* Health = ControlledPawn->FindComponentByClass<UPDHealthComponent>();
	return Health != nullptr && Health->IsDead();
}

bool APDBotAIController::StartDirectMove(const FVector& Destination, float InAcceptanceRadius)
{
	StopDirectMove();

	APawn* ControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (ControlledPawn == nullptr || World == nullptr || IsPawnDead())
	{
		return false;
	}

	// Straight steering is a fallback only: validate that the destination is free for the pawn
	// capsule and that the straight line from the bot is clear of cover, walls and other pawns.
	float Radius = 0.f;
	float HalfHeight = 0.f;
	ControlledPawn->GetSimpleCollisionCylinder(Radius, HalfHeight);
	const FVector PawnCenter = ControlledPawn->GetActorLocation();
	const FVector DestinationCenter = Destination + FVector(0.f, 0.f, HalfHeight + 2.f);
	const FCollisionShape CapsuleShape = FCollisionShape::MakeCapsule(Radius * 0.9f, HalfHeight * 0.9f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDDirectMoveStart), false, ControlledPawn);

	if (World->OverlapBlockingTestByChannel(DestinationCenter, FQuat::Identity, ECC_Pawn, CapsuleShape, Params))
	{
		UE_LOG(LogPD, Verbose, TEXT("APDBotAIController: %s direct move rejected, destination %s is blocked."), *GetNameSafe(this), *Destination.ToCompactString());
		return false;
	}

	FHitResult BlockHit;
	if (World->LineTraceSingleByChannel(BlockHit, PawnCenter, DestinationCenter, ECC_Pawn, Params))
	{
		UE_LOG(LogPD, Verbose, TEXT("APDBotAIController: %s direct move rejected, line to %s crosses %s."), *GetNameSafe(this), *Destination.ToCompactString(), *GetNameSafe(BlockHit.GetActor()));
		return false;
	}

	DirectMoveDestination = Destination;
	DirectMoveAcceptanceRadius = FMath::Max(InAcceptanceRadius, 10.f);
	DirectMoveTimeLeft = 2.5f;
	bDirectMoving = true;
	return true;
}

void APDBotAIController::StopDirectMove()
{
	bDirectMoving = false;
}

void APDBotAIController::OnUnPossess()
{
	StopDirectMove();
	if (UPDHealthComponent* OldHealth = BoundHealth.Get())
	{
		OldHealth->OnDamaged.RemoveDynamic(this, &APDBotAIController::HandleOwnerDamaged);
	}
	BoundHealth.Reset();
	bRetreating = false;
	bSquadPushing = false;
	Super::OnUnPossess();
}

void APDBotAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APawn* ControlledPawn = GetPawn();
	if (ControlledPawn == nullptr)
	{
		StopDirectMove();
		return;
	}

	// Dead bots must not request or keep any movement (nav path or direct steer).
	if (IsPawnDead())
	{
		StopDirectMove();
		if (UPathFollowingComponent* PathFollowing = GetPathFollowingComponent())
		{
			if (PathFollowing->GetStatus() != EPathFollowingStatus::Idle)
			{
				StopMovement();
			}
		}
		return;
	}

	// Match over: bots hold fire (fire tasks) and stop moving at once (strafe path, direct steer, flee).
	if (IsMatchEnded())
	{
		StopDirectMove();
		if (UPathFollowingComponent* PathFollowing = GetPathFollowingComponent())
		{
			if (PathFollowing->GetStatus() != EPathFollowingStatus::Idle)
			{
				StopMovement();
			}
		}
		return;
	}

	// Melee Rusher: steer at the target and hit it up close (no firing).
	if (IsMelee())
	{
		UpdateMelee(ControlledPawn, DeltaSeconds);
	}

	// React to threats (short-fuse throwables, incoming MOAB bombers) before any other movement logic.
	UpdateThreatReaction(ControlledPawn, DeltaSeconds);

	// Squad behaviour: push together on a hurt or reloading target, and move to cover when hurt.
	UpdateSquadPush(ControlledPawn, DeltaSeconds);
	UpdateLowHealthRetreat(ControlledPawn, DeltaSeconds);

	// No target yet: walk the navmesh toward the player until sight (25 m + line of sight) picks them up.
	// While TargetActor is null the behavior tree tasks do not move the pawn, so this path does not fight them.
	if (!IsValid(GetTargetActor()))
	{
		SeekRetryTime -= DeltaSeconds;
		UPathFollowingComponent* SeekPath = GetPathFollowingComponent();
		const UWorld* SeekWorld = GetWorld();
		const float SeekNow = SeekWorld ? SeekWorld->GetTimeSeconds() : 0.f;
		// Do not overwrite a fresh flee / dodge order (throwable, incoming MOAB, damage dodge) with a seek move.
		const bool bFleeing = (SeekNow - LastFleeTime) < 1.0f;
		if (!bFleeing && SeekRetryTime <= 0.f && (SeekPath == nullptr || SeekPath->GetStatus() == EPathFollowingStatus::Idle))
		{
			SeekRetryTime = 1.5f;
			if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
			{
				const UPDHealthComponent* PlayerHealth = PlayerPawn->FindComponentByClass<UPDHealthComponent>();
				if (PlayerHealth == nullptr || !PlayerHealth->IsDead())
				{
					// Realistic approach: close in to about 12 m and hold there until sight picks the player up,
					// instead of sprinting straight at the player.
					const FVector PlayerLocation = PlayerPawn->GetActorLocation();
					FVector AwayFromPlayer = ControlledPawn->GetActorLocation() - PlayerLocation;
					AwayFromPlayer.Z = 0.f;
					const FVector AwayDir = AwayFromPlayer.IsNearlyZero() ? FVector::ForwardVector : AwayFromPlayer.GetSafeNormal();
					const FVector SeekTarget(PlayerLocation.X + AwayDir.X * 1200.f, PlayerLocation.Y + AwayDir.Y * 1200.f, PlayerLocation.Z);
					const EPathFollowingRequestResult::Type SeekResult = MoveToLocation(SeekTarget, 150.f, true, true, false, true, nullptr, true);
					UE_LOG(LogPD, Verbose, TEXT("PDBotAIController: %s seeking player, MoveToLocation result=%d."), *GetName(), static_cast<int32>(SeekResult));
					// Navmesh broken by destruction: steer straight at the seek point instead.
					if (SeekResult == EPathFollowingRequestResult::Failed)
					{
						StartDirectMove(SeekTarget, 150.f);
					}
				}
			}
		}
	}

	if (!bDirectMoving)
	{
		return;
	}

	DirectMoveTimeLeft -= DeltaSeconds;
	if (DirectMoveTimeLeft <= 0.f)
	{
		StopDirectMove();
		return;
	}

	FVector ToGoal = DirectMoveDestination - ControlledPawn->GetActorLocation();
	ToGoal.Z = 0.f;
	if (static_cast<float>(ToGoal.SizeSquared()) <= DirectMoveAcceptanceRadius * DirectMoveAcceptanceRadius)
	{
		StopDirectMove();
		return;
	}

	// Stop steering when the straight line to the destination becomes blocked (cover, wall, another pawn).
	if (const UWorld* World = GetWorld())
	{
		float Radius = 0.f;
		float HalfHeight = 0.f;
		ControlledPawn->GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FVector DestinationCenter = DirectMoveDestination + FVector(0.f, 0.f, HalfHeight + 2.f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDDirectMoveTick), false, ControlledPawn);
		FHitResult BlockHit;
		if (World->LineTraceSingleByChannel(BlockHit, ControlledPawn->GetActorLocation(), DestinationCenter, ECC_Pawn, Params))
		{
			StopDirectMove();
			return;
		}
	}

	ControlledPawn->AddMovementInput(ToGoal.GetSafeNormal(), 1.f);
}

void APDBotAIController::BuildRuntimeBehaviorTree(UBehaviorTree* Tree)
{
	if (Tree == nullptr || Tree->RootNode != nullptr)
	{
		return;
	}

	if (Tree->BlackboardAsset == nullptr)
	{
		Tree->BlackboardAsset = LoadObject<UBlackboardData>(nullptr, TEXT("/Game/PD/AI/BB_PDBot.BB_PDBot"));
	}

	auto AddTaskChild = [](UBTCompositeNode* Parent, UBTTaskNode* Task)
	{
		FBTCompositeChild Child;
		Child.ChildTask = Task;
		Parent->Children.Add(Child);
	};

	UBTComposite_Selector* Root = NewObject<UBTComposite_Selector>(Tree, TEXT("PDRuntimeRoot"));
	Root->NodeName = TEXT("PD Bot Root");

	// Main loop: pick a strafe point, move to it, fire a burst, pause.
	UBTComposite_Sequence* MainLoop = NewObject<UBTComposite_Sequence>(Tree, TEXT("PDMainLoop"));
	MainLoop->NodeName = TEXT("PD Strafe And Fire");
	UBTTask_PDSelectStrafePoint* SelectTask = NewObject<UBTTask_PDSelectStrafePoint>(Tree, TEXT("PDSelectStrafePoint"));
	UBTTask_PDStrafeToTarget* StrafeTask = NewObject<UBTTask_PDStrafeToTarget>(Tree, TEXT("PDStrafeToTarget"));
	FireTask = NewObject<UBTTask_PDFireAtTarget>(Tree, TEXT("PDFireAtTarget"));
	PauseTask = NewObject<UBTTask_Wait>(Tree, TEXT("PDBotPause"));
	PauseTask->WaitTime = PDBotBasePauseWait;
	PauseTask->RandomDeviation = PDBotBasePauseDeviation;
	AddTaskChild(MainLoop, SelectTask);
	AddTaskChild(MainLoop, StrafeTask);
	AddTaskChild(MainLoop, FireTask);
	AddTaskChild(MainLoop, PauseTask);

	// Fallback when strafing is not possible (for example no nav path): fire in place, then pause.
	UBTComposite_Sequence* FireLoop = NewObject<UBTComposite_Sequence>(Tree, TEXT("PDFireLoop"));
	FireLoop->NodeName = TEXT("PD Fire In Place");
	FallbackFireTask = NewObject<UBTTask_PDFireAtTarget>(Tree, TEXT("PDFireAtTargetFallback"));
	FallbackPauseTask = NewObject<UBTTask_Wait>(Tree, TEXT("PDBotPauseFallback"));
	FallbackPauseTask->WaitTime = PDBotBasePauseWait;
	FallbackPauseTask->RandomDeviation = PDBotBasePauseDeviation;
	AddTaskChild(FireLoop, FallbackFireTask);
	AddTaskChild(FireLoop, FallbackPauseTask);

	FBTCompositeChild MainChild;
	MainChild.ChildComposite = MainLoop;
	Root->Children.Add(MainChild);
	FBTCompositeChild FireChild;
	FireChild.ChildComposite = FireLoop;
	Root->Children.Add(FireChild);

	Tree->RootNode = Root;
	ApplyArchetypeToTasks();
	UE_LOG(LogPD, Log, TEXT("APDBotAIController: built transient runtime behavior tree copy for %s."), *GetNameSafe(this));
}

void APDBotAIController::SetTargetActor(AActor* NewTarget)
{
	UBlackboardComponent* BlackboardComp = GetBlackboardComponent();
	if (BlackboardComp == nullptr)
	{
		return;
	}

	BlackboardComp->SetValueAsObject(TargetActorKey, NewTarget);

	if (IsValid(NewTarget))
	{
		BlackboardComp->SetValueAsVector(LastKnownLocationKey, NewTarget->GetActorLocation());
	}
}

AActor* APDBotAIController::GetTargetActor()
{
	UBlackboardComponent* BlackboardComp = GetBlackboardComponent();
	return BlackboardComp ? Cast<AActor>(BlackboardComp->GetValueAsObject(TargetActorKey)) : nullptr;
}

void APDBotAIController::UpdateMelee(APawn* ControlledPawn, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (World == nullptr || ControlledPawn == nullptr)
	{
		StopDirectMove();
		return;
	}
	AActor* Target = GetTargetActor();
	if (!IsValid(Target))
	{
		// The Rusher does not wait for sight: it goes for the player pawn (on foot or inside a driven vehicle).
		APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
		const APDVehicle* PlayerVehicle = Cast<APDVehicle>(PlayerPawn);
		if (PlayerPawn != nullptr && PlayerPawn != GetPawn() && !(PlayerVehicle != nullptr && PlayerVehicle->IsDestroyedVehicle()))
		{
			SetTargetActor(PlayerPawn);
			Target = PlayerPawn;
		}
	}
	if (!IsValid(Target))
	{
		StopDirectMove();
		return;
	}
	if (const UPDHealthComponent* TargetHealth = Target->FindComponentByClass<UPDHealthComponent>())
	{
		if (TargetHealth->IsDead())
		{
			StopDirectMove();
			return;
		}
	}
	const FVector PawnLocation = ControlledPawn->GetActorLocation();
	const FVector TargetLocation = Target->GetActorLocation();
	const float Dist2D = FVector::Dist2D(PawnLocation, TargetLocation);
	MeleePathRetry -= DeltaSeconds;
	if (Dist2D > 120.f && !bDirectMoving)
	{
		const UPathFollowingComponent* MeleePath = GetPathFollowingComponent();
		const bool bPathIdle = MeleePath == nullptr || MeleePath->GetStatus() == EPathFollowingStatus::Idle;
		if (bPathIdle)
		{
			if (!StartDirectMove(TargetLocation, 60.f) && MeleePathRetry <= 0.f)
			{
				// Direct line blocked (wall, cover): take the navmesh path instead.
				MeleePathRetry = 0.5f;
				MoveToLocation(TargetLocation, 80.f, true, true, false, true, nullptr, true);
			}
		}
	}
	if (Dist2D <= MeleeRange)
	{
		const double Now = World->GetTimeSeconds();
		if (Now - LastMeleeTime < MeleeInterval)
		{
			return;
		}
		LastMeleeTime = Now;
		if (UPDHealthComponent* Health = Target->FindComponentByClass<UPDHealthComponent>())
		{
			if (!Health->IsDead())
			{
				Health->ApplyDirectDamage(MeleeDamage, TargetLocation, ControlledPawn);
				UE_LOG(LogPD, Log, TEXT("PDBotAIController: %s melee hit on %s for %.0f."), *GetNameSafe(this), *GetNameSafe(Target), MeleeDamage);
			}
		}
		else if (APDVehicle* Vehicle = Cast<APDVehicle>(Target))
		{
			Vehicle->ApplyVehicleDamage(MeleeDamage * 2.f, TargetLocation, FVector::ZeroVector);
			UE_LOG(LogPD, Log, TEXT("PDBotAIController: %s melee hit on vehicle %s for %.0f."), *GetNameSafe(this), *GetNameSafe(Target), MeleeDamage * 2.f);
		}
	}
}

void APDBotAIController::ConfigureArchetype(int32 InArchetypeIndex)
{
	ArchetypeIndex = ((InArchetypeIndex % 5) + 5) % 5;

	ArchetypeDamage = 8.f;
	ArchetypeShots = 3;
	ArchetypeInterval = 0.22f;
	ArchetypeRange = 3200.f;
	ArchetypeWalkSpeed = 250.f;
	const TCHAR* ArchetypeName = TEXT("Rifle");
	switch (ArchetypeIndex)
	{
	case 1:
		ArchetypeDamage = 5.f; ArchetypeShots = 4; ArchetypeInterval = 0.12f; ArchetypeRange = 1900.f; ArchetypeWalkSpeed = 310.f; ArchetypeName = TEXT("SMG");
		break;
	case 2:
		ArchetypeDamage = 6.f; ArchetypeShots = 5; ArchetypeInterval = 0.16f; ArchetypeRange = 3600.f; ArchetypeWalkSpeed = 230.f; ArchetypeName = TEXT("LMG");
		break;
	case 3:
		ArchetypeDamage = 16.f; ArchetypeShots = 1; ArchetypeInterval = 1.0f; ArchetypeRange = 6000.f; ArchetypeWalkSpeed = 210.f; ArchetypeName = TEXT("Sniper");
		break;
	case 4:
		ArchetypeDamage = MeleeDamage; ArchetypeShots = 1; ArchetypeInterval = MeleeInterval; ArchetypeRange = MeleeRange; ArchetypeWalkSpeed = 440.f; ArchetypeName = TEXT("Rusher");
		break;
	default:
		break;
	}
	FlankSide = ((GetUniqueID() % 2) == 0) ? 1.f : -1.f;

	// If possession has not built the runtime tree yet, BuildRuntimeBehaviorTree applies the profile later.
	const int32 TasksUpdated = ApplyArchetypeToTasks();
	ApplyArchetypeMovement();
	UE_LOG(LogPD, Log, TEXT("PDBotAIController: %s archetype %d (%s) dmg=%.0f shots=%d interval=%.2f range=%.0f speed=%.0f tasks=%d diff=%d"),
		*GetNameSafe(this), ArchetypeIndex, ArchetypeName, ArchetypeDamage, ArchetypeShots, ArchetypeInterval, ArchetypeRange, ArchetypeWalkSpeed, TasksUpdated, GetDifficultyValue());
}

void APDBotAIController::ApplyArchetypeMovement()
{
	if (ACharacter* BotChar = Cast<ACharacter>(GetPawn()))
	{
		if (UCharacterMovementComponent* Move = BotChar->GetCharacterMovement())
		{
			Move->MaxWalkSpeed = ArchetypeWalkSpeed;
		}
	}
}

bool APDBotAIController::CanOpenFireNow(double Now)
{
	const UWorld* World = GetWorld();

	// Drop stale entries (dead / gone controllers, other worlds, or shots older than the window).
	for (int32 Index = GPDRecentShooters.Num() - 1; Index >= 0; --Index)
	{
		const FPDFireGateEntry& Entry = GPDRecentShooters[Index];
		if (!Entry.Controller.IsValid() || Entry.World.Get() != World || (Now - Entry.Time) > PDBotFireWindowSeconds)
		{
			GPDRecentShooters.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}

	// This bot is already firing: refresh its time stamp and stay allowed.
	for (FPDFireGateEntry& Entry : GPDRecentShooters)
	{
		if (Entry.Controller.Get() == this)
		{
			Entry.Time = Now;
			return true;
		}
	}

	if (GPDRecentShooters.Num() >= PDBotMaxConcurrentShooters)
	{
		return false;
	}

	FPDFireGateEntry NewEntry;
	NewEntry.Controller = this;
	NewEntry.World = World;
	NewEntry.Time = Now;
	GPDRecentShooters.Add(NewEntry);
	return true;
}

int32 APDBotAIController::ApplyArchetypeToTasks()
{
	RefreshDifficulty();
	int32 Updated = 0;
	if (FireTask != nullptr)
	{
		++Updated;
	}
	if (FallbackFireTask != nullptr)
	{
		++Updated;
	}
	return Updated;
}

int32 APDBotAIController::GetDifficultyValue() const
{
	const UWorld* World = GetWorld();
	if (World != nullptr)
	{
		if (const APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>())
		{
			return FMath::Clamp(static_cast<int32>(GameMode->GetDifficulty()), 0, 2);
		}
	}
	return 1; // Normal
}

void APDBotAIController::ReadDifficultyScale(float& OutReaction, float& OutSpread, float& OutDamage, float& OutPause) const
{
	OutReaction = 1.f;
	OutSpread = 1.f;
	OutDamage = 1.f;
	OutPause = 1.f;
	switch (GetDifficultyValue())
	{
	case 0: // Easy
		OutReaction = 1.4f;
		OutSpread = 1.35f;
		OutDamage = 0.70f;
		OutPause = 1.2f;
		break;
	case 2: // Hard
		OutReaction = 0.70f;
		OutSpread = 0.75f;
		OutDamage = 1.25f;
		OutPause = 0.85f;
		break;
	default: // Normal
		break;
	}
}

void APDBotAIController::RefreshDifficulty()
{
	float ReactionMult = 1.f;
	float SpreadMult = 1.f;
	float DamageMult = 1.f;
	float PauseMult = 1.f;
	ReadDifficultyScale(ReactionMult, SpreadMult, DamageMult, PauseMult);
	DifficultySpreadMultiplier = SpreadMult;
	MeleeDamage = 12.f * DamageMult;
	MeleeInterval = 0.8f * PauseMult;

	UBTTask_PDFireAtTarget* Tasks[2] = { FireTask.Get(), FallbackFireTask.Get() };
	for (UBTTask_PDFireAtTarget* Task : Tasks)
	{
		if (Task != nullptr)
		{
			Task->FireDamage = ArchetypeDamage * DamageMult;
			Task->BurstShots = ArchetypeShots;
			Task->FireInterval = ArchetypeInterval;
			Task->MaxRange = ArchetypeRange;
			Task->ReactionDelay = PDBotBaseReactionDelay * ReactionMult;
		}
	}

	UBTTask_Wait* Waits[2] = { PauseTask.Get(), FallbackPauseTask.Get() };
	for (UBTTask_Wait* Wait : Waits)
	{
		if (Wait != nullptr)
		{
			Wait->WaitTime = PDBotBasePauseWait * PauseMult;
			Wait->RandomDeviation = PDBotBasePauseDeviation;
		}
	}
}

bool APDBotAIController::IsMatchEnded() const
{
	const UWorld* World = GetWorld();
	if (World != nullptr)
	{
		if (const APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>())
		{
			return GameMode->GetMatchPhase() == EPDMatchPhase::Ended;
		}
	}
	return false;
}

float APDBotAIController::GetBotAimSpreadDegrees() const
{
	float BaseSpread = 2.8f; // Rifle
	switch (ArchetypeIndex)
	{
	case 1:
		BaseSpread = 3.6f; // SMG
		break;
	case 2:
		BaseSpread = 3.2f; // LMG
		break;
	case 3:
		BaseSpread = 0.6f; // Sniper
		break;
	default:
		break;
	}
	return BaseSpread * DifficultySpreadMultiplier;
}

// (Melee Rusher profile: no shots; UpdateMelee steers the bot and applies the hit damage.)

void APDBotAIController::ClaimStrafePoint(const FVector& Point)
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	for (int32 Index = GPDStrafeClaims.Num() - 1; Index >= 0; --Index)
	{
		const FPDStrafeClaimEntry& Entry = GPDStrafeClaims[Index];
		if (!Entry.Controller.IsValid() || Entry.World.Get() != World || (Now - Entry.Time) > PDStrafeClaimLifeSeconds)
		{
			GPDStrafeClaims.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}
	for (FPDStrafeClaimEntry& Entry : GPDStrafeClaims)
	{
		if (Entry.Controller.Get() == this)
		{
			Entry.Point = Point;
			Entry.Time = Now;
			return;
		}
	}
	FPDStrafeClaimEntry NewEntry;
	NewEntry.Controller = this;
	NewEntry.World = World;
	NewEntry.Point = Point;
	NewEntry.Time = Now;
	GPDStrafeClaims.Add(NewEntry);
}

bool APDBotAIController::IsStrafePointTaken(const FVector& Point, float MinDistance) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	const float MinDistSq = FMath::Square(FMath::Max(MinDistance, 0.f));
	for (const FPDStrafeClaimEntry& Entry : GPDStrafeClaims)
	{
		const APDBotAIController* Other = Entry.Controller.Get();
		if (Other == nullptr || Other == this || Entry.World.Get() != World || Other->GetPawn() == nullptr)
		{
			continue;
		}
		if ((Now - Entry.Time) <= PDStrafeClaimLifeSeconds && FVector::DistSquared2D(Entry.Point, Point) < MinDistSq)
		{
			return true;
		}
	}
	return false;
}

void APDBotAIController::UpdateSquadPush(APawn* ControlledPawn, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (World == nullptr || ControlledPawn == nullptr)
	{
		bSquadPushing = false;
		return;
	}
	SquadScanCooldown -= DeltaSeconds;
	if (SquadScanCooldown > 0.f)
	{
		return;
	}
	SquadScanCooldown = 0.4f;

	AActor* Target = GetTargetActor();
	const bool bWasPushing = bSquadPushing;
	bSquadPushing = false;
	if (IsValid(Target))
	{
		const UPDHealthComponent* TargetHealth = Target->FindComponentByClass<UPDHealthComponent>();
		const bool bTargetHurt = TargetHealth != nullptr && !TargetHealth->IsDead() && TargetHealth->GetHealthPercent() <= PDBotPushHealthFraction;
		bool bTargetReloading = false;
		if (const APDCharacter* TargetChar = Cast<APDCharacter>(Target))
		{
			const UPDWeaponComponent* Weapon = TargetChar->GetWeaponComponent();
			bTargetReloading = Weapon != nullptr && Weapon->IsReloading();
		}
		bSquadPushing = bTargetHurt || bTargetReloading;
	}
	const float Now = World->GetTimeSeconds();
	if (bSquadPushing && !bWasPushing && (Now - LastSquadLogTime) > 2.f)
	{
		LastSquadLogTime = Now;
		UE_LOG(LogPD, Log, TEXT("PD bots: %s squad push (target reloading or hurt)."), *GetNameSafe(this));
	}
}

void APDBotAIController::UpdateLowHealthRetreat(APawn* ControlledPawn, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const UPDHealthComponent* Health = ControlledPawn ? ControlledPawn->FindComponentByClass<UPDHealthComponent>() : nullptr;
	const bool bLowHealth = World != nullptr && ControlledPawn != nullptr && !IsMelee()
		&& Health != nullptr && !Health->IsDead() && Health->GetHealthPercent() <= PDBotLowHealthFraction;
	AActor* Target = GetTargetActor();
	if (!bLowHealth || !IsValid(Target))
	{
		bRetreating = false;
		return;
	}
	const float Now = World->GetTimeSeconds();
	RetreatPathRetry -= DeltaSeconds;
	if ((Now - LastFleeTime) < 1.0f)
	{
		// A throwable or MOAB flee order owns the move first.
		return;
	}
	const UPathFollowingComponent* RetreatPath = GetPathFollowingComponent();
	const bool bPathIdle = RetreatPath == nullptr || RetreatPath->GetStatus() == EPathFollowingStatus::Idle;
	if (!bPathIdle || RetreatPathRetry > 0.f)
	{
		return;
	}

	FVector CoverPoint = FVector::ZeroVector;
	if (!FindCoverPoint(ControlledPawn, Target->GetActorLocation(), CoverPoint))
	{
		// No covered spot nearby: keep fighting instead of freezing in the open.
		bRetreating = false;
		RetreatPathRetry = 1.0f;
		return;
	}

	ClaimStrafePoint(CoverPoint);
	const bool bWasRetreating = bRetreating;
	if (FVector::DistSquared2D(CoverPoint, ControlledPawn->GetActorLocation()) < FMath::Square(120.f))
	{
		// Already in cover: hold here while health regenerates.
		bRetreating = true;
		RetreatPathRetry = 1.0f;
	}
	else if (IssueFleeMove(CoverPoint))
	{
		bRetreating = true;
		RetreatPathRetry = PDBotRetreatMoveInterval;
	}
	else
	{
		RetreatPathRetry = 0.6f;
	}

	if (bRetreating && !bWasRetreating)
	{
		UE_LOG(LogPD, Log, TEXT("PD bots: %s low health retreat (hp=%.0f%%)."), *GetNameSafe(this), Health->GetHealthPercent() * 100.f);
	}
}

bool APDBotAIController::FindCoverPoint(APawn* ControlledPawn, const FVector& ThreatLocation, FVector& OutPoint)
{
	const UWorld* World = GetWorld();
	if (World == nullptr || ControlledPawn == nullptr)
	{
		return false;
	}
	const FVector PawnLocation = ControlledPawn->GetActorLocation();
	const FVector ThreatEye = ThreatLocation + FVector(0.f, 0.f, 60.f);
	FCollisionQueryParams SightParams(SCENE_QUERY_STAT(PDBotCoverSearch), false, ControlledPawn);
	if (const AActor* Target = GetTargetActor())
	{
		SightParams.AddIgnoredActor(Target);
	}
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		FVector Candidate = FVector::ZeroVector;
		if (!UNavigationSystemV1::K2_GetRandomReachablePointInRadius(this, PawnLocation, Candidate, PDBotRetreatSearchRadius))
		{
			continue;
		}
		if (FVector::DistSquared2D(Candidate, PawnLocation) < FMath::Square(150.f))
		{
			continue;
		}
		if (IsStrafePointTaken(Candidate, PDBotStrafeSpacingCm))
		{
			continue;
		}
		FHitResult SightHit;
		if (World->LineTraceSingleByChannel(SightHit, ThreatEye, Candidate + FVector(0.f, 0.f, 100.f), PDChannels::WeaponTrace, SightParams))
		{
			OutPoint = Candidate;
			return true;
		}
	}
	return false;
}

void APDBotAIController::HandleOwnerDamaged(float DamageAmount, FVector SourceLocation, bool bLethal)
{
	if (bLethal || DamageAmount <= 0.f)
	{
		return;
	}
	if (bRetreating)
	{
		return;
	}
	RetreatPathRetry = 0.f;
	const APawn* ControlledPawn = GetPawn();
	const UPDHealthComponent* Health = ControlledPawn ? ControlledPawn->FindComponentByClass<UPDHealthComponent>() : nullptr;
	if (Health != nullptr && Health->GetHealthPercent() <= PDBotLowHealthFraction)
	{
		// Low health: the next Tick picks a cover point instead of a sideways dodge.
		return;
	}
	StartDodge(&SourceLocation);
}

bool APDBotAIController::IssueFleeMove(const FVector& Destination)
{
	if (GetPawn() == nullptr)
	{
		return false;
	}
	const EPathFollowingRequestResult::Type Result = MoveToLocation(Destination, 50.f, true, true, false, true, nullptr, true);
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		return true;
	}
	if (Result == EPathFollowingRequestResult::Failed)
	{
		return StartDirectMove(Destination, 150.f);
	}
	return false;
}

void APDBotAIController::StartDodge(const FVector* SourceLocation)
{
	UWorld* World = GetWorld();
	APawn* ControlledPawn = GetPawn();
	if (World == nullptr || ControlledPawn == nullptr || IsPawnDead())
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	if (Now - LastDodgeTime < 0.6f || Now - LastFleeTime < 0.2f)
	{
		return;
	}
	FVector Side = ControlledPawn->GetActorRightVector() * (bDodgeToRight ? 1.f : -1.f);
	if (SourceLocation != nullptr)
	{
		// Dodge to the side of the incoming shot line instead of fixed left / right.
		const FVector ToAttacker = (*SourceLocation - ControlledPawn->GetActorLocation()).GetSafeNormal2D();
		if (!ToAttacker.IsNearlyZero())
		{
			FVector Lateral(-ToAttacker.Y, ToAttacker.X, 0.f);
			if (FVector::DotProduct(Lateral, Side) < 0.f)
			{
				Lateral = -Lateral;
			}
			Side = Lateral;
		}
	}
	const FVector Destination = ControlledPawn->GetActorLocation() + Side * 350.f;
	if (IssueFleeMove(Destination))
	{
		LastDodgeTime = Now;
		bDodgeToRight = !bDodgeToRight;
		UE_LOG(LogPD, Verbose, TEXT("PDBotAIController: %s dodging after damage."), *GetName());
	}
}

void APDBotAIController::UpdateThreatReaction(APawn* ControlledPawn, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (World == nullptr || ControlledPawn == nullptr)
	{
		return;
	}
	ThreatScanCooldown -= DeltaSeconds;
	if (ThreatScanCooldown > 0.f)
	{
		return;
	}
	ThreatScanCooldown = 0.45f;

	const float Now = World->GetTimeSeconds();
	if (Now - LastFleeTime < 0.9f)
	{
		return;
	}
	const FVector PawnLocation = ControlledPawn->GetActorLocation();

	// 1. Live throwable with a short fuse: run away from it.
	for (TActorIterator<APDThrowable> It(World); It; ++It)
	{
		const APDThrowable* Throwable = *It;
		if (!IsValid(Throwable) || Throwable->GetFuseRemaining() > 2.0f)
		{
			continue;
		}
		const FVector ThrowableLocation = Throwable->GetActorLocation();
		const FVector ToThrowable = ThrowableLocation - PawnLocation;
		if (ToThrowable.SizeSquared2D() > FMath::Square(900.f))
		{
			continue;
		}
		const FVector Away = (-ToThrowable).GetSafeNormal2D();
		const FVector Destination = PawnLocation + (Away.IsNearlyZero() ? FVector::ForwardVector : Away) * 800.f;
		if (IssueFleeMove(Destination))
		{
			LastFleeTime = Now;
			UE_LOG(LogPD, Verbose, TEXT("PDBotAIController: %s fleeing throwable at (%.0f,%.0f,%.0f)."), *GetName(), ThrowableLocation.X, ThrowableLocation.Y, ThrowableLocation.Z);
		}
		return;
	}

	// 2. Incoming MOAB bomber: leave the blast circle plus a safety margin.
	const float SafeRadius = APDMOAB::MOABBlastRadius + 400.f;
	for (TActorIterator<APDAirSupport> It(World); It; ++It)
	{
		const APDAirSupport* Bomber = *It;
		if (!IsValid(Bomber) || Bomber->HasDroppedMOAB())
		{
			continue;
		}
		const FVector BomberTarget = Bomber->GetTargetPoint();
		const FVector FromTarget = PawnLocation - BomberTarget;
		if (FromTarget.SizeSquared2D() > FMath::Square(SafeRadius))
		{
			continue;
		}
		const FVector Away = FromTarget.GetSafeNormal2D();
		const FVector Destination = BomberTarget + (Away.IsNearlyZero() ? FVector::ForwardVector : Away) * (APDMOAB::MOABBlastRadius + 700.f);
		if (IssueFleeMove(Destination))
		{
			LastFleeTime = Now;
			UE_LOG(LogPD, Verbose, TEXT("PDBotAIController: %s fleeing incoming MOAB at (%.0f,%.0f,%.0f)."), *GetName(), BomberTarget.X, BomberTarget.Y, BomberTarget.Z);
		}
		return;
	}
}

void APDBotAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!IsValid(Actor) || Actor == GetPawn())
	{
		return;
	}

	if (bOnlyTargetPlayerPawns)
	{
		const APawn* SensedPawn = Cast<APawn>(Actor);
		if (SensedPawn == nullptr || !SensedPawn->IsPlayerControlled())
		{
			return;
		}
	}

	UBlackboardComponent* BlackboardComp = GetBlackboardComponent();
	if (BlackboardComp == nullptr)
	{
		return;
	}

	if (Stimulus.WasSuccessfullySensed())
	{
		BlackboardComp->SetValueAsObject(TargetActorKey, Actor);
		BlackboardComp->SetValueAsVector(LastKnownLocationKey, Actor->GetActorLocation());
	}
	else
	{
		BlackboardComp->SetValueAsVector(LastKnownLocationKey, Stimulus.StimulusLocation);

		// Only drop the target if the lost actor is the current target.
		if (BlackboardComp->GetValueAsObject(TargetActorKey) == Actor)
		{
			BlackboardComp->SetValueAsObject(TargetActorKey, nullptr);
		}
	}
}
