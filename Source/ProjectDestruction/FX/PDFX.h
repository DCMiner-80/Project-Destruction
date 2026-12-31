#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UWorld;

/** Surface kind of a bullet hit: chooses the spark and dust mix. */
enum class EPDHitSurface : uint8
{
	Concrete,
	Metal,
	Wood
};

/** Spawn-time parameters for one ejected shell casing. */
struct FPDCasingParams
{
	/** Casing length in cm. */
	float Length = 4.5f;

	/** Casing radius in cm. */
	float Radius = 0.95f;

	/** Casing body colour (linear). Default is brass. */
	FLinearColor Color = FLinearColor(0.75f, 0.52f, 0.12f, 1.f);
};

/**
 * Low-level combat FX spawners. Every function is safe to call with a null world (no-op).
 * Visuals come from engine basic shapes and the /Game/PD/Materials/M_PD_FX_* materials
 * (with a BasicShapeMaterial fallback when the FX materials are not imported).
 */
namespace FPDFX
{
	/** Small muzzle flash at Location, oriented along Direction. Scale 1 = rifle. */
	void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction, float Scale = 1.f);

	/** Ejects one physical shell casing with an initial velocity in cm/s. */
	void SpawnShellCasing(UWorld* World, const FVector& Location, const FVector& Velocity, const FPDCasingParams& Params);

	/** Bullet impact at Location (Normal = surface normal): sparks, dust puffs and a bullet-hole decal. Surface picks the spark/dust mix, TravelDirection makes grazing metal sparks skip along the surface. */
	void SpawnImpact(UWorld* World, const FVector& Location, const FVector& Normal, const FLinearColor& SparkColor, float Scale = 1.f, bool bSpawnDecal = true, EPDHitSurface Surface = EPDHitSurface::Concrete, const FVector& TravelDirection = FVector::ZeroVector);

	/** Explosion visual scaled by Radius (cm): fireball, sparks, smoke column, flash light, debris for large blasts. */
	void SpawnExplosion(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color = FLinearColor(1.f, 0.55f, 0.16f, 1.f));

	/** GPU (Niagara) particle burst for the MOAB blast at Location, scaled by Radius (cm). */
	void SpawnMOABParticles(UWorld* World, const FVector& Location, float Radius);

	/** GPU (Niagara) spark burst and dust puffs for a bullet hit at Location, thrown out along Normal. Scale 1 = rifle hit. */
	void SpawnImpactParticles(UWorld* World, const FVector& Location, const FVector& Normal, float Scale = 1.f, EPDHitSurface Surface = EPDHitSurface::Concrete, const FVector& TravelDirection = FVector::ZeroVector);

	/** GPU (Niagara) dust puffs only (no sparks): car crashes, blast dust rings. Scale 1 = hit dust size, up to 8. */
	void SpawnDustBurst(UWorld* World, const FVector& Location, const FVector& Normal, float Scale = 1.f);

	/** Dark scorch decal on a surface. Radius is the decal half-size in cm. */
	void SpawnScorch(UWorld* World, const FVector& Location, const FVector& Normal, float Radius);

	/**
	 * Destroys map actors tagged "PDDestructible" whose bounds centre is within Radius of Origin.
	 * Skips actors tagged "PDEnduring", every APawn / AController, and (when MaxBoundsRadius > 0)
	 * actors whose bounding-sphere radius exceeds MaxBoundsRadius. Returns the number destroyed.
	 * Destroys everything in this call (immediate). For blasts use QueueDestructiblesInRadius.
	 */
	int32 DestroyDestructiblesInRadius(UWorld* World, const FVector& Origin, float Radius, float MaxBoundsRadius, const AActor* IgnoreActor = nullptr);

	/**
	 * Same actor selection as DestroyDestructiblesInRadius, but the actors are queued on an
	 * APDDestructionPump that destroys at most 16 per frame (no frame spike on a MOAB).
	 * Returns the number of actors queued.
	 */
	int32 QueueDestructiblesInRadius(UWorld* World, const FVector& Origin, float Radius, float MaxBoundsRadius, const AActor* IgnoreActor = nullptr);

	/** Spawns up to Count physical debris chunks (APDDebris) flying out along Direction. Global cap 24 live chunks. */
	void SpawnDebris(UWorld* World, const FVector& Location, const FVector& Direction, float Radius, int32 Count, float ChunkSizeCm = 22.f);

	/** Adds a camera shake to the local player when it is inside Radius of Origin. Strength in degrees. */
	void ShakeLocalPlayers(UWorld* World, const FVector& Origin, float Radius, float Strength);

	// Internal helpers shared with the FX actors (defined in PDFX.cpp).
	UMaterialInterface* LoadAddMaterial();
	UMaterialInterface* LoadTransMaterial();
	UMaterialInterface* LoadHoleDecalMaterial();
	UMaterialInterface* LoadScorchDecalMaterial();
	UMaterialInstanceDynamic* MakeFXMID(UObject* Outer, bool bAdditive, const FLinearColor& Color, float Brightness, float Opacity);
	UMaterialInstanceDynamic* MakeBasicMID(UObject* Outer, const FLinearColor& Color, float Roughness);
}
