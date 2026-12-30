#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PDCoreTypes.h"
#include "PDCharacterMovementComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnMovementStateChanged, EPDMovementState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FPDOnFootstep);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnLand, float, ImpactSpeed);

/**
 * Omnimovement character movement component.
 *
 * Owns: 360-degree directional sprint, momentum-preserving slide (slide-cancel into sprint),
 * capsule-sweep ledge mantling, mid-air directional supine dive (dive-to-prone on landing),
 * prone posture and procedural first-person camera roll / pitch offsets.
 *
 * All movement math is DeltaTime based and allocation free. Tick stays enabled because the
 * state machine is driven from TickComponent.
 */
UCLASS(ClassGroup = (ProjectDestruction), meta = (BlueprintSpawnableComponent))
class PROJECTDESTRUCTION_API UPDCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UPDCharacterMovementComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// ------------------------------------------------------------------
	// Contract API (knowledge.md section 6.6)
	// ------------------------------------------------------------------

	/** Current high level movement state. AnimBP / HUD read this. */
	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	EPDMovementState GetMovementState() const;

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsSliding() const { return bIsSliding; }

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsDiving() const { return bIsDiving; }

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsMantling() const { return bIsMantling; }

	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsProne() const { return bIsProne; }

	/** Raw 2D move input: X = forward, Y = right (relative to control yaw). Magnitude 0..1. */
	UFUNCTION(BlueprintCallable, Category = "PD|Movement")
	void SetMoveInput(const FVector2D& InMoveInput);

	/** Hold state of the sprint action. Rising edge is latched for slide-cancel-into-sprint. */
	UFUNCTION(BlueprintCallable, Category = "PD|Movement")
	void SetSprintHeld(bool bHeld);

	/** Start a slide from the current ground momentum, if allowed. */
	UFUNCTION(BlueprintCallable, Category = "PD|Movement")
	void TrySlide();

	/** Start a directional supine dive (from ground or mid-air). Transitions to prone on landing. */
	UFUNCTION(BlueprintCallable, Category = "PD|Movement")
	void TryDive();

	/** Try to mantle a ledge in the input / facing direction using capsule sweeps. */
	UFUNCTION(BlueprintCallable, Category = "PD|Movement")
	void TryMantle();

	/** Toggle prone on the ground. Prone blocks sprint; jump or sprint cancels it. */
	UFUNCTION(BlueprintCallable, Category = "PD|Movement")
	void ToggleProne();

	/** Procedural camera roll in degrees (strafe lean, slide tilt, dive supine roll). */
	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	float GetProceduralCameraRoll() const { return CurrentCameraRoll; }

	/** Procedural camera pitch offset in degrees (slide / mantle / dive). */
	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	float GetProceduralCameraPitchOffset() const { return CurrentCameraPitchOffset; }

	/** Horizontal speed normalized to max forward sprint speed (0..1). Used for spread and AnimBP. */
	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	float GetCurrentSpeedNormalized() const;

	/** 0..1 blend for the supine dive pose / camera roll. AnimBP can use this for the dive body pose. */
	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	float GetDiveAlpha() const { return DiveAlpha; }

	/** True while sprinting in any of the 360 degree directions. */
	UFUNCTION(BlueprintPure, Category = "PD|Movement")
	bool IsSprinting() const { return bIsSprinting; }

	// ------------------------------------------------------------------
	// Delegates (Character binds these for weapon / audio glue)
	// ------------------------------------------------------------------

	UPROPERTY(BlueprintAssignable, Category = "PD|Movement")
	FPDOnMovementStateChanged OnMovementStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "PD|Movement")
	FPDOnFootstep OnFootstep;

	UPROPERTY(BlueprintAssignable, Category = "PD|Movement")
	FPDOnLand OnLand;

	// ------------------------------------------------------------------
	// UCharacterMovementComponent overrides
	// ------------------------------------------------------------------

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
	virtual float GetMaxSpeed() const override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations) override;
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;

	// ------------------------------------------------------------------
	// Tunables (EditDefaultsOnly)
	// ------------------------------------------------------------------

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float WalkSpeed = 420.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float SprintForwardSpeed = 720.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float SprintLateralSpeed = 600.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float SprintBackwardSpeed = 520.f;

	/** |dot(moveDir, controlForward)| below this = lateral, above + = forward, below - = backward. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0", ClampMax = "1"))
	float SprintForwardDotThreshold = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float ProneSpeed = 140.f;

	/** Extra speed from a slide-cancel-into-sprint decays at this rate (cm/s^2). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float SprintMomentumDecay = 900.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Locomotion", meta = (ClampMin = "0"))
	float ProneHalfHeight = 34.f;

	// Slide

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideImpulseBoost = 150.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideMinStartSpeed = 250.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideMaxSpeed = 1100.f;

	/** Slide speed decay in cm/s^2 (applied by the slide math, not by ground friction). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideDeceleration = 900.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideEndSpeed = 300.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideMaxTime = 1.1f;

	/** Minimum slide time before a sprint press can cancel the slide into sprint. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideMinCancelTime = 0.1f;

	/** In-slide steering speed in degrees per second (lateral input only). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Slide", meta = (ClampMin = "0"))
	float SlideSteerRateDeg = 70.f;

	// Mantle

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "0"))
	float MantleReach = 85.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "0"))
	float MantleMinHeight = 35.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "0"))
	float MantleMaxHeight = 225.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "0.01"))
	float MantleDuration = 0.32f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle")
	float MantleArcHeight = 18.f;

	/** Extra distance past the wall face for the stand point. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "0"))
	float MantleStandOffset = 8.f;

	/** Capsule probe half height for the forward wall sweeps. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "1"))
	float MantleProbeHalfHeight = 36.f;

	/** Probe heights above the feet for the 3 forward sweeps (low / mid / high wall). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle")
	float MantleProbeHeightOffsets[3] = { 20.f, 90.f, 160.f };

	/** Automatically try to mantle while airborne (jumping at a ledge). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle")
	bool bAutoMantleInAir = true;

	/** Seconds between automatic air mantle probes (avoids per-frame traces). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Mantle", meta = (ClampMin = "0.01"))
	float MantleAutoProbeInterval = 0.08f;

	// Dive

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Dive", meta = (ClampMin = "0"))
	float DiveHorizontalSpeed = 850.f;

	/** Upward launch speed when diving from the ground. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Dive", meta = (ClampMin = "0"))
	float DiveGroundUpwardSpeed = 260.f;

	/** Upward bump when diving while already in the air. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Dive")
	float DiveAirUpwardSpeed = 90.f;

	/** Seconds for the supine camera roll blend to reach full value. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Dive", meta = (ClampMin = "0.01"))
	float DiveRotateTime = 0.22f;

	// Camera feel

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera")
	float StrafeCameraRoll = 2.5f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera")
	float SlideCameraRoll = 9.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera")
	float SlideCameraPitchOffset = -3.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera")
	float DiveCameraRoll = 78.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera")
	float DiveCameraPitchOffset = 12.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera")
	float MantleCameraPitchOffset = -6.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera", meta = (ClampMin = "0"))
	float CameraRollInterpSpeed = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Camera", meta = (ClampMin = "0"))
	float CameraPitchInterpSpeed = 10.f;

	// Footsteps

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Footstep", meta = (ClampMin = "1"))
	float FootstepStrideWalk = 180.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Footstep", meta = (ClampMin = "1"))
	float FootstepStrideSprint = 230.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Footstep", meta = (ClampMin = "1"))
	float FootstepStrideProne = 110.f;

	UPROPERTY(EditDefaultsOnly, Category = "PD|Movement|Footstep", meta = (ClampMin = "0"))
	float FootstepMinSpeed = 40.f;

private:
	// ------------------------------------------------------------------
	// Internal state
	// ------------------------------------------------------------------

	static constexpr uint8 CustomMode_Mantling = 0;

	// Input
	FVector2D MoveInput = FVector2D::ZeroVector;
	bool bSprintHeld = false;
	bool bSprintPressedLatch = false;

	// Derived state
	EPDMovementState CurrentState = EPDMovementState::Idle;
	bool bIsSprinting = false;
	bool bIsSliding = false;
	bool bIsDiving = false;
	bool bIsMantling = false;
	bool bIsProne = false;

	// Slide
	float SlideTime = 0.f;
	float SlideSpeed = 0.f;
	FVector SlideDirection = FVector::ForwardVector;
	float SavedGroundFriction = 8.f;
	float SavedBrakingDeceleration = 2048.f;

	// Sprint momentum (slide-cancel-into-sprint)
	float SprintMomentumBoost = 0.f;

	// Mantle
	float MantleElapsed = 0.f;
	float MantleProbeCooldown = 0.f;
	FVector MantleStartLocation = FVector::ZeroVector;
	FVector MantleMidLocation = FVector::ZeroVector;
	FVector MantleTargetLocation = FVector::ZeroVector;

	// Dive
	FVector DiveDirection = FVector::ForwardVector;
	float DiveElapsed = 0.f;
	float DiveAlpha = 0.f;

	// Camera
	float CurrentCameraRoll = 0.f;
	float CurrentCameraPitchOffset = 0.f;

	// Footsteps
	float FootstepDistance = 0.f;

	// Standing capsule half height captured in BeginPlay (restored when leaving prone).
	float StandingHalfHeight = 88.f;

	// Prone exit: retry cooldown, time spent prone, and move-cancel arming (see TickComponent).
	float ProneTime = 0.f;
	float ProneExitCooldown = 0.f;
	bool bProneMoveCancelArmed = false;

	// ------------------------------------------------------------------
	// Internal helpers
	// ------------------------------------------------------------------

	float GetControlYaw() const;
	FVector GetWorldMoveDirection() const;
	float GetMoveInputMagnitude() const;
	bool IsAimingByOwner() const;
	bool CanSprintNow() const;
	float GetSprintSpeedForCurrentDirection() const;
	float GetDesiredGroundSpeed() const;

	void UpdateSlide(float DeltaTime);
	void StartSlide();
	void EndSlide(bool bIntoSprint);

	void EnterProne();
	void ExitProne();

	bool FindMantleTarget(const FVector& Direction, FVector& OutStandLocation) const;
	void BeginMantle(const FVector& StandLocation);
	void PhysMantle(float DeltaTime, int32 Iterations);
	void UpdateMantleProbe(float DeltaTime);

	void UpdateSprintMomentum(float DeltaTime);
	void UpdateDive(float DeltaTime);
	void UpdateProceduralCamera(float DeltaTime);
	void UpdateFootsteps(float DeltaTime);
	void UpdateMovementState();

	/** Overlap test used before growing the capsule back to standing height. */
	bool HasRoomForCapsule(const FVector& Location, float Radius, float HalfHeight) const;
};
