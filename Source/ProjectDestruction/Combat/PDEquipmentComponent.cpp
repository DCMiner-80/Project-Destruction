#include "PDEquipmentComponent.h"
#include "ProjectDestruction.h"
#include "Camera/CameraComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Combat/PDThrowable.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

UPDEquipmentComponent::UPDEquipmentComponent()
{
	// Pure timer-driven FSM: no component tick.
	PrimaryComponentTick.bCanEverTick = false;
	bAutoActivate = true;
}

void UPDEquipmentComponent::BeginPlay()
{
	Super::BeginPlay();
	bShuttingDown = false;
	CurrentState = EPDEquipmentState::Ready;
	MaxTacticalCharges = FMath::Max(0, TacticalCharges);
	MaxLethalCharges = FMath::Max(0, LethalCharges);
}

void UPDEquipmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bShuttingDown = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StateTimerHandle);
	}

	CurrentState = EPDEquipmentState::Ready;
	Super::EndPlay(EndPlayReason);
}

bool UPDEquipmentComponent::IsOwnerDead() const
{
	const AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr)
	{
		return true;
	}
	const UPDHealthComponent* Health = OwnerActor->FindComponentByClass<UPDHealthComponent>();
	return Health != nullptr && Health->IsDead();
}

void UPDEquipmentComponent::UseTactical()
{
	TryUseEquipment(EPDEquipmentType::Tactical);
}

void UPDEquipmentComponent::UseLethal()
{
	TryUseEquipment(EPDEquipmentType::Lethal);
}

void UPDEquipmentComponent::SetInfiniteCharges(bool bNewInfinite)
{
	if (bInfiniteCharges != bNewInfinite)
	{
		bInfiniteCharges = bNewInfinite;
		if (bInfiniteCharges)
		{
			// Both slots always have at least one charge while infinite charges are on.
			TacticalCharges = FMath::Max(TacticalCharges, FMath::Max(1, MaxTacticalCharges));
			LethalCharges = FMath::Max(LethalCharges, FMath::Max(1, MaxLethalCharges));
		}
		if (!IsOwnerDead())
		{
			OnEquipmentChanged.Broadcast(ActiveType, CurrentState, GetChargesForType(ActiveType));
		}
	}
	UE_LOG(LogPD, Log, TEXT("PDEquipment: infinite charges=%d"), bInfiniteCharges ? 1 : 0);
}

bool UPDEquipmentComponent::IsInfiniteCharges() const
{
	return bInfiniteCharges;
}

void UPDEquipmentComponent::TryUseEquipment(EPDEquipmentType Type)
{
	// No new equipment after EndPlay, after death, or while a previous action is still running.
	if (bShuttingDown || CurrentState != EPDEquipmentState::Ready || IsOwnerDead())
	{
		return;
	}

	if (GetChargesForType(Type) <= 0)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	ActiveType = Type;
	// Developer mode: the charge is not spent.
	if (!bInfiniteCharges)
	{
		if (Type == EPDEquipmentType::Tactical)
		{
			--TacticalCharges;
		}
		else
		{
			--LethalCharges;
		}
	}

	SetState(EPDEquipmentState::Equipping);
	// A listener of OnEquipmentChanged may have destroyed the owner (EndPlay sets bShuttingDown).
	if (bShuttingDown)
	{
		return;
	}
	World->GetTimerManager().SetTimer(StateTimerHandle, this, &UPDEquipmentComponent::FinishEquip, FMath::Max(EquipTime, 0.01f), false);
}

void UPDEquipmentComponent::SetState(EPDEquipmentState NewState)
{
	CurrentState = NewState;
	OnEquipmentChanged.Broadcast(ActiveType, CurrentState, GetChargesForType(ActiveType));
}

void UPDEquipmentComponent::FinishEquip()
{
	if (bShuttingDown || CurrentState != EPDEquipmentState::Equipping)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	// The owner died while equipping: cancel before Active, refund the charge and return to Ready.
	// A charge spent on equipment that reached Active or Cooldown is not refunded (the item was deployed).
	if (IsOwnerDead())
	{
		// With infinite charges nothing was spent, so nothing is refunded (charges stay capped).
		if (!bInfiniteCharges)
		{
			if (ActiveType == EPDEquipmentType::Tactical)
			{
				++TacticalCharges;
			}
			else
			{
				++LethalCharges;
			}
		}
		UE_LOG(LogPD, Verbose, TEXT("UPDEquipmentComponent: owner died while equipping; charge refunded."));
		SetState(EPDEquipmentState::Ready);
		return;
	}

	FVector Origin = FVector::ZeroVector;
	FVector ThrowDirection = FVector::ForwardVector;

	if (const AActor* OwnerActor = GetOwner())
	{
		Origin = OwnerActor->GetActorLocation();
		ThrowDirection = OwnerActor->GetActorForwardVector();

		if (const APawn* Pawn = Cast<APawn>(OwnerActor))
		{
			if (Pawn->GetController() != nullptr)
			{
				ThrowDirection = Pawn->GetControlRotation().Vector();
			}
		}
	}

	// Broadcast Active first, then the cosmetic / gameplay deploy hook.
	SetState(EPDEquipmentState::Active);
	if (bShuttingDown)
	{
		return;
	}
	if (IsOwnerDead())
	{
		// Died before the item left the hand: refund the charge so it is not lost (none spent while infinite).
		if (!bInfiniteCharges)
		{
			if (ActiveType == EPDEquipmentType::Tactical) { ++TacticalCharges; } else { ++LethalCharges; }
		}
		UE_LOG(LogPD, Verbose, TEXT("UPDEquipmentComponent: owner died during deploy; charge refunded."));
		SetState(EPDEquipmentState::Ready);
		return;
	}
	OnEquipmentDeployed(ActiveType, Origin, ThrowDirection);

	// The deploy hook may have shut the component down or killed the owner: never re-arm after that.
	if (bShuttingDown)
	{
		return;
	}
	if (IsOwnerDead())
	{
		// Died after the deploy hook but before any throwable spawned: refund the charge (none spent while infinite).
		if (!bInfiniteCharges)
		{
			if (ActiveType == EPDEquipmentType::Tactical) { ++TacticalCharges; } else { ++LethalCharges; }
		}
		UE_LOG(LogPD, Verbose, TEXT("UPDEquipmentComponent: owner died before throwable spawn; charge refunded."));
		SetState(EPDEquipmentState::Ready);
		return;
	}

	// Spawn the real throwable in C++: Lethal = frag grenade, Tactical = timed sticky mine.
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		FVector ThrowOrigin = OwnerPawn->GetPawnViewLocation();
		FVector ThrowDir = OwnerPawn->GetControlRotation().Vector();
		if (const UCameraComponent* Camera = OwnerPawn->FindComponentByClass<UCameraComponent>())
		{
			ThrowOrigin = Camera->GetComponentLocation();
			ThrowDir = Camera->GetComponentRotation().Vector();
		}

		const FRotationMatrix DirMatrix(ThrowDir.Rotation());
		const FVector Right = DirMatrix.GetUnitAxis(EAxis::Y);
		const FVector Up = DirMatrix.GetUnitAxis(EAxis::Z);
		const bool bFrag = (ActiveType == EPDEquipmentType::Lethal);
		const FVector SpawnPos = ThrowOrigin + ThrowDir * 70.f + Right * 18.f - Up * 10.f;

		FVector OwnerVelocity = OwnerPawn->GetVelocity();
		OwnerVelocity.Z = 0.f;
		OwnerVelocity = OwnerVelocity.GetClampedToMaxSize(900.f);
		const FVector ThrowVelocity = ThrowDir * (bFrag ? 1350.f : 1700.f) + Up * (bFrag ? 210.f : 130.f) + Right * 25.f + OwnerVelocity;
		const EPDThrowableKind Kind = bFrag ? EPDThrowableKind::FragGrenade : EPDThrowableKind::StickyMine;

		APDThrowable::SpawnThrowable(World, Kind, SpawnPos, ThrowVelocity, GetOwner(), OwnerPawn->GetController());
		UE_LOG(LogPD, Log, TEXT("PDEquipment: deployed %s from (%.0f,%.0f,%.0f) dir=(%.2f,%.2f,%.2f) charges left=%d"),
			bFrag ? TEXT("frag_grenade") : TEXT("sticky_mine"), SpawnPos.X, SpawnPos.Y, SpawnPos.Z, ThrowDir.X, ThrowDir.Y, ThrowDir.Z, GetChargesForType(ActiveType));
	}

	World->GetTimerManager().SetTimer(StateTimerHandle, this, &UPDEquipmentComponent::FinishActive, FMath::Max(ActiveDuration, 0.01f), false);
}

void UPDEquipmentComponent::FinishActive()
{
	if (bShuttingDown || CurrentState != EPDEquipmentState::Active)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	SetState(EPDEquipmentState::Cooldown);
	// A listener of OnEquipmentChanged may have destroyed the owner: never re-arm after EndPlay.
	if (bShuttingDown)
	{
		return;
	}
	World->GetTimerManager().SetTimer(StateTimerHandle, this, &UPDEquipmentComponent::FinishCooldown, FMath::Max(Cooldown, 0.01f), false);
}

void UPDEquipmentComponent::FinishCooldown()
{
	if (bShuttingDown || CurrentState != EPDEquipmentState::Cooldown)
	{
		return;
	}

	SetState(EPDEquipmentState::Ready);
}
