#include "PDHealthComponent.h"
#include "ProjectDestruction.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "TimerManager.h"
#include "Vehicles/PDVehicle.h"

namespace
{
	/** True for the player character, on foot or hidden inside a driven vehicle. */
	bool IsPlayerCharacter(const APDCharacter* Character)
	{
		if (Character == nullptr)
		{
			return false;
		}
		if (Character->IsPlayerControlled())
		{
			return true;
		}
		const UWorld* World = Character->GetWorld();
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APDVehicle* Vehicle = PC ? Cast<APDVehicle>(PC->GetPawn()) : nullptr;
		return Vehicle != nullptr && Vehicle->GetDriverCharacter() == Character;
	}

	/** True when the damage causer is the player pawn or a vehicle the player drives. */
	bool IsPlayerCausedDamage(const AActor* Causer)
	{
		if (const APDCharacter* CauserChar = Cast<APDCharacter>(Causer))
		{
			return IsPlayerCharacter(CauserChar);
		}
		if (const APDVehicle* Vehicle = Cast<APDVehicle>(Causer))
		{
			return IsPlayerCharacter(Vehicle->GetDriverCharacter());
		}
		return false;
	}
}

UPDHealthComponent::UPDHealthComponent()
{
	// Tick exists only while regeneration is active. It is disabled in the constructor,
	// in BeginPlay, while waiting for RegenDelay, and again when regeneration ends.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	bAutoActivate = true;
}

void UPDHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	Health = FMath::Max(MaxHealth, 1.f);
	bDead = false;
	SetComponentTickEnabled(false);

	if (AActor* OwnerActor = GetOwner())
	{
		OwnerActor->OnTakeAnyDamage.AddDynamic(this, &UPDHealthComponent::HandleTakeAnyDamage);
	}
}

void UPDHealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopRegen();

	if (AActor* OwnerActor = GetOwner())
	{
		OwnerActor->OnTakeAnyDamage.RemoveDynamic(this, &UPDHealthComponent::HandleTakeAnyDamage);
	}

	Super::EndPlay(EndPlayReason);
}

void UPDHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bDead || !bEnableRegen || Health >= MaxHealth)
	{
		SetComponentTickEnabled(false);
		return;
	}

	Health = FMath::Min(Health + RegenRate * DeltaTime, MaxHealth);

	if (Health >= MaxHealth)
	{
		Health = MaxHealth;
		OnHealthChanged.Broadcast(Health, MaxHealth);
		SetComponentTickEnabled(false);
		return;
	}

	// Throttle HUD updates: broadcast at most once per whole health point while regenerating.
	if (Health - LastRegenBroadcastHealth >= 1.f)
	{
		LastRegenBroadcastHealth = Health;
		OnHealthChanged.Broadcast(Health, MaxHealth);
	}
}

void UPDHealthComponent::Heal(float Amount)
{
	if (bDead || Amount <= 0.f)
	{
		return;
	}

	const float NewHealth = FMath::Min(Health + Amount, MaxHealth);
	if (NewHealth > Health)
	{
		Health = NewHealth;
		OnHealthChanged.Broadcast(Health, MaxHealth);
	}

	if (Health >= MaxHealth)
	{
		StopRegen();
	}
}

void UPDHealthComponent::ResetHealth()
{
	StopRegen();
	bDead = false;
	Health = FMath::Max(MaxHealth, 1.f);
	OnHealthChanged.Broadcast(Health, MaxHealth);
}

void UPDHealthComponent::SetInvulnerable(bool bNewInvulnerable)
{
	bInvulnerable = bNewInvulnerable;
	UE_LOG(LogPD, Log, TEXT("PDHealth: invulnerable=%d on %s"), bInvulnerable ? 1 : 0, *GetNameSafe(GetOwner()));
}

void UPDHealthComponent::ApplyDirectDamage(float Amount, FVector HitLocation, AActor* Causer, FName BoneName)
{
	if (bDead || bInvulnerable || Amount <= 0.f)
	{
		return;
	}

	const float Multiplier = GetZoneMultiplierForBone(BoneName, HeadMultiplier, TorsoMultiplier, LimbMultiplier);
	const FVector SourceLocation = IsValid(Causer) ? Causer->GetActorLocation() : HitLocation;
	ApplyDamageInternal(Amount * Multiplier, SourceLocation, Causer);
}

bool UPDHealthComponent::HandlePointDamage(float Damage, FVector HitLocation, AActor* DamageCauser, FName BoneName)
{
	if (!bDead && !bInvulnerable && Damage > 0.f)
	{
		const float Multiplier = GetZoneMultiplierForBone(BoneName, HeadMultiplier, TorsoMultiplier, LimbMultiplier);
		const FVector SourceLocation = IsValid(DamageCauser) ? DamageCauser->GetActorLocation() : HitLocation;
		ApplyDamageInternal(Damage * Multiplier, SourceLocation, DamageCauser);
	}

	// The health component owns damage handling for this actor: always consume the event.
	return true;
}

void UPDHealthComponent::HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (Damage <= 0.f)
	{
		return;
	}

	// Generic / radial damage carries no hit bone, so it is applied without a zone multiplier.
	const FVector SourceLocation = IsValid(DamageCauser)
		? DamageCauser->GetActorLocation()
		: (GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector);
	ApplyDamageInternal(Damage, SourceLocation, DamageCauser);
}

void UPDHealthComponent::ApplyDamageInternal(float FinalDamage, const FVector& SourceLocation, AActor* Causer)
{
	if (bDead || bInvulnerable || FinalDamage <= 0.f)
	{
		return;
	}

	const float AppliedDamage = FMath::Min(FinalDamage, Health);
	Health = FMath::Max(Health - FinalDamage, 0.f);
	const bool bLethal = Health <= 0.f;

	if (bLethal)
	{
		// Mark dead and stop regeneration before the broadcasts, so a listener that deals
		// damage again from OnHealthChanged / OnDamaged is ignored.
		bDead = true;
		StopRegen();
	}

	// Match stats: damage the player took, and damage the player dealt to bots.
	if (UWorld* World = GetWorld())
	{
		if (APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>())
		{
			const APDCharacter* OwnerChar = Cast<APDCharacter>(GetOwner());
			if (OwnerChar != nullptr)
			{
				if (IsPlayerCharacter(OwnerChar))
				{
					GameMode->NotifyPlayerDamageTaken(AppliedDamage);
				}
				else if (IsPlayerCausedDamage(Causer))
				{
					GameMode->NotifyPlayerDamageDealt(AppliedDamage);
				}
			}
		}
	}

	OnHealthChanged.Broadcast(Health, MaxHealth);
	OnDamaged.Broadcast(AppliedDamage, SourceLocation, bLethal);

	if (bLethal && bDead)
	{
		// Still dead after the broadcasts: a listener may have revived the owner with ResetHealth().
		OnDeath.Broadcast(Causer);
	}
	else if (!bLethal && bEnableRegen)
	{
		ArmRegenDelay();
	}
}

void UPDHealthComponent::ArmRegenDelay()
{
	if (!bEnableRegen || bDead || Health >= MaxHealth)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	// Wait for the delay on a timer: no tick while waiting.
	SetComponentTickEnabled(false);
	World->GetTimerManager().SetTimer(RegenTimerHandle, this, &UPDHealthComponent::BeginRegen, FMath::Max(RegenDelay, 0.01f), false);
}

void UPDHealthComponent::BeginRegen()
{
	if (bDead || !bEnableRegen || Health >= MaxHealth)
	{
		return;
	}

	LastRegenBroadcastHealth = Health;
	SetComponentTickEnabled(true);
}

void UPDHealthComponent::StopRegen()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RegenTimerHandle);
	}

	SetComponentTickEnabled(false);
}

float UPDHealthComponent::GetZoneMultiplierForBone(FName BoneName, float HeadMultiplier, float TorsoMultiplier, float LimbMultiplier)
{
	if (BoneName.IsNone())
	{
		return TorsoMultiplier;
	}

	const FString Bone = BoneName.ToString().ToLower();

	if (Bone.Contains(TEXT("head")))
	{
		return HeadMultiplier;
	}

	if (Bone.Contains(TEXT("spine")) || Bone.Contains(TEXT("pelvis")) || Bone.Contains(TEXT("clavicle")) || Bone.Contains(TEXT("neck")))
	{
		return TorsoMultiplier;
	}

	if (Bone.Contains(TEXT("upperarm")) || Bone.Contains(TEXT("lowerarm")) || Bone.Contains(TEXT("hand"))
		|| Bone.Contains(TEXT("thigh")) || Bone.Contains(TEXT("calf")) || Bone.Contains(TEXT("foot")))
	{
		return LimbMultiplier;
	}

	return TorsoMultiplier;
}
