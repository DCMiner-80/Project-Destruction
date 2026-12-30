#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PDVehicle.generated.h"

class APDCharacter;
class UCameraComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Simple drivable vehicle / flyable plane for the player.
 * Enter or exit with F near the vehicle (or while driving / flying).
 * Ground vehicle: W/S throttle and brake/reverse, A/D steer, follows the ground with a downward trace.
 * Plane: W/S throttle, A/D yaw, Space climb, LeftControl descend, gentle bank into turns.
 * Input is polled directly from the player controller (no Enhanced Input assets needed).
 * No health: explosions and bullets do not destroy it. The chase camera is its view target.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDVehicle : public APawn
{
	GENERATED_BODY()

public:
	APDVehicle();

	/** Sets ground or flying mode and builds the visuals (paint colour for body and wings). */
	void InitializeVehicle(bool bInFlying, const FLinearColor& Paint);

	/** F key on foot: possesses the nearest free vehicle within MaxEnterDistance of Character. */
	static bool TryEnterNearest(APDCharacter* Character, APlayerController* PC);

	/** Shows the player again next to this vehicle. */
	void ExitVehicle(APlayerController* PC);

	/** Distance (cm) in which F enters a vehicle. */
	static constexpr float MaxEnterDistance = 500.f;

	virtual void Tick(float DeltaSeconds) override;

private:
	/** The character that drove this vehicle (weak, used to give control back on exit). */
	void SetDriverCharacter(APDCharacter* InCharacter);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Cabin;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Wing;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> TailFin;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Wheels;

	UPROPERTY()
	TObjectPtr<UCameraComponent> ChaseCamera;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	TWeakObjectPtr<APDCharacter> DriverCharacter;
	bool bFlying = false;
	float CurrentSpeed = 0.f;
	float CurrentSteer = 0.f;
	float CurrentPitch = 0.f;
	float CurrentRoll = 0.f;
	float GroundZ = 0.f;
	bool bHasGroundZ = false;
	/** World time of the last F-enter; blocks an instant exit in the same frame. */
	double EnterWorldTime = -1.0;
};
