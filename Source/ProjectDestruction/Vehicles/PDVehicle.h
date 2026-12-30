#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PDVehicle.generated.h"

class APDCharacter;
class UAudioComponent;
class UInputAction;
class UCameraComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Drivable vehicle / flyable plane / armed tank for the player.
 * Enter or exit with F near the vehicle (or while driving / flying). Exit is refused when a
 * flying vehicle is more than 300 cm above the ground.
 * Ground vehicle (car, tank): W/S throttle and brake/reverse, A/D steer, follows the ground with a
 * downward trace. Plane: W/S throttle, A/D yaw, Space climb, LeftControl descend, gentle bank.
 * Tank: LeftMouseButton fires the cannon along the hull forward. The shot starts at torso height,
 * so a flat shot hits bots on flat ground. Mouse up/down aims the cannon from -12 to +25 degrees
 * (the barrel pitches with it; sensitivity and invert-Y follow the player settings).
 * The cannon has a 0.9 s cooldown and does 80 damage with small blast FX.
 * Input is polled directly from the player controller (no Enhanced Input assets needed).
 *
 * Health: car 200, plane 150, tank 400. Bullets damage the vehicle through TakeDamage.
 * Fast crashes, hard ground contact and running over bots hurt the vehicle; bots in front of a
 * fast ground vehicle are run over. At zero health the driver is put out, bots within 500 cm take
 * 120 damage, an explosion plays, and the vehicle stays as a dark wreck that cannot be entered.
 * A looping engine sound follows the speed (silent when the sound asset is missing).
 */
UCLASS()
class PROJECTDESTRUCTION_API APDVehicle : public APawn
{
	GENERATED_BODY()

public:
	APDVehicle();

	/** Sets ground (car) or flying (plane) mode and builds the visuals (paint colour for body and wings). */
	void InitializeVehicle(bool bInFlying, const FLinearColor& Paint);

	/** Builds the armed tank: ground vehicle with a bigger armoured body, a turret and a cannon barrel. */
	void InitializeTank(const FLinearColor& Paint);

	/** Lowers vehicle health and destroys the vehicle at zero. Called by TakeDamage (bullets) and crash/run-over logic. */
	void ApplyVehicleDamage(float Damage, const FVector& HitPoint, const FVector& ShotDir);

	/** Bullets call TakeDamage through ApplyPointDamage; damage is forwarded to ApplyVehicleDamage. */
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** F key on foot: possesses the nearest intact vehicle within MaxEnterDistance of Character. */
	static bool TryEnterNearest(APDCharacter* Character, APlayerController* PC);

	/** Shows the player again next to this vehicle (refused when a flying vehicle is too high). */
	void ExitVehicle(APlayerController* PC);

	/** Always puts the driver back on the ground, even from high in the plane. Used on restart and respawn. */
	void ForceExitVehicle(APlayerController* PC);

	virtual void UnPossessed() override;

	/** ?VehicleTest=1 scripted self-test: enter, drive, exit, fly, high-exit refused, land, exit, enter the tank and hit a target with the cannon (flat shot at torso height and a raised shot with up/down aim). Returns true while running. */
	static bool TickSelfTest(APDCharacter* Character, APlayerController* PC, float DeltaSeconds);

	/** Distance (cm) in which F enters a vehicle. */
	static constexpr float MaxEnterDistance = 500.f;

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "PD|Vehicle")
	float GetVehicleHealth() const { return VehicleHealth; }

	UFUNCTION(BlueprintPure, Category = "PD|Vehicle")
	float GetVehicleMaxHealth() const { return VehicleMaxHealth; }

	UFUNCTION(BlueprintPure, Category = "PD|Vehicle")
	bool IsDestroyedVehicle() const { return bDestroyed; }

	UFUNCTION(BlueprintPure, Category = "PD|Vehicle")
	bool IsTank() const { return bTank; }

	/** Current cannon pitch in degrees (positive = up, -12..+25). */
	UFUNCTION(BlueprintPure, Category = "PD|Vehicle")
	float GetCannonPitch() const { return CannonPitch; }

	/** Character that currently drives or flies this vehicle, or null when it is empty. The driver is hidden while inside. */
	APDCharacter* GetDriverCharacter() const { return DriverCharacter.Get(); }

private:
	/** The character that drove this vehicle (weak, used to give control back on exit). */
	void SetDriverCharacter(APDCharacter* InCharacter);

	/** Shared exit path; bForce skips the plane altitude check. */
	void ExitVehicleInternal(APlayerController* PC, bool bForce);

	/** Builds meshes and layout: 0 = car, 1 = plane, 2 = tank. */
	void BuildVisuals(int32 Kind, const FLinearColor& Paint);

	void InitEngineAudio();
	void StartEngineAudio();
	void StopEngineAudio();
	void UpdateEngineAudio();

	/** Fast crashes and running over bots for ground vehicles. */
	void CheckRunOver(const FVector& Forward);
	void HandleCrash(float Damage, AActor* HitActor);
	void DamageBot(APDCharacter* Bot, float Damage, const FVector& HitPoint);
	void FireTankCannon();
	/** Moves and pitches the barrel mesh to match CannonPitch. */
	void UpdateCannonVisual();
	void DestroyVehicle();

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
	TObjectPtr<UStaticMeshComponent> Turret;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Barrel;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Wheels;

	UPROPERTY()
	TObjectPtr<UCameraComponent> ChaseCamera;

	UPROPERTY()
	TObjectPtr<UAudioComponent> EngineAudio;

	/** IA_Look Enhanced Input action: its Y value aims the tank cannon (same value the character uses on foot). */
	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	TWeakObjectPtr<APDCharacter> DriverCharacter;
	bool bFlying = false;
	bool bTank = false;
	bool bDestroyed = false;
	float CurrentSpeed = 0.f;
	float CurrentSteer = 0.f;
	float CurrentPitch = 0.f;
	float CurrentRoll = 0.f;
	/** Tank cannon pitch in degrees (positive = up), set by mouse Y while driving the tank. */
	float CannonPitch = 0.f;
	float GroundZ = 0.f;
	bool bHasGroundZ = false;
	/** World time of the last F-enter; blocks an instant exit in the same frame. */
	double EnterWorldTime = -1.0;

	float VehicleHealth = 200.f;
	float VehicleMaxHealth = 200.f;
	float LastCrashTime = -1000.f;
	float LastTankFireTime = -1000.f;
	bool bEngineStarted = false;
	/** Last run-over time per bot, so one pass cannot hit the same bot every frame. */
	TMap<TWeakObjectPtr<APDCharacter>, double> RunOverTimes;

	/** Self-test input override (used only by TickSelfTest). */
	bool bTestInput = false;
	float TestThrottle = 0.f;
	float TestSteer = 0.f;
	bool bTestClimb = false;
	bool bTestDescend = false;
};
