#include "Combat/PDThrowable.h"

#include "Combat/PDHealthComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/PDFX.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PDCoreTypes.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "TimerManager.h"

namespace
{
	constexpr float ThrowGravity = 980.f;
	constexpr float FragFuseSeconds = 2.6f;
	constexpr float StickyFuseSeconds = 6.0f;
	constexpr float FragRadius = 650.f;
	constexpr float FragDamage = 180.f;
	constexpr float StickyRadius = 750.f;
	constexpr float StickyDamage = 280.f;
	constexpr float FragRestitution = 0.38f;
	constexpr float FragTangentialDamping = 0.62f;
	constexpr float FragRestSpeed = 110.f;
	constexpr float PropDestroyMaxExtent = 300.f;
	constexpr float ThrowableFallbackLife = 15.f;

	const TCHAR* const ThrowSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const ThrowCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const ThrowCylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
}

APDThrowable::APDThrowable()
{
	// Ticks only while flying; resting frags and stuck mines are driven by timers.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	CapMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cap"));
	LightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Light"));

	UStaticMeshComponent* CompList[3] = { BodyMesh, CapMesh, LightMesh };
	for (UStaticMeshComponent* Comp : CompList)
	{
		Comp->SetupAttachment(Root);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(false);
		Comp->bReceivesDecals = false;
		Comp->SetCanEverAffectNavigation(false);
	}
}

void APDThrowable::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FuseTimerHandle);
		World->GetTimerManager().ClearTimer(BlinkTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

APDThrowable* APDThrowable::SpawnThrowable(UWorld* World, EPDThrowableKind InKind, const FVector& InLocation, const FVector& InVelocity, AActor* InThrower, AController* InInstigator)
{
	if (World == nullptr)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDThrowable* Throwable = World->SpawnActor<APDThrowable>(APDThrowable::StaticClass(), FTransform(InLocation), SpawnParams);
	if (Throwable == nullptr)
	{
		return nullptr;
	}

	Throwable->Kind = InKind;
	Throwable->Velocity = InVelocity;
	Throwable->Thrower = InThrower;
	Throwable->InstigatorController = InInstigator;
	Throwable->AngularVelocity = FRandomStream(static_cast<int32>(GetTypeHash(FMath::RoundToInt(InLocation.X) + FMath::RoundToInt(InLocation.Y) * 31))).VRand() * 300.f;
	Throwable->BuildVisuals();
	Throwable->SetLifeSpan(ThrowableFallbackLife);

	const TCHAR* KindName = (InKind == EPDThrowableKind::FragGrenade) ? TEXT("frag") : TEXT("sticky_mine");
	// FuseTime is the full fuse handed to ArmFuse later: frags arm now, sticky mines arm when they stick.
	Throwable->FuseTime = (InKind == EPDThrowableKind::FragGrenade) ? FragFuseSeconds : StickyFuseSeconds;
	if (InKind == EPDThrowableKind::FragGrenade)
	{
		Throwable->ArmFuse(FragFuseSeconds);
	}
	UE_LOG(LogPD, Log, TEXT("PDThrowable: %s spawned at (%.0f,%.0f,%.0f) vel=(%.0f,%.0f,%.0f) fuse=%.1fs"),
		KindName, InLocation.X, InLocation.Y, InLocation.Z, InVelocity.X, InVelocity.Y, InVelocity.Z,
		(InKind == EPDThrowableKind::FragGrenade) ? FragFuseSeconds : StickyFuseSeconds);
	return Throwable;
}

void APDThrowable::BuildVisuals()
{
	if (bVisualsBuilt || !BodyMesh || !CapMesh || !LightMesh)
	{
		return;
	}
	bVisualsBuilt = true;

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, ThrowSpherePath);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, ThrowCubePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, ThrowCylinderPath);

	if (Kind == EPDThrowableKind::FragGrenade)
	{
		HalfThickness = 5.6f;
		if (Sphere)
		{
			BodyMesh->SetStaticMesh(Sphere);
		}
		BodyMesh->SetRelativeScale3D(FVector(0.105f));                 // ~10.5 cm olive body
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		if (UMaterialInstanceDynamic* BodyMID = FPDFX::MakeBasicMID(this, FLinearColor(0.045f, 0.065f, 0.03f, 1.f), 0.62f))
		{
			MIDs.Add(BodyMID);
			BodyMesh->SetMaterial(0, BodyMID);
		}
		if (Cylinder)
		{
			CapMesh->SetStaticMesh(Cylinder);
		}
		CapMesh->SetRelativeScale3D(FVector(0.032f, 0.032f, 0.05f));   // fuse cap
		CapMesh->SetRelativeLocation(FVector(0.f, 0.f, 5.8f));
		if (UMaterialInstanceDynamic* CapMID = FPDFX::MakeBasicMID(this, FLinearColor(0.22f, 0.22f, 0.24f, 1.f), 0.35f))
		{
			MIDs.Add(CapMID);
			CapMesh->SetMaterial(0, CapMID);
		}
		LightMesh->SetVisibility(false);
	}
	else
	{
		HalfThickness = 3.2f;
		if (Cube)
		{
			BodyMesh->SetStaticMesh(Cube);
		}
		BodyMesh->SetRelativeScale3D(FVector(0.15f, 0.15f, 0.055f));   // 15 x 15 x 5.5 cm mine body
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		if (UMaterialInstanceDynamic* BodyMID = FPDFX::MakeBasicMID(this, FLinearColor(0.035f, 0.04f, 0.045f, 1.f), 0.45f))
		{
			MIDs.Add(BodyMID);
			BodyMesh->SetMaterial(0, BodyMID);
		}
		if (Cylinder)
		{
			CapMesh->SetStaticMesh(Cylinder);
		}
		CapMesh->SetRelativeScale3D(FVector(0.11f, 0.11f, 0.04f));     // magnetic base plate
		CapMesh->SetRelativeLocation(FVector(0.f, 0.f, -2.9f));
		if (UMaterialInstanceDynamic* CapMID = FPDFX::MakeBasicMID(this, FLinearColor(0.20f, 0.20f, 0.22f, 1.f), 0.35f))
		{
			MIDs.Add(CapMID);
			CapMesh->SetMaterial(0, CapMID);
		}
		if (Sphere)
		{
			LightMesh->SetStaticMesh(Sphere);
		}
		LightMesh->SetRelativeScale3D(FVector(0.036f));                // red blinking indicator
		LightMesh->SetRelativeLocation(FVector(0.f, 0.f, 3.8f));
		if (UMaterialInstanceDynamic* LightMID = FPDFX::MakeBasicMID(this, FLinearColor(1.f, 0.05f, 0.02f, 1.f), 0.2f))
		{
			MIDs.Add(LightMID);
			LightMesh->SetMaterial(0, LightMID);
		}
	}
}

float APDThrowable::GetFuseRemaining() const
{
	const UWorld* World = GetWorld();
	if (!World || FuseStartTime < 0.f)
	{
		return FuseTime;
	}
	return FMath::Max(0.f, FuseStartTime + FuseTime - World->GetTimeSeconds());
}

void APDThrowable::ArmFuse(float Delay)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FuseTime = FMath::Max(0.05f, Delay);
	FuseStartTime = World->GetTimeSeconds();
	World->GetTimerManager().SetTimer(FuseTimerHandle, this, &APDThrowable::HandleFuseExpired, FuseTime, false);
}

void APDThrowable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bStuck || bExploded || DeltaSeconds <= 0.f)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	Velocity.Z -= ThrowGravity * DeltaSeconds;
	const FVector Prev = GetActorLocation();
	const FVector Next = Prev + Velocity * DeltaSeconds;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDThrowable), false, Thrower.Get());
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Prev, Next, PDChannels::WeaponTrace, Params))
	{
		HandleImpact(Hit);
	}
	else
	{
		SetActorLocation(Next);
		AddActorLocalRotation(FRotator(AngularVelocity.X * DeltaSeconds, AngularVelocity.Y * DeltaSeconds, AngularVelocity.Z * DeltaSeconds));
	}

	if (GetActorLocation().Z < -500.f)
	{
		Destroy();
	}
}

void APDThrowable::HandleImpact(const FHitResult& Hit)
{
	const FVector N = Hit.ImpactNormal;

	if (Kind == EPDThrowableKind::StickyMine)
	{
		StickTo(Hit);
		return;
	}

	// Frag grenade: bounce with restitution and tangential friction.
	const float VN = FVector::DotProduct(Velocity, N);
	if (VN < 0.f)
	{
		const FVector Reflected = Velocity - (1.f + FragRestitution) * VN * N;
		const FVector NormalPart = N * FVector::DotProduct(Reflected, N);
		const FVector Tangential = (Reflected - NormalPart) * FragTangentialDamping;
		Velocity = Tangential + NormalPart;
	}
	SetActorLocation(Hit.ImpactPoint + N * HalfThickness);
	++BounceCount;
	AngularVelocity *= 0.6f;

	const float Speed = Velocity.Size();
	if (BounceCount <= 2)
	{
		UE_LOG(LogPD, Verbose, TEXT("PDThrowable: frag bounce %d at (%.0f,%.0f,%.0f) speed=%.0f"), BounceCount, Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Speed);
	}
	if (Speed < FragRestSpeed)
	{
		Velocity = FVector::ZeroVector;
		SetActorTickEnabled(false);
	}
}

void APDThrowable::StickTo(const FHitResult& Hit)
{
	const FVector N = Hit.ImpactNormal.GetSafeNormal();
	SetActorLocation(Hit.ImpactPoint + N * (HalfThickness + 1.f));
	SetActorRotation(FRotationMatrix::MakeFromZ(N).Rotator());
	Velocity = FVector::ZeroVector;
	bStuck = true;
	SetActorTickEnabled(false);

	AActor* HitActor = Hit.GetActor();
	if (HitActor != nullptr)
	{
		// Follow the hit actor: a mine on a moving pawn moves with it.
		AttachToActor(HitActor, FAttachmentTransformRules(EAttachmentRule::KeepWorld, false));
	}
	UE_LOG(LogPD, Log, TEXT("PDThrowable: sticky mine stuck to %s at (%.0f,%.0f,%.0f), fuse=%.1fs"),
		HitActor ? *HitActor->GetName() : TEXT("world"), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, StickyFuseSeconds);

	ArmFuse(StickyFuseSeconds);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BlinkTimerHandle, this, &APDThrowable::HandleBlink, BlinkInterval, true);
	}
}

void APDThrowable::HandleBlink()
{
	if (bExploded || !LightMesh)
	{
		return;
	}
	bBlinkOn = !bBlinkOn;
	LightMesh->SetVisibility(bBlinkOn);

	// Blink faster in the last 1.5 seconds.
	if (BlinkInterval > 0.1f && GetFuseRemaining() < 1.5f)
	{
		BlinkInterval = 0.08f;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(BlinkTimerHandle, this, &APDThrowable::HandleBlink, BlinkInterval, true);
		}
	}
}

void APDThrowable::HandleFuseExpired()
{
	Explode();
	Destroy();
}

void APDThrowable::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const bool bFrag = (Kind == EPDThrowableKind::FragGrenade);
	const float Radius = bFrag ? FragRadius : StickyRadius;
	const float BaseDamage = bFrag ? FragDamage : StickyDamage;
	const FVector Center = GetActorLocation();

	int32 DamagedPawns = 0;
	int32 KilledPawns = 0;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Pawn = *It;
		if (Pawn == nullptr)
		{
			continue;
		}
		UPDHealthComponent* PawnHealth = Pawn->FindComponentByClass<UPDHealthComponent>();
		if (PawnHealth == nullptr || PawnHealth->IsDead())
		{
			continue;
		}
		const float Dist = FVector::Dist(Pawn->GetActorLocation(), Center);
		if (Dist > Radius)
		{
			continue;
		}
		const float Falloff = FMath::Lerp(1.f, 0.15f, FMath::Clamp(Dist / Radius, 0.f, 1.f));
		PawnHealth->ApplyDirectDamage(BaseDamage * Falloff, Center, this);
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
	const int32 DestroyedProps = FPDFX::QueueDestructiblesInRadius(World, Center, Radius, PropDestroyMaxExtent, nullptr);
	// Grenades and sticky mines also hurt vehicles and feed the destruction score.
	APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
	const int32 DamagedVehicles = GameMode ? GameMode->DamageVehiclesInRadius(Center, Radius, BaseDamage * 0.75f, this) : 0;
	if (GameMode != nullptr)
	{
		// Destroyed vehicles report themselves from DestroyVehicle; only props are scored here.
		GameMode->NotifyDestruction(DestroyedProps, 0, Center);
	}
	FPDFX::SpawnExplosion(World, Center + FVector(0.f, 0.f, 25.f), Radius, bFrag ? FLinearColor(1.f, 0.55f, 0.16f, 1.f) : FLinearColor(1.f, 0.38f, 0.12f, 1.f));
	FPDFX::ShakeLocalPlayers(World, Center, Radius * 2.4f, 5.f);

	UE_LOG(LogPD, Log, TEXT("PDThrowable: %s exploded at (%.0f,%.0f,%.0f) radius=%.0f damage=%.0f damagedPawns=%d killedPawns=%d destroyedProps=%d damagedVehicles=%d"),
		bFrag ? TEXT("frag") : TEXT("sticky_mine"), Center.X, Center.Y, Center.Z, Radius, BaseDamage, DamagedPawns, KilledPawns, DestroyedProps, DamagedVehicles);
}
