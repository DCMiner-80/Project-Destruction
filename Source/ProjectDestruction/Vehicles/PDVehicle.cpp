#include "Vehicles/PDVehicle.h"

#include "Camera/CameraComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedPlayerInput.h"
#include "FX/PDFX.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "Movement/PDCharacter.h"
#include "PDCoreTypes.h"
#include "PDGameMode.h"
#include "PDPlayerController.h"
#include "ProjectDestruction.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/PDHUDWidget.h"
#include "UnrealClient.h"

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

	// Vehicle health and damage tuning.
	constexpr float PDVehicleCarHealth = 200.f;
	constexpr float PDVehiclePlaneHealth = 150.f;
	constexpr float PDVehicleTankHealth = 400.f;
	constexpr float PDVehicleRunOverSpeed = 450.f;
	constexpr float PDVehicleCrashSpeed = 550.f;
	constexpr float PDVehicleRunOverDamage = 60.f;
	constexpr float PDVehicleRunOverRadius = 180.f;
	constexpr float PDVehicleBlastRadius = 500.f;
	constexpr float PDVehicleTankBlastRadius = 260.f;
	constexpr float PDVehicleTankBlastDamage = 35.f;
	constexpr float PDVehicleWreckDriverDamage = 40.f;
	constexpr float PDVehicleBlastDamage = 120.f;
	constexpr float PDVehicleTankCannonDamage = 80.f;
	constexpr float PDVehicleTankCannonCooldown = 0.9f;
	constexpr float PDVehicleTankCannonRange = 8000.f;
	// Height of the tank cannon ray start above the vehicle root. A standing character capsule spans
	// 0..176 cm, so the ray starts at torso height and a flat shot at 0 degrees hits characters on flat ground.
	constexpr float PDVehicleTankShotHeight = 95.f;
	constexpr float PDVehicleTankRayStartForward = 260.f;
	// Up/down aim: mouse Y pitches the cannon (degrees, positive = up) between these limits.
	constexpr float PDVehicleTankPitchMin = -12.f;
	constexpr float PDVehicleTankPitchMax = 25.f;
	// Barrel visuals: the barrel pivots around its rear end inside the turret (relative to the root).
	constexpr float PDVehicleTankBarrelPivotX = 30.f;
	constexpr float PDVehicleTankBarrelHeight = 205.f;
	constexpr float PDVehicleTankBarrelHalfLength = 160.f;
	constexpr float PDVehiclePlaneCrashSpeed = 1400.f;
	constexpr float PDVehicleCrashCooldown = 0.35f;
	constexpr float PDVehicleRunOverCooldown = 1.f;

	/** Ground height under a point for traces that ignore one vehicle. Without a hit the point itself counts as ground level (the vehicle root sits on the road). */
	float PDVehicleTraceGroundZ(UWorld* World, const FVector& Location, const AActor* Ignore)
	{
		if (World == nullptr)
		{
			return Location.Z;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleGround), false, Ignore);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Location + FVector(0.f, 0.f, 100.f), Location - FVector(0.f, 0.f, 6000.f), PDChannels::WeaponTrace, Params))
		{
			return Hit.ImpactPoint.Z;
		}
		return Location.Z;
	}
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
	Turret = MakePart(TEXT("Turret"));
	Barrel = MakePart(TEXT("Barrel"));
	for (UStaticMeshComponent* Part : { Cabin.Get(), Wing.Get(), TailFin.Get(), Turret.Get(), Barrel.Get() })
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

	EngineAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("EngineAudio"));
	EngineAudio->SetupAttachment(Root);
	EngineAudio->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
	EngineAudio->SetAutoActivate(false);

	// The same look action the character uses on foot: its Y value is "look up" in degrees after the
	// player look sensitivity, so the tank aim follows the same mouse feel and invert-Y setting.
	static ConstructorHelpers::FObjectFinder<UInputAction> LookActionFinder(TEXT("/Game/PD/Input/IA_Look.IA_Look"));
	if (LookActionFinder.Succeeded())
	{
		LookAction = LookActionFinder.Object;
	}
}

void APDVehicle::InitializeVehicle(bool bInFlying, const FLinearColor& Paint)
{
	BuildVisuals(bInFlying ? 1 : 0, Paint);
}

void APDVehicle::InitializeTank(const FLinearColor& Paint)
{
	BuildVisuals(2, Paint);
}

void APDVehicle::BuildVisuals(int32 Kind, const FLinearColor& Paint)
{
	bFlying = (Kind == 1);
	bTank = (Kind == 2);
	bDestroyed = false;
	CannonPitch = 0.f;
	VehicleMaxHealth = bFlying ? PDVehiclePlaneHealth : (bTank ? PDVehicleTankHealth : PDVehicleCarHealth);
	VehicleHealth = VehicleMaxHealth;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	for (UStaticMeshComponent* Part : { Body.Get(), Cabin.Get(), Wing.Get(), TailFin.Get(), Turret.Get() })
	{
		if (Cube && Part)
		{
			Part->SetStaticMesh(Cube);
		}
	}
	if (Cylinder && Barrel)
	{
		Barrel->SetStaticMesh(Cylinder);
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
	MIDs.Reset();
	if (PaintMID) { MIDs.Add(PaintMID); }
	if (GlassMID) { MIDs.Add(GlassMID); }
	if (WheelMID) { MIDs.Add(WheelMID); }

	if (Kind == 0)
	{
		// Car / truck: body 420 x 190 x 75 cm, cabin on top, 4 wheels (62 cm diameter).
		Body->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
		Body->SetRelativeScale3D(FVector(4.2f, 1.9f, 0.75f));
		Cabin->SetRelativeLocation(FVector(-25.f, 0.f, 122.f));
		Cabin->SetRelativeScale3D(FVector(2.0f, 1.62f, 0.58f));
		Wing->SetVisibility(false);
		TailFin->SetVisibility(false);
		Turret->SetVisibility(false);
		Barrel->SetVisibility(false);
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
	else if (Kind == 1)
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
		Turret->SetVisibility(false);
		Barrel->SetVisibility(false);
		for (UStaticMeshComponent* Wheel : Wheels)
		{
			Wheel->SetVisibility(false);
		}
		ChaseCamera->SetRelativeLocation(FVector(-900.f, 0.f, 260.f));
		ChaseCamera->SetRelativeRotation(FRotator(-10.f, 0.f, 0.f));
	}
	else
	{
		// Tank: hull 500 x 240 x 95 cm, low cabin, turret and a 3.2 m cannon barrel forward (+X).
		Body->SetRelativeLocation(FVector(0.f, 0.f, 75.f));
		Body->SetRelativeScale3D(FVector(5.0f, 2.4f, 0.95f));
		Cabin->SetRelativeLocation(FVector(-20.f, 0.f, 150.f));
		Cabin->SetRelativeScale3D(FVector(2.0f, 1.9f, 0.55f));
		Wing->SetVisibility(false);
		TailFin->SetVisibility(false);
		Turret->SetVisibility(true);
		Turret->SetRelativeLocation(FVector(0.f, 0.f, 195.f));
		Turret->SetRelativeScale3D(FVector(1.7f, 1.7f, 0.62f));
		Barrel->SetVisibility(true);
		Barrel->SetRelativeLocation(FVector(190.f, 0.f, 205.f));
		Barrel->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		Barrel->SetRelativeScale3D(FVector(0.28f, 0.28f, 3.2f));
		if (WheelMID) { Barrel->SetMaterial(0, WheelMID); }
		const FVector WheelPos[4] = { FVector(170.f, -112.f, 38.f), FVector(170.f, 112.f, 38.f), FVector(-170.f, -112.f, 38.f), FVector(-170.f, 112.f, 38.f) };
		for (int32 Index = 0; Index < Wheels.Num(); ++Index)
		{
			UStaticMeshComponent* Wheel = Wheels[Index];
			Wheel->SetVisibility(true);
			Wheel->SetRelativeLocation(WheelPos[Index]);
			Wheel->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			Wheel->SetRelativeScale3D(FVector(0.8f, 0.8f, 0.3f));
			if (WheelMID) { Wheel->SetMaterial(0, WheelMID); }
		}
		ChaseCamera->SetRelativeLocation(FVector(-840.f, 0.f, 430.f));
		ChaseCamera->SetRelativeRotation(FRotator(-17.f, 0.f, 0.f));
	}

	if (PaintMID)
	{
		Body->SetMaterial(0, PaintMID);
		Wing->SetMaterial(0, PaintMID);
		TailFin->SetMaterial(0, PaintMID);
		Turret->SetMaterial(0, PaintMID);
	}
	if (GlassMID) { Cabin->SetMaterial(0, GlassMID); }

	if (!bFlying)
	{
		// Drop the parked vehicle onto the road right away, so it does not float until the first drive input.
		// The model is built with the wheel bottom at relative Z 0, so the actor root sits on the road surface.
		if (UWorld* World = GetWorld())
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleSpawn), false, this);
			FHitResult Hit;
			const FVector Loc = GetActorLocation();
			if (World->LineTraceSingleByChannel(Hit, Loc + FVector(0.f, 0.f, 150.f), Loc - FVector(0.f, 0.f, 800.f), PDChannels::WeaponTrace, Params))
			{
				GroundZ = Hit.ImpactPoint.Z;
				bHasGroundZ = true;
				SetActorLocation(FVector(Loc.X, Loc.Y, GroundZ), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}

	InitEngineAudio();
}

void APDVehicle::InitEngineAudio()
{
	if (!EngineAudio)
	{
		return;
	}
	const TCHAR* SoundPath = bFlying
		? TEXT("/Game/PD/Audio/SW_PlaneEngine.SW_PlaneEngine")
		: TEXT("/Game/PD/Audio/SW_CarEngine.SW_CarEngine");
	USoundWave* Wave = LoadObject<USoundWave>(nullptr, SoundPath);
	if (Wave == nullptr)
	{
		UE_LOG(LogPD, Verbose, TEXT("PDVehicle: engine sound %s missing, vehicle stays silent."), SoundPath);
		return;
	}
	Wave->bLooping = true;
	EngineAudio->SetSound(Wave);
	EngineAudio->SetVolumeMultiplier(0.25f);
	EngineAudio->SetPitchMultiplier(0.8f);
}

void APDVehicle::StartEngineAudio()
{
	if (bDestroyed || !EngineAudio || EngineAudio->Sound == nullptr)
	{
		return;
	}
	if (!bEngineStarted)
	{
		EngineAudio->Play();
		bEngineStarted = true;
	}
}

void APDVehicle::StopEngineAudio()
{
	if (EngineAudio && bEngineStarted)
	{
		EngineAudio->Stop();
		bEngineStarted = false;
	}
}

void APDVehicle::UpdateEngineAudio()
{
	if (!EngineAudio || !bEngineStarted)
	{
		return;
	}
	const float SpeedAlpha = bFlying
		? FMath::Clamp(CurrentSpeed / FlyMaxSpeed, 0.f, 1.f)
		: FMath::Clamp(FMath::Abs(CurrentSpeed) / GroundMaxSpeed, 0.f, 1.f);
	EngineAudio->SetVolumeMultiplier(FMath::Lerp(0.25f, 0.65f, SpeedAlpha));
	EngineAudio->SetPitchMultiplier(FMath::Lerp(0.75f, 1.7f, SpeedAlpha));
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
		if (!IsValid(Vehicle) || Vehicle->bDestroyed)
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
	Best->StartEngineAudio();
	// Hide the driver while driving: bots cannot shoot or kill the parked character.
	Character->SetActorHiddenInGame(true);
	Character->SetActorEnableCollision(false);
	PC->Possess(Best);
	UE_LOG(LogPD, Log, TEXT("PDVehicle: %s entered by %s at (%.0f,%.0f,%.0f)."), *Best->GetName(), *Character->GetName(), Character->GetActorLocation().X, Character->GetActorLocation().Y, Character->GetActorLocation().Z);
	return true;
}

void APDVehicle::ExitVehicle(APlayerController* PC)
{
	ExitVehicleInternal(PC, false);
}

void APDVehicle::ForceExitVehicle(APlayerController* PC)
{
	ExitVehicleInternal(PC, true);
}

void APDVehicle::UnPossessed()
{
	Super::UnPossessed();
	StopEngineAudio();
	DriverCharacter = nullptr;
}

void APDVehicle::ExitVehicleInternal(APlayerController* PC, bool bForce)
{
	if (PC == nullptr)
	{
		return;
	}
	UWorld* World = GetWorld();
	APDCharacter* Character = DriverCharacter.Get();
	if (!IsValid(Character) || World == nullptr)
	{
		DriverCharacter = nullptr;
		StopEngineAudio();
		return;
	}

	// Find the ground under the vehicle so the player never drops out of the sky or into a wall.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleExit), false, this);
	Params.AddIgnoredActor(Character);
	const FVector CarLocation = GetActorLocation();
	FHitResult GroundHit;
	float ExitGroundZ = CarLocation.Z;
	if (World->LineTraceSingleByChannel(GroundHit, CarLocation + FVector(0.f, 0.f, 100.f), CarLocation - FVector(0.f, 0.f, 6000.f), PDChannels::WeaponTrace, Params))
	{
		ExitGroundZ = GroundHit.ImpactPoint.Z;
	}
	if (!bForce && bFlying && CarLocation.Z - ExitGroundZ > 300.f)
	{
		// Plane is too high to step out: stay in the air, the pilot must descend (or land) first. Keep the airspeed.
		UE_LOG(LogPD, Verbose, TEXT("PDVehicle: %s exit refused, %.0f cm above ground."), *GetName(), CarLocation.Z - ExitGroundZ);
		return;
	}
	CurrentSpeed = 0.f;
	CurrentSteer = 0.f;

	// Try right, left, then behind the vehicle; use the first spot where the character capsule fits.
	// The hidden driver has collision off, so GetSimpleCollisionCylinder would return 0: read the capsule directly.
	float Radius = 34.f;
	float HalfHeight = 88.f;
	if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
	{
		Radius = Capsule->GetScaledCapsuleRadius();
		HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	}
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
	DriverCharacter = nullptr;
	StopEngineAudio();
	UE_LOG(LogPD, Log, TEXT("PDVehicle: %s exited at (%.0f,%.0f,%.0f)."), *GetName(), ExitLocation.X, ExitLocation.Y, ExitLocation.Z);
}

float APDVehicle::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDestroyed || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	FVector HitPoint = GetActorLocation();
	FVector ShotDir = FVector::ZeroVector;
	if (DamageEvent.GetTypeID() == FPointDamageEvent::ClassID)
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		HitPoint = PointEvent.HitInfo.ImpactPoint;
		ShotDir = PointEvent.ShotDirection;
	}
	ApplyVehicleDamage(DamageAmount, HitPoint, ShotDir);
	return DamageAmount;
}

void APDVehicle::ApplyVehicleDamage(float Damage, const FVector& HitPoint, const FVector& ShotDir)
{
	if (bDestroyed || Damage <= 0.f || bTestInput)
	{
		return;
	}
	VehicleHealth -= Damage;
	UE_LOG(LogPD, Verbose, TEXT("PDVehicle: %s took %.0f damage (health %.0f/%.0f)."), *GetName(), Damage, FMath::Max(0.f, VehicleHealth), VehicleMaxHealth);
	if (VehicleHealth <= 0.f)
	{
		DestroyVehicle();
	}
}

void APDVehicle::DamageBot(APDCharacter* Bot, float Damage, const FVector& HitPoint)
{
	if (!IsValid(Bot) || Bot->IsPlayerControlled() || Bot == DriverCharacter.Get())
	{
		return;
	}
	if (UPDHealthComponent* Health = Bot->FindComponentByClass<UPDHealthComponent>())
	{
		if (!Health->IsDead())
		{
			Health->ApplyDirectDamage(Damage, HitPoint, this);
		}
	}
}

void APDVehicle::HandleCrash(float Damage, AActor* HitActor)
{
	if (bDestroyed || Damage <= 0.f)
	{
		return;
	}
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (Now - LastCrashTime < PDVehicleCrashCooldown)
	{
		return;
	}
	LastCrashTime = Now;
	const float Applied = FMath::Max(5.f, Damage);
	UE_LOG(LogPD, Log, TEXT("PDVehicle: crash %s into %s, %.0f damage."), *GetName(), HitActor ? *HitActor->GetName() : TEXT("ground"), Applied);
	ApplyVehicleDamage(Applied, GetActorLocation(), FVector::ZeroVector);
}

void APDVehicle::CheckRunOver(const FVector& Forward)
{
	if (bDestroyed || bTestInput || FMath::Abs(CurrentSpeed) < PDVehicleRunOverSpeed)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const FVector Front = GetActorLocation() + Forward * 200.f;
	for (TActorIterator<APDCharacter> It(World); It; ++It)
	{
		APDCharacter* Bot = *It;
		if (!IsValid(Bot) || Bot == DriverCharacter.Get() || Bot->IsPlayerControlled())
		{
			continue;
		}
		if (FVector::DistSquared2D(Bot->GetActorLocation(), Front) > FMath::Square(PDVehicleRunOverRadius))
		{
			continue;
		}
		if (double* LastTime = RunOverTimes.Find(TWeakObjectPtr<APDCharacter>(Bot)))
		{
			if (Now - *LastTime < PDVehicleRunOverCooldown)
			{
				continue;
			}
		}
		if (RunOverTimes.Num() > 64)
		{
			RunOverTimes.Reset();
		}
		RunOverTimes.Add(TWeakObjectPtr<APDCharacter>(Bot), Now);
		UE_LOG(LogPD, Log, TEXT("PDVehicle: ran over %s at %.0f cm/s."), *Bot->GetName(), FMath::Abs(CurrentSpeed));
		DamageBot(Bot, PDVehicleRunOverDamage, Bot->GetActorLocation());
		CurrentSpeed *= 0.55f;
		break;
	}
}

void APDVehicle::FireTankCannon()
{
	UWorld* World = GetWorld();
	if (World == nullptr || bDestroyed)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastTankFireTime < PDVehicleTankCannonCooldown)
	{
		return;
	}
	LastTankFireTime = Now;
	const FVector Forward = GetActorForwardVector();
	// The ray starts at torso height in front of the hull: a ray from the barrel (205 cm above
	// the root) would pass over a standing character (capsule top at 176 cm). The shot then
	// follows the cannon pitch set with mouse up/down.
	const FVector AimDir = FRotator(CannonPitch, GetActorRotation().Yaw, 0.f).Vector();
	const FVector BarrelCenter = Barrel ? Barrel->GetComponentLocation() : GetActorLocation() + FVector(0.f, 0.f, PDVehicleTankBarrelHeight);
	const FVector Muzzle = BarrelCenter + AimDir * PDVehicleTankBarrelHalfLength;
	const FVector RayStart = GetActorLocation() + Forward * PDVehicleTankRayStartForward + FVector(0.f, 0.f, PDVehicleTankShotHeight);
	const FVector RayEnd = RayStart + AimDir * PDVehicleTankCannonRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleCannon), false, this);
	if (APDCharacter* Driver = DriverCharacter.Get())
	{
		Params.AddIgnoredActor(Driver);
	}
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, RayStart, RayEnd, PDChannels::WeaponTrace, Params);
	const FVector EndPoint = bHit ? Hit.ImpactPoint : RayEnd;
	FPDFX::SpawnMuzzleFlash(World, Muzzle, AimDir, 3.f);
	FPDFX::ShakeLocalPlayers(World, GetActorLocation(), 1500.f, 4.f);
	FString HitName = TEXT("none");
	AActor* const DirectHitActor = bHit ? Hit.GetActor() : nullptr;
	bool bHitBot = false;
	bool bKilledBot = false;
	if (bHit)
	{
		if (APDCharacter* Bot = Cast<APDCharacter>(DirectHitActor))
		{
			HitName = Bot->GetName();
			DamageBot(Bot, PDVehicleTankCannonDamage, Hit.ImpactPoint);
			bHitBot = true;
			const UPDHealthComponent* Health = IsValid(Bot) ? Bot->FindComponentByClass<UPDHealthComponent>() : nullptr;
			bKilledBot = Health != nullptr && Health->IsDead();
		}
		else if (DirectHitActor != nullptr)
		{
			HitName = DirectHitActor->GetName();
		}
	}

	// Blast feedback: fireball, camera shake, small splash on nearby bots, vehicles and props.
	const FVector BlastCenter = EndPoint;
	FPDFX::SpawnExplosion(World, BlastCenter, PDVehicleTankBlastRadius, FLinearColor(1.f, 0.58f, 0.18f, 1.f));
	FPDFX::ShakeLocalPlayers(World, BlastCenter, 900.f, 3.f);
	int32 BlastBots = 0;
	for (TActorIterator<APDCharacter> It(World); It; ++It)
	{
		APDCharacter* Bot = *It;
		if (!IsValid(Bot) || Bot == DirectHitActor || Bot->IsPlayerControlled() || Bot == DriverCharacter.Get())
		{
			continue;
		}
		const float Dist = FVector::Dist(Bot->GetActorLocation(), BlastCenter);
		if (Dist > PDVehicleTankBlastRadius)
		{
			continue;
		}
		const float Falloff = FMath::Lerp(1.f, 0.25f, FMath::Clamp(Dist / PDVehicleTankBlastRadius, 0.f, 1.f));
		DamageBot(Bot, PDVehicleTankBlastDamage * Falloff, BlastCenter);
		++BlastBots;
		bHitBot = true;
		const UPDHealthComponent* PostHealth = IsValid(Bot) ? Bot->FindComponentByClass<UPDHealthComponent>() : nullptr;
		if (PostHealth != nullptr && PostHealth->IsDead())
		{
			bKilledBot = true;
		}
	}
	const int32 BlastProps = FPDFX::QueueDestructiblesInRadius(World, BlastCenter, PDVehicleTankBlastRadius, 120.f, this);
	APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
	const int32 BlastVehicles = GameMode ? GameMode->DamageVehiclesInRadius(BlastCenter, PDVehicleTankBlastRadius, 60.f, this) : 0;
	if (GameMode != nullptr)
	{
		// Destroyed vehicles report themselves from DestroyVehicle; only props are scored here.
		GameMode->NotifyDestruction(BlastProps, 0, BlastCenter);
	}
	if (bHitBot)
	{
		if (const APDPlayerController* PDController = Cast<APDPlayerController>(GetController()))
		{
			if (UPDHUDWidget* HUD = PDController->GetHUDWidget())
			{
				HUD->ShowVehicleHitMarker(bKilledBot);
			}
		}
	}
	UE_LOG(LogPD, Log, TEXT("PDVehicle: tank fired hit=%s pitch=%.0f blastBots=%d blastVehicles=%d blastProps=%d"), *HitName, CannonPitch, BlastBots, BlastVehicles, BlastProps);
}

void APDVehicle::UpdateCannonVisual()
{
	if (!bTank || Barrel == nullptr)
	{
		return;
	}
	// Rotate the barrel around its rear end in the turret so the muzzle rises and falls with the aim.
	const FVector AimDir = FRotator(CannonPitch, 0.f, 0.f).Vector();
	Barrel->SetRelativeLocation(FVector(PDVehicleTankBarrelPivotX, 0.f, PDVehicleTankBarrelHeight) + AimDir * PDVehicleTankBarrelHalfLength);
	Barrel->SetRelativeRotation(FRotator(90.f - CannonPitch, 0.f, 0.f));
}

void APDVehicle::DestroyVehicle()
{
	if (bDestroyed)
	{
		return;
	}
	bDestroyed = true;
	VehicleHealth = 0.f;
	CurrentSpeed = 0.f;
	CurrentSteer = 0.f;
	UWorld* World = GetWorld();

	// The wreck blast hurts the driver before putting them on the ground.
	if (APDCharacter* Driver = DriverCharacter.Get())
	{
		if (UPDHealthComponent* DriverHealth = Driver->GetHealthComponent())
		{
			if (!DriverHealth->IsDead())
			{
				DriverHealth->ApplyDirectDamage(PDVehicleWreckDriverDamage, GetActorLocation(), this);
				UE_LOG(LogPD, Log, TEXT("PDVehicle: %s wreck blast hurt the driver for %.0f."), *GetName(), PDVehicleWreckDriverDamage);
			}
		}
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (IsValid(DriverCharacter.Get()))
		{
			// Force: a plane shot down in the air must not trap the pilot in the wreck.
			ForceExitVehicle(PC);
		}
	}
	DriverCharacter = nullptr;
	StopEngineAudio();
	if (World != nullptr)
	{
		if (APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>())
		{
			GameMode->NotifyDestruction(0, 1, GetActorLocation());
		}
	}

	if (World != nullptr)
	{
		const FVector Loc = GetActorLocation();
		FPDFX::SpawnExplosion(World, Loc + FVector(0.f, 0.f, 40.f), 420.f, FLinearColor(1.f, 0.5f, 0.14f, 1.f));
		FPDFX::SpawnDebris(World, Loc, FVector::UpVector, 260.f, 8, 20.f);
		FPDFX::ShakeLocalPlayers(World, Loc, 1200.f, 6.f);
		for (TActorIterator<APDCharacter> It(World); It; ++It)
		{
			APDCharacter* Bot = *It;
			if (!IsValid(Bot) || Bot->IsPlayerControlled())
			{
				continue;
			}
			if (FVector::DistSquared(Bot->GetActorLocation(), Loc) > FMath::Square(PDVehicleBlastRadius))
			{
				continue;
			}
			DamageBot(Bot, PDVehicleBlastDamage, Loc);
		}
		if (UMaterialInstanceDynamic* WreckMID = FPDFX::MakeBasicMID(this, FLinearColor(0.02f, 0.02f, 0.022f, 1.f), 0.92f))
		{
			MIDs.Add(WreckMID);
			for (UStaticMeshComponent* Part : { Body.Get(), Cabin.Get(), Wing.Get(), TailFin.Get(), Turret.Get(), Barrel.Get() })
			{
				if (Part)
				{
					Part->SetMaterial(0, WreckMID);
				}
			}
		}
		for (UStaticMeshComponent* Wheel : Wheels)
		{
			if (Wheel)
			{
				Wheel->SetVisibility(false);
			}
		}
		if (Body)
		{
			Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	SetActorTickEnabled(false);
	UE_LOG(LogPD, Log, TEXT("PDVehicle: %s destroyed."), *GetName());
}

void APDVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDestroyed || DeltaSeconds <= 0.f)
	{
		return;
	}
	if (GetController() == nullptr)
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
	const APDPlayerController* PDController = Cast<APDPlayerController>(PC);
	const FKey ExitKey = PDController ? PDController->GetVehicleKey() : EKeys::F;
	if (!bTestInput && (PC->WasInputKeyJustPressed(ExitKey) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left)) && World->GetTimeSeconds() - EnterWorldTime > 0.2)
	{
		ExitVehicle(PC);
		return;
	}
	if (bTank && !bTestInput)
	{
		// Aim the cannon with the character's IA_Look value (Y is positive when the mouse moves up,
		// the input mapping negates MouseY). Its value is the same per-frame look delta in degrees
		// that the character applies to the view on foot, so the tank follows the same mouse feel,
		// look sensitivity and invert-Y setting.
		if (LookAction != nullptr)
		{
			if (const UEnhancedPlayerInput* EnhancedInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput))
			{
				const FVector2D Look = EnhancedInput->GetActionValue(LookAction).Get<FVector2D>();
				float AimDelta = Look.Y;
				if (const APDPlayerController* LookPC = Cast<APDPlayerController>(PC))
				{
					AimDelta *= LookPC->GetLookSensitivity();
					if (LookPC->IsLookYInverted())
					{
						AimDelta = -AimDelta;
					}
				}
				const float NewPitch = FMath::Clamp(CannonPitch + AimDelta, PDVehicleTankPitchMin, PDVehicleTankPitchMax);
				if (!FMath::IsNearlyEqual(NewPitch, CannonPitch))
				{
					CannonPitch = NewPitch;
					UpdateCannonVisual();
				}
			}
		}
		if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			FireTankCannon();
			if (bDestroyed)
			{
				return;
			}
		}
	}

	const float Throttle = bTestInput
		? TestThrottle
		: ((PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f));
	const float Steer = bTestInput
		? TestSteer
		: ((PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f));
	const bool bClimbInput = bTestInput ? bTestClimb : PC->IsInputKeyDown(EKeys::SpaceBar);
	const bool bDescendInput = bTestInput ? bTestDescend : PC->IsInputKeyDown(EKeys::LeftControl);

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
			const float ImpactSpeed = FMath::Abs(CurrentSpeed);
			APDCharacter* HitChar = Cast<APDCharacter>(Hit.GetActor());
			if (HitChar != nullptr && !HitChar->IsPlayerControlled() && HitChar != DriverCharacter.Get())
			{
				if (ImpactSpeed >= PDVehicleRunOverSpeed)
				{
					UE_LOG(LogPD, Log, TEXT("PDVehicle: ran over %s at %.0f cm/s."), *HitChar->GetName(), ImpactSpeed);
					DamageBot(HitChar, PDVehicleRunOverDamage, Hit.ImpactPoint);
				}
			}
			else if (ImpactSpeed > PDVehicleCrashSpeed && !bTestInput)
			{
				// Crash dust puff on the wall or car that was hit, bigger for faster crashes.
				FPDFX::SpawnDustBurst(World, Hit.ImpactPoint, Hit.ImpactNormal, FMath::Clamp(ImpactSpeed / 900.f, 1.f, 4.f));
				HandleCrash(ImpactSpeed * 0.05f, Hit.GetActor());
			}
			CurrentSpeed = 0.f;
			if (bDestroyed)
			{
				return;
			}
		}
		else
		{
			FVector NewLocation = Location + Step;
			// Follow the ground: downward trace for the road height, keep the wheels on it.
			FHitResult GroundHit;
			if (World->LineTraceSingleByChannel(GroundHit, NewLocation + FVector(0.f, 0.f, 220.f), NewLocation - FVector(0.f, 0.f, 600.f), PDChannels::WeaponTrace, Params))
			{
				GroundZ = GroundHit.ImpactPoint.Z;
				bHasGroundZ = true;
			}
			if (bHasGroundZ)
			{
				NewLocation.Z = FMath::FInterpTo(NewLocation.Z, GroundZ, DeltaSeconds, 12.f);
			}
			SetActorLocationAndRotation(NewLocation, FRotator(0.f, NewYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
		CheckRunOver(Forward);
		if (bDestroyed)
		{
			return;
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
		if (bClimbInput)
		{
			NewZ += FlyClimbRate * DeltaSeconds;
		}
		if (bDescendInput)
		{
			NewZ -= FlyClimbRate * DeltaSeconds;
		}
		NewZ = FMath::Clamp(NewZ, FlyMinZ, FlyMaxZ);

		// Low fast flight scrapes the ground: light damage and a speed loss.
		if (NewZ <= FlyMinZ + 1.f && CurrentSpeed > PDVehiclePlaneCrashSpeed && !bTestInput)
		{
			HandleCrash(40.f, nullptr);
			if (bDestroyed)
			{
				return;
			}
			CurrentSpeed *= 0.4f;
			NewZ = FlyMinZ + 60.f;
		}

		// Keep the plane inside the arena footprint and above the roofs.
		const FVector Forward = FRotator(0.f, NewYaw, 0.f).Vector();
		FVector NewLocation = Location + Forward * CurrentSpeed * DeltaSeconds;
		NewLocation.Z = NewZ;
		NewLocation.X = FMath::Clamp(NewLocation.X, -5200.f, 5200.f);
		NewLocation.Y = FMath::Clamp(NewLocation.Y, -4200.f, 4200.f);
		SetActorLocationAndRotation(NewLocation, FRotator(CurrentPitch, NewYaw, CurrentRoll), false, nullptr, ETeleportType::TeleportPhysics);
	}

	UpdateEngineAudio();
}

bool APDVehicle::TickSelfTest(APDCharacter* Character, APlayerController* PC, float DeltaSeconds)
{
	static int32 Step = 0;
	static float StepTime = 0.f;
	static float SelfTestTimer = 0.f;
	static TWeakObjectPtr<APDVehicle> TestCar;
	static TWeakObjectPtr<APDVehicle> TestPlane;
	static TWeakObjectPtr<APDVehicle> TestTank;
	static TWeakObjectPtr<APDCharacter> TestCharacter;
	static FVector StepStart = FVector::ZeroVector;
	static TWeakObjectPtr<UWorld> TestWorld;
	static FVector TestLandLoc = FVector::ZeroVector;
	static TWeakObjectPtr<APDCharacter> BotTestMelee;
	static TWeakObjectPtr<APDCharacter> BotTestShooter;
	static float BotTestHealthBefore = -1.f;

	auto Fail = [PC](const TCHAR* Reason) -> bool
	{
		UE_LOG(LogPD, Log, TEXT("PDVehicle: SELFTEST FAIL: %s"), Reason);
		// Never leave the player inside a test vehicle: the rest of the game and test hooks need the character.
		if (PC != nullptr)
		{
			if (APDVehicle* Driven = Cast<APDVehicle>(PC->GetPawn()))
			{
				Driven->bTestInput = false;
				Driven->TestThrottle = 0.f;
				Driven->TestSteer = 0.f;
				Driven->bTestClimb = false;
				Driven->bTestDescend = false;
				// Force: a failed test must never leave the player inside a vehicle (even high in the plane).
				Driven->ForceExitVehicle(PC);
			}
		}
		if (APDVehicle* Car = TestCar.Get())
		{
			Car->bTestInput = false;
			Car->TestThrottle = 0.f;
			Car->TestSteer = 0.f;
		}
		if (APDVehicle* Plane = TestPlane.Get())
		{
			Plane->bTestInput = false;
			Plane->bTestClimb = false;
			Plane->bTestDescend = false;
		}
		if (APDVehicle* Tank = TestTank.Get())
		{
			Tank->bTestInput = false;
			Tank->TestThrottle = 0.f;
			Tank->TestSteer = 0.f;
			Tank->CannonPitch = 0.f;
			Tank->UpdateCannonVisual();
		}
		Step = 0;
		StepTime = 0.f;
		SelfTestTimer = 0.f;
		TestCar = nullptr;
		TestPlane = nullptr;
		TestTank = nullptr;
		TestCharacter = nullptr;
		return false;
	};
	auto GroundZ = [](UWorld* InWorld, const FVector& At, const AActor* Ignore) -> float
	{
		return PDVehicleTraceGroundZ(InWorld, At, Ignore);
	};

	UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (World == nullptr)
	{
		return Fail(TEXT("no player controller or world"));
	}
	if (Step != 0 && (!TestWorld.IsValid() || TestWorld.Get() != World))
	{
		// A new world (map reload) starts the test from the top.
		Step = 0;
		StepTime = 0.f;
		SelfTestTimer = 0.f;
		TestCar = nullptr;
		TestPlane = nullptr;
		TestTank = nullptr;
		TestCharacter = nullptr;
	}
	TestWorld = World;
	SelfTestTimer += DeltaSeconds;
	if (SelfTestTimer > 45.f)
	{
		return Fail(TEXT("timeout"));
	}

	if (Step == 0)
	{
		APDCharacter* PlayerChar = Character;
		if (PlayerChar == nullptr)
		{
			PlayerChar = Cast<APDCharacter>(PC->GetPawn());
		}
		if (PlayerChar == nullptr)
		{
			for (TActorIterator<APDCharacter> It(World); It; ++It)
			{
				if (It->IsPlayerControlled())
				{
					PlayerChar = *It;
					break;
				}
			}
		}
		if (PlayerChar == nullptr)
		{
			for (TActorIterator<APDCharacter> It(World); It; ++It)
			{
				if (It->GetController() == nullptr && It->IsHidden())
				{
					PlayerChar = *It;
					break;
				}
			}
		}
		if (PlayerChar == nullptr)
		{
			return Fail(TEXT("no player character"));
		}
		TestCar = nullptr;
		TestPlane = nullptr;
		for (TActorIterator<APDVehicle> It(World); It; ++It)
		{
			APDVehicle* Vehicle = *It;
			if (!IsValid(Vehicle) || Vehicle->bDestroyed || Vehicle->bTank)
			{
				continue;
			}
			if (Vehicle->bFlying)
			{
				if (!TestPlane.IsValid())
				{
					TestPlane = Vehicle;
				}
			}
			else if (!TestCar.IsValid())
			{
				TestCar = Vehicle;
			}
		}
		if (!TestCar.IsValid() || !TestPlane.IsValid())
		{
			return Fail(TEXT("car or plane missing"));
		}
		TestCharacter = PlayerChar;
		UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test start (car=%s plane=%s)."), *TestCar->GetName(), *TestPlane->GetName());

		APDVehicle* Car = TestCar.Get();
		// The spawn lane has a parked car 4.5 m ahead; move the test car to the open south alley for a straight drive.
		Car->SetActorLocationAndRotation(FVector(-3900.f, -2300.f, 2.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		const FVector CarLoc = Car->GetActorLocation();
		PlayerChar->SetActorLocation(CarLoc - Car->GetActorRightVector() * 200.f + FVector(0.f, 0.f, 40.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (!TryEnterNearest(PlayerChar, PC) || PC->GetPawn() != Car)
		{
			return Fail(TEXT("could not enter the car"));
		}
		Car->bTestInput = true;
		Car->TestThrottle = 0.f;
		Car->TestSteer = 0.f;
		StepStart = Car->GetActorLocation();
		Step = 1;
		StepTime = 0.f;
		return true;
	}

	APDCharacter* PlayerChar = TestCharacter.Get();
	if (!IsValid(PlayerChar))
	{
		return Fail(TEXT("player character lost"));
	}

	if (Step == 1)
	{
		APDVehicle* Car = TestCar.Get();
		if (!IsValid(Car))
		{
			return Fail(TEXT("car lost"));
		}
		Car->TestThrottle = 1.f;
		Car->TestSteer = 0.f;
		StepTime += DeltaSeconds;
		if (StepTime < 2.f)
		{
			return true;
		}
		const float Moved = FVector::Dist2D(Car->GetActorLocation(), StepStart);
		Car->TestThrottle = 0.f;
		if (Moved < 250.f)
		{
			if (PC->GetPawn() == Car)
			{
				Car->ExitVehicle(PC);
			}
			Car->bTestInput = false;
			return Fail(TEXT("car did not drive far enough"));
		}
		UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test car drove %.0f cm."), Moved);
		// Normal drive mode from here: the test bots below damage the car through ApplyVehicleDamage.
		Car->TestSteer = 0.f;
		Car->bTestInput = false;
		Step = 6;
		StepTime = 0.f;
		return true;
	}

	if (Step == 6)
	{
		// Rusher bot beside the driven car: it must run at the car and hurt it with melee hits (bot vs driven vehicle).
		APDVehicle* Car = TestCar.Get();
		APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
		if (!IsValid(Car) || GameMode == nullptr)
		{
			return Fail(TEXT("car lost during the bot test"));
		}
		StepTime += DeltaSeconds;
		if (BotTestHealthBefore < 0.f)
		{
			float CarRadius = 0.f;
			float CarHalfHeight = 0.f;
			Car->GetSimpleCollisionCylinder(CarRadius, CarHalfHeight);
			const float SpawnOffset = FMath::Clamp(CarRadius + 45.f, 110.f, 190.f);
			const FVector CarLoc = Car->GetActorLocation();
			const FVector Sides[4] = { Car->GetActorRightVector(), -Car->GetActorRightVector(), Car->GetActorForwardVector(), -Car->GetActorForwardVector() };
			const FCollisionShape BotShape = FCollisionShape::MakeCapsule(30.f, 88.f);
			FCollisionQueryParams BotSpawnParams(SCENE_QUERY_STAT(PDVehicleMeleeBot), false, Car);
			BotSpawnParams.AddIgnoredActor(PlayerChar);
			FVector SpawnLoc = FVector::ZeroVector;
			bool bFreeSpot = false;
			for (const FVector& Side : Sides)
			{
				const FVector TryLoc = CarLoc + Side * SpawnOffset + FVector(0.f, 0.f, 95.f);
				if (!World->OverlapBlockingTestByChannel(TryLoc, FQuat::Identity, ECC_Pawn, BotShape, BotSpawnParams))
				{
					SpawnLoc = TryLoc;
					bFreeSpot = true;
					break;
				}
			}
			if (!bFreeSpot)
			{
				return Fail(TEXT("no free spot for the melee test bot"));
			}
			BotTestMelee = GameMode->SpawnBotAtTransform(FTransform(FRotator::ZeroRotator, SpawnLoc), 4);
			if (!BotTestMelee.IsValid())
			{
				return Fail(TEXT("could not spawn the melee test bot"));
			}
			BotTestHealthBefore = Car->VehicleHealth;
			return true;
		}
		if (Car->VehicleHealth < BotTestHealthBefore - 0.01f)
		{
			UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test melee bot hurt the driven car %.0f -> %.0f health."), BotTestHealthBefore, Car->VehicleHealth);
			if (APDCharacter* MeleeBot = BotTestMelee.Get())
			{
				MeleeBot->Destroy();
			}
			BotTestMelee = nullptr;
			BotTestHealthBefore = -1.f;
			Step = 7;
			StepTime = 0.f;
			return true;
		}
		if (StepTime > 4.f)
		{
			if (APDCharacter* MeleeBot = BotTestMelee.Get())
			{
				MeleeBot->Destroy();
			}
			BotTestMelee = nullptr;
			return Fail(TEXT("melee bot did not hurt the driven car"));
		}
		return true;
	}

	if (Step == 7)
	{
		// Rifle bot in front of the driven car: it must see the car and hurt it with bullets (bot vs driven vehicle).
		APDVehicle* Car = TestCar.Get();
		APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
		if (!IsValid(Car) || GameMode == nullptr)
		{
			return Fail(TEXT("car lost during the shooter test"));
		}
		StepTime += DeltaSeconds;
		if (!BotTestShooter.IsValid() && BotTestHealthBefore <= -0.5f)
		{
			const FVector CarLoc = Car->GetActorLocation();
			const float ShooterDistance = 480.f;
			const FVector Dirs[4] = { Car->GetActorForwardVector(), -Car->GetActorForwardVector(), Car->GetActorRightVector(), -Car->GetActorRightVector() };
			const FCollisionShape BotShape = FCollisionShape::MakeCapsule(30.f, 88.f);
			FCollisionQueryParams BotSpawnParams(SCENE_QUERY_STAT(PDVehicleShooterBot), false, Car);
			BotSpawnParams.AddIgnoredActor(PlayerChar);
			FCollisionQueryParams SightParams(SCENE_QUERY_STAT(PDVehicleShooterSight), false, Car);
			SightParams.AddIgnoredActor(PlayerChar);
			FVector SpawnLoc = FVector::ZeroVector;
			bool bClearSpot = false;
			for (const FVector& Dir : Dirs)
			{
				const FVector TryLoc = CarLoc + Dir * ShooterDistance + FVector(0.f, 0.f, 95.f);
				if (World->OverlapBlockingTestByChannel(TryLoc, FQuat::Identity, ECC_Pawn, BotShape, BotSpawnParams))
				{
					continue;
				}
				FHitResult SightHit;
				if (World->LineTraceSingleByChannel(SightHit, TryLoc + FVector(0.f, 0.f, 60.f), CarLoc + FVector(0.f, 0.f, 60.f), PDChannels::WeaponTrace, SightParams))
				{
					continue;
				}
				SpawnLoc = TryLoc;
				bClearSpot = true;
				break;
			}
			if (!bClearSpot)
			{
				return Fail(TEXT("no clear spot for the shooter test bot"));
			}
			const FVector ToCar = (CarLoc - SpawnLoc).GetSafeNormal2D();
			BotTestShooter = GameMode->SpawnBotAtTransform(FTransform(ToCar.Rotation(), SpawnLoc), 0);
			if (!BotTestShooter.IsValid())
			{
				return Fail(TEXT("could not spawn the shooter test bot"));
			}
			BotTestHealthBefore = Car->VehicleHealth;
			return true;
		}
		if (BotTestShooter.IsValid() && Car->VehicleHealth < BotTestHealthBefore - 0.01f)
		{
			UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test shooter bot hurt the driven car %.0f -> %.0f health."), BotTestHealthBefore, Car->VehicleHealth);
			if (APDCharacter* ShooterBot = BotTestShooter.Get())
			{
				ShooterBot->Destroy();
			}
			BotTestShooter = nullptr;
			BotTestHealthBefore = -1.f;
			Car->ExitVehicle(PC);
			if (PC->GetPawn() != PlayerChar || PlayerChar->IsHidden())
			{
				return Fail(TEXT("car exit did not restore the character"));
			}
			if (PlayerChar->GetActorLocation().Z < 80.f)
			{
				return Fail(TEXT("car exit placed the character too low"));
			}
			UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test car exit height ok (Z=%.0f)."), PlayerChar->GetActorLocation().Z);
			Step = 2;
			StepTime = 0.f;
			return true;
		}
		if (StepTime > 8.f)
		{
			if (APDCharacter* ShooterBot = BotTestShooter.Get())
			{
				ShooterBot->Destroy();
			}
			BotTestShooter = nullptr;
			return Fail(TEXT("shooter bot did not hurt the driven car"));
		}
		return true;
	}

	// Steps 2..4 drive the plane; step 5 only uses the tank.
	APDVehicle* Plane = TestPlane.Get();
	if (Step != 5 && !IsValid(Plane))
	{
		return Fail(TEXT("plane lost"));
	}

	if (Step == 2)
	{
		const FVector PlaneLoc = Plane->GetActorLocation();
		PlayerChar->SetActorLocation(PlaneLoc - Plane->GetActorRightVector() * 200.f + FVector(0.f, 0.f, 40.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (!TryEnterNearest(PlayerChar, PC) || PC->GetPawn() != Plane)
		{
			return Fail(TEXT("could not enter the plane"));
		}
		Plane->bTestInput = true;
		Plane->TestThrottle = 1.f;
		Plane->TestSteer = 0.f;
		Plane->bTestClimb = true;
		Plane->bTestDescend = false;
		StepStart = Plane->GetActorLocation();
		Step = 3;
		StepTime = 0.f;
		return true;
	}

	if (Step == 3)
	{
		Plane->TestThrottle = 1.f;
		Plane->TestSteer = 0.f;
		Plane->bTestClimb = true;
		Plane->bTestDescend = false;
		StepTime += DeltaSeconds;
		const FVector PlaneLoc = Plane->GetActorLocation();
		const float Height = PlaneLoc.Z - GroundZ(World, PlaneLoc, Plane);
		if (StepTime >= 1.5f && (Height >= 350.f || StepTime >= 4.f))
		{
			const float Rose = PlaneLoc.Z - StepStart.Z;
			Plane->bTestClimb = false;
			if (Rose < 100.f || Height <= 300.f)
			{
				Plane->bTestInput = false;
				return Fail(TEXT("plane did not climb high enough"));
			}
			const APawn* BeforePawn = PC->GetPawn();
			Plane->ExitVehicle(PC);
			if (PC->GetPawn() != BeforePawn || PC->GetPawn() != Plane)
			{
				Plane->bTestInput = false;
				return Fail(TEXT("high plane exit was not refused"));
			}
			UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test high exit refused at %.0f cm above ground."), Height);
			// Bring the plane down near the ground, then exit normally.
			FVector LandLoc = PlaneLoc;
			LandLoc.Z = FMath::Max(FlyMinZ, GroundZ(World, PlaneLoc, Plane) + 120.f);
			TestLandLoc = LandLoc;
			Plane->SetActorLocation(LandLoc, false, nullptr, ETeleportType::TeleportPhysics);
			Plane->CurrentSpeed = 0.f;
			Plane->TestThrottle = 0.f;
			Plane->bTestDescend = true;
			Step = 4;
			StepTime = 0.f;
		}
		return true;
	}

	if (Step == 4)
	{
		Plane->TestThrottle = 0.f;
		Plane->bTestDescend = true;
		StepTime += DeltaSeconds;
		if (StepTime < 0.4f)
		{
			return true;
		}
		Plane->bTestDescend = false;
		// The plane glides forward with throttle 0, so put it back over the same low ground spot before exiting.
		Plane->CurrentSpeed = 0.f;
		Plane->SetActorLocation(TestLandLoc, false, nullptr, ETeleportType::TeleportPhysics);
		Plane->bTestInput = false;
		Plane->ExitVehicle(PC);
		if (PC->GetPawn() != PlayerChar || PlayerChar->IsHidden())
		{
			return Fail(TEXT("plane exit did not restore the character"));
		}
		UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test plane landed and exited."));

		// Tank cannon: enter the tank and check that a flat shot hits a character at torso height.
		APDVehicle* Tank = nullptr;
		for (TActorIterator<APDVehicle> It(World); It; ++It)
		{
			APDVehicle* Candidate = *It;
			if (IsValid(Candidate) && !Candidate->bDestroyed && Candidate->bTank)
			{
				Tank = Candidate;
				break;
			}
		}
		if (Tank == nullptr)
		{
			return Fail(TEXT("tank missing"));
		}
		const FVector TankLoc = Tank->GetActorLocation();
		PlayerChar->SetActorLocation(TankLoc - Tank->GetActorRightVector() * 220.f + FVector(0.f, 0.f, 40.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (!TryEnterNearest(PlayerChar, PC) || PC->GetPawn() != Tank)
		{
			return Fail(TEXT("could not enter the tank"));
		}
		Tank->bTestInput = true;
		Tank->TestThrottle = 0.f;
		Tank->TestSteer = 0.f;
		TestTank = Tank;
		// Screenshot with UI: shows the tank cannon reticle on the HUD while the player drives the tank.
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/PDVehicleTank.png")), true, false);
		UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test tank reticle screenshot requested."));
		Step = 5;
		StepTime = 0.f;
		return true;
	}

	if (Step == 5)
	{
		APDVehicle* Tank = TestTank.Get();
		if (!IsValid(Tank))
		{
			return Fail(TEXT("tank lost"));
		}
		StepTime += DeltaSeconds;
		if (StepTime < 0.2f)
		{
			return true;
		}

		// Face the first open direction around the tank (a wall right in front would block the shot).
		// The direction must be clear for the flat shot and for the raised shot used to check up/down aim.
		const FVector TankLoc = Tank->GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDVehicleTankTest), false, Tank);
		Params.AddIgnoredActor(PlayerChar);
		const float YawOffsets[4] = { 0.f, 90.f, -90.f, 180.f };
		const float RaisedRayDistance = 375.f; // raised dummy ~6 m ahead and 2.5 m up, on the +25 degree aim line
		FVector ShotForward = FVector::ZeroVector;
		FVector ShotRayStart = FVector::ZeroVector;
		FVector ShotRaisedDir = FVector::ZeroVector;
		for (const float YawOffset : YawOffsets)
		{
			const FVector Candidate = FRotator(0.f, Tank->GetActorRotation().Yaw + YawOffset, 0.f).Vector();
			const FVector RayStart = TankLoc + Candidate * PDVehicleTankRayStartForward + FVector(0.f, 0.f, PDVehicleTankShotHeight);
			const FVector RaisedDir = FRotator(PDVehicleTankPitchMax, Candidate.Rotation().Yaw, 0.f).Vector();
			FHitResult BlockHit;
			if (World->LineTraceSingleByChannel(BlockHit, RayStart, RayStart + Candidate * 700.f, PDChannels::WeaponTrace, Params))
			{
				continue;
			}
			// Raised shot line: stop 30 cm before the raised target spot, so only walls and bots in front of it count.
			if (World->LineTraceSingleByChannel(BlockHit, RayStart, RayStart + RaisedDir * (RaisedRayDistance - 30.f), PDChannels::WeaponTrace, Params))
			{
				continue;
			}
			ShotForward = Candidate;
			ShotRayStart = RayStart;
			ShotRaisedDir = RaisedDir;
			break;
		}
		if (ShotForward.IsNearlyZero())
		{
			return Fail(TEXT("no clear space around the tank"));
		}
		Tank->SetActorRotation(FRotator(0.f, ShotForward.Rotation().Yaw, 0.f));

		// Spawns a dummy, fires one cannon shot at the given pitch and returns its health before and after.
		auto ShootDummy = [World, Tank](float Pitch, const FVector& TargetLoc, float& OutBefore, float& OutAfter) -> bool
		{
			Tank->CannonPitch = Pitch;
			Tank->UpdateCannonVisual();
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APDCharacter* Target = World->SpawnActor<APDCharacter>(APDCharacter::StaticClass(), FTransform(FRotator::ZeroRotator, TargetLoc), SpawnParams);
			if (Target == nullptr)
			{
				return false;
			}
			const UPDHealthComponent* Health = Target->FindComponentByClass<UPDHealthComponent>();
			OutBefore = Health ? Health->GetHealth() : 0.f;
			// The self-test fires two shots in one frame; the normal 0.9 s cooldown does not apply here.
			Tank->LastTankFireTime = -1000.f;
			Tank->FireTankCannon();
			OutAfter = Health ? Health->GetHealth() : 0.f;
			Target->Destroy();
			return true;
		};

		// Park the test car 1.9 m beside the flat dummy: shot 1's blast must hurt it (explosive splash on vehicles).
		APDVehicle* SplashCar = TestCar.Get();
		float CarHealthBefore = -1.f;
		if (IsValid(SplashCar) && !SplashCar->bDestroyed)
		{
			const FVector ShotRight = FVector::CrossProduct(FVector::UpVector, ShotForward);
			const FVector CarSpot = TankLoc + ShotForward * 330.f + ShotRight * 190.f;
			SplashCar->SetActorLocationAndRotation(CarSpot, FRotator(0.f, ShotForward.Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			CarHealthBefore = SplashCar->VehicleHealth;
		}

		// Shot 1: the flat shot (0 degrees) must hit a standing bot dummy 3.3 m in front of the hull.
		const FVector FlatTargetLoc = TankLoc + ShotForward * 330.f + FVector(0.f, 0.f, 90.f);
		float FlatBefore = 0.f;
		float FlatAfter = 0.f;
		if (!ShootDummy(0.f, FlatTargetLoc, FlatBefore, FlatAfter))
		{
			return Fail(TEXT("could not spawn the cannon test target"));
		}
		if (FlatAfter >= FlatBefore - 0.01f)
		{
			return Fail(TEXT("tank cannon did not hit the target"));
		}
		UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test tank cannon hit %.0f -> %.0f health."), FlatBefore, FlatAfter);
		if (CarHealthBefore >= 0.f)
		{
			const float CarHealthAfter = IsValid(SplashCar) ? SplashCar->VehicleHealth : 0.f;
			if (CarHealthAfter >= CarHealthBefore - 0.01f)
			{
				return Fail(TEXT("tank cannon blast did not hurt the car"));
			}
			UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test tank blast hurt the car %.0f -> %.0f health."), CarHealthBefore, CarHealthAfter);
			// Screenshot with UI: the vehicle hit marker is visible for a short time after the blast.
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/PDVehicleBlast.png")), true, false);
			UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test blast hit marker screenshot requested."));
		}

		// Shot 2: up/down aim. Max pitch must hit a dummy on the raised aim line, above the flat shot line.
		const FVector RaisedTargetLoc = ShotRayStart + ShotRaisedDir * RaisedRayDistance;
		float RaisedBefore = 0.f;
		float RaisedAfter = 0.f;
		if (!ShootDummy(PDVehicleTankPitchMax, RaisedTargetLoc, RaisedBefore, RaisedAfter))
		{
			return Fail(TEXT("could not spawn the raised cannon test target"));
		}
		if (RaisedAfter >= RaisedBefore - 0.01f)
		{
			return Fail(TEXT("tank cannon up/down aim did not hit the raised target"));
		}
		UE_LOG(LogPD, Log, TEXT("PDVehicle: self-test tank cannon aim hit %.0f -> %.0f health at pitch %.0f."), RaisedBefore, RaisedAfter, PDVehicleTankPitchMax);

		Tank->CannonPitch = 0.f;
		Tank->UpdateCannonVisual();
		Tank->bTestInput = false;
		Tank->ForceExitVehicle(PC);
		TestTank = nullptr;
		if (PC->GetPawn() != PlayerChar || PlayerChar->IsHidden())
		{
			return Fail(TEXT("tank exit did not restore the character"));
		}
		UE_LOG(LogPD, Log, TEXT("PDVehicle: SELFTEST PASS"));
		Step = 0;
		StepTime = 0.f;
		SelfTestTimer = 0.f;
		TestCar = nullptr;
		TestPlane = nullptr;
		TestCharacter = nullptr;
		return false;
	}

	return Fail(TEXT("bad state"));
}

void APDVehicle::SetDriverCharacter(APDCharacter* InCharacter)
{
	DriverCharacter = InCharacter;
}
