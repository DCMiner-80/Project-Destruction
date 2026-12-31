#include "Weapons/PDWeaponComponent.h"

#include "Audio/PDAudioManagerComponent.h"
#include "Camera/CameraComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "TimerManager.h"
#include "FX/PDBullet.h"
#include "FX/PDFX.h"
#include "Weapons/PDWeaponCatalog.h"
#include "Weapons/PDWeaponViewModel.h"

UPDWeaponComponent::UPDWeaponComponent()
{
	// Tick drives the sway spring, ADS FOV interpolation, recoil recovery and bloom decay.
	// All work in TickComponent is float math; nothing is allocated and no traces happen there.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	// Default realistic loadout: assault rifle, SMG, shotgun, marksman rifle, pistol.
	BuildDefaultLoadout();
}

void UPDWeaponComponent::BeginPlay()
{
	Super::BeginPlay();

	// C++ CDO default is the full loadout. Repair an empty list or the old single-rifle default
	// that an older Blueprint template may still carry; a custom list set on a Blueprint is kept.
	if (Weapons.Num() == 0 || (Weapons.Num() == 1 && Weapons[0].WeaponId == FName("AR_PD_Default")))
	{
		BuildDefaultLoadout();
	}
	if (!Weapons.IsValidIndex(CurrentWeaponIndex))
	{
		CurrentWeaponIndex = 0;
	}
	InitRuntimeStates();

	EnsureCachedRefs();

	// Sway, ADS FOV and recoil matter only for a player-controlled pawn. AI bots skip the tick.
	if (const AController* OwnerController = GetOwnerController(); OwnerController != nullptr && !OwnerController->IsPlayerController())
	{
		SetComponentTickEnabled(false);
	}

	const uint32 Seed = GetOwner() ? static_cast<uint32>(GetTypeHash(GetOwner()->GetFName())) : 0u;
	SpreadStream.Initialize(static_cast<int32>(Seed ^ 0x5bd1e995u));

	bHasLookBaseline = false;
	CurrentBloom = 0.f;

	// Publish the initial state (HUD binding later reads getters directly).
	// Copy the config: broadcasts below may swap or rebuild Weapons.
	const FPDWeaponConfig Cfg = GetConfig();
	OnWeaponChanged.Broadcast(Cfg.WeaponId, GetCurrentAmmo(), GetReserveAmmo());
	OnAmmoChanged.Broadcast(GetCurrentAmmo(), GetReserveAmmo());
	LastBroadcastSpread = GetCurrentSpread();
	OnSpreadChanged.Broadcast(LastBroadcastSpread);
}

void UPDWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UPDWeaponComponent::InitRuntimeStates()
{
	RuntimeStates.SetNum(Weapons.Num());
	for (int32 i = 0; i < Weapons.Num(); ++i)
	{
		RuntimeStates[i].CurrentAmmo = FMath::Max(0, Weapons[i].MagazineSize);
		RuntimeStates[i].ReserveAmmo = FMath::Max(0, Weapons[i].ReserveAmmo);
	}
}

void UPDWeaponComponent::BuildDefaultLoadout()
{
	// Loadout data lives in PDWeaponCatalog: 17 weapons. Slots 0-4 keep the original tuning
	// (slot 0 = AR_PD_Default, the weapon AI bots fire).
	Weapons.Reset();
	PDWeaponCatalog::BuildDefaultLoadout(Weapons);
}

void UPDWeaponComponent::EnsureCachedRefs()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!CachedCamera.IsValid())
	{
		if (UCameraComponent* Camera = Owner->FindComponentByClass<UCameraComponent>())
		{
			CachedCamera = Camera;
			HipFieldOfView = Camera->FieldOfView;
			CurrentFOV = HipFieldOfView;
		}
	}
	if (!CachedAudio.IsValid())
	{
		CachedAudio = Owner->FindComponentByClass<UPDAudioManagerComponent>();
	}
	if (!CachedHealth.IsValid())
	{
		CachedHealth = Owner->FindComponentByClass<UPDHealthComponent>();
	}
}

const FPDWeaponConfig& UPDWeaponComponent::GetConfig() const
{
	if (Weapons.IsValidIndex(CurrentWeaponIndex))
	{
		return Weapons[CurrentWeaponIndex];
	}
	if (Weapons.Num() > 0)
	{
		return Weapons[0];
	}
	return FallbackConfig;
}

UPDWeaponComponent::FPDWeaponRuntimeState* UPDWeaponComponent::GetRuntimeState()
{
	return RuntimeStates.IsValidIndex(CurrentWeaponIndex) ? &RuntimeStates[CurrentWeaponIndex] : nullptr;
}

APawn* UPDWeaponComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

AController* UPDWeaponComponent::GetOwnerController() const
{
	if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		return Pawn->GetController();
	}
	return GetOwner() ? GetOwner()->GetInstigatorController() : nullptr;
}

bool UPDWeaponComponent::IsOwnerDead() const
{
	return CachedHealth.IsValid() && CachedHealth->IsDead();
}

void UPDWeaponComponent::GetViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	if (const UCameraComponent* Camera = CachedCamera.Get())
	{
		OutLocation = Camera->GetComponentLocation();
		OutRotation = Camera->GetComponentRotation();
		return;
	}
	if (const AActor* Owner = GetOwner())
	{
		Owner->GetActorEyesViewPoint(OutLocation, OutRotation);
		return;
	}
	OutLocation = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
}

FVector UPDWeaponComponent::GetMuzzleLocation() const
{
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetViewPoint(ViewLocation, ViewRotation);
	return ViewLocation + ViewRotation.RotateVector(GetConfig().MuzzleOffset);
}

bool UPDWeaponComponent::IsHeadshotBoneName(const FName& BoneName)
{
	if (BoneName.IsNone())
	{
		return false;
	}
	return BoneName.ToString().StartsWith(TEXT("head"), ESearchCase::IgnoreCase);
}

// ------------------------------------------------------------------ Getters

bool UPDWeaponComponent::IsReloading() const
{
	return bIsReloading;
}

bool UPDWeaponComponent::IsAiming() const
{
	return bAiming;
}

bool UPDWeaponComponent::IsHolstered() const
{
	return bHolstered;
}

int32 UPDWeaponComponent::GetCurrentAmmo() const
{
	return RuntimeStates.IsValidIndex(CurrentWeaponIndex) ? RuntimeStates[CurrentWeaponIndex].CurrentAmmo : 0;
}

int32 UPDWeaponComponent::GetReserveAmmo() const
{
	return RuntimeStates.IsValidIndex(CurrentWeaponIndex) ? RuntimeStates[CurrentWeaponIndex].ReserveAmmo : 0;
}

int32 UPDWeaponComponent::GetMagazineSize() const
{
	return GetConfig().MagazineSize;
}

float UPDWeaponComponent::GetCurrentSpread() const
{
	const FPDWeaponConfig& Cfg = GetConfig();

	float Spread = Cfg.BaseSpreadDegrees + CurrentBloom;
	if (bSprinting)
	{
		Spread += Cfg.SprintSpreadPenalty;
	}
	if (bSliding)
	{
		Spread += Cfg.SlideSpreadPenalty;
	}
	if (bInAir)
	{
		Spread += Cfg.AirSpreadPenalty;
	}
	if (bAiming)
	{
		Spread *= Cfg.AdsSpreadMultiplier;
	}
	return FMath::Clamp(Spread, 0.f, FMath::Max(0.f, Cfg.MaxSpreadDegrees));
}

FName UPDWeaponComponent::GetCurrentWeaponId() const
{
	return GetConfig().WeaponId;
}

FString UPDWeaponComponent::GetCurrentWeaponName() const
{
	return GetConfig().DisplayName;
}

int32 UPDWeaponComponent::GetWeaponSlotIndex() const
{
	return CurrentWeaponIndex;
}

int32 UPDWeaponComponent::GetWeaponCount() const
{
	return Weapons.Num();
}

FVector2D UPDWeaponComponent::GetSwayOffset() const
{
	return SwayOffset;
}

float UPDWeaponComponent::GetAdsAlpha() const
{
	const FPDWeaponConfig& Cfg = GetConfig();
	const float Range = HipFieldOfView - Cfg.ADSFieldOfView;
	if (FMath::Abs(Range) <= KINDA_SMALL_NUMBER)
	{
		return bAiming ? 1.f : 0.f;
	}
	return FMath::Clamp((HipFieldOfView - CurrentFOV) / Range, 0.f, 1.f);
}

// ------------------------------------------------------------------ Fire control

void UPDWeaponComponent::SetHipFieldOfView(float NewHipFOV)
{
	HipFieldOfView = FMath::Clamp(NewHipFOV, 50.f, 130.f);
}

void UPDWeaponComponent::StartFire()
{
	if (bHolstered || IsOwnerDead() || bTriggerHeld)
	{
		return;
	}
	bTriggerHeld = true;
	BeginFireCycle();
}

void UPDWeaponComponent::StopFire()
{
	bTriggerHeld = false;
	BurstRemaining = 0;
	ClearFireTimer();
}

void UPDWeaponComponent::ClearFireTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FireTimerHandle);
	}
}

bool UPDWeaponComponent::CanFireNow() const
{
	const UWorld* World = GetWorld();
	if (!World || bIsReloading || bHolstered || IsOwnerDead())
	{
		return false;
	}
	if (GetCurrentAmmo() <= 0)
	{
		return false;
	}
	return (World->GetTimeSeconds() - LastFireTime) >= (GetConfig().GetFireInterval() - 0.0005f);
}

void UPDWeaponComponent::BeginFireCycle()
{
	UWorld* World = GetWorld();
	if (!World || bHolstered || IsOwnerDead() || bIsReloading)
	{
		return;
	}

	// Copy the config: FireShot / StartReloadInternal broadcast delegates that may change Weapons.
	const FPDWeaponConfig Cfg = GetConfig();
	if (GetCurrentAmmo() <= 0)
	{
		if (Cfg.bAutoReloadOnEmpty)
		{
			StartReloadInternal();
		}
		return;
	}

	if (Cfg.FireMode == EPDWeaponFireMode::SemiAuto)
	{
		if (CanFireNow())
		{
			FireShot();
		}
		return;
	}

	BurstRemaining = (Cfg.FireMode == EPDWeaponFireMode::Burst) ? FMath::Max(1, Cfg.BurstCount) : 1;

	if (CanFireNow())
	{
		FireShot();
		if (Cfg.FireMode == EPDWeaponFireMode::Burst)
		{
			--BurstRemaining;
		}
	}

	// FireShot may have started an auto reload or emptied the magazine; do not arm the loop timer then.
	if (bIsReloading || bHolstered || IsOwnerDead() || GetCurrentAmmo() <= 0)
	{
		return;
	}
	if (Cfg.FireMode == EPDWeaponFireMode::Burst && BurstRemaining <= 0)
	{
		return;
	}

	const float Interval = Cfg.GetFireInterval();
	World->GetTimerManager().SetTimer(FireTimerHandle, this, &UPDWeaponComponent::HandleFireTimer, Interval, true, Interval);
}

void UPDWeaponComponent::HandleFireTimer()
{
	if (!bTriggerHeld || bHolstered || IsOwnerDead() || bIsReloading)
	{
		ClearFireTimer();
		BurstRemaining = 0;
		return;
	}

	// Copy the config: FireShot and StartReloadInternal below broadcast delegates.
	const FPDWeaponConfig Cfg = GetConfig();
	if (Cfg.FireMode == EPDWeaponFireMode::Burst && BurstRemaining <= 0)
	{
		ClearFireTimer();
		return;
	}

	if (GetCurrentAmmo() <= 0)
	{
		ClearFireTimer();
		BurstRemaining = 0;
		if (Cfg.bAutoReloadOnEmpty)
		{
			StartReloadInternal();
		}
		return;
	}

	if (!CanFireNow())
	{
		return;
	}

	FireShot();

	if (Cfg.FireMode == EPDWeaponFireMode::Burst)
	{
		--BurstRemaining;
		if (BurstRemaining <= 0)
		{
			ClearFireTimer();
		}
	}

	if (bIsReloading || bHolstered || IsOwnerDead() || GetCurrentAmmo() <= 0)
	{
		ClearFireTimer();
		BurstRemaining = 0;
	}
}

void UPDWeaponComponent::FireShot()
{
	UWorld* World = GetWorld();
	FPDWeaponRuntimeState* State = GetRuntimeState();
	if (!World || !State || State->CurrentAmmo <= 0)
	{
		return;
	}

	// Copy the config: delegates broadcast below must not be able to invalidate a reference.
	const FPDWeaponConfig Cfg = GetConfig();
	const float Now = World->GetTimeSeconds();

	// Deterministic recoil: the curve sample is chosen by shot index, reset after a short pause.
	if ((Now - LastRecoilTime) > Cfg.RecoilResetTime)
	{
		ShotIndex = 0;
	}
	const float CurveT = (Cfg.MagazineSize > 1)
		? FMath::Clamp(static_cast<float>(ShotIndex) / static_cast<float>(Cfg.MagazineSize - 1), 0.f, 1.f)
		: 0.f;
	RecoilTargetPitch += Cfg.RecoilVertical.Sample(CurveT) * Cfg.RecoilVerticalKick;
	RecoilTargetYaw += Cfg.RecoilHorizontal.Sample(CurveT) * Cfg.RecoilHorizontalKick;
	LastRecoilTime = Now;
	LastFireTime = Now;
	++ShotIndex;

	// Developer mode: shots never consume ammo, so the magazine stays full and never auto-reloads.
	if (!bInfiniteAmmo)
	{
		--State->CurrentAmmo;
	}
	const int32 NewAmmo = State->CurrentAmmo;
	const int32 ReserveAmmo = State->ReserveAmmo;
	CurrentBloom = FMath::Min(CurrentBloom + Cfg.BloomPerShot, Cfg.MaxBloom);

	// Shot direction: view forward rotated inside the current spread cone.
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetViewPoint(ViewLocation, ViewRotation);
	const float HalfAngleRad = FMath::DegreesToRadians(GetCurrentSpread() * 0.5f);
	const FVector ShotDirection = SpreadStream.VRandCone(ViewRotation.Vector(), HalfAngleRad).GetSafeNormal();
	const FVector MuzzleLocation = ViewLocation + ViewRotation.RotateVector(Cfg.MuzzleOffset);

	if (UPDAudioManagerComponent* Audio = CachedAudio.Get())
	{
		const APawn* Pawn = GetOwnerPawn();
		const bool bFirstPerson = Pawn != nullptr && Pawn->IsPlayerControlled();
		Audio->PlayGunfire(MuzzleLocation, bFirstPerson, Cfg.SoundClass);
		Audio->PlayShellCasing(MuzzleLocation);
	}
	// Accuracy stat: one shot per trigger pull for the player weapon.
	if (const APawn* ShooterPawn = GetOwnerPawn())
	{
		if (ShooterPawn->IsPlayerControlled())
		{
			if (APDGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<APDGameMode>() : nullptr)
			{
				GameMode->NotifyPlayerShot();
			}
		}
	}

	// Visual FX: muzzle flash, ejected casing, then the travelling bullet(s).
	SpawnShotFX(Cfg, ViewLocation, ViewRotation, MuzzleLocation, ShotDirection);
	UE_LOG(LogPD, Verbose, TEXT("PDWeapon %s fired ammo=%d/%d speed=%.0f casing=%d"), *Cfg.WeaponId.ToString(), NewAmmo, ReserveAmmo, Cfg.BulletSpeed, Cfg.CasingLength > 0.1f ? 1 : 0);

	OnWeaponFired(MuzzleLocation);
	OnAmmoChanged.Broadcast(NewAmmo, ReserveAmmo);
	RecomputeSpreadAndBroadcast();

	// Every weapon fires real travelling bullets (APDBullet): the primary shot first, then the
	// shotgun pellets in a cone around it. One ammo round, one recoil kick, one bloom step, one
	// gunshot cue, one muzzle flash and one casing ejection per trigger pull.
	const bool bMultiPellet = Cfg.PelletCount > 1;
	SpawnBulletShot(Cfg, MuzzleLocation, ShotDirection, bMultiPellet);

	const int32 PelletCount = FMath::Clamp(Cfg.PelletCount, 1, 32);
	const float PelletHalfAngleRad = FMath::DegreesToRadians(FMath::Max(0.f, Cfg.PelletSpreadDegrees) * 0.5f);
	if (PelletCount > 1 && PelletHalfAngleRad > KINDA_SMALL_NUMBER)
	{
		for (int32 PelletIndex = 1; PelletIndex < PelletCount; ++PelletIndex)
		{
			// Deterministic via SpreadStream; each pellet is its own bullet with damage and hit markers.
			const FVector PelletDirection = SpreadStream.VRandCone(ShotDirection, PelletHalfAngleRad).GetSafeNormal();
			const float PelletOffAxisDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(PelletDirection, ShotDirection), -1.f, 1.f)));
			UE_LOG(LogPD, Verbose, TEXT("PDWeapon %s pellet %d/%d offAxis=%.2f deg (cone half-angle %.2f deg)"),
				*Cfg.WeaponId.ToString(), PelletIndex + 1, PelletCount, PelletOffAxisDeg, FMath::RadiansToDegrees(PelletHalfAngleRad));
			SpawnBulletShot(Cfg, MuzzleLocation, PelletDirection, true);
		}
	}

	// Re-fetch: delegate handlers broadcast above may have changed the weapon list.
	State = GetRuntimeState();
	if (!State || State->CurrentAmmo <= 0)
	{
		ClearFireTimer();
		BurstRemaining = 0;
		if (Cfg.bAutoReloadOnEmpty)
		{
			StartReloadInternal();
		}
	}
}

// ------------------------------------------------------------------ Ballistics

void UPDWeaponComponent::SpawnBulletShot(const FPDWeaponConfig& Cfg, const FVector& MuzzleLocation, const FVector& Direction, bool bPellet)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDBullet* Bullet = World->SpawnActor<APDBullet>(APDBullet::StaticClass(), MuzzleLocation, Direction.Rotation(), SpawnParams);
	if (!Bullet)
	{
		return;
	}

	FPDBulletParams Params;
	Params.Damage = Cfg.Damage;
	Params.FalloffStart = Cfg.DamageFalloffStart;
	Params.FalloffEnd = Cfg.DamageFalloffEnd;
	Params.MinDamageFraction = Cfg.MinDamageFraction;
	Params.ExplosionRadius = Cfg.ExplosionRadius;
	Params.ExplosionDamage = Cfg.ExplosionDamage;
	Params.Speed = FMath::Max(Cfg.BulletSpeed, 500.f);
	Params.MaxRange = Cfg.MaxRange;
	Params.GravityScale = Cfg.BulletGravity;
	Params.TracerScale = Cfg.TracerScale * (bPellet ? 0.75f : 1.f);
	Params.ImpactScale = Cfg.TracerScale * (bPellet ? 0.6f : 1.f);
	Params.TracerColor = FLinearColor(1.f, 0.72f, 0.30f, 1.f);
	Params.ImpactColor = Cfg.ExplosionRadius > 0.f ? FLinearColor(1.f, 0.55f, 0.18f, 1.f) : FLinearColor(1.f, 0.62f, 0.25f, 1.f);
	Bullet->InitializeBullet(Params, Direction, GetOwner(), GetOwnerController(), this);
}

void UPDWeaponComponent::SpawnShotFX(const FPDWeaponConfig& Cfg, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& MuzzleLocation, const FVector& ShotDirection)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Muzzle flash at the barrel tip.
	FPDFX::SpawnMuzzleFlash(World, MuzzleLocation, ShotDirection, Cfg.MuzzleFlashScale);

	// Shell casing out of the ejection port (not for rocket / grenade launchers with CasingLength 0).
	if (Cfg.CasingLength > 0.1f && Cfg.CasingRadius > 0.05f)
	{
		const FRotationMatrix ViewMatrix(ViewRotation);
		const FVector Right = ViewMatrix.GetUnitAxis(EAxis::Y);
		const FVector Up = ViewMatrix.GetUnitAxis(EAxis::Z);
		const FVector Forward = ViewRotation.Vector();

		FPDCasingParams Casing;
		Casing.Length = Cfg.CasingLength;
		Casing.Radius = Cfg.CasingRadius;
		Casing.Color = Cfg.CasingColor;

		const FVector EjectLocation = ViewLocation + ViewRotation.RotateVector(Cfg.EjectOffset);
		FVector EjectVelocity = Right * SpreadStream.FRandRange(150.f, 230.f)
			+ Up * SpreadStream.FRandRange(110.f, 175.f)
			+ Forward * SpreadStream.FRandRange(-45.f, 25.f);
		if (const APawn* OwnerPawn = GetOwnerPawn())
		{
			EjectVelocity += OwnerPawn->GetVelocity();
		}
		FPDFX::SpawnShellCasing(World, EjectLocation, EjectVelocity, Casing);
	}
}

void UPDWeaponComponent::NotifyProjectileHit(bool bHeadshot, bool bKilled, FVector ImpactPoint)
{
	OnHitConfirmed.Broadcast(bHeadshot, bKilled, ImpactPoint);

	if (bHeadshot)
	{
		if (UPDAudioManagerComponent* Audio = CachedAudio.Get())
		{
			Audio->PlayHeadshotChime(ImpactPoint);
		}
	}
}

// ------------------------------------------------------------------ Reload FSM

void UPDWeaponComponent::Reload()
{
	StartReloadInternal();
}

bool UPDWeaponComponent::StartReloadInternal()
{
	UWorld* World = GetWorld();
	if (!World || bIsReloading || bHolstered || IsOwnerDead())
	{
		return false;
	}
	// Developer mode: the magazine is always full, so reload is a no-op.
	if (bInfiniteAmmo)
	{
		return false;
	}

	// Copy the config: the broadcasts below run while this function would otherwise hold a reference.
	const FPDWeaponConfig Cfg = GetConfig();
	FPDWeaponRuntimeState* State = GetRuntimeState();
	if (!State || State->CurrentAmmo >= Cfg.MagazineSize || State->ReserveAmmo <= 0)
	{
		return false;
	}

	bIsReloading = true;
	BurstRemaining = 0;
	ClearFireTimer();

	World->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UPDWeaponComponent::HandleReloadFinished, FMath::Max(0.05f, Cfg.ReloadTime), false);

	if (UPDAudioManagerComponent* Audio = CachedAudio.Get())
	{
		const FVector OwnerLocation = GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
		Audio->PlayCue(EPDAudioCue::Reload, OwnerLocation);
	}

	OnReloadStarted();
	OnReloadStateChanged.Broadcast(true);
	RecomputeSpreadAndBroadcast();
	return true;
}

void UPDWeaponComponent::HandleReloadFinished()
{
	bIsReloading = false;

	// Copy the config: the broadcasts below may swap weapons or rebuild the config array.
	const FPDWeaponConfig Cfg = GetConfig();
	if (FPDWeaponRuntimeState* State = GetRuntimeState())
	{
		const int32 Needed = FMath::Max(0, Cfg.MagazineSize - State->CurrentAmmo);
		const int32 Taken = FMath::Min(Needed, State->ReserveAmmo);
		State->CurrentAmmo += Taken;
		State->ReserveAmmo -= Taken;
		OnAmmoChanged.Broadcast(State->CurrentAmmo, State->ReserveAmmo);
	}

	ShotIndex = 0;
	OnReloadFinished();
	OnReloadStateChanged.Broadcast(false);
	RecomputeSpreadAndBroadcast();

	// Full-auto and burst weapons resume firing when the trigger is still held.
	if (bTriggerHeld && !bHolstered && !IsOwnerDead() && Cfg.FireMode != EPDWeaponFireMode::SemiAuto)
	{
		BeginFireCycle();
	}
}

void UPDWeaponComponent::CancelReload()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReloadTimerHandle);
	}
	if (bIsReloading)
	{
		bIsReloading = false;
		BurstRemaining = 0;
		OnReloadStateChanged.Broadcast(false);
	}
}

// ------------------------------------------------------------------ Weapon switch / holster

void UPDWeaponComponent::NextWeapon()
{
	if (Weapons.Num() <= 1)
	{
		return;
	}
	EquipWeapon((CurrentWeaponIndex + 1) % Weapons.Num());
}

void UPDWeaponComponent::SelectWeaponSlot(int32 SlotIndex)
{
	if (!Weapons.IsValidIndex(SlotIndex) || SlotIndex == CurrentWeaponIndex)
	{
		return;
	}
	EquipWeapon(SlotIndex);
}

bool UPDWeaponComponent::SelectWeaponById(FName WeaponId)
{
	for (int32 i = 0; i < Weapons.Num(); ++i)
	{
		if (Weapons[i].WeaponId == WeaponId)
		{
			SelectWeaponSlot(i);
			return true;
		}
	}
	return false;
}

void UPDWeaponComponent::EquipWeapon(int32 NewIndex)
{
	if (!Weapons.IsValidIndex(NewIndex))
	{
		return;
	}

	CancelReload();
	StopFire();

	ShotIndex = 0;
	CurrentBloom = 0.f;

	CurrentWeaponIndex = NewIndex;

	// Only resizes if a Blueprint changed the weapon list at runtime (not expected in gameplay).
	if (RuntimeStates.Num() != Weapons.Num())
	{
		InitRuntimeStates();
	}

	// Copy the config: OnWeaponEquipped and the broadcasts below may change Weapons.
	const FPDWeaponConfig Cfg = GetConfig();
	OnWeaponEquipped(Cfg.WeaponId);
	UE_LOG(LogPD, Verbose, TEXT("PDWeapon equipped %s [%d/%d] ammo %d/%d"), *Cfg.DisplayName, CurrentWeaponIndex + 1, Weapons.Num(), GetCurrentAmmo(), GetReserveAmmo());
	// The first-person view model follows the weapon id every tick; log the layout so tests can confirm the gun changes.
	UE_LOG(LogPD, Verbose, TEXT("PDWeapon: view model changed to %d for %s"), UPDWeaponViewModel::GetWeaponIndexForId(Cfg.WeaponId), *Cfg.DisplayName);
	OnWeaponChanged.Broadcast(Cfg.WeaponId, GetCurrentAmmo(), GetReserveAmmo());
	OnAmmoChanged.Broadcast(GetCurrentAmmo(), GetReserveAmmo());
	RecomputeSpreadAndBroadcast();
}

void UPDWeaponComponent::RefillAllAmmo()
{
	if (Weapons.Num() == 0)
	{
		return;
	}
	// Only resizes if a Blueprint changed the weapon list at runtime (not expected in gameplay).
	if (RuntimeStates.Num() != Weapons.Num())
	{
		InitRuntimeStates();
	}
	for (int32 i = 0; i < Weapons.Num(); ++i)
	{
		RuntimeStates[i].ReserveAmmo = FMath::Max(0, Weapons[i].ReserveAmmo);
	}
	UE_LOG(LogPD, Verbose, TEXT("PDWeapon: ammo refilled for %d weapons"), Weapons.Num());
	OnAmmoChanged.Broadcast(GetCurrentAmmo(), GetReserveAmmo());
}

void UPDWeaponComponent::SetInfiniteAmmo(bool bNewInfinite)
{
	if (bInfiniteAmmo != bNewInfinite)
	{
		bInfiniteAmmo = bNewInfinite;
		if (bInfiniteAmmo)
		{
			// Stop a running reload and refill every magazine and reserve so all weapons are ready.
			CancelReload();
			// Only resizes if a Blueprint changed the weapon list at runtime (not expected in gameplay).
			if (RuntimeStates.Num() != Weapons.Num())
			{
				InitRuntimeStates();
			}
			for (int32 i = 0; i < Weapons.Num(); ++i)
			{
				RuntimeStates[i].CurrentAmmo = FMath::Max(0, Weapons[i].MagazineSize);
				RuntimeStates[i].ReserveAmmo = FMath::Max(RuntimeStates[i].ReserveAmmo, FMath::Max(0, Weapons[i].ReserveAmmo));
			}
		}
		OnAmmoChanged.Broadcast(GetCurrentAmmo(), GetReserveAmmo());
	}
	UE_LOG(LogPD, Log, TEXT("PDWeapon: infinite ammo=%d"), bInfiniteAmmo ? 1 : 0);
}

bool UPDWeaponComponent::IsInfiniteAmmo() const
{
	return bInfiniteAmmo;
}

void UPDWeaponComponent::SetHolstered(bool bInHolstered)
{
	if (bHolstered == bInHolstered)
	{
		return;
	}
	bHolstered = bInHolstered;

	if (bHolstered)
	{
		bTriggerHeld = false;
		BurstRemaining = 0;
		ClearFireTimer();
		CancelReload();

		if (bAiming)
		{
			bAiming = false;
			OnAdsStateChanged.Broadcast(false);
		}
		RecomputeSpreadAndBroadcast();
	}
}

// ------------------------------------------------------------------ ADS

void UPDWeaponComponent::StartAim()
{
	if (bAiming || bHolstered || IsOwnerDead())
	{
		return;
	}
	bAiming = true;
	OnAdsStateChanged.Broadcast(true);
	RecomputeSpreadAndBroadcast();
}

void UPDWeaponComponent::StopAim()
{
	if (!bAiming)
	{
		return;
	}
	bAiming = false;
	OnAdsStateChanged.Broadcast(false);
	RecomputeSpreadAndBroadcast();
}

// ------------------------------------------------------------------ Spread

void UPDWeaponComponent::NotifyMovementStateChanged(bool bInSprinting, bool bInSliding, bool bIsInAir)
{
	if (bSprinting == bInSprinting && bSliding == bInSliding && bInAir == bIsInAir)
	{
		return;
	}
	bSprinting = bInSprinting;
	bSliding = bInSliding;
	bInAir = bIsInAir;
	RecomputeSpreadAndBroadcast();
}

void UPDWeaponComponent::RecomputeSpreadAndBroadcast()
{
	const float NewSpread = GetCurrentSpread();
	if (FMath::Abs(NewSpread - LastBroadcastSpread) > 0.02f)
	{
		LastBroadcastSpread = NewSpread;
		OnSpreadChanged.Broadcast(NewSpread);
	}
}

// ------------------------------------------------------------------ Per-frame feel (no allocation)

void UPDWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (const AController* OwnerController = GetOwnerController(); OwnerController != nullptr && !OwnerController->IsPlayerController())
	{
		// Non-player pawns (AI bots) never need the feel tick.
		SetComponentTickEnabled(false);
		return;
	}

	if (!GetOwner() || DeltaTime <= 0.f)
	{
		return;
	}

	EnsureCachedRefs();

	const FPDWeaponConfig& Cfg = GetConfig();

	UpdateCameraADS(DeltaTime, Cfg);
	UpdateSway(DeltaTime, Cfg);
	UpdateRecoil(DeltaTime, Cfg);

	// Bloom recovers to zero; broadcast only when the value actually moved.
	if (CurrentBloom > 0.f)
	{
		CurrentBloom = FMath::Max(0.f, CurrentBloom - Cfg.BloomRecoveryPerSecond * DeltaTime);
		RecomputeSpreadAndBroadcast();
	}
}

void UPDWeaponComponent::UpdateCameraADS(float DeltaTime, const FPDWeaponConfig& Cfg)
{
	UCameraComponent* Camera = CachedCamera.Get();
	if (!Camera)
	{
		return;
	}

	const float TargetFOV = bAiming ? Cfg.ADSFieldOfView : HipFieldOfView;
	if (!FMath::IsNearlyEqual(CurrentFOV, TargetFOV, 0.01f))
	{
		CurrentFOV = FMath::FInterpTo(CurrentFOV, TargetFOV, DeltaTime, FMath::Max(0.01f, Cfg.ADSInterpSpeed));
	}
	if (!FMath::IsNearlyEqual(Camera->FieldOfView, CurrentFOV, 0.001f))
	{
		Camera->SetFieldOfView(CurrentFOV);
	}
}

void UPDWeaponComponent::UpdateSway(float DeltaTime, const FPDWeaponConfig& Cfg)
{
	AController* Controller = GetOwnerController();
	if (!Controller)
	{
		return;
	}

	// Player look rotation = control rotation minus the recoil offset applied on previous frames.
	const FRotator Control = Controller->GetControlRotation();
	const float LookPitch = Control.Pitch - RecoilCurrentPitch;
	const float LookYaw = Control.Yaw - RecoilCurrentYaw;

	if (!bHasLookBaseline)
	{
		LastLookPitch = LookPitch;
		LastLookYaw = LookYaw;
		bHasLookBaseline = true;
	}

	// Angular look velocity this frame (deg/s), clamped against teleports and hitches.
	const float YawVelocity = FMath::Clamp(FMath::FindDeltaAngleDegrees(LastLookYaw, LookYaw) / DeltaTime, -1080.f, 1080.f);
	const float PitchVelocity = FMath::Clamp((LookPitch - LastLookPitch) / DeltaTime, -1080.f, 1080.f);
	LastLookPitch = LookPitch;
	LastLookYaw = LookYaw;

	const float AdsScale = bAiming ? Cfg.SwayAdsMultiplier : 1.f;
	SwayTarget.X = FMath::Clamp(-YawVelocity * Cfg.SwayLookScale, -Cfg.SwayMaxAngle, Cfg.SwayMaxAngle) * AdsScale;
	SwayTarget.Y = FMath::Clamp(-PitchVelocity * Cfg.SwayLookScale, -Cfg.SwayMaxAngle, Cfg.SwayMaxAngle) * AdsScale;

	// Spring-damper: a = -k * (x - target) - c * v, integrated with fixed sub-steps.
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime * 60.f), 1, 4);
	const float H = DeltaTime / static_cast<float>(Steps);
	for (int32 i = 0; i < Steps; ++i)
	{
		SwayVelocity += (-Cfg.SwayStiffness * (SwayOffset - SwayTarget) - Cfg.SwayDamping * SwayVelocity) * H;
		SwayOffset += SwayVelocity * H;
	}
	SwayOffset.X = FMath::Clamp(static_cast<float>(SwayOffset.X), -Cfg.SwayMaxAngle, Cfg.SwayMaxAngle);
	SwayOffset.Y = FMath::Clamp(static_cast<float>(SwayOffset.Y), -Cfg.SwayMaxAngle, Cfg.SwayMaxAngle);
}

void UPDWeaponComponent::UpdateRecoil(float DeltaTime, const FPDWeaponConfig& Cfg)
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	// Recover the target toward zero after the recovery delay, then let the camera follow it back.
	if ((Now - LastRecoilTime) > Cfg.RecoilRecoveryDelay)
	{
		RecoilTargetPitch = FMath::FInterpTo(RecoilTargetPitch, 0.f, DeltaTime, Cfg.RecoilRecoverySpeed);
		RecoilTargetYaw = FMath::FInterpTo(RecoilTargetYaw, 0.f, DeltaTime, Cfg.RecoilRecoverySpeed);
	}
	RecoilCurrentPitch = FMath::FInterpTo(RecoilCurrentPitch, RecoilTargetPitch, DeltaTime, Cfg.RecoilRiseSpeed);
	RecoilCurrentYaw = FMath::FInterpTo(RecoilCurrentYaw, RecoilTargetYaw, DeltaTime, Cfg.RecoilRiseSpeed);

	const float DeltaPitch = RecoilCurrentPitch - AppliedRecoilPitch;
	const float DeltaYaw = RecoilCurrentYaw - AppliedRecoilYaw;
	AppliedRecoilPitch = RecoilCurrentPitch;
	AppliedRecoilYaw = RecoilCurrentYaw;

	if (FMath::Abs(DeltaPitch) <= KINDA_SMALL_NUMBER && FMath::Abs(DeltaYaw) <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	if (AController* Controller = GetOwnerController())
	{
		FRotator Control = Controller->GetControlRotation();
		Control.Pitch = FRotator::NormalizeAxis(Control.Pitch + DeltaPitch);
		Control.Yaw += DeltaYaw;
		Controller->SetControlRotation(Control);
	}
}
