#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "PDFXActors.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Shared base for the short-lived procedural FX actors (muzzle flash, impact, explosion).
 * Parts are /Engine/BasicShapes meshes with additive or translucent FX material instances.
 * Every part moves, scales and fades for its Life and is hidden after that. The actor destroys
 * itself when the longest part is done. No collision, no shadows, no decals, no nav influence.
 */
UCLASS(Abstract)
class PROJECTDESTRUCTION_API APDTransientFX : public AActor
{
	GENERATED_BODY()

public:
	APDTransientFX();

	virtual void Tick(float DeltaSeconds) override;

protected:
	enum EPDMaterialMode
	{
		MatAdditive = 0,
		MatTranslucent = 1,
		MatBasic = 2
	};

	struct FPartData
	{
		UStaticMeshComponent* Comp = nullptr;
		UMaterialInstanceDynamic* MID = nullptr;
		FVector BaseScale = FVector(1.f);
		FVector Velocity = FVector::ZeroVector;
		FVector AngularDegPerSec = FVector::ZeroVector;
		float Gravity = 0.f;
		float Delay = 0.f;
		float Life = 0.5f;
		float StartMul = 1.f;
		float EndMul = 1.f;
		float Opacity = 1.f;
		bool bFade = true;
		bool bStarted = false;
	};

	void AddFXPart(UStaticMesh* Mesh, const FVector& RelLocation, const FRotator& RelRotation, const FVector& SizeCm, const FLinearColor& Color, int32 MatMode, float Brightness, float Opacity, float Roughness, float LifeSeconds, float StartMul, float EndMul, float DelaySeconds, const FVector& VelocityCm, float GravityAccel, const FVector& AngularDegPerSec, bool bFade);

	/** Adds one point light that starts at Intensity and fades to zero over LightSeconds (handled in Tick). */
	void AddFlashLight(const FVector& RelLocation, float Intensity, float AttenuationRadius, float LightSeconds, const FLinearColor& Color);

	UStaticMesh* GetCube();
	UStaticMesh* GetSphere();
	UStaticMesh* GetCylinder();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	TArray<FPartData> PartData;
	FRandomStream Rand;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> FlashLight;

	float LightStartIntensity = 0.f;
	float LightLife = 0.5f;
	float Age = 0.f;
	float Life = 1.f;
};

/** Additive flame core + star for one gunshot. Actor rotation is the shot direction. */
UCLASS()
class PROJECTDESTRUCTION_API APDMuzzleFlashFX : public APDTransientFX
{
	GENERATED_BODY()

public:
	APDMuzzleFlashFX();
	void SetupFlash(float Scale);
};

/** Sparks + dust puffs on a bullet hit. Actor location is the impact point, zero rotation. */
UCLASS()
class PROJECTDESTRUCTION_API APDImpactFX : public APDTransientFX
{
	GENERATED_BODY()

public:
	APDImpactFX();
	/** bMetalFlash adds a very short warm flash light (metal hits only). */
	void SetupImpact(const FVector& Normal, const FLinearColor& SparkColor, float Scale, bool bMetalFlash = false);
};

/** Fireball, sparks, smoke column, expanding dust ring, debris and a fading flash light. */
UCLASS()
class PROJECTDESTRUCTION_API APDExplosionFX : public APDTransientFX
{
	GENERATED_BODY()

public:
	APDExplosionFX();
	void SetupExplosion(float Radius, const FLinearColor& Color);
};
