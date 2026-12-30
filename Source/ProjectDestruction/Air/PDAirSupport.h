#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDAirSupport.generated.h"

class APDMOAB;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/**
 * MOAB bomber aircraft (air support).
 * Spawned by APDGameMode::RequestMOAB at Target + (-6500, 0, 4200). Flies along +X at
 * FlightSpeed, drops one APDMOAB shortly before it reaches the target X, then leaves the map
 * and destroys itself. Purely visual + delivery logic; the MOAB actor does the damage.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDAirSupport : public AActor
{
	GENERATED_BODY()

public:
	APDAirSupport();

	/** Sets the drop target, the caller and the instigating controller, then builds the visuals. */
	void InitializeAirSupport(const FVector& InTarget, AActor* InCaller, AController* InCallerController);

	/** Ground point the bomber will drop its MOAB on (zero before InitializeAirSupport). */
	FVector GetTargetPoint() const { return TargetPoint; }

	/** True after the bomber has released its MOAB (the bot flee logic ignores finished runs). */
	bool HasDroppedMOAB() const { return bDropped; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void BuildVisuals();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Fuselage;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Nose;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Cockpit;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Wings;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> TailPlane;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> TailFin;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> EngineLeft;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> EngineRight;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	UPROPERTY(Transient)
	TObjectPtr<APDMOAB> DroppedMOAB;

	FVector TargetPoint = FVector::ZeroVector;
	FVector FlightVelocity = FVector(3200.f, 0.f, 0.f);
	float DropX = 0.f;
	float LeaveX = 0.f;
	float FlightSpeed = 3200.f;
	float Elapsed = 0.f;
	float DropDelayOffset = 180.f;
	bool bDropped = false;
	bool bVisualsBuilt = false;
	TWeakObjectPtr<AActor> CallerActor;
	TWeakObjectPtr<AController> CallerController;
};
