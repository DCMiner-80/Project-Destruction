#include "FX/PDBullet.h"

#include "Audio/PDAudioManagerComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/PDFX.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "Vehicles/PDVehicle.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	/** Small destructible props (bounds extent <= this) take gunfire damage; bigger structures do not. */
	constexpr float PropGunfireMaxExtent = 180.f;

	/** Number of bullet hits that break one small destructible prop. */
	constexpr int32 PropGunfireHitsToBreak = 8;

	/** Short zone name for hit logs. */
	const TCHAR* ZoneName(EPDHitZone Zone)
	{
		switch (Zone)
		{
		case EPDHitZone::Head: return TEXT("head");
		case EPDHitZone::Torso: return TEXT("torso");
		case EPDHitZone::Limb: return TEXT("limb");
		default: return TEXT("none");
		}
	}
}

APDBullet::APDBullet()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	TracerComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tracer"));
	TracerComp->SetupAttachment(Root);
	TracerComp->SetMobility(EComponentMobility::Movable);
	TracerComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TracerComp->SetGenerateOverlapEvents(false);
	TracerComp->SetCastShadow(false);
	TracerComp->bReceivesDecals = false;
	TracerComp->SetCanEverAffectNavigation(false);
}

void APDBullet::InitializeBullet(const FPDBulletParams& InParams, const FVector& InDirection, AActor* InShooter, AController* InInstigator, UPDWeaponComponent* InOwningWeapon)
{
	Params = InParams;
	Shooter = InShooter;
	InstigatorController = InInstigator;
	OwningWeapon = InOwningWeapon;

	const FVector Direction = InDirection.GetSafeNormal();
	const float SafeSpeed = FMath::Max(Params.Speed, 1.f);
	Velocity = Direction * SafeSpeed;
	StartLocation = GetActorLocation();
	Travelled = 0.f;

	if (const UWorld* World = GetWorld())
	{
		StartTime = World->GetTimeSeconds();
	}

	SetActorRotation(Direction.Rotation());

	// Tracer: a stretched additive cube along the flight axis (+X).
	if (TracerComp)
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			TracerComp->SetStaticMesh(Cube);
		}
		const float S = FMath::Clamp(Params.TracerScale, 0.2f, 6.f);
		const float Thickness = FMath::Max(2.2f, 4.2f * S);
		// Faster rounds draw a longer streak (pistol ~0.8x, rifle ~1.5x, sniper ~1.8x of the base length).
		const float SpeedFactor = FMath::Clamp(SafeSpeed / 30000.f, 0.7f, 1.8f);
		const float Length = FMath::Max(45.f, 210.f * S * SpeedFactor);
		TracerComp->SetRelativeScale3D(FVector(Length / 100.f, Thickness / 100.f, Thickness / 100.f));
		TracerComp->SetRelativeLocation(FVector(-Length * 0.35f, 0.f, 0.f));
		if (UMaterialInstanceDynamic* MID = FPDFX::MakeFXMID(this, true, Params.TracerColor, 14.f, 1.f))
		{
			TracerMID = MID;
			TracerComp->SetMaterial(0, MID);
		}
	}

	SetLifeSpan(FMath::Clamp(Params.MaxRange / SafeSpeed + 1.f, 0.5f, 12.f));
}

void APDBullet::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || DeltaSeconds <= 0.f)
	{
		return;
	}

	if (Params.GravityScale > 0.f)
	{
		Velocity.Z -= 980.f * Params.GravityScale * DeltaSeconds;
	}

	const FVector Current = GetActorLocation();
	const float Speed = FMath::Max(Velocity.Size(), 1.f);
	const FVector Direction = Velocity / Speed;
	const float Step = Speed * DeltaSeconds;
	const float Remaining = Params.MaxRange - Travelled;
	if (Remaining <= 0.f)
	{
		Destroy();
		return;
	}

	const bool bRangeEnds = Step >= Remaining;
	const FVector Next = Current + Direction * (bRangeEnds ? Remaining : Step);

	SetActorRotation((Params.GravityScale > 0.f) ? Velocity.Rotation() : Direction.Rotation());

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PDBullet), false, Shooter.Get());
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Current, Next, PDChannels::WeaponTrace, QueryParams))
	{
		HandleHit(Hit);
		return;
	}

	SetActorLocation(Next);
	Travelled += FVector::Dist(Current, Next);
	if (bRangeEnds)
	{
		Destroy();
	}
}

void APDBullet::HandleHit(const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		Destroy();
		return;
	}
	AActor* HitActor = Hit.GetActor();
	if (!HitActor)
	{
		Destroy();
		return;
	}

	if (Params.ExplosionRadius > 0.f)
	{
		HandleExplosiveHit(Hit);
		return;
	}

	const FVector TravelDirection = Velocity.GetSafeNormal();
	const float FlightTime = World->GetTimeSeconds() - StartTime;
	const float Distance = FVector::Dist(StartLocation, Hit.ImpactPoint);

	const UPDHealthComponent* Health = HitActor->FindComponentByClass<UPDHealthComponent>();
	const bool bPawnTarget = Health != nullptr;
	const bool bWasAlive = Health != nullptr && !Health->IsDead();

	// Hit zone: named skeleton bone first, then the impact height on the target (procedural bots
	// have no skeleton, so a shot above the shoulders is a head hit and a low shot is a limb hit).
	const EPDHitZone HitZone = bPawnTarget ? UPDHealthComponent::ClassifyHitZone(Hit.BoneName, Hit.ImpactPoint, HitActor) : EPDHitZone::None;
	const bool bHeadshot = HitZone == EPDHitZone::Head;

	// Bullet energy loss: full damage up to FalloffStart, then a linear drop to MinDamageFraction at FalloffEnd.
	float Falloff = 1.f;
	if (Params.FalloffEnd > Params.FalloffStart)
	{
		const float FalloffAlpha = FMath::Clamp((Distance - Params.FalloffStart) / (Params.FalloffEnd - Params.FalloffStart), 0.f, 1.f);
		Falloff = FMath::Lerp(1.f, FMath::Clamp(Params.MinDamageFraction, 0.f, 1.f), FalloffAlpha);
	}
	const float FinalDamage = Params.Damage * Falloff;

	// Bots never hurt each other: a bullet fired by a bot ignores hits on other non-player pawns.
	const APawn* ShooterPawn = Cast<APawn>(Shooter.Get());
	const APawn* HitPawn = Cast<APawn>(HitActor);
	const bool bFriendlyPawn = ShooterPawn != nullptr && !ShooterPawn->IsPlayerControlled()
		&& HitPawn != nullptr && !HitPawn->IsPlayerControlled();
	if (!bFriendlyPawn)
	{
		UGameplayStatics::ApplyPointDamage(HitActor, FinalDamage, TravelDirection, Hit, InstigatorController.Get(), Shooter.Get(), UDamageType::StaticClass());
	}
	else
	{
		UE_LOG(LogPD, Verbose, TEXT("PDBullet: %s bullet ignored friendly pawn %s."), *GetNameSafe(ShooterPawn), *HitPawn->GetName());
	}

	const float ImpactScale = Params.ImpactScale;
	// Surface kind: vehicles give metal sparks, small destructible props give wood dust, everything else concrete.
	EPDHitSurface Surface = EPDHitSurface::Concrete;
	if (!bPawnTarget && IsValid(HitActor))
	{
		if (HitActor->IsA(APDVehicle::StaticClass()))
		{
			Surface = EPDHitSurface::Metal;
		}
		else if (HitActor->ActorHasTag(FName(TEXT("PDDestructible"))))
		{
			// Only small props are wood: big destructible buildings and structures stay concrete.
			FVector PropOrigin = FVector::ZeroVector;
			FVector PropExtent = FVector::ZeroVector;
			HitActor->GetActorBounds(false, PropOrigin, PropExtent);
			if (PropExtent.Size() <= PropGunfireMaxExtent)
			{
				Surface = EPDHitSurface::Wood;
			}
		}
	}
	FPDFX::SpawnImpact(World, Hit.ImpactPoint, Hit.ImpactNormal, bPawnTarget ? FLinearColor(0.75f, 0.06f, 0.04f, 1.f) : Params.ImpactColor, ImpactScale, !bPawnTarget, Surface, TravelDirection);
	// Impact sound through the shooter's audio manager: body hit or wall hit.
	if (const APDCharacter* ShooterChar = Cast<APDCharacter>(Shooter.Get()))
	{
		if (UPDAudioManagerComponent* Audio = ShooterChar->GetAudioManager())
		{
			Audio->PlayCue(bPawnTarget ? EPDAudioCue::ImpactFlesh : EPDAudioCue::ImpactWall, Hit.ImpactPoint, 1.f, 1.f);
		}
	}

	// Saved now so logs never read the actor after it may be destroyed below.
	const FString HitName = HitActor ? HitActor->GetName() : FString();

	// Gunfire damage to small destructible props: every 8th bullet on the same prop breaks it.
	if (!bPawnTarget && IsValid(HitActor) && HitActor->ActorHasTag(FName(TEXT("PDDestructible"))))
	{
		FVector PropBoundsOrigin = FVector::ZeroVector;
		FVector PropBoundsExtent = FVector::ZeroVector;
		HitActor->GetActorBounds(false, PropBoundsOrigin, PropBoundsExtent);
		if (PropBoundsExtent.Size() <= PropGunfireMaxExtent)
		{
			static TMap<TWeakObjectPtr<AActor>, int32> PropGunfireHits;
			if (PropGunfireHits.Num() > 512)
			{
				for (auto It = PropGunfireHits.CreateIterator(); It; ++It)
				{
					if (!It.Key().IsValid())
					{
						It.RemoveCurrent();
					}
				}
			}
			const TWeakObjectPtr<AActor> PropKey(HitActor);
			int32& PropHits = PropGunfireHits.FindOrAdd(PropKey);
			++PropHits;
			if (PropHits >= PropGunfireHitsToBreak)
			{
				const FString PropName = HitActor->GetName();
				PropGunfireHits.Remove(PropKey);
				HitActor->Destroy();
				FPDFX::SpawnDebris(World, Hit.ImpactPoint, -TravelDirection, 120.f, 3, 12.f);
				UE_LOG(LogPD, Verbose, TEXT("PDBullet: prop %s destroyed by gunfire after %d hits"), *PropName, PropGunfireHitsToBreak);
			}
		}
	}

	if (UPDWeaponComponent* Weapon = OwningWeapon.Get())
	{
		if (IsValid(HitActor))
		{
			Weapon->OnShotImpact(Hit.ImpactPoint, Hit.ImpactNormal, bHeadshot);
		}
		const UPDHealthComponent* PostHealth = IsValid(HitActor) ? HitActor->FindComponentByClass<UPDHealthComponent>() : nullptr;
		if (PostHealth != nullptr)
		{
			const bool bKilled = bWasAlive && PostHealth->IsDead();
			Weapon->NotifyProjectileHit(bHeadshot, bKilled, Hit.ImpactPoint);
			// Accuracy: a player bullet that hit a pawn counts as a hit.
			if (bPawnTarget && ShooterPawn != nullptr && ShooterPawn->IsPlayerControlled())
			{
				if (APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>())
				{
					GameMode->NotifyPlayerShotHit();
				}
			}
		}
	}

	UE_LOG(LogPD, Verbose, TEXT("PDBullet: hit %s at (%.0f,%.0f,%.0f) dist=%.0fcm flight=%.3fs headshot=%d pawn=%d zone=%s falloff=%.2f dmg=%.1f"),
		*HitName, Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Distance, FlightTime, bHeadshot ? 1 : 0, bPawnTarget ? 1 : 0, ZoneName(HitZone), Falloff, FinalDamage);

	Destroy();
}

void APDBullet::HandleExplosiveHit(const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	AActor* HitActor = Hit.GetActor();
	if (!World || !HitActor)
	{
		Destroy();
		return;
	}

	const float Radius = FMath::Max(1.f, Params.ExplosionRadius);
	int32 DamagedPawns = 0;
	int32 KilledPawns = 0;
	const FVector ExplosionPoint = Hit.ImpactPoint;

	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Pawn = *It;
		if (!Pawn || Pawn == Shooter.Get())
		{
			continue;
		}
		UPDHealthComponent* PawnHealth = Pawn->FindComponentByClass<UPDHealthComponent>();
		if (!PawnHealth || PawnHealth->IsDead())
		{
			continue;
		}
		const float Dist = FVector::Dist(Pawn->GetActorLocation(), ExplosionPoint);
		if (Dist > Radius)
		{
			continue;
		}
		const float Falloff = FMath::Lerp(1.f, 0.15f, FMath::Clamp(Dist / Radius, 0.f, 1.f));
		PawnHealth->ApplyDirectDamage(Params.ExplosionDamage * Falloff, ExplosionPoint, Shooter.Get());
		++DamagedPawns;
		if (IsValid(Pawn))
		{
			const UPDHealthComponent* PostHealth = Pawn->FindComponentByClass<UPDHealthComponent>();
			if (PostHealth && PostHealth->IsDead())
			{
				++KilledPawns;
			}
		}
	}

	// Budgeted destruction: the pump removes the queued props over several frames.
	const int32 DestroyedProps = FPDFX::QueueDestructiblesInRadius(World, ExplosionPoint, Radius, 300.f, Shooter.Get());
	// Explosive rounds also hurt vehicles and feed the destruction score.
	APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
	const int32 DamagedVehicles = GameMode ? GameMode->DamageVehiclesInRadius(ExplosionPoint, Radius, Params.ExplosionDamage * 0.75f, Shooter.Get()) : 0;
	if (GameMode != nullptr)
	{
		// Destroyed vehicles report themselves from DestroyVehicle; only props are scored here.
		GameMode->NotifyDestruction(DestroyedProps, 0, ExplosionPoint);
	}
	FPDFX::SpawnExplosion(World, ExplosionPoint + Hit.ImpactNormal * 20.f, Radius, Params.ImpactColor);
	FPDFX::ShakeLocalPlayers(World, ExplosionPoint, Radius * 2.2f, 5.f);

	if (UPDWeaponComponent* Weapon = OwningWeapon.Get())
	{
		const bool bHeadshot = UPDWeaponComponent::IsHeadshotBoneName(Hit.BoneName);
		Weapon->OnShotImpact(Hit.ImpactPoint, Hit.ImpactNormal, bHeadshot);
	}

	const float FlightTime = World->GetTimeSeconds() - StartTime;
	UE_LOG(LogPD, Log, TEXT("PDBullet: explosive hit on %s at (%.0f,%.0f,%.0f) radius=%.0f damaged=%d killed=%d props=%d vehicles=%d flight=%.3fs"),
		*HitActor->GetName(), ExplosionPoint.X, ExplosionPoint.Y, ExplosionPoint.Z, Radius, DamagedPawns, KilledPawns, DestroyedProps, DamagedVehicles, FlightTime);

	Destroy();
}
