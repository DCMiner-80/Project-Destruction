#include "Movement/PDCharacterMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "Movement/PDCharacter.h"

namespace
{
	/** Capsule radius scale for downward ledge sweeps and headroom checks. */
	constexpr float PDStandCheckScale = 0.95f;

	/** Capsule radius scale for the forward wall probes. */
	constexpr float PDProbeRadiusScale = 0.9f;

	/** Minimum normal Z for a surface to count as a walkable ledge top. */
	constexpr float PDMinLedgeNormalZ = 0.7f;

	/** Extra vertical margin above MantleMaxHeight for the downward sweep start. */
	constexpr float PDMantleSweepTopMargin = 20.f;

	/** Number of forward wall probes (must match MantleProbeHeightOffsets). */
	constexpr int32 PDMantleProbeCount = 3;

	/** Slide vertical velocity below this keeps the slide on the ground. */
	constexpr float PDSlideMaxFallSpeed = -50.f;

	/** Minimum time between prone-exit headroom probes (avoids per-frame overlap tests). */
	constexpr float PDProneRetryInterval = 0.15f;

	/** Time without move input while prone before move input can cancel prone. */
	constexpr float PDProneMoveCancelDelay = 0.15f;
}

UPDCharacterMovementComponent::UPDCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The omnimovement state machine is driven from TickComponent (required for a custom CMC).
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;

	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;

	MaxWalkSpeed = WalkSpeed;
	MaxAcceleration = 2600.f;
	BrakingDecelerationWalking = 2048.f;
	GroundFriction = 8.f;
	AirControl = 0.35f;
	JumpZVelocity = 480.f;
	GravityScale = 1.25f;
	bCanWalkOffLedges = true;
}

void UPDCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	if (CharacterOwner && CharacterOwner->GetCapsuleComponent())
	{
		StandingHalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
}

// ------------------------------------------------------------------ Public input API

void UPDCharacterMovementComponent::SetMoveInput(const FVector2D& InMoveInput)
{
	MoveInput = InMoveInput;
	if (MoveInput.SizeSquared() > 1.f)
	{
		MoveInput.Normalize();
	}
}

void UPDCharacterMovementComponent::SetSprintHeld(bool bHeld)
{
	bSprintHeld = bHeld;
	if (bHeld)
	{
		// Latch the press so a slide can cancel into sprint even if the press came in early.
		bSprintPressedLatch = true;
	}
	else
	{
		// Releasing sprint consumes the latch so a stale press cannot cancel a later prone or slide.
		bSprintPressedLatch = false;
	}
}

void UPDCharacterMovementComponent::TrySlide()
{
	if (!CharacterOwner || bIsSliding || bIsMantling || bIsDiving)
	{
		return;
	}
	if (!IsMovingOnGround())
	{
		return;
	}
	if (bIsProne)
	{
		ExitProne();
		if (bIsProne)
		{
			return;
		}
	}
	if (Velocity.Size2D() < SlideMinStartSpeed)
	{
		return;
	}
	StartSlide();
}

void UPDCharacterMovementComponent::TryDive()
{
	if (!CharacterOwner || bIsDiving || bIsMantling)
	{
		return;
	}

	if (bIsSliding)
	{
		EndSlide(false);
	}
	if (bIsProne)
	{
		ExitProne();
		if (bIsProne)
		{
			return;
		}
	}

	FVector Dir = GetWorldMoveDirection().GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		Dir = FRotator(0.f, GetControlYaw(), 0.f).Vector();
	}
	Dir.Z = 0.f;
	Dir = Dir.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return;
	}

	DiveDirection = Dir;
	bIsDiving = true;
	DiveElapsed = 0.f;

	const bool bWasGrounded = IsMovingOnGround();
	Velocity.X = DiveDirection.X * DiveHorizontalSpeed;
	Velocity.Y = DiveDirection.Y * DiveHorizontalSpeed;
	if (bWasGrounded)
	{
		Velocity.Z = DiveGroundUpwardSpeed;
		SetMovementMode(MOVE_Falling);
	}
	else
	{
		Velocity.Z = FMath::Max(static_cast<float>(Velocity.Z), 0.f) + DiveAirUpwardSpeed;
	}

	bSprintPressedLatch = false;
	SprintMomentumBoost = 0.f;
}

void UPDCharacterMovementComponent::TryMantle()
{
	if (!CharacterOwner || bIsMantling || bIsDiving)
	{
		return;
	}

	FVector Dir = GetWorldMoveDirection().GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		Dir = FRotator(0.f, GetControlYaw(), 0.f).Vector();
	}

	FVector StandLocation = FVector::ZeroVector;
	if (FindMantleTarget(Dir, StandLocation))
	{
		BeginMantle(StandLocation);
	}
}

void UPDCharacterMovementComponent::ToggleProne()
{
	if (!CharacterOwner || bIsMantling || bIsDiving)
	{
		return;
	}
	if (bIsProne)
	{
		ExitProne();
		return;
	}
	if (!IsMovingOnGround())
	{
		return;
	}
	if (bIsSliding)
	{
		EndSlide(false);
	}
	EnterProne();
}

EPDMovementState UPDCharacterMovementComponent::GetMovementState() const
{
	return CurrentState;
}

float UPDCharacterMovementComponent::GetCurrentSpeedNormalized() const
{
	const float MaxSpeed = FMath::Max(SprintForwardSpeed, 1.f);
	return FMath::Clamp(static_cast<float>(Velocity.Size2D()) / MaxSpeed, 0.f, 1.f);
}

// ------------------------------------------------------------------ UCharacterMovementComponent overrides

void UPDCharacterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	if (!CharacterOwner || !UpdatedComponent || DeltaTime <= 0.f)
	{
		Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
		return;
	}

	// Forgiving prone exit, without a loop that would undo a dive landing or probe every frame:
	// - sprint input always stands the character up;
	// - move input cancels prone only after the input was released once (move-cancel armed).
	ProneExitCooldown = FMath::Max(0.f, ProneExitCooldown - DeltaTime);
	if (bIsProne && IsMovingOnGround())
	{
		if ((bSprintHeld || bSprintPressedLatch) && ProneExitCooldown <= 0.f)
		{
			ExitProne();
		}
		else if (!bSprintHeld)
		{
			ProneTime += DeltaTime;
			const float InputSizeSq = MoveInput.SizeSquared();
			if (InputSizeSq < 0.01f)
			{
				if (ProneTime > PDProneMoveCancelDelay)
				{
					bProneMoveCancelArmed = true;
				}
			}
			else if (bProneMoveCancelArmed && InputSizeSq > 0.64f && ProneExitCooldown <= 0.f)
			{
				ExitProne();
			}
		}
	}

	bIsSprinting = CanSprintNow();

	// Slide, dive and mantle own the velocity: drain the movement component input vector so
	// CalcVelocity does not re-accelerate toward the stick input this step.
	if (bIsSliding || bIsMantling || bIsDiving)
	{
		ConsumeInputVector();
	}
	else if (CharacterOwner && MoveInput.SizeSquared() > KINDA_SMALL_NUMBER)
	{
		// Feed the stick input (SetMoveInput) into the standard movement input vector so CalcVelocity accelerates the character.
		CharacterOwner->AddMovementInput(GetWorldMoveDirection(), 1.f);
	}

	// Airborne mantle assist. Probes are throttled by MantleAutoProbeInterval (no per-frame traces).
	UpdateMantleProbe(DeltaTime);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Post-physics state updates prepare velocity and feel for the next step.
	if (bIsSliding)
	{
		UpdateSlide(DeltaTime);
	}
	UpdateSprintMomentum(DeltaTime);
	UpdateDive(DeltaTime);
	UpdateProceduralCamera(DeltaTime);
	UpdateFootsteps(DeltaTime);
	UpdateMovementState();
}

void UPDCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);

	const bool bIsMantleCustom = (MovementMode == MOVE_Custom && CustomMovementMode == CustomMode_Mantling);
	if (bIsMantling && !bIsMantleCustom)
	{
		// The mantle was aborted externally (DisableMovement, teleport, ...).
		bIsMantling = false;
	}

	if (MovementMode == MOVE_Falling)
	{
		if (bIsSliding)
		{
			EndSlide(false);
		}
		if (bIsProne)
		{
			// Exits only when there is headroom; otherwise the character keeps the prone capsule.
			ExitProne();
		}
	}
}

float UPDCharacterMovementComponent::GetMaxSpeed() const
{
	if (bIsMantling)
	{
		// PhysMantle moves the capsule directly; CalcVelocity is not used in this mode.
		return WalkSpeed;
	}
	if (bIsSliding)
	{
		// Never clamp the slide momentum; the slide curve owns the deceleration.
		return FMath::Max(SlideMaxSpeed, SlideSpeed);
	}
	if (bIsProne && IsMovingOnGround())
	{
		return ProneSpeed;
	}
	if (bIsDiving || !IsMovingOnGround())
	{
		// Never clamp dive or fall momentum in CalcVelocity.
		return FMath::Max(FMath::Max(MaxWalkSpeed, WalkSpeed), static_cast<float>(Velocity.Size2D()));
	}
	return GetDesiredGroundSpeed();
}

void UPDCharacterMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (CustomMovementMode == CustomMode_Mantling)
	{
		PhysMantle(DeltaTime, Iterations);
		return;
	}
	Super::PhysCustom(DeltaTime, Iterations);
}

void UPDCharacterMovementComponent::ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations)
{
	const float ImpactSpeed = FMath::Abs(Velocity.Z);
	const bool bWasDiving = bIsDiving;

	Super::ProcessLanded(Hit, remainingTime, Iterations);

	if (bWasDiving)
	{
		// Dive-to-prone: a supine dive that touches down goes straight into prone.
		bIsDiving = false;
		if (CharacterOwner)
		{
			// Clear a held jump so the character does not pop out of prone on landing.
			CharacterOwner->StopJumping();
		}
		EnterProne();
	}
	if (bIsSliding)
	{
		EndSlide(false);
	}

	OnLand.Broadcast(ImpactSpeed);
}

bool UPDCharacterMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	if (bIsMantling || bIsDiving)
	{
		return false;
	}
	if (bIsProne)
	{
		ExitProne();
		if (bIsProne)
		{
			// No headroom to stand: consume the jump without leaving prone.
			return true;
		}
	}
	if (bIsSliding)
	{
		EndSlide(false);
	}
	return Super::DoJump(bReplayingMoves, DeltaTime);
}

// ------------------------------------------------------------------ Derived helpers

float UPDCharacterMovementComponent::GetControlYaw() const
{
	if (CharacterOwner)
	{
		if (const AController* Controller = CharacterOwner->GetController())
		{
			return Controller->GetControlRotation().Yaw;
		}
		return CharacterOwner->GetActorRotation().Yaw;
	}
	return 0.f;
}

FVector UPDCharacterMovementComponent::GetWorldMoveDirection() const
{
	FVector2D Input = MoveInput;
	if (Input.SizeSquared() > 1.f)
	{
		Input.Normalize();
	}
	const FRotator YawRotation(0.f, GetControlYaw(), 0.f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	FVector Dir = Forward * Input.X + Right * Input.Y;
	Dir.Z = 0.f;
	return Dir;
}

float UPDCharacterMovementComponent::GetMoveInputMagnitude() const
{
	return FMath::Clamp(static_cast<float>(MoveInput.Size()), 0.f, 1.f);
}

bool UPDCharacterMovementComponent::IsAimingByOwner() const
{
	const APDCharacter* PDChar = Cast<APDCharacter>(CharacterOwner);
	return PDChar != nullptr && PDChar->IsAiming();
}

bool UPDCharacterMovementComponent::CanSprintNow() const
{
	if (!CharacterOwner || bIsMantling || bIsSliding || bIsDiving || bIsProne)
	{
		return false;
	}
	if (!bSprintHeld || !IsMovingOnGround())
	{
		return false;
	}
	if (GetMoveInputMagnitude() < 0.1f)
	{
		return false;
	}
	if (IsAimingByOwner())
	{
		return false;
	}
	return true;
}

float UPDCharacterMovementComponent::GetSprintSpeedForCurrentDirection() const
{
	const FVector MoveDir = GetWorldMoveDirection();
	if (MoveDir.SizeSquared() <= KINDA_SMALL_NUMBER)
	{
		return SprintForwardSpeed;
	}
	const FVector ControlForward = FRotationMatrix(FRotator(0.f, GetControlYaw(), 0.f)).GetUnitAxis(EAxis::X);
	const float ForwardDot = FVector::DotProduct(MoveDir.GetSafeNormal(), ControlForward);
	if (ForwardDot > SprintForwardDotThreshold)
	{
		return SprintForwardSpeed;
	}
	if (ForwardDot < -SprintForwardDotThreshold)
	{
		return SprintBackwardSpeed;
	}
	return SprintLateralSpeed;
}

float UPDCharacterMovementComponent::GetDesiredGroundSpeed() const
{
	if (bIsProne)
	{
		return ProneSpeed;
	}
	if (bIsSprinting)
	{
		return GetSprintSpeedForCurrentDirection() + SprintMomentumBoost;
	}
	return WalkSpeed;
}

// ------------------------------------------------------------------ Slide

void UPDCharacterMovementComponent::StartSlide()
{
	FVector Dir = Velocity;
	Dir.Z = 0.f;
	if (!Dir.Normalize())
	{
		Dir = GetWorldMoveDirection().GetSafeNormal();
		if (Dir.IsNearlyZero())
		{
			Dir = FRotator(0.f, GetControlYaw(), 0.f).Vector();
		}
	}

	SlideDirection = Dir;
	SlideSpeed = FMath::Clamp(static_cast<float>(Velocity.Size2D()) + SlideImpulseBoost, SlideMinStartSpeed, SlideMaxSpeed);
	SlideTime = 0.f;
	bIsSliding = true;

	// The slide curve owns the deceleration: zero ground friction and braking while sliding.
	SavedGroundFriction = GroundFriction;
	SavedBrakingDeceleration = BrakingDecelerationWalking;
	GroundFriction = 0.f;
	BrakingDecelerationWalking = 0.f;

	// The press that started the slide must not also cancel it.
	bSprintPressedLatch = false;

	Velocity = SlideDirection * SlideSpeed;
}

void UPDCharacterMovementComponent::UpdateSlide(float DeltaTime)
{
	if (!CharacterOwner)
	{
		return;
	}
	if (!IsMovingOnGround() || Velocity.Z < PDSlideMaxFallSpeed)
	{
		EndSlide(false);
		return;
	}

	SlideTime += DeltaTime;

	// Slide-cancel into sprint: only a fresh sprint press (latched rising edge) after the minimum slide time.
	// Holding sprint (the normal Shift+W -> Ctrl slide input) must not cancel the slide.
	if (SlideTime >= SlideMinCancelTime && bSprintPressedLatch && !IsAimingByOwner())
	{
		Velocity.X = SlideDirection.X * SlideSpeed;
		Velocity.Y = SlideDirection.Y * SlideSpeed;
		EndSlide(true);
		return;
	}

	// Lateral input steers the slide direction.
	const float Steer = FMath::Clamp(static_cast<float>(MoveInput.Y), -1.f, 1.f);
	if (FMath::Abs(Steer) > 0.05f && SlideSteerRateDeg > KINDA_SMALL_NUMBER)
	{
		SlideDirection = SlideDirection.RotateAngleAxis(-Steer * SlideSteerRateDeg * DeltaTime, FVector::UpVector);
		SlideDirection.Z = 0.f;
		SlideDirection.Normalize();
	}

	SlideSpeed = FMath::Max(0.f, SlideSpeed - SlideDeceleration * DeltaTime);

	if (SlideSpeed <= SlideEndSpeed || SlideTime >= SlideMaxTime)
	{
		Velocity.X = SlideDirection.X * SlideSpeed;
		Velocity.Y = SlideDirection.Y * SlideSpeed;
		EndSlide(false);
		return;
	}

	Velocity.X = SlideDirection.X * SlideSpeed;
	Velocity.Y = SlideDirection.Y * SlideSpeed;
}

void UPDCharacterMovementComponent::EndSlide(bool bIntoSprint)
{
	if (!bIsSliding)
	{
		return;
	}

	bIsSliding = false;
	GroundFriction = SavedGroundFriction;
	BrakingDecelerationWalking = SavedBrakingDeceleration;
	SlideTime = 0.f;

	if (bIntoSprint)
	{
		// Momentum-preserving slide cancel: the slide speed above the sprint cap decays over time.
		const float SprintBase = GetSprintSpeedForCurrentDirection();
		SprintMomentumBoost = FMath::Max(SprintMomentumBoost, FMath::Max(0.f, SlideSpeed - SprintBase));
	}

	bSprintPressedLatch = false;
	SlideSpeed = 0.f;
}

// ------------------------------------------------------------------ Prone

void UPDCharacterMovementComponent::EnterProne()
{
	if (bIsProne || !CharacterOwner)
	{
		return;
	}

	UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	if (!Capsule)
	{
		bIsProne = true;
		return;
	}

	const float CurrentHalf = Capsule->GetScaledCapsuleHalfHeight();
	const float TargetHalf = FMath::Min(ProneHalfHeight, CurrentHalf);
	if (TargetHalf < CurrentHalf)
	{
		Capsule->SetCapsuleHalfHeight(TargetHalf, true);
		// Keep the feet on the floor while the capsule centre drops.
		CharacterOwner->AddActorWorldOffset(FVector(0.f, 0.f, -(CurrentHalf - TargetHalf)));
	}
	bIsProne = true;
	ProneTime = 0.f;
	ProneExitCooldown = 0.f;
	bProneMoveCancelArmed = false;
	bSprintPressedLatch = false;
}

void UPDCharacterMovementComponent::ExitProne()
{
	if (!bIsProne || !CharacterOwner)
	{
		return;
	}

	UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	if (!Capsule)
	{
		bIsProne = false;
		return;
	}

	const float CurrentHalf = Capsule->GetScaledCapsuleHalfHeight();
	const float TargetHalf = FMath::Max(StandingHalfHeight, CurrentHalf);
	const float GrowDelta = TargetHalf - CurrentHalf;

	if (GrowDelta > KINDA_SMALL_NUMBER)
	{
		const FVector TargetLocation = CharacterOwner->GetActorLocation() + FVector(0.f, 0.f, GrowDelta);
		if (!HasRoomForCapsule(TargetLocation, Capsule->GetScaledCapsuleRadius(), TargetHalf))
		{
			// Blocked by a ceiling or low cover: stay prone and wait before the next probe.
			ProneExitCooldown = PDProneRetryInterval;
			return;
		}
		Capsule->SetCapsuleHalfHeight(TargetHalf, true);
		CharacterOwner->AddActorWorldOffset(FVector(0.f, 0.f, GrowDelta));
	}

	bIsProne = false;
	bSprintPressedLatch = false;
	ProneTime = 0.f;
	ProneExitCooldown = 0.f;
	bProneMoveCancelArmed = false;
}

bool UPDCharacterMovementComponent::HasRoomForCapsule(const FVector& Location, float Radius, float HalfHeight) const
{
	const UWorld* World = GetWorld();
	if (!World || !CharacterOwner)
	{
		return true;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDPostureSpaceCheck), false, CharacterOwner);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius * PDStandCheckScale, HalfHeight * PDStandCheckScale);
	return !World->OverlapBlockingTestByChannel(Location, FQuat::Identity, ECC_Visibility, Shape, Params);
}

// ------------------------------------------------------------------ Mantle

bool UPDCharacterMovementComponent::FindMantleTarget(const FVector& Direction, FVector& OutStandLocation) const
{
	const UWorld* World = GetWorld();
	const UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	if (!World || !Capsule)
	{
		return false;
	}

	FVector Dir = Direction;
	Dir.Z = 0.f;
	if (!Dir.Normalize())
	{
		return false;
	}

	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float CurrentHalf = Capsule->GetScaledCapsuleHalfHeight();
	const float StandingHalf = FMath::Max(StandingHalfHeight, CurrentHalf);
	// Feet of the current capsule (correct for standing and for prone posture).
	const FVector Feet = CharacterOwner->GetActorLocation() - FVector(0.f, 0.f, CurrentHalf);

	// ECC_Visibility: world geometry blocks this channel, pawns ignore it by default.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMantleProbe), false, CharacterOwner);

	const FCollisionShape ProbeShape = FCollisionShape::MakeCapsule(Radius * PDProbeRadiusScale, MantleProbeHalfHeight);
	const FCollisionShape StandShape = FCollisionShape::MakeCapsule(Radius * PDStandCheckScale, StandingHalf * PDStandCheckScale);

	for (int32 ProbeIndex = 0; ProbeIndex < PDMantleProbeCount; ++ProbeIndex)
	{
		const float ZOffset = FMath::Clamp(MantleProbeHeightOffsets[ProbeIndex], 0.f, MantleMaxHeight);
		const FVector ProbeStart = Feet + FVector(0.f, 0.f, ZOffset) + Dir * (Radius * PDProbeRadiusScale * 0.5f);
		const FVector ProbeEnd = ProbeStart + Dir * (MantleReach + Radius * PDProbeRadiusScale);

		FHitResult WallHit;
		if (!World->SweepSingleByChannel(WallHit, ProbeStart, ProbeEnd, FQuat::Identity, ECC_Visibility, ProbeShape, Params))
		{
			continue;
		}
		if (WallHit.bStartPenetrating)
		{
			continue;
		}
		// Only near-vertical faces qualify as a mantle wall.
		if (FMath::Abs(WallHit.ImpactNormal.Z) > 0.5f)
		{
			continue;
		}
		// The wall surface must face the character.
		const FVector WallNormal = FVector(WallHit.ImpactNormal.X, WallHit.ImpactNormal.Y, 0.f).GetSafeNormal();
		if (FVector::DotProduct(WallNormal, Dir) > -0.25f)
		{
			continue;
		}

		FVector ToImpact = WallHit.ImpactPoint - CharacterOwner->GetActorLocation();
		ToImpact.Z = 0.f;
		const float WallDistance = FMath::Max(0.f, static_cast<float>(FVector::DotProduct(ToImpact, Dir)));
		const float StandDistance = WallDistance + Radius + MantleStandOffset;
		const FVector ColumnBase = Feet + Dir * StandDistance;

		// Downward sweep of a full standing capsule to find the ledge top.
		const FVector DownStart = ColumnBase + FVector(0.f, 0.f, MantleMaxHeight + StandingHalf + PDMantleSweepTopMargin);
		const FVector DownEnd = ColumnBase + FVector(0.f, 0.f, StandingHalf * PDStandCheckScale - 5.f);

		FHitResult TopHit;
		if (!World->SweepSingleByChannel(TopHit, DownStart, DownEnd, FQuat::Identity, ECC_Visibility, StandShape, Params))
		{
			continue;
		}
		if (TopHit.bStartPenetrating || TopHit.ImpactNormal.Z < PDMinLedgeNormalZ)
		{
			continue;
		}

		const float LedgeZ = TopHit.Location.Z - StandingHalf * PDStandCheckScale;
		const float Rise = LedgeZ - Feet.Z;
		if (Rise < MantleMinHeight || Rise > MantleMaxHeight)
		{
			continue;
		}

		// Standing space on top of the ledge must be free.
		const FVector StandLocation = TopHit.Location;
		if (World->OverlapBlockingTestByChannel(StandLocation, FQuat::Identity, ECC_Visibility, StandShape, Params))
		{
			continue;
		}

		OutStandLocation = StandLocation;
		return true;
	}

	return false;
}

void UPDCharacterMovementComponent::BeginMantle(const FVector& StandLocation)
{
	if (!CharacterOwner)
	{
		return;
	}

	if (bIsSliding)
	{
		EndSlide(false);
	}
	if (bIsDiving)
	{
		bIsDiving = false;
	}
	if (bIsProne)
	{
		ExitProne();
		if (bIsProne)
		{
			// No headroom to stand: do not enter the mantle path.
			return;
		}
	}

	MantleStartLocation = CharacterOwner->GetActorLocation();
	MantleTargetLocation = StandLocation;
	MantleElapsed = 0.f;

	// Quadratic Bezier control point: forward over the ledge and above the target height.
	MantleMidLocation = FMath::Lerp(MantleStartLocation, MantleTargetLocation, 0.65f);
	MantleMidLocation.Z = FMath::Max(MantleStartLocation.Z, MantleTargetLocation.Z) + MantleArcHeight;

	bIsMantling = true;
	SprintMomentumBoost = 0.f;
	bSprintPressedLatch = false;
	Velocity = FVector::ZeroVector;

	SetMovementMode(MOVE_Custom, CustomMode_Mantling);
}

void UPDCharacterMovementComponent::PhysMantle(float DeltaTime, int32 Iterations)
{
	if (!CharacterOwner || !UpdatedComponent)
	{
		return;
	}

	MantleElapsed += DeltaTime;
	const float T = FMath::Clamp(MantleElapsed / FMath::Max(MantleDuration, 0.01f), 0.f, 1.f);
	const float OneMinusT = 1.f - T;

	// Quadratic Bezier: P(t) = (1-t)^2 * Start + 2(1-t)t * Mid + t^2 * Target.
	const FVector PathLocation =
		MantleStartLocation * (OneMinusT * OneMinusT) +
		MantleMidLocation * (2.f * OneMinusT * T) +
		MantleTargetLocation * (T * T);

	const FVector Delta = PathLocation - CharacterOwner->GetActorLocation();
	if (!Delta.IsNearlyZero())
	{
		FHitResult Hit(1.f);
		SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentRotation(), true, Hit);
	}

	if (T >= 1.f || MantleElapsed >= MantleDuration)
	{
		bIsMantling = false;
		Velocity = FVector::ZeroVector;
		// Falling lets the normal floor check settle the character on the ledge.
		SetMovementMode(MOVE_Falling);
	}
}

void UPDCharacterMovementComponent::UpdateMantleProbe(float DeltaTime)
{
	MantleProbeCooldown = FMath::Max(0.f, MantleProbeCooldown - DeltaTime);

	if (!bAutoMantleInAir || !CharacterOwner || bIsMantling || bIsDiving || bIsSliding || bIsProne)
	{
		return;
	}
	if (IsMovingOnGround() || MantleProbeCooldown > 0.f)
	{
		return;
	}

	// Throttle: at most one probe attempt per interval, never per frame.
	MantleProbeCooldown = FMath::Max(MantleAutoProbeInterval, 0.01f);

	FVector Dir = GetWorldMoveDirection().GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		Dir = FRotator(0.f, GetControlYaw(), 0.f).Vector();
	}

	FVector StandLocation = FVector::ZeroVector;
	if (FindMantleTarget(Dir, StandLocation))
	{
		BeginMantle(StandLocation);
	}
}

// ------------------------------------------------------------------ Momentum, dive, camera, footsteps, state

void UPDCharacterMovementComponent::UpdateSprintMomentum(float DeltaTime)
{
	if (SprintMomentumBoost <= 0.f)
	{
		return;
	}
	if (bIsSprinting)
	{
		SprintMomentumBoost = FMath::Max(0.f, SprintMomentumBoost - SprintMomentumDecay * DeltaTime);
	}
	else
	{
		SprintMomentumBoost = 0.f;
	}
}

void UPDCharacterMovementComponent::UpdateDive(float DeltaTime)
{
	if (!bIsDiving)
	{
		return;
	}

	DiveElapsed += DeltaTime;

	// Fallback for landings that bypassed ProcessLanded (for example a teleport onto the floor).
	if (IsMovingOnGround())
	{
		bIsDiving = false;
		EnterProne();
	}
	else if (MovementMode == MOVE_None)
	{
		bIsDiving = false;
	}
}

void UPDCharacterMovementComponent::UpdateProceduralCamera(float DeltaTime)
{
	float TargetRoll = 0.f;
	float TargetPitch = 0.f;

	// Supine dive blend (0 = upright, 1 = full dive roll).
	const float DiveTargetAlpha = bIsDiving ? 1.f : 0.f;
	DiveAlpha = FMath::FInterpConstantTo(DiveAlpha, DiveTargetAlpha, DeltaTime, 1.f / FMath::Max(DiveRotateTime, 0.01f));

	const FVector Right = FRotationMatrix(FRotator(0.f, GetControlYaw(), 0.f)).GetUnitAxis(EAxis::Y);

	if (DiveAlpha > KINDA_SMALL_NUMBER)
	{
		TargetRoll += DiveCameraRoll * DiveAlpha;
		TargetPitch += DiveCameraPitchOffset * DiveAlpha;
	}
	else if (bIsSliding)
	{
		// Steer lean: roll toward the side the slide is pointing at.
		const float SlideLean = FVector::DotProduct(SlideDirection, Right);
		TargetRoll += SlideCameraRoll * SlideLean;
		TargetPitch += SlideCameraPitchOffset;
	}
	else if (bIsMantling)
	{
		TargetPitch += MantleCameraPitchOffset;
	}
	else if (CharacterOwner)
	{
		// Strafe lean while sprinting.
		const float SideSpeed = static_cast<float>(FVector::DotProduct(Velocity, Right));
		const float LeanAlpha = FMath::Clamp(SideSpeed / FMath::Max(SprintForwardSpeed, 1.f), -1.f, 1.f);
		TargetRoll += StrafeCameraRoll * LeanAlpha;
	}

	CurrentCameraRoll = FMath::FInterpTo(CurrentCameraRoll, TargetRoll, DeltaTime, CameraRollInterpSpeed);
	CurrentCameraPitchOffset = FMath::FInterpTo(CurrentCameraPitchOffset, TargetPitch, DeltaTime, CameraPitchInterpSpeed);
}

void UPDCharacterMovementComponent::UpdateFootsteps(float DeltaTime)
{
	if (!CharacterOwner || bIsMantling || bIsSliding || bIsDiving || !IsMovingOnGround())
	{
		return;
	}

	const float Speed = static_cast<float>(Velocity.Size2D());
	if (Speed < FootstepMinSpeed)
	{
		FootstepDistance = 0.f;
		return;
	}

	FootstepDistance += Speed * DeltaTime;

	const float Stride = bIsProne ? FootstepStrideProne : (bIsSprinting ? FootstepStrideSprint : FootstepStrideWalk);
	if (FootstepDistance >= Stride)
	{
		FootstepDistance = FMath::Fmod(FootstepDistance, Stride);
		OnFootstep.Broadcast();
	}
}

void UPDCharacterMovementComponent::UpdateMovementState()
{
	EPDMovementState NewState = EPDMovementState::Idle;

	if (bIsMantling)
	{
		NewState = EPDMovementState::Mantling;
	}
	else if (bIsSliding)
	{
		NewState = EPDMovementState::Sliding;
	}
	else if (bIsDiving)
	{
		NewState = EPDMovementState::Diving;
	}
	else if (MovementMode == MOVE_None)
	{
		NewState = EPDMovementState::Idle;
	}
	else if (bIsProne)
	{
		NewState = EPDMovementState::Prone;
	}
	else if (!IsMovingOnGround())
	{
		NewState = EPDMovementState::Airborne;
	}
	else if (bIsSprinting)
	{
		NewState = EPDMovementState::Sprinting;
	}
	else if (Velocity.SizeSquared2D() > 100.f || MoveInput.SizeSquared() > 0.01f)
	{
		NewState = EPDMovementState::Walking;
	}

	if (NewState != CurrentState)
	{
		CurrentState = NewState;
		OnMovementStateChanged.Broadcast(NewState);
	}
}
