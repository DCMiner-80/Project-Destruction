#include "PDHealthComponent.h"
#include "ProjectDestruction.h"
#include "Components/CapsuleComponent.h"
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

	/** Height fractions of the body (capsule) used when a hit has no skeleton bone. */
	constexpr float PDHeadZoneFraction = 0.76f;
	constexpr float PDLimbZoneFraction = 0.38f;

	/** Zone name for damage logs. */
	const TCHAR* ZoneLogName(EPDHitZone Zone)
	{
		switch (Zone)
		{
		case EPDHitZone::Head: return TEXT("head");
		case EPDHitZone::Torso: return TEXT("torso");
		case EPDHitZone::Limb: return TEXT("limb");
		default: return TEXT("none");
		}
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
		const EPDHitZone Zone = ClassifyHitZone(BoneName, HitLocation, GetOwner());
		const float Multiplier = Zone == EPDHitZone::Head ? HeadMultiplier
			: (Zone == EPDHitZone::Limb ? LimbMultiplier : TorsoMultiplier);
		UE_LOG(LogPD, Verbose, TEXT("PDHealth: %s point hit zone=%s multiplier=%.2f damage=%.1f health_before=%.0f"),
			*GetNameSafe(GetOwner()), ZoneLogName(Zone), Multiplier, Damage * Multiplier, Health);
		const FVector SourceLocation = IsValid(DamageCauser) ? DamageCauser->GetActorLocation() : HitLocation;
		ApplyDamageInternal(Damage * Multiplier, SourceLocation, DamageCauser);
	}

	// The health component owns damage handling for this actor: always consume the event.
	return true;
}

EPDHitZone UPDHealthComponent::ClassifyHitZone(FName BoneName, FVector HitLocation, const AActor* HitActor)
{
	// 1) Named skeleton bone: skeletal meshes carry the exact body part.
	if (!BoneName.IsNone())
	{
		const FString Bone = BoneName.ToString().ToLower();
		if (Bone.Contains(TEXT("head")))
		{
			return EPDHitZone::Head;
		}
		if (Bone.Contains(TEXT("upperarm")) || Bone.Contains(TEXT("lowerarm")) || Bone.Contains(TEXT("hand"))
			|| Bone.Contains(TEXT("thigh")) || Bone.Contains(TEXT("calf")) || Bone.Contains(TEXT("foot")))
		{
			return EPDHitZone::Limb;
		}
		return EPDHitZone::Torso;
	}

	// 2) No bone (procedural shape bodies): use the impact height on the character capsule.
	//    The capsule is the real body volume; actor bounds also include view models and FX parts.
	if (HitActor != nullptr)
	{
		float BodyBottom = 0.f;
		float BodyHeight = 0.f;
		if (const UCapsuleComponent* Capsule = HitActor->FindComponentByClass<UCapsuleComponent>())
		{
			const FVector CapsuleCenter = Capsule->GetComponentLocation();
			BodyHeight = Capsule->GetScaledCapsuleHalfHeight() * 2.f;
			BodyBottom = CapsuleCenter.Z - Capsule->GetScaledCapsuleHalfHeight();
		}
		else
		{
			FVector BoundsOrigin = FVector::ZeroVector;
			FVector BoundsExtent = FVector::ZeroVector;
			HitActor->GetActorBounds(false, BoundsOrigin, BoundsExtent);
			BodyHeight = BoundsExtent.Z * 2.f;
			BodyBottom = BoundsOrigin.Z - BoundsExtent.Z;
		}
		if (BodyHeight > 1.f)
		{
			const float Fraction = (HitLocation.Z - BodyBottom) / BodyHeight;
			if (Fraction >= PDHeadZoneFraction)
			{
				return EPDHitZone::Head;
			}
			if (Fraction <= PDLimbZoneFraction)
			{
				return EPDHitZone::Limb;
			}
			return EPDHitZone::Torso;
		}
	}

	return EPDHitZone::Torso;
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
	switch (ClassifyHitZone(BoneName, FVector::ZeroVector, nullptr))
	{
	case EPDHitZone::Head: return HeadMultiplier;
	case EPDHitZone::Limb: return LimbMultiplier;
	default: return TorsoMultiplier;
	}
}
