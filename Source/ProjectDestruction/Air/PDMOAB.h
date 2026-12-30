#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDMOAB.generated.h"

class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Massive Ordnance Air Blast bomb dropped by APDAirSupport.
 * Falls ballistically, then explodes on first surface contact or after MaxFallTime:
 *  - blast radius 2250 cm (about 25.2 percent of the 9000 x 7000 cm map footprint)
 *  - destroys every map actor tagged "PDDestructible" inside the blast (buildings, props, vehicles,
 *    lamps) but never actors tagged "PDEnduring"
 *  - damages every pawn in the blast with linear falloff 1.0 -> 0.25
 */
UCLASS()
class PROJECTDESTRUCTION_API APDMOAB : public AActor
{
	GENERATED_BODY()

public:
	APDMOAB();

	/** Sets velocity, caller and instigator, then builds the bomb visuals. */
	void InitializeMOAB(const FVector& InVelocity, AActor* InCaller, AController* InInstigator);

	virtual void Tick(float DeltaSeconds) override;

	/** Blast radius in cm (2250 cm = 25.2 % of the 9000 x 7000 cm battle map). */
	static constexpr float MOABBlastRadius = 2250.f;

	/** Blast damage at the centre point (falloff 1.0 -> 0.25 at the edge). */
	static constexpr float MOABBlastDamage = 5000.f;

	/** Map footprint used for the coverage log line (cm). */
	static constexpr float MapFootprintX = 9000.f;
	static constexpr float MapFootprintY = 7000.f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void BuildVisuals();
	void Explode(const FVector& GroundPoint, const FVector& GroundNormal, const TCHAR* Reason);
	void DamagePawns(const FVector& Center, int32& OutDamaged, int32& OutKilled);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> NoseMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FinsHorizontal;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FinsVertical;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BandMesh;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	FVector Velocity = FVector::ZeroVector;
	float Elapsed = 0.f;
	float MaxFallTime = 8.f;
	bool bExploded = false;
	bool bVisualsBuilt = false;
	TWeakObjectPtr<AActor> CallerActor;
	TWeakObjectPtr<AController> InstigatorController;
};
