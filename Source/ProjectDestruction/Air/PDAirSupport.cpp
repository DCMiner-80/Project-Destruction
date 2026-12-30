#include "Air/PDAirSupport.h"

#include "Air/PDMOAB.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FX/PDFX.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProjectDestruction.h"

namespace
{
	constexpr float BomberFlightSpeed = 3200.f;      // cm/s along +X
	constexpr float BomberReleaseLead = 700.f;       // MOAB release point is this far before Target.X
	constexpr float BomberLeaveDistance = 6500.f;    // destroy after flying this far past Target.X
	constexpr float BomberMaxLifetime = 18.f;
	constexpr float BomberStoreOffset = 180.f;       // bomb hangs this far below the fuselage
	const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* const Plane = TEXT("Plane");
}

APDAirSupport::APDAirSupport()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Fuselage = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fuselage"));
	Nose = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Nose"));
	Cockpit = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cockpit"));
	Wings = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wings"));
	TailPlane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TailPlane"));
	TailFin = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TailFin"));
	EngineLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EngineLeft"));
	EngineRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EngineRight"));

	UStaticMeshComponent* CompList[] = { Fuselage, Nose, Cockpit, Wings, TailPlane, TailFin, EngineLeft, EngineRight };
	for (UStaticMeshComponent* Comp : CompList)
	{
		Comp->SetupAttachment(Root);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->bReceivesDecals = false;
		Comp->SetCanEverAffectNavigation(false);
	}
	Cockpit->SetCastShadow(false);
}

void APDAirSupport::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
}

void APDAirSupport::InitializeAirSupport(const FVector& InTarget, AActor* InCaller, AController* InCallerController)
{
	TargetPoint = InTarget;
	CallerActor = InCaller;
	CallerController = InCallerController;
	FlightVelocity = FVector(BomberFlightSpeed, 0.f, 0.f);
	DropX = TargetPoint.X - BomberReleaseLead;
	LeaveX = TargetPoint.X + BomberLeaveDistance;
	Elapsed = 0.f;
	bDropped = false;

	// Spawner places the actor at Target + (-6500, 0, 4200): keep the actor where it is.
	BuildVisuals();
	UE_LOG(LogPD, Log, TEXT("PDAirSupport: bomber active at (%.0f,%.0f,%.0f), target (%.0f,%.0f,%.0f), speed=%.0f, release at X=%.0f"),
		GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, TargetPoint.X, TargetPoint.Y, TargetPoint.Z, BomberFlightSpeed, DropX);
}

void APDAirSupport::BuildVisuals()
{
	if (bVisualsBuilt)
	{
		return;
	}
	bVisualsBuilt = true;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, CylinderPath);

	UMaterialInstanceDynamic* BodyMID = FPDFX::MakeBasicMID(this, FLinearColor(0.050f, 0.058f, 0.068f, 1.f), 0.55f);
	UMaterialInstanceDynamic* DarkMID = FPDFX::MakeBasicMID(this, FLinearColor(0.026f, 0.030f, 0.035f, 1.f), 0.45f);
	UMaterialInstanceDynamic* AccentMID = FPDFX::MakeBasicMID(this, FLinearColor(0.24f, 0.028f, 0.018f, 1.f), 0.50f);
	UMaterialInstanceDynamic* GlassMID = FPDFX::MakeBasicMID(this, FLinearColor(0.01f, 0.035f, 0.06f, 1.f), 0.12f);
	for (UMaterialInstanceDynamic* MID : { BodyMID, DarkMID, AccentMID, GlassMID })
	{
		if (MID)
		{
			MIDs.Add(MID);
		}
	}

	auto Setup = [](UStaticMeshComponent* Comp, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, UMaterialInstanceDynamic* MID)
	{
		if (Comp == nullptr)
		{
			return;
		}
		if (Mesh)
		{
			Comp->SetStaticMesh(Mesh);
		}
		Comp->SetRelativeLocation(Loc);
		Comp->SetRelativeScale3D(Scale);
		if (MID)
		{
			Comp->SetMaterial(0, MID);
		}
	};

	// Aircraft points along +X. Fuselage 24 m long, wings 42 m span.
	Setup(Fuselage, Cube, FVector(0.f, 0.f, 0.f), FVector(24.f, 3.2f, 3.2f), BodyMID);
	Setup(Nose, Sphere, FVector(1200.f, 0.f, 0.f), FVector(3.6f, 3.2f, 3.2f), BodyMID);
	Setup(Cockpit, Cube, FVector(1010.f, 0.f, 190.f), FVector(2.4f, 1.9f, 0.9f), GlassMID);
	Setup(Wings, Cube, FVector(80.f, 0.f, 40.f), FVector(5.2f, 42.f, 0.8f), DarkMID);
	Setup(TailPlane, Cube, FVector(-1040.f, 0.f, 110.f), FVector(2.8f, 14.f, 0.5f), DarkMID);
	Setup(TailFin, Cube, FVector(-1080.f, 0.f, 420.f), FVector(3.2f, 0.6f, 5.2f), AccentMID);
	if (EngineLeft && Cylinder)
	{
		EngineLeft->SetStaticMesh(Cylinder);
		EngineLeft->SetRelativeLocation(FVector(170.f, 1150.f, -95.f));
		EngineLeft->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		EngineLeft->SetRelativeScale3D(FVector(1.3f, 1.3f, 5.4f));
		if (DarkMID)
		{
			EngineLeft->SetMaterial(0, DarkMID);
		}
	}
	if (EngineRight && Cylinder)
	{
		EngineRight->SetStaticMesh(Cylinder);
		EngineRight->SetRelativeLocation(FVector(170.f, -1150.f, -95.f));
		EngineRight->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		EngineRight->SetRelativeScale3D(FVector(1.3f, 1.3f, 5.4f));
		if (DarkMID)
		{
			EngineRight->SetMaterial(0, DarkMID);
		}
	}
}

void APDAirSupport::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || DeltaSeconds <= 0.f)
	{
		return;
	}

	FVector Loc = GetActorLocation() + FlightVelocity * DeltaSeconds;
	SetActorLocation(Loc);
	Elapsed += DeltaSeconds;

	if (!bDropped && Loc.X >= DropX)
	{
		bDropped = true;

		// Store position under the belly. Compute the velocity so the bomb reaches TargetPoint.
		const FVector DropLoc = Loc + FVector(0.f, 0.f, -BomberStoreOffset);
		const float DeltaX = FMath::Max(TargetPoint.X - DropLoc.X, 60.f);
		const float FallTime = DeltaX / BomberFlightSpeed;
		const float DeltaZ = (TargetPoint.Z + 15.f) - DropLoc.Z;
		const float GravityZ = 980.f;
		const float VelZ = (DeltaZ + 0.5f * GravityZ * FallTime * FallTime) / FMath::Max(FallTime, 0.05f);
		const FVector BombVelocity(BomberFlightSpeed, 0.f, VelZ);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APDMOAB* MOAB = World->SpawnActor<APDMOAB>(APDMOAB::StaticClass(), FTransform(DropLoc), SpawnParams);
		if (MOAB)
		{
			MOAB->InitializeMOAB(BombVelocity, CallerActor.Get(), CallerController.Get());
			DroppedMOAB = MOAB;
			UE_LOG(LogPD, Log, TEXT("PDAirSupport: bomber at (%.0f,%.0f,%.0f) dropping MOAB on (%.0f,%.0f,%.0f) vel=(%.0f,%.0f,%.0f) flightTime=%.2fs"),
				Loc.X, Loc.Y, Loc.Z, TargetPoint.X, TargetPoint.Y, TargetPoint.Z, BombVelocity.X, BombVelocity.Y, BombVelocity.Z, FallTime);
		}
	}

	if (Loc.X >= LeaveX || Elapsed >= BomberMaxLifetime)
	{
		UE_LOG(LogPD, Log, TEXT("PDAirSupport: bomber left the area at (%.0f,%.0f,%.0f), despawning."), Loc.X, Loc.Y, Loc.Z);
		Destroy();
	}
}
