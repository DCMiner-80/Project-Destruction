#include "Weapons/PDProjectile.h"

#include "Combat/PDHealthComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Weapons/PDWeaponComponent.h"

APDProjectile::APDProjectile()
{
	// Only live projectiles tick. Each tick does one trace and no allocation.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(CollisionRadius);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CollisionSphere->SetGenerateOverlapEvents(false);
	CollisionSphere->SetCanEverAffectNavigation(false);
	SetRootComponent(CollisionSphere);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionSphere;
	ProjectileMovement->bSweepCollision = false;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bInitialVelocityInLocalSpace = false;
	ProjectileMovement->ProjectileGravityScale = 0.f;
	ProjectileMovement->InitialSpeed = 0.f;
	ProjectileMovement->MaxSpeed = 0.f;

	InitialLifeSpan = 5.f;
}

void APDProjectile::InitializeProjectile(float InDamage, const FVector& InDirection, float InSpeed, float InMaxRange, AActor* InShooter, AController* InInstigator, UPDWeaponComponent* InOwningWeapon)
{
	Damage = FMath::Max(0.f, InDamage);
	MaxRange = FMath::Max(1.f, InMaxRange);
	TravelledDistance = 0.f;
	Shooter = InShooter;
	InstigatorController = InInstigator;
	OwningWeapon = InOwningWeapon;
	LastTracedLocation = GetActorLocation();

	const float SafeSpeed = FMath::Max(InSpeed, 1.f);
	const FVector Direction = InDirection.GetSafeNormal();

	if (ProjectileMovement)
	{
		ProjectileMovement->MaxSpeed = SafeSpeed;
		ProjectileMovement->Velocity = Direction * SafeSpeed;
		ProjectileMovement->SetComponentTickEnabled(true);
		ProjectileMovement->Activate(true);
	}

	// Lifetime covers range travel plus a small margin.
	SetLifeSpan(FMath::Clamp((MaxRange / SafeSpeed) + 0.5f, 0.5f, 10.f));
}

void APDProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || DeltaSeconds <= 0.f)
	{
		return;
	}

	const FVector Current = GetActorLocation();
	const float StepSq = static_cast<float>(FVector::DistSquared(Current, LastTracedLocation));
	if (StepSq < 1.f)
	{
		// The movement component has not advanced yet this frame.
		return;
	}

	if (TravelledDistance + FMath::Sqrt(StepSq) >= MaxRange)
	{
		// Trace only the remaining range segment, then expire.
		const FVector ToEnd = FMath::Lerp(LastTracedLocation, Current, FMath::Clamp((MaxRange - TravelledDistance) / FMath::Sqrt(StepSq), 0.f, 1.f));
		if (!ProcessSweep(LastTracedLocation, ToEnd))
		{
			Destroy();
		}
		return;
	}

	const bool bHit = ProcessSweep(LastTracedLocation, Current);
	if (!bHit)
	{
		TravelledDistance += FMath::Sqrt(StepSq);
		LastTracedLocation = Current;
	}
}

bool APDProjectile::ProcessSweep(const FVector& From, const FVector& To)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// Ignore the shooter through the constructor (single actor, no extra ignore-list add). The
	// projectile itself has collision disabled, so the trace cannot hit its own sphere.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDProjectileSweep), false, Shooter.Get());

	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, From, To, PDChannels::WeaponTrace, Params))
	{
		return false;
	}

	AActor* HitActor = Hit.GetActor();
	if (!HitActor)
	{
		return false;
	}

	const FVector TravelDirection = (To - From).GetSafeNormal();
	const bool bHeadshot = UPDWeaponComponent::IsHeadshotBoneName(Hit.BoneName);
	const UPDHealthComponent* Health = HitActor->FindComponentByClass<UPDHealthComponent>();
	const bool bWasAlive = Health != nullptr && !Health->IsDead();

	UGameplayStatics::ApplyPointDamage(HitActor, Damage, TravelDirection, Hit, InstigatorController.Get(), Shooter.Get(), UDamageType::StaticClass());

	// Same impact hook as hitscan shots, for every projectile hit (targets and world surfaces).
	if (UPDWeaponComponent* ImpactWeapon = OwningWeapon.Get())
	{
		ImpactWeapon->OnShotImpact(Hit.ImpactPoint, Hit.ImpactNormal, bHeadshot);
	}

	// ApplyPointDamage and OnShotImpact may destroy the target or the shooter: read health only after both, with IsValid.
	const UPDHealthComponent* PostHitHealth = IsValid(HitActor) ? HitActor->FindComponentByClass<UPDHealthComponent>() : nullptr;
	if (PostHitHealth != nullptr)
	{
		// Hit markers only for damageable targets; a kill needs the target to have been alive before the hit.
		const bool bKilled = bWasAlive && PostHitHealth->IsDead();
		if (UPDWeaponComponent* Weapon = OwningWeapon.Get())
		{
			Weapon->NotifyProjectileHit(bHeadshot, bKilled, Hit.ImpactPoint);
		}
	}

	Destroy();
	return true;
}
