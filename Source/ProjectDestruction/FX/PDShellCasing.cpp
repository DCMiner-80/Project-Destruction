#include "FX/PDShellCasing.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PDCoreTypes.h"
#include "ProjectDestruction.h"
#include "TimerManager.h"

namespace
{
	constexpr float CasingGravity = 980.f;
	constexpr float CasingRestitution = 0.36f;
	constexpr float CasingTangentialDamping = 0.6f;
	constexpr float CasingRestSpeed = 95.f;
	constexpr float CasingLifeSeconds = 4.5f;
	constexpr int32 PoolMaxCasingActors = 48;

	/** Per-world free list. Weak pointers: a pooled casing destroyed with the world just drops out. */
	TArray<TWeakObjectPtr<APDShellCasing>> GCasingPool;
	TWeakObjectPtr<UWorld> GCasingPoolWorld;

	FRandomStream MakeCasingStream(const FVector& Location)
	{
		const uint32 Hash = GetTypeHash(FMath::RoundToInt(Location.X)) ^ (GetTypeHash(FMath::RoundToInt(Location.Y)) << 7) ^ (GetTypeHash(FMath::RoundToInt(Location.Z)) << 13);
		return FRandomStream(static_cast<int32>(Hash ^ 0x2f6e2b1u));
	}
}

APDShellCasing::APDShellCasing()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CasingMesh"));
	MeshComp->SetupAttachment(Root);
	MeshComp->SetMobility(EComponentMobility::Movable);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetGenerateOverlapEvents(false);
	MeshComp->SetCastShadow(false);
	MeshComp->bReceivesDecals = false;
	MeshComp->SetCanEverAffectNavigation(false);
}

void APDShellCasing::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LifeTimerHandle);
	}
	for (int32 Index = GCasingPool.Num() - 1; Index >= 0; --Index)
	{
		if (!GCasingPool[Index].IsValid() || GCasingPool[Index].Get() == this)
		{
			GCasingPool.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}
	Super::EndPlay(EndPlayReason);
}

APDShellCasing* APDShellCasing::Acquire(UWorld* World, const FVector& Location, const FVector& InVelocity, const FPDCasingParams& InParams)
{
	if (World == nullptr)
	{
		return nullptr;
	}
	if (GCasingPoolWorld.Get() != World)
	{
		GCasingPool.Reset();
		GCasingPoolWorld = World;
	}

	APDShellCasing* Casing = nullptr;
	while (GCasingPool.Num() > 0)
	{
		const TWeakObjectPtr<APDShellCasing> Candidate = GCasingPool[GCasingPool.Num() - 1];
		GCasingPool.SetNum(GCasingPool.Num() - 1, EAllowShrinking::No);
		if (Candidate.IsValid())
		{
			Casing = Candidate.Get();
			break;
		}
	}
	if (Casing == nullptr)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Casing = World->SpawnActor<APDShellCasing>(APDShellCasing::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);
		if (Casing == nullptr)
		{
			return nullptr;
		}
	}

	Casing->bInPool = false;
	Casing->SetActorHiddenInGame(false);
	Casing->SetActorLocation(Location);
	Casing->Launch(InVelocity, InParams);
	return Casing;
}

void APDShellCasing::Launch(const FVector& InVelocity, const FPDCasingParams& InParams)
{
	const float Length = FMath::Clamp(InParams.Length, 1.2f, 5.5f);
	Radius = FMath::Clamp(InParams.Radius, 0.35f, 1.5f);
	Velocity = InVelocity;
	BounceCount = 0;
	bSettled = false;

	if (UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		if (MeshComp->GetStaticMesh() != Cylinder)
		{
			MeshComp->SetStaticMesh(Cylinder);
		}
	}
	// Engine cylinder is 100 cm tall along local Z.
	MeshComp->SetRelativeScale3D(FVector(Radius * 2.f / 100.f, Radius * 2.f / 100.f, Length / 100.f));

	if (MID == nullptr)
	{
		if (UMaterialInstanceDynamic* NewMID = FPDFX::MakeBasicMID(this, InParams.Color, 0.32f))
		{
			MID = NewMID;
			MeshComp->SetMaterial(0, MID);
		}
	}
	else
	{
		MID->SetVectorParameterValue(FName(TEXT("Color")), InParams.Color);
	}

	FRandomStream Stream = MakeCasingStream(GetActorLocation());
	SetActorRotation(FRotator(Stream.FRandRange(0.f, 180.f), Stream.FRandRange(0.f, 360.f), Stream.FRandRange(0.f, 180.f)).Quaternion());
	AngularVelocity = Stream.VRand() * Stream.FRandRange(420.f, 860.f);

	SetActorTickEnabled(true);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(LifeTimerHandle, this, &APDShellCasing::ReleaseToPool, CasingLifeSeconds, false);
	}
	UE_LOG(LogPD, Verbose, TEXT("PDFX: casing spawned at (%.0f,%.0f,%.0f) vel=(%.0f,%.0f,%.0f) len=%.1f"), GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, Velocity.X, Velocity.Y, Velocity.Z, Length);
}

void APDShellCasing::ReleaseToPool()
{
	if (bInPool)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(LifeTimerHandle);
	}
	bInPool = true;
	bSettled = false;
	Velocity = FVector::ZeroVector;
	AngularVelocity = FVector::ZeroVector;
	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);

	if (GCasingPoolWorld.Get() != World)
	{
		GCasingPool.Reset();
		GCasingPoolWorld = World;
	}
	if (GCasingPool.Num() < PoolMaxCasingActors)
	{
		GCasingPool.Add(this);
	}
	else
	{
		Destroy();
	}
}

void APDShellCasing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bSettled || DeltaSeconds <= 0.f)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	Velocity.Z -= CasingGravity * DeltaSeconds;
	const FVector Prev = GetActorLocation();
	const FVector Next = Prev + Velocity * DeltaSeconds;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDCasing), false, this);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Prev, Next, PDChannels::WeaponTrace, Params))
	{
		const FVector N = Hit.ImpactNormal;
		SetActorLocation(Hit.ImpactPoint + N * (Radius + 0.6f));

		const float VN = FVector::DotProduct(Velocity, N);
		if (VN < 0.f)
		{
			const FVector Reflected = Velocity - (1.f + CasingRestitution) * VN * N;
			const FVector NormalPart = N * FVector::DotProduct(Reflected, N);
			const FVector Tangential = (Reflected - NormalPart) * CasingTangentialDamping;
			Velocity = Tangential + NormalPart;
		}
		++BounceCount;
		AngularVelocity *= 0.55f;

		if (BounceCount == 1)
		{
			UE_LOG(LogPD, Verbose, TEXT("PDFX: casing bounced at (%.0f,%.0f,%.0f) speed=%.0f"), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Velocity.Size());
		}
		if (Velocity.SizeSquared() < FMath::Square(CasingRestSpeed))
		{
			Velocity = FVector::ZeroVector;
			bSettled = true;
			SetActorTickEnabled(false);
			return;
		}
	}
	else
	{
		SetActorLocation(Next);
	}

	AddActorLocalRotation(FRotator(AngularVelocity.X * DeltaSeconds, AngularVelocity.Y * DeltaSeconds, AngularVelocity.Z * DeltaSeconds));

	if (GetActorLocation().Z < -300.f)
	{
		ReleaseToPool();
	}
}
