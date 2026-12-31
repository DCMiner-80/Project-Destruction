#include "FX/PDFX.h"

#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/PDBullet.h"
#include "FX/PDDebris.h"
#include "FX/PDDestructionPump.h"
#include "FX/PDFXActors.h"
#include "FX/PDShellCasing.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Movement/PDCharacter.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectDestruction.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	const TCHAR* const AddMaterialPath = TEXT("/Game/PD/Materials/M_PD_FX_Add.M_PD_FX_Add");
	const TCHAR* const TransMaterialPath = TEXT("/Game/PD/Materials/M_PD_FX_Trans.M_PD_FX_Trans");
	const TCHAR* const HoleDecalPath = TEXT("/Game/PD/Materials/M_PD_Decal_Hole.M_PD_Decal_Hole");
	const TCHAR* const ScorchDecalPath = TEXT("/Game/PD/Materials/M_PD_Decal_Scorch.M_PD_Decal_Scorch");
	const TCHAR* const BasicShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	const FName ColorParam(TEXT("Color"));
	const FName BrightnessParam(TEXT("Brightness"));
	const FName OpacityParam(TEXT("Opacity"));
	const FName RoughnessParam(TEXT("Roughness"));
	const FName DestructTag(TEXT("PDDestructible"));
	const FName EnduringTag(TEXT("PDEnduring"));

	// Global cap on live physics debris chunks and how long each one stays.
	constexpr int32 DebrisMaxActors = 24;
	constexpr float DebrisLifeSeconds = 14.f;

	// Niagara GPU particle systems (engine template copies made by Tools/pd_fx_particles.py).
	const TCHAR* const MOABParticlesPath = TEXT("/Game/PD/FX/NS_PD_MOABBurst.NS_PD_MOABBurst");
	const TCHAR* const MOABSmokePath = TEXT("/Game/PD/FX/NS_PD_MOABSmoke.NS_PD_MOABSmoke");
	const TCHAR* const ImpactParticlesPath = TEXT("/Game/PD/FX/NS_PD_ImpactBurst.NS_PD_ImpactBurst");
	const TCHAR* const ImpactSmokePath = TEXT("/Game/PD/FX/NS_PD_ImpactSmoke.NS_PD_ImpactSmoke");
	// The engine burst systems are small (about 25 cm of fire at scale 1): scale them up to the blast and hit sizes.
	constexpr float MOABParticlesScaleDivisor = 95.f;
	// Hit particles start this far off the surface so the dust depth fade never cuts them at the wall.
	constexpr float ImpactSpawnOffsetCm = 12.f;
	constexpr float ImpactDustScale = 0.6f;
	// Live GPU hit bursts (spark and dust components together); under heavy fire new hits skip particles.
	constexpr int32 ImpactBurstCap = 48;

	/** One-time cache for a Niagara system, loaded on first use. */
	struct FParticleSystemCache
	{
		TStrongObjectPtr<UNiagaraSystem> System;
		bool bTried = false;
	};

	/** Loads a Niagara system once and logs the simulation target of each emitter (GPU or CPU). */
	UNiagaraSystem* LoadParticleSystem(FParticleSystemCache& Cache, const TCHAR* AssetPath, const TCHAR* Label)
	{
		if (!Cache.bTried)
		{
			Cache.bTried = true;
			Cache.System.Reset(LoadObject<UNiagaraSystem>(nullptr, AssetPath));
			if (!Cache.System.IsValid())
			{
				UE_LOG(LogPD, Warning, TEXT("PDFX: GPU particle system missing: %s"), AssetPath);
				return nullptr;
			}
#if WITH_EDITOR
			const TArray<FNiagaraEmitterHandle>& Handles = Cache.System->GetEmitterHandles();
			UE_LOG(LogPD, Log, TEXT("PDFX: %s system loaded (%s), emitters=%d"), Label, AssetPath, Handles.Num());
			for (int32 Index = 0; Index < Handles.Num(); ++Index)
			{
				const FVersionedNiagaraEmitterData* EmitterData = Handles[Index].GetEmitterData();
				const bool bGpuSim = EmitterData != nullptr && EmitterData->SimTarget == ENiagaraSimTarget::GPUComputeSim;
				UE_LOG(LogPD, Log, TEXT("PDFX: %s emitter %d sim=%s enabled=%d"), Label, Index, bGpuSim ? TEXT("GPU") : TEXT("CPU"), Handles[Index].GetIsEnabled() ? 1 : 0);
			}
#endif
		}
		return Cache.System.Get();
	}

	// One cache per particle system, shared by every spawner.
	FParticleSystemCache MOABBurstCache;
	FParticleSystemCache MOABSmokeCache;
	FParticleSystemCache ImpactSparkCache;
	FParticleSystemCache ImpactDustCache;
}

UMaterialInterface* FPDFX::LoadAddMaterial()
{
	return LoadObject<UMaterialInterface>(nullptr, AddMaterialPath);
}

UMaterialInterface* FPDFX::LoadTransMaterial()
{
	return LoadObject<UMaterialInterface>(nullptr, TransMaterialPath);
}

UMaterialInterface* FPDFX::LoadHoleDecalMaterial()
{
	return LoadObject<UMaterialInterface>(nullptr, HoleDecalPath);
}

UMaterialInterface* FPDFX::LoadScorchDecalMaterial()
{
	return LoadObject<UMaterialInterface>(nullptr, ScorchDecalPath);
}

UMaterialInstanceDynamic* FPDFX::MakeFXMID(UObject* Outer, bool bAdditive, const FLinearColor& Color, float Brightness, float Opacity)
{
	if (!Outer)
	{
		return nullptr;
	}
	UMaterialInterface* Base = bAdditive ? LoadAddMaterial() : LoadTransMaterial();
	if (Base)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Outer))
		{
			MID->SetVectorParameterValue(ColorParam, Color);
			MID->SetScalarParameterValue(BrightnessParam, Brightness);
			MID->SetScalarParameterValue(OpacityParam, Opacity);
			return MID;
		}
	}
	// Fallback: lit basic-shape material. Not glowing, but always visible.
	return MakeBasicMID(Outer, Color, 0.4f);
}

UMaterialInstanceDynamic* FPDFX::MakeBasicMID(UObject* Outer, const FLinearColor& Color, float Roughness)
{
	if (!Outer)
	{
		return nullptr;
	}
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, BasicShapeMaterialPath))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Outer))
		{
			MID->SetVectorParameterValue(ColorParam, Color);
			MID->SetScalarParameterValue(RoughnessParam, Roughness);
			return MID;
		}
	}
	return nullptr;
}

void FPDFX::SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction, float Scale)
{
	if (!World)
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APDMuzzleFlashFX* FX = World->SpawnActor<APDMuzzleFlashFX>(APDMuzzleFlashFX::StaticClass(), Location, Direction.Rotation(), SpawnParams))
	{
		FX->SetupFlash(Scale);
	}
}

void FPDFX::SpawnShellCasing(UWorld* World, const FVector& Location, const FVector& Velocity, const FPDCasingParams& Params)
{
	if (!World)
	{
		return;
	}
	// First-person readability: casings are spawned a bit smaller than real size so they do not fill the view.
	FPDCasingParams Scaled = Params;
	Scaled.Length = FMath::Clamp(Params.Length * 0.72f, 1.5f, 5.f);
	Scaled.Radius = FMath::Clamp(Params.Radius * 0.72f, 0.35f, 1.4f);
	APDShellCasing::Acquire(World, Location, Velocity, Scaled);
}

void FPDFX::SpawnImpact(UWorld* World, const FVector& Location, const FVector& Normal, const FLinearColor& SparkColor, float Scale, bool bSpawnDecal, EPDHitSurface Surface, const FVector& TravelDirection)
{
	if (!World)
	{
		return;
	}
	const FVector N = Normal.GetSafeNormal();
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APDImpactFX* FX = World->SpawnActor<APDImpactFX>(APDImpactFX::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams))
	{
		FX->SetupImpact(Normal, SparkColor, Scale, Surface == EPDHitSurface::Metal);
	}

	// GPU spark burst and dust puffs thrown out of the surface along the hit normal.
	SpawnImpactParticles(World, Location, N, Scale, Surface, TravelDirection);

	if (bSpawnDecal)
	{
		if (UMaterialInterface* HoleBase = LoadHoleDecalMaterial())
		{
			if (UMaterialInstanceDynamic* DecalMID = UMaterialInstanceDynamic::Create(HoleBase, World))
			{
				const float HalfSize = 5.5f * FMath::Clamp(Scale, 0.4f, 3.f);
				UGameplayStatics::SpawnDecalAtLocation(World, DecalMID, FVector(10.f, HalfSize, HalfSize), Location + N * 1.5f, N.Rotation(), 30.f);
			}
		}
	}
}

void FPDFX::SpawnExplosion(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color)
{
	if (!World)
	{
		return;
	}
	const float SafeRadius = FMath::Max(50.f, Radius);
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APDExplosionFX* FX = World->SpawnActor<APDExplosionFX>(APDExplosionFX::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams))
	{
		FX->SetupExplosion(SafeRadius, Color);
	}

	// Physical debris chunks thrown out of the blast (capped by a global actor budget inside SpawnDebris).
	const bool bBigBlast = SafeRadius >= 800.f;
	SpawnDebris(World, Location, FVector::UpVector, SafeRadius, bBigBlast ? 7 : 2, bBigBlast ? 30.f : 13.f);

	// Explosion sound: one shared wave, played in 3D with distance falloff, volume grows with radius.
	static TStrongObjectPtr<USoundBase> ExplosionWave;
	static TStrongObjectPtr<USoundAttenuation> ExplosionAttenuation;
	static bool bTriedExplosionWaveLoad = false;
	if (!bTriedExplosionWaveLoad)
	{
		bTriedExplosionWaveLoad = true;
		ExplosionWave.Reset(LoadObject<USoundBase>(nullptr, TEXT("/Game/PD/Audio/SW_Explosion.SW_Explosion")));
		if (!ExplosionWave.IsValid())
		{
			UE_LOG(LogPD, Warning, TEXT("PDFX: failed to load /Game/PD/Audio/SW_Explosion, explosions stay silent."));
		}
	}
	if (!ExplosionAttenuation.IsValid())
	{
		USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(GetTransientPackage(), NAME_None, RF_Transient);
		Attenuation->Attenuation.bAttenuate = true;
		Attenuation->Attenuation.bSpatialize = true;
		Attenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		Attenuation->Attenuation.AttenuationShapeExtents = FVector(500.f, 0.f, 0.f);
		Attenuation->Attenuation.FalloffDistance = 8000.f;
		ExplosionAttenuation.Reset(Attenuation);
	}
	if (ExplosionWave.IsValid() && ExplosionAttenuation.IsValid())
	{
		const float Volume = FMath::Clamp(SafeRadius / 700.f, 0.45f, 1.8f);
		UGameplayStatics::PlaySoundAtLocation(World, ExplosionWave.Get(), Location, FRotator::ZeroRotator, Volume, FMath::FRandRange(0.92f, 1.06f), 0.f, ExplosionAttenuation.Get());
	}
}

void FPDFX::SpawnMOABParticles(UWorld* World, const FVector& Location, float Radius)
{
	if (!World)
	{
		return;
	}
	UNiagaraSystem* Loaded = LoadParticleSystem(MOABBurstCache, MOABParticlesPath, TEXT("MOAB particles"));
	if (Loaded == nullptr)
	{
		return;
	}
	const float FinalScale = FMath::Clamp(Radius / MOABParticlesScaleDivisor, 1.f, 24.f);
	const FRotator Rotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Loaded, Location, Rotation, FVector(FinalScale), true, true, ENCPoolMethod::AutoRelease, true);
	UE_LOG(LogPD, Log, TEXT("PDFX: MOAB GPU particles spawned at (%.0f,%.0f,%.0f) radius=%.0f scale=%.2f%s"), Location.X, Location.Y, Location.Z, Radius, FinalScale, Component ? TEXT("") : TEXT(" (null component)"));

	// Lingering smoke cloud: three offset layers of the radial smoke burst, spread over the blast area.
	if (UNiagaraSystem* Smoke = LoadParticleSystem(MOABSmokeCache, MOABSmokePath, TEXT("MOAB smoke particles")))
	{
		const float BaseSmokeScale = FMath::Clamp(Radius / 330.f, 2.f, 9.f);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FVector Offset(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), 70.f + Index * 110.f);
			const FRotator SmokeRotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Smoke, Location + Offset, SmokeRotation, FVector(BaseSmokeScale + Index * 0.6f), true, true, ENCPoolMethod::AutoRelease, true);
		}
		UE_LOG(LogPD, Log, TEXT("PDFX: MOAB smoke GPU particles spawned at (%.0f,%.0f,%.0f) scale=%.2f"), Location.X, Location.Y, Location.Z, BaseSmokeScale);
	}

	// Ground dust ring: six dust bursts in a wide ring on the ground around the blast.
	if (UNiagaraSystem* Dust = LoadParticleSystem(ImpactDustCache, ImpactSmokePath, TEXT("impact dust particles")))
	{
		const int32 Puffs = 6;
		for (int32 Index = 0; Index < Puffs; ++Index)
		{
			const float Angle = (2.f * PI * Index) / Puffs + FMath::FRandRange(-0.2f, 0.2f);
			const float RingRadius = Radius * 0.45f * FMath::FRandRange(0.75f, 1.05f);
			const FVector GroundOffset(FMath::Cos(Angle) * RingRadius, FMath::Sin(Angle) * RingRadius, 20.f);
			const FRotator DustRotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Dust, Location + GroundOffset, DustRotation, FVector(FMath::Clamp(Radius / 300.f, 1.f, 8.f)), true, true, ENCPoolMethod::AutoRelease, true);
		}
		UE_LOG(LogPD, Log, TEXT("PDFX: MOAB dust ring spawned at (%.0f,%.0f,%.0f) puffs=%d"), Location.X, Location.Y, Location.Z, Puffs);
	}
}

void FPDFX::SpawnDustBurst(UWorld* World, const FVector& Location, const FVector& Normal, float Scale)
{
	if (!World)
	{
		return;
	}
	const FVector N = Normal.IsNearlyZero() ? FVector::UpVector : Normal.GetSafeNormal();
	if (UNiagaraSystem* Dust = LoadParticleSystem(ImpactDustCache, ImpactSmokePath, TEXT("impact dust particles")))
	{
		const FRotator Rotation(N.Rotation().Pitch, N.Rotation().Yaw, FMath::FRandRange(0.f, 360.f));
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Dust, Location + N * ImpactSpawnOffsetCm, Rotation, FVector(FMath::Clamp(Scale, 0.3f, 8.f)), true, true, ENCPoolMethod::AutoRelease, true);
	}
}

void FPDFX::SpawnImpactParticles(UWorld* World, const FVector& Location, const FVector& Normal, float Scale, EPDHitSurface Surface, const FVector& TravelDirection)
{
	if (!World)
	{
		return;
	}
	const FVector N = Normal.IsNearlyZero() ? FVector::UpVector : Normal.GetSafeNormal();
	const float BaseScale = FMath::Clamp(Scale, 0.3f, 3.f);
	const FVector SpawnLocation = Location + N * ImpactSpawnOffsetCm;

	// Surface mix: metal throws more sparks and less dust, wood throws few sparks and much dust.
	float SparkMul = 1.f;
	float DustMul = 1.f;
	if (Surface == EPDHitSurface::Metal)
	{
		SparkMul = 1.25f;
		DustMul = 0.7f;
	}
	else if (Surface == EPDHitSurface::Wood)
	{
		SparkMul = 0.3f;
		DustMul = 1.3f;
	}

	// Live burst cap: under heavy fire new hits skip GPU particles (decal, sound and mesh FX still play).
	// Pooled (auto-release) components stay valid after they finish, so an entry is live only while active.
	static TArray<TWeakObjectPtr<UNiagaraComponent>> LiveBursts;
	for (int32 Index = LiveBursts.Num() - 1; Index >= 0; --Index)
	{
		const UNiagaraComponent* Live = LiveBursts[Index].Get();
		if (Live == nullptr || !Live->IsActive())
		{
			LiveBursts.RemoveAtSwap(Index);
		}
	}
	if (LiveBursts.Num() + 2 > ImpactBurstCap)
	{
		UE_LOG(LogPD, Verbose, TEXT("PDFX: impact burst cap reached (%d live), skipping GPU hit particles"), LiveBursts.Num());
		return;
	}

	// Spark burst: a grazing hit on metal throws sparks along the surface (reflected travel direction).
	FVector SparkAxis = N;
	bool bGrazing = false;
	if (Surface == EPDHitSurface::Metal && !TravelDirection.IsNearlyZero())
	{
		const FVector Travel = TravelDirection.GetSafeNormal();
		if (FVector::DotProduct(Travel, -N) < 0.6f)
		{
			const FVector Reflected = (Travel - 2.f * FVector::DotProduct(Travel, N) * N).GetSafeNormal();
			SparkAxis = (N * 0.45f + Reflected * 0.9f).GetSafeNormal();
			bGrazing = true;
		}
	}
	const FRotator SparkRotation(SparkAxis.Rotation().Pitch, SparkAxis.Rotation().Yaw, FMath::FRandRange(0.f, 360.f));

	if (UNiagaraSystem* Spark = LoadParticleSystem(ImpactSparkCache, ImpactParticlesPath, TEXT("impact particles")))
	{
		const float SparkScale = BaseScale * SparkMul * (bGrazing ? 1.15f : 1.f);
		UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Spark, SpawnLocation, SparkRotation, FVector(SparkScale), true, true, ENCPoolMethod::AutoRelease, true);
		if (Component)
		{
			LiveBursts.Add(Component);
		}
		UE_LOG(LogPD, Verbose, TEXT("PDFX: impact GPU particles spawned at (%.0f,%.0f,%.0f) scale=%.2f%s"), Location.X, Location.Y, Location.Z, SparkScale, Component ? TEXT("") : TEXT(" (null component)"));
	}

	// Soft dust puffs: a smaller burst with the dust material, thrown straight out of the surface.
	const FRotator DustRotation(N.Rotation().Pitch, N.Rotation().Yaw, FMath::FRandRange(0.f, 360.f));
	if (UNiagaraSystem* Dust = LoadParticleSystem(ImpactDustCache, ImpactSmokePath, TEXT("impact dust particles")))
	{
		const float DustScale = BaseScale * ImpactDustScale * DustMul;
		UNiagaraComponent* DustComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Dust, SpawnLocation, DustRotation, FVector(DustScale), true, true, ENCPoolMethod::AutoRelease, true);
		if (DustComponent)
		{
			LiveBursts.Add(DustComponent);
		}
		UE_LOG(LogPD, Verbose, TEXT("PDFX: impact dust GPU particles spawned at (%.0f,%.0f,%.0f) scale=%.2f%s"), Location.X, Location.Y, Location.Z, DustScale, DustComponent ? TEXT("") : TEXT(" (null component)"));
	}
}

void FPDFX::SpawnScorch(UWorld* World, const FVector& Location, const FVector& Normal, float Radius)
{
	if (!World)
	{
		return;
	}
	const FVector N = Normal.GetSafeNormal();
	if (UMaterialInterface* ScorchBase = LoadScorchDecalMaterial())
	{
		if (UMaterialInstanceDynamic* DecalMID = UMaterialInstanceDynamic::Create(ScorchBase, World))
		{
			UGameplayStatics::SpawnDecalAtLocation(World, DecalMID, FVector(24.f, Radius, Radius), Location + N * 3.f, N.Rotation(), 180.f);
		}
	}
}

namespace
{
	/** Shared actor selection for the immediate and the budgeted destruction helpers. */
	void CollectDestructiblesInRadius(UWorld* World, const FVector& Origin, float Radius, float MaxBoundsRadius, const AActor* IgnoreActor, TArray<AActor*>& OutActors)
	{
		if (!World || Radius <= 0.f)
		{
			return;
		}

		const float RadiusSq = Radius * Radius;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!Actor || Actor == IgnoreActor)
			{
				continue;
			}
			if (Actor->IsA(APawn::StaticClass()) || Actor->IsA(AController::StaticClass()))
			{
				continue;
			}
			// FX helpers are never blast targets.
			if (Actor->IsA(APDDestructionPump::StaticClass()) || Actor->IsA(APDDebris::StaticClass()))
			{
				continue;
			}
			if (Actor->ActorHasTag(EnduringTag) || !Actor->ActorHasTag(DestructTag))
			{
				continue;
			}

			FVector BoundsOrigin = FVector::ZeroVector;
			FVector BoundsExtent = FVector::ZeroVector;
			Actor->GetActorBounds(false, BoundsOrigin, BoundsExtent);
			if (MaxBoundsRadius > 0.f && BoundsExtent.Size() > MaxBoundsRadius)
			{
				continue;
			}
			if (FVector::DistSquared(BoundsOrigin, Origin) > RadiusSq)
			{
				continue;
			}
			OutActors.Add(Actor);
		}
	}
}

int32 FPDFX::DestroyDestructiblesInRadius(UWorld* World, const FVector& Origin, float Radius, float MaxBoundsRadius, const AActor* IgnoreActor)
{
	TArray<AActor*> ToDestroy;
	CollectDestructiblesInRadius(World, Origin, Radius, MaxBoundsRadius, IgnoreActor, ToDestroy);

	int32 Destroyed = 0;
	for (AActor* Actor : ToDestroy)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
			++Destroyed;
		}
	}
	return Destroyed;
}

int32 FPDFX::QueueDestructiblesInRadius(UWorld* World, const FVector& Origin, float Radius, float MaxBoundsRadius, const AActor* IgnoreActor)
{
	TArray<AActor*> ToDestroy;
	CollectDestructiblesInRadius(World, Origin, Radius, MaxBoundsRadius, IgnoreActor, ToDestroy);
	if (ToDestroy.Num() == 0)
	{
		return 0;
	}
	APDDestructionPump* Pump = APDDestructionPump::FindOrCreate(World);
	if (Pump == nullptr)
	{
		return 0;
	}
	const int32 Queued = ToDestroy.Num();
	Pump->Enqueue(ToDestroy);
	return Queued;
}

void FPDFX::SpawnDebris(UWorld* World, const FVector& Location, const FVector& Direction, float Radius, int32 Count, float ChunkSizeCm)
{
	if (!World || Count <= 0)
	{
		return;
	}

	int32 Existing = 0;
	for (TActorIterator<APDDebris> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			++Existing;
		}
	}
	const int32 Allowed = FMath::Clamp(DebrisMaxActors - Existing, 0, Count);
	if (Allowed <= 0)
	{
		return;
	}

	const FVector BaseDir = Direction.IsNearlyZero() ? FVector::UpVector : Direction.GetSafeNormal();
	FRandomStream Stream(static_cast<int32>(GetTypeHash(FMath::RoundToInt(Location.X) * 73856093) ^ GetTypeHash(FMath::RoundToInt(Location.Y) * 19349663) ^ GetTypeHash(FMath::RoundToInt(Location.Z) * 83492791)));
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	int32 Spawned = 0;
	for (int32 Index = 0; Index < Allowed; ++Index)
	{
		const FVector Dir = (BaseDir * 0.5f + FVector(0.f, 0.f, 0.9f) + Stream.VRand() * 0.8f).GetSafeNormal();
		const FVector Offset = Stream.VRand() * Radius * 0.10f + FVector(0.f, 0.f, 15.f);
		const FVector Velocity = Dir * Stream.FRandRange(260.f, 720.f) + FVector(0.f, 0.f, 140.f);
		const float Size = ChunkSizeCm * Stream.FRandRange(0.65f, 1.3f);
		const FLinearColor Color = (Index % 2 == 0) ? FLinearColor(0.16f, 0.155f, 0.15f, 1.f) : FLinearColor(0.085f, 0.07f, 0.055f, 1.f);
		const FRotator StartRotation(Stream.FRandRange(0.f, 360.f), Stream.FRandRange(0.f, 360.f), Stream.FRandRange(0.f, 360.f));
		if (APDDebris* Chunk = World->SpawnActor<APDDebris>(APDDebris::StaticClass(), Location + Offset, StartRotation, SpawnParams))
		{
			Chunk->InitializeDebris(Velocity, Size, Color, DebrisLifeSeconds);
			++Spawned;
		}
	}
	UE_LOG(LogPD, Verbose, TEXT("PDFX: debris spawned=%d (live before=%d) at (%.0f,%.0f,%.0f)"), Spawned, Existing, Location.X, Location.Y, Location.Z);
}

void FPDFX::ShakeLocalPlayers(UWorld* World, const FVector& Origin, float Radius, float Strength)
{
	if (!World || Strength <= 0.f)
	{
		return;
	}
	for (TActorIterator<APDCharacter> It(World); It; ++It)
	{
		APDCharacter* Char = *It;
		if (!Char || !Char->IsLocallyControlled())
		{
			continue;
		}
		const float Dist = FVector::Dist(Char->GetActorLocation(), Origin);
		if (Dist > Radius)
		{
			continue;
		}
		const float Falloff = FMath::Lerp(1.f, 0.2f, FMath::Clamp(Dist / FMath::Max(Radius, 1.f), 0.f, 1.f));
		Char->AddCameraShake(Strength * Falloff, 0.75f);
	}
}
