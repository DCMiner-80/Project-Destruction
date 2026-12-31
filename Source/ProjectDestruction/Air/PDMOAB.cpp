#include "Air/PDMOAB.h"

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

namespace
{
	constexpr float BombGravity = 980.f;
	constexpr float BombFallbackLife = 12.f;
	const TCHAR* const MOABCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const MOABSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const MOABCylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
}

APDMOAB::APDMOAB()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	NoseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Nose"));
	FinsHorizontal = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FinsHorizontal"));
	FinsVertical = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FinsVertical"));
	BandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Band"));

	UStaticMeshComponent* CompList[] = { BodyMesh, NoseMesh, FinsHorizontal, FinsVertical, BandMesh };
	for (UStaticMeshComponent* Comp : CompList)
	{
		Comp->SetupAttachment(Root);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->bReceivesDecals = false;
		Comp->SetCanEverAffectNavigation(false);
	}
}

void APDMOAB::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
}

void APDMOAB::InitializeMOAB(const FVector& InVelocity, AActor* InCaller, AController* InInstigator)
{
	Velocity = InVelocity;
	CallerActor = InCaller;
	InstigatorController = InInstigator;
	Elapsed = 0.f;
	bExploded = false;
	SetLifeSpan(BombFallbackLife);
	BuildVisuals();
	UE_LOG(LogPD, Log, TEXT("PDMOAB: released at (%.0f,%.0f,%.0f) vel=(%.0f,%.0f,%.0f) blastRadius=%.0fcm"),
		GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, Velocity.X, Velocity.Y, Velocity.Z, MOABBlastRadius);
}

void APDMOAB::BuildVisuals()
{
	if (bVisualsBuilt)
	{
		return;
	}
	bVisualsBuilt = true;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, MOABCubePath);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, MOABSpherePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, MOABCylinderPath);

	UMaterialInstanceDynamic* BodyMID = FPDFX::MakeBasicMID(this, FLinearColor(0.055f, 0.070f, 0.036f, 1.f), 0.55f);   // olive drab
	UMaterialInstanceDynamic* DarkMID = FPDFX::MakeBasicMID(this, FLinearColor(0.025f, 0.028f, 0.030f, 1.f), 0.45f);
	UMaterialInstanceDynamic* BandMID = FPDFX::MakeBasicMID(this, FLinearColor(0.55f, 0.42f, 0.04f, 1.f), 0.45f);   // yellow band
	for (UMaterialInstanceDynamic* MID : { BodyMID, DarkMID, BandMID })
	{
		if (MID)
		{
			MIDs.Add(MID);
		}
	}

	// Bomb body: 420 cm long, 110 cm diameter. Cylinder axis rolled along X (pitch 90).
	if (BodyMesh)
	{
		if (Cylinder)
		{
			BodyMesh->SetStaticMesh(Cylinder);
		}
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		BodyMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		BodyMesh->SetRelativeScale3D(FVector(1.1f, 1.1f, 4.2f));
		if (BodyMID)
		{
			BodyMesh->SetMaterial(0, BodyMID);
		}
	}
	if (NoseMesh)
	{
		if (Sphere)
		{
			NoseMesh->SetStaticMesh(Sphere);
		}
		NoseMesh->SetRelativeLocation(FVector(-215.f, 0.f, 0.f));
		NoseMesh->SetRelativeScale3D(FVector(1.1f, 1.1f, 1.1f));
		if (DarkMID)
		{
			NoseMesh->SetMaterial(0, DarkMID);
		}
	}
	if (FinsHorizontal)
	{
		if (Cube)
		{
			FinsHorizontal->SetStaticMesh(Cube);
		}
		FinsHorizontal->SetRelativeLocation(FVector(170.f, 0.f, 0.f));
		FinsHorizontal->SetRelativeScale3D(FVector(0.7f, 2.9f, 0.16f));
		if (DarkMID)
		{
			FinsHorizontal->SetMaterial(0, DarkMID);
		}
	}
	if (FinsVertical)
	{
		if (Cube)
		{
			FinsVertical->SetStaticMesh(Cube);
		}
		FinsVertical->SetRelativeLocation(FVector(170.f, 0.f, 0.f));
		FinsVertical->SetRelativeScale3D(FVector(0.7f, 0.16f, 2.9f));
		if (DarkMID)
		{
			FinsVertical->SetMaterial(0, DarkMID);
		}
	}
	if (BandMesh)
	{
		if (Cylinder)
		{
			BandMesh->SetStaticMesh(Cylinder);
		}
		BandMesh->SetRelativeLocation(FVector(-60.f, 0.f, 0.f));
		BandMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		BandMesh->SetRelativeScale3D(FVector(1.16f, 1.16f, 0.5f));
		if (BandMID)
		{
			BandMesh->SetMaterial(0, BandMID);
		}
	}
}

void APDMOAB::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || bExploded || DeltaSeconds <= 0.f)
	{
		return;
	}

	Velocity.Z -= BombGravity * DeltaSeconds;
	const FVector Prev = GetActorLocation();
	const FVector Next = Prev + Velocity * DeltaSeconds;
	Elapsed += DeltaSeconds;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMOAB), false, this);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Prev, Next, PDChannels::WeaponTrace, Params))
	{
		// Explode just above the surface.
		const FVector N = Hit.ImpactNormal.GetSafeNormal();
		Explode(Hit.ImpactPoint, N, TEXT("impact"));
		return;
	}

	SetActorLocation(Next);
	// Point the nose along the velocity vector.
	const FVector Dir = Velocity.GetSafeNormal();
	if (!Dir.IsNearlyZero())
	{
		const FQuat Tilt = FRotationMatrix::MakeFromX(Dir).ToQuat();
		SetActorRotation(Tilt);
	}

	if (Next.Z < -1000.f || Elapsed >= MaxFallTime)
	{
		// A bomb that never hit ground geometry explodes at street level under its current X/Y, so the blast radius stays true.
		Explode(FVector(Next.X, Next.Y, 0.f), FVector::UpVector, TEXT("timeout"));
	}
}

void APDMOAB::Explode(const FVector& GroundPoint, const FVector& GroundNormal, const TCHAR* Reason)
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	SetActorTickEnabled(false);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Radius = MOABBlastRadius;
	const FVector Normal = GroundNormal.IsNearlyZero() ? FVector::UpVector : GroundNormal.GetSafeNormal();
	const FVector Center = GroundPoint + Normal * 40.f;

	UE_LOG(LogPD, Log, TEXT("PDMOAB: detonating (%s) at (%.0f,%.0f,%.0f)"), Reason, GroundPoint.X, GroundPoint.Y, GroundPoint.Z);

	// 1a. Vehicle wreck debris: one burst per vehicle cluster inside the blast, spawned before the parts are destroyed.
	// Debris has its own global actor cap (24), so this never grows without bound.
	{
		TSet<FIntVector> VehicleClusters;
		int32 ClustersSpawned = 0;
		int32 VehicleParts = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!IsValid(Actor) || Actor == this || !Actor->ActorHasTag(FName(TEXT("PDVehicle"))) || !Actor->ActorHasTag(FName(TEXT("PDDestructible"))))
			{
				continue;
			}
			const FVector PartLocation = Actor->GetActorLocation();
			if (FVector::DistSquared(PartLocation, Center) > Radius * Radius)
			{
				continue;
			}
			++VehicleParts;
			// 500 cm buckets merge the parts of one vehicle (cars ~440 cm, bus ~1050 cm) into one or two clusters.
			const FIntVector ClusterKey(FMath::RoundToInt(PartLocation.X / 500.f), FMath::RoundToInt(PartLocation.Y / 500.f), 0);
			bool bAlreadySeen = false;
			for (const FIntVector& Seen : VehicleClusters)
			{
				if (Seen == ClusterKey)
				{
					bAlreadySeen = true;
					break;
				}
			}
			if (bAlreadySeen)
			{
				continue;
			}
			VehicleClusters.Add(ClusterKey);
			if (ClustersSpawned < 6)
			{
				FPDFX::SpawnDebris(World, FVector(PartLocation.X, PartLocation.Y, 60.f), FVector::UpVector, 350.f, 4, 24.f);
				++ClustersSpawned;
				UE_LOG(LogPD, Log, TEXT("PDMOAB: vehicle wreck debris at (%.0f,%.0f,%.0f)"), PartLocation.X, PartLocation.Y, PartLocation.Z);
			}
		}
		if (VehicleParts > 0)
		{
			UE_LOG(LogPD, Log, TEXT("PDMOAB: %d vehicle parts in blast, %d wreck debris bursts spawned."), VehicleParts, ClustersSpawned);
		}
	}

	// 1. Map destruction: everything tagged PDDestructible inside the blast, nothing tagged PDEnduring.
	// Budgeted: the queue collects the actors now and a pump destroys at most 16 per frame (no frame spike).
	const int32 DestroyedActors = FPDFX::QueueDestructiblesInRadius(World, Center, Radius, 0.f, this);

	// 2. Pawn damage with linear falloff 1.0 -> 0.25, plus vehicles and the destruction score.
	int32 DamagedPawns = 0;
	int32 KilledPawns = 0;
	DamagePawns(Center, DamagedPawns, KilledPawns);
	APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
	const int32 DamagedVehicles = GameMode ? GameMode->DamageVehiclesInRadius(Center, Radius, MOABBlastDamage * 0.75f, this) : 0;
	if (GameMode != nullptr)
	{
		// Destroyed vehicles report themselves from DestroyVehicle; only props are scored here.
		GameMode->NotifyDestruction(DestroyedActors, 0, Center);
	}
	if (DamagedVehicles > 0)
	{
		UE_LOG(LogPD, Log, TEXT("PDMOAB: %d vehicles damaged in blast."), DamagedVehicles);
	}

	// 3. Presentation: fireball, smoke, flash, debris, big scorch mark on the ground.
	FPDFX::SpawnExplosion(World, Center + Normal * 60.f, Radius, FLinearColor(1.f, 0.52f, 0.16f, 1.f));
	// GPU particle burst for the MOAB blast, scaled with the blast radius.
	FPDFX::SpawnMOABParticles(World, Center + Normal * 80.f, Radius);
	FPDFX::SpawnScorch(World, GroundPoint + Normal * 2.f, Normal, Radius * 0.5f);
	FPDFX::ShakeLocalPlayers(World, Center, Radius * 1.6f, 9.f);

	const float Footprint = MapFootprintX * MapFootprintY;
	const float CoveragePercent = (PI * Radius * Radius / Footprint) * 100.f;
	UE_LOG(LogPD, Log, TEXT("PDMOAB: exploded at (%.0f,%.0f,%.0f), radius=%.0fcm, covers %.1f%% of map footprint, destroyed=%d map actors, damagedPawns=%d killedPawns=%d"),
		GroundPoint.X, GroundPoint.Y, GroundPoint.Z, Radius, CoveragePercent, DestroyedActors, DamagedPawns, KilledPawns);

	// Leave the spent bomb case in the crater for a few seconds, then remove it.
	SetLifeSpan(4.f);
}

void APDMOAB::DamagePawns(const FVector& Center, int32& OutDamaged, int32& OutKilled)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float Radius = MOABBlastRadius;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Pawn = *It;
		if (Pawn == nullptr)
		{
			continue;
		}
		UPDHealthComponent* Health = Pawn->FindComponentByClass<UPDHealthComponent>();
		if (Health == nullptr || Health->IsDead())
		{
			continue;
		}
		const float Dist = FVector::Dist(Pawn->GetActorLocation(), Center);
		if (Dist > Radius)
		{
			continue;
		}
		const float Falloff = FMath::Lerp(1.f, 0.25f, FMath::Clamp(Dist / Radius, 0.f, 1.f));
		Health->ApplyDirectDamage(MOABBlastDamage * Falloff, Center, this);
		++OutDamaged;
		if (IsValid(Pawn))
		{
			const UPDHealthComponent* PostHealth = Pawn->FindComponentByClass<UPDHealthComponent>();
			if (PostHealth && PostHealth->IsDead())
			{
				++OutKilled;
			}
		}
	}
}
