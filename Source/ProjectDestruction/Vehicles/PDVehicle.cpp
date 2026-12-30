#include "Vehicles/PDVehicle.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/PDFX.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Movement/PDCharacter.h"
#include "PDCoreTypes.h"
#include "ProjectDestruction.h"

namespace
{
	constexpr float GroundMaxSpeed = 950.f;
	constexpr float GroundReverseSpeed = 420.f;
	constexpr float GroundAcceleration = 800.f;
	constexpr float GroundBrake = 1700.f;
	constexpr float GroundDrag = 480.f;
	constexpr float GroundSteerRate = 78.f;

	constexpr float FlyMaxSpeed = 2600.f;
	constexpr float FlyAcceleration = 1200.f;
	constexpr float FlyDrag = 260.f;
	constexpr float FlySteerRate = 65.f;
	constexpr float FlyClimbRate = 750.f;
	constexpr float FlyMinZ = 150.f;
	constexpr float FlyMaxZ = 3400.f;

	constexpr float CastHalfHeight = 70.f;
}

APDVehicle::APDVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	auto MakePart = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Root);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(true);
		Part->SetCanEverAffectNavigation(false);
		return Part;
	};

	Body = MakePart(TEXT("Body"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	Cabin = MakePart(TEXT("Cabin"));
	Wing = MakePart(TEXT("Wing"));
	TailFin = MakePart(TEXT("TailFin"));
	for (UStaticMeshComponent* Part : { Cabin, Wing, TailFin })
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	for (int32 Index = 0; Index < 4; ++Index)
	{
		UStaticMeshComponent* Wheel = MakePart(*FString::Printf(TEXT("Wheel%d"), Index));
		Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wheels.Add(Wheel);
	}

	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(Root);
	ChaseCamera->SetRelativeLocation(FVector(-720.f, 0.f, 330.f));
	ChaseCamera->SetRelativeRotation(FRotator(-16.f, 0.f, 0.f));
	ChaseCamera->SetFieldOfView(85.f);
	ChaseCamera->bUsePawnControlRotation = false;
}

void APDVehicle::InitializeVehicle(bool bInFlying, const FLinearColor& Paint)
{
	bFlying = bInFlying;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	for (UStaticMeshComponent* Part : { Body.Get(), Cabin.Get(), Wing.Get(), TailFin.Get() })
	{
		if (Cube)
		{
			Part->SetStaticMesh(Cube);
		}
	}
	for (UStaticMeshComponent* Wheel : Wheels)
	{
		if (Cylinder)
		{
			Wheel->SetStaticMesh(Cylinder);
		}
	}

	const FLinearColor Dark(0.02f, 0.02f, 0.024f, 1.f);
	UMaterialInstanceDynamic* PaintMID = FPDFX::MakeBasicMID(this, Paint, 0.3f);
	UMaterialInstanceDynamic* GlassMID = FPDFX::MakeBasicMID(this, FLinearColor(0.05f, 0.08f, 0.11f, 1.f), 0.12f);
	UMaterialInstanceDynamic* WheelMID = FPDFX::MakeBasicMID(this, Dark, 0.85f);
	if (PaintMID) { MIDs.Add(PaintMID); }
	if (GlassMID) { MIDs.Add(GlassMID); }
	if (WheelMID) { MIDs.Add(WheelMID); }

	if (!bFlying)
	{
		// Car / truck: body 420 x 190 x 75 cm, cabin on top, 4 wheels (62 cm diameter).
		Body->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
		Body->SetRelativeScale3D(FVector(4.2f, 1.9f, 0.75f));
		Cabin->SetRelativeLocation(FVector(-25.f, 0.f, 122.f));
		Cabin->SetRelativeScale3D(FVector(2.0f, 1.62f, 0.58f));
		Wing->SetVisibility(false);
		TailFin->SetVisibility(false);
		const FVector WheelPos[4] = { FVector(135.f, -93.f, 31.f), FVector(135.f, 93.f, 31.f), FVector(-135.f, -93.f, 31.f), FVector(-135.f, 93.f, 31.f) };
		for (int32 Index = 0; Index < Wheels.Num(); ++Index)
		{
			UStaticMeshComponent* Wheel = Wheels[Index];
			Wheel->SetVisibility(true);
			Wheel->SetRelativeLocation(WheelPos[Index]);
			Wheel->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			Wheel->SetRelativeScale3D(FVector(0.62f, 0.62f, 0.24f));
			if (WheelMID) { Wheel->SetMaterial(0, WheelMID); }
		}
		ChaseCamera->SetRelativeLocation(FVector(-720.f, 0.f, 330.f));
		ChaseCamera->SetRelativeRotation(FRotator(-16.f, 0.f, 0.f));
	}
	else
	{
		// Light plane: fuselage 520 x 110 x 70 cm, 7.5 m wing, tail fin.
		Body->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		Body->SetRelativeScale3D(FVector(5.2f, 1.1f, 0.7f));
		Cabin->SetRelativeLocation(FVector(35.f, 0.f, 58.f));
		Cabin->SetRelativeScale3D(FVector(1.5f, 0.9f, 0.5f));
		Wing->SetVisibility(true);
		Wing->SetRelativeLocation(FVector(20.f, 0.f, 25.f));
		Wing->SetRelativeScale3D(FVector(1.7f, 7.5f, 0.12f));
		TailFin->SetVisibility(true);
		TailFin->SetRelativeLocation(FVector(-230.f, 0.f, 70.f));
		TailFin->SetRelativeScale3D(FVector(0.9f, 0.12f, 1.3f));
		for (UStaticMeshComponent* Wheel : Wheels)
		{
			Wheel->SetVisibility(false);
		}
		ChaseCamera->SetRelativeLocation(FVector(-900.f, 0.f, 260.f));
		ChaseCamera->SetRelativeRotation(FRotator(-10.f, 0.f, 0.f));
	}

	if (PaintMID) { Body->SetMaterial(0, PaintMID); Wing->SetMaterial(0, PaintMID); TailFin->SetMaterial(0, PaintMID); }
	if (GlassMID) { Cabin->SetMaterial(0, GlassMID); }

	if (!bFlying)
	{
		// Drop the parked car onto the road right away, so it does not float until the first drive input.
		if (UWorld* World = GetWorld())
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleSpawn), false, this);
			FHitResult Hit;
			const FVector Loc = GetActorLocation();
			if (World->LineTraceSingleByChannel(Hit, Loc + FVector(0.f, 0.f, 150.f), Loc - FVector(0.f, 0.f, 800.f), PDChannels::WeaponTrace, Params))
			{
				GroundZ = Hit.ImpactPoint.Z + CastHalfHeight;
				bHasGroundZ = true;
				SetActorLocation(FVector(Loc.X, Loc.Y, GroundZ), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}
}

bool APDVehicle::TryEnterNearest(APDCharacter* Character, APlayerController* PC)
{
	if (Character == nullptr || PC == nullptr || Character->IsDead())
	{
		return false;
	}
	UWorld* World = Character->GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	APDVehicle* Best = nullptr;
	float BestDistSq = FMath::Square(MaxEnterDistance);
	for (TActorIterator<APDVehicle> It(World); It; ++It)
	{
		APDVehicle* Vehicle = *It;
		if (!IsValid(Vehicle))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(Vehicle->GetActorLocation(), Character->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Vehicle;
		}
	}
	if (Best == nullptr)
	{
		return false;
	}
	Best->SetDriverCharacter(Character);
	Best->EnterWorldTime = World->GetTimeSeconds();
	// Hide the driver while driving: bots cannot shoot or kill the parked character.
	Character->SetActorHiddenInGame(true);
	Character->SetActorEnableCollision(false);
	PC->Possess(Best);
	UE_LOG(LogPD, Log, TEXT("PDVehicle: %s entered by %s at (%.0f,%.0f,%.0f)."), *Best->GetName(), *Character->GetName(), Character->GetActorLocation().X, Character->GetActorLocation().Y, Character->GetActorLocation().Z);
	return true;
}

void APDVehicle::ExitVehicle(APlayerController* PC)
{
	if (PC == nullptr)
	{
		return;
	}
	UWorld* World = GetWorld();
	APDCharacter* Character = DriverCharacter.Get();
	CurrentSpeed = 0.f;
	CurrentSteer = 0.f;
	if (!IsValid(Character) || World == nullptr)
	{
		return;
	}

	// Find the ground under the vehicle so the player never drops out of the sky or into a wall.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleExit), false, this);
	Params.AddIgnoredActor(Character);
	const FVector CarLocation = GetActorLocation();
	FHitResult GroundHit;
	float ExitGroundZ = CarLocation.Z - CastHalfHeight;
	if (World->LineTraceSingleByChannel(GroundHit, CarLocation + FVector(0.f, 0.f, 100.f), CarLocation - FVector(0.f, 0.f, 6000.f), PDChannels::WeaponTrace, Params))
	{
		ExitGroundZ = GroundHit.ImpactPoint.Z;
	}
	if (bFlying && CarLocation.Z - ExitGroundZ > 300.f)
	{
		// Plane is too high to step out: stay in the air, the pilot must descend (or land) first.
		UE_LOG(LogPD, Verbose, TEXT("PDVehicle: %s exit refused, %.0f cm above ground."), *GetName(), CarLocation.Z - ExitGroundZ);
		return;
	}

	// Try right, left, then behind the vehicle; use the first spot where the character capsule fits.
	float Radius = 34.f;
	float HalfHeight = 88.f;
	Character->GetSimpleCollisionCylinder(Radius, HalfHeight);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius * 0.9f, HalfHeight * 0.9f);
	const FVector Center(CarLocation.X, CarLocation.Y, ExitGroundZ + HalfHeight + 12.f);
	const FVector Offsets[3] = { GetActorRightVector() * 220.f, -GetActorRightVector() * 220.f, -GetActorForwardVector() * 320.f };
	FVector ExitLocation = Center + Offsets[0];
	for (const FVector& Offset : Offsets)
	{
		const FVector Candidate = Center + Offset;
		if (!World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, Shape, Params))
		{
			ExitLocation = Candidate;
			break;
		}
	}

	Character->SetActorHiddenInGame(false);
	Character->SetActorEnableCollision(true);
	Character->SetActorLocation(ExitLocation, false, nullptr, ETeleportType::TeleportPhysics);
	PC->Possess(Character);
	UE_LOG(LogPD, Log, TEXT("PDVehicle: %s exited at (%.0f,%.0f,%.0f)."), *GetName(), ExitLocation.X, ExitLocation.Y, ExitLocation.Z);
}

void APDVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (DeltaSeconds <= 0.f || GetController() == nullptr)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (PC == nullptr || !IsLocallyControlled() || !PC->IsLocalController())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Ignore the F press that entered the vehicle in this same frame.
	if (PC->WasInputKeyJustPressed(EKeys::F) && World->GetTimeSeconds() - EnterWorldTime > 0.2)
	{
		ExitVehicle(PC);
		return;
	}

	const float Throttle = (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f);
	const float Steer = (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f);

	CurrentSteer = FMath::FInterpTo(CurrentSteer, Steer, DeltaSeconds, 6.f);
	const FVector Location = GetActorLocation();
	const float OldYaw = GetActorRotation().Yaw;

	if (!bFlying)
	{
		if (Throttle > 0.f)
		{
			CurrentSpeed = FMath::Min(CurrentSpeed + GroundAcceleration * DeltaSeconds, GroundMaxSpeed);
		}
		else if (Throttle < 0.f)
		{
			CurrentSpeed = FMath::Max(CurrentSpeed - (CurrentSpeed > 0.f ? GroundBrake : GroundAcceleration) * DeltaSeconds, -GroundReverseSpeed);
		}
		else
		{
			CurrentSpeed = FMath::FInterpConstantTo(CurrentSpeed, 0.f, DeltaSeconds, GroundDrag);
		}

		// Ackermann-like steering: less turn at low speed, no turn while standing still.
		const float SpeedFactor = FMath::Clamp(FMath::Abs(CurrentSpeed) / 320.f, 0.f, 1.f);
		const float NewYaw = OldYaw + CurrentSteer * GroundSteerRate * SpeedFactor * DeltaSeconds * (CurrentSpeed < 0.f ? -1.f : 1.f);
		const FVector Forward = FRotator(0.f, NewYaw, 0.f).Vector();
		const FVector Step = Forward * CurrentSpeed * DeltaSeconds;

		// Stop at walls, cover and other vehicles: sweep a short probe ahead of the body.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleProbe), false, this);
		FHitResult Hit;
		const FVector ProbeStart = Location + FVector(0.f, 0.f, 45.f);
		if (FMath::Abs(CurrentSpeed) > 1.f && World->LineTraceSingleByChannel(Hit, ProbeStart, ProbeStart + Step.GetSafeNormal() * (Step.Size() + 90.f), PDChannels::WeaponTrace, Params))
		{
			CurrentSpeed = 0.f;
		}
		else
		{
			FVector NewLocation = Location + Step;
			// Follow the ground: downward trace for the road height, keep the wheels on it.
			FHitResult GroundHit;
			if (World->LineTraceSingleByChannel(GroundHit, NewLocation + FVector(0.f, 0.f, 220.f), NewLocation - FVector(0.f, 0.f, 600.f), PDChannels::WeaponTrace, Params))
			{
				GroundZ = GroundHit.ImpactPoint.Z + CastHalfHeight;
				bHasGroundZ = true;
			}
			if (bHasGroundZ)
			{
				NewLocation.Z = FMath::FInterpTo(NewLocation.Z, GroundZ, DeltaSeconds, 12.f);
			}
			SetActorLocationAndRotation(NewLocation, FRotator(0.f, NewYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	else
	{
		if (Throttle > 0.f)
		{
			CurrentSpeed = FMath::Min(CurrentSpeed + FlyAcceleration * DeltaSeconds, FlyMaxSpeed);
		}
		else if (Throttle < 0.f)
		{
			CurrentSpeed = FMath::Max(CurrentSpeed - FlyAcceleration * DeltaSeconds, 0.f);
		}
		else
		{
			CurrentSpeed = FMath::FInterpConstantTo(CurrentSpeed, FlyMaxSpeed * 0.45f, DeltaSeconds, FlyDrag);
		}

		const float NewYaw = OldYaw + CurrentSteer * FlySteerRate * DeltaSeconds;
		const float TargetPitch = CurrentSteer * 8.f * FMath::Clamp(CurrentSpeed / 1200.f, 0.f, 1.f);
		const float TargetRoll = -CurrentSteer * 24.f * FMath::Clamp(CurrentSpeed / 1200.f, 0.f, 1.f);
		CurrentPitch = FMath::FInterpTo(CurrentPitch, TargetPitch, DeltaSeconds, 3.f);
		CurrentRoll = FMath::FInterpTo(CurrentRoll, TargetRoll, DeltaSeconds, 3.f);

		float NewZ = Location.Z;
		if (PC->IsInputKeyDown(EKeys::SpaceBar))
		{
			NewZ += FlyClimbRate * DeltaSeconds;
		}
		if (PC->IsInputKeyDown(EKeys::LeftControl))
		{
			NewZ -= FlyClimbRate * DeltaSeconds;
		}
		NewZ = FMath::Clamp(NewZ, FlyMinZ, FlyMaxZ);

		// Keep the plane inside the arena footprint and above the roofs.
		const FVector Forward = FRotator(0.f, NewYaw, 0.f).Vector();
		FVector NewLocation = Location + Forward * CurrentSpeed * DeltaSeconds;
		NewLocation.Z = NewZ;
		NewLocation.X = FMath::Clamp(NewLocation.X, -5200.f, 5200.f);
		NewLocation.Y = FMath::Clamp(NewLocation.Y, -4200.f, 4200.f);
		SetActorLocationAndRotation(NewLocation, FRotator(CurrentPitch, NewYaw, CurrentRoll), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void APDVehicle::SetDriverCharacter(APDCharacter* InCharacter)
{
	DriverCharacter = InCharacter;
}
