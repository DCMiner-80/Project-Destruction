#include "Movement/PDCharacter.h"

#include "Audio/PDAudioManagerComponent.h"
#include "Camera/CameraComponent.h"
#include "Combat/PDEquipmentComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedActionKeyMapping.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Movement/PDCharacterMovementComponent.h"
#include "PDGameMode.h"
#include "PDPlayerController.h"
#include "ProjectDestruction.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Vehicles/PDVehicle.h"
#include "Weapons/PDWeaponComponent.h"
#include "Weapons/PDWeaponViewModel.h"

namespace
{
	/** Seconds between player death and respawn at a PlayerStart. */
	constexpr float PlayerRespawnDelay = 3.f;
}

const FName APDCharacter::WeaponComponentName(TEXT("WeaponComponent"));
const FName APDCharacter::HealthComponentName(TEXT("HealthComponent"));
const FName APDCharacter::EquipmentComponentName(TEXT("EquipmentComponent"));
const FName APDCharacter::AudioManagerComponentName(TEXT("AudioManagerComponent"));
const FName APDCharacter::CameraComponentName(TEXT("FirstPersonCamera"));

APDCharacter::APDCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPDCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	// Tick only applies camera roll / pitch and camera eye height. No gameplay logic here.
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(36.f, 88.f);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(CameraComponentName);
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
	FirstPersonCamera->bUsePawnControlRotation = false;
	FirstPersonCamera->SetFieldOfView(90.f);

	WeaponViewModel = CreateDefaultSubobject<UPDWeaponViewModel>(TEXT("WeaponViewModel"));
	WeaponViewModel->SetupAttachment(FirstPersonCamera);
	WeaponViewModel->SetRelativeLocation(FVector(21.f, 13.f, -14.5f));
	WeaponViewModel->SetRelativeRotation(FRotator(0.f, -2.f, -3.f));

	WeaponComponent = CreateDefaultSubobject<UPDWeaponComponent>(WeaponComponentName);
	HealthComponent = CreateDefaultSubobject<UPDHealthComponent>(HealthComponentName);
	EquipmentComponent = CreateDefaultSubobject<UPDEquipmentComponent>(EquipmentComponentName);
	AudioManagerComponent = CreateDefaultSubobject<UPDAudioManagerComponent>(AudioManagerComponentName);

	// Default Enhanced Input assets generated under /Game/PD/Input. Blueprints can override them.
	static ConstructorHelpers::FObjectFinder<UInputMappingContext> MappingContextFinder(TEXT("/Game/PD/Input/IMC_Default.IMC_Default"));
	if (MappingContextFinder.Succeeded())
	{
		DefaultMappingContext = MappingContextFinder.Object;
	}

#define PD_FIND_INPUT_ACTION(Member, AssetName) \
	{ \
		static ConstructorHelpers::FObjectFinder<UInputAction> Finder(TEXT("/Game/PD/Input/" #AssetName "." #AssetName)); \
		if (Finder.Succeeded()) { Member = Finder.Object; } \
	}
	PD_FIND_INPUT_ACTION(IA_Move, IA_Move)
	PD_FIND_INPUT_ACTION(IA_Look, IA_Look)
	PD_FIND_INPUT_ACTION(IA_Jump, IA_Jump)
	PD_FIND_INPUT_ACTION(IA_Sprint, IA_Sprint)
	PD_FIND_INPUT_ACTION(IA_Slide, IA_Slide)
	PD_FIND_INPUT_ACTION(IA_Dive, IA_Dive)
	PD_FIND_INPUT_ACTION(IA_Prone, IA_Prone)
	PD_FIND_INPUT_ACTION(IA_Fire, IA_Fire)
	PD_FIND_INPUT_ACTION(IA_Aim, IA_Aim)
	PD_FIND_INPUT_ACTION(IA_Reload, IA_Reload)
	PD_FIND_INPUT_ACTION(IA_Tactical, IA_Tactical)
	PD_FIND_INPUT_ACTION(IA_Lethal, IA_Lethal)
	PD_FIND_INPUT_ACTION(IA_SwapWeapon, IA_SwapWeapon)
#undef PD_FIND_INPUT_ACTION
}

void APDCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->OnMovementStateChanged.AddDynamic(this, &APDCharacter::HandleMovementStateChanged);
		Move->OnFootstep.AddDynamic(this, &APDCharacter::HandleFootstep);
		Move->OnLand.AddDynamic(this, &APDCharacter::HandleLand);

		// Publish the spawn movement snapshot so weapon spread and HUD start correct.
		HandleMovementStateChanged(Move->GetMovementState());
	}

	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &APDCharacter::HandleDeath);
	}

	RefreshWeaponViewModel();
}

void APDCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Direct key poll for the MOAB air support call. MOAB has no Enhanced Input mapping:
	// B is the MOAB key. This poll is the only trigger.
	if (!bIsDead && IsLocallyControlled())
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			// Rebindable keys come from the player controller (pause menu Controls page).
			const APDPlayerController* PDController = Cast<APDPlayerController>(PC);
			const FKey MOABKey = PDController ? PDController->GetMOABKey() : EKeys::B;
			const FKey VehicleKey = PDController ? PDController->GetVehicleKey() : EKeys::F;
			if (PC->WasInputKeyJustPressed(MOABKey) || PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Left))
			{
				Input_MOABStarted(FInputActionValue());
			}

			// Vehicle key: enter the nearest free vehicle (exit while driving / flying is polled by APDVehicle).
			if (PC->WasInputKeyJustPressed(VehicleKey) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left))
			{
				APDVehicle::TryEnterNearest(this, PC);
			}

			// Direct weapon slot selection: top-row digits 1..9 and 0 map to slots 0..9 (all ten).
			if (WeaponComponent)
			{
				static const FKey SlotKeys[10] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero };
				for (int32 Slot = 0; Slot < 10; ++Slot)
				{
					if (PC->WasInputKeyJustPressed(SlotKeys[Slot]))
					{
						WeaponComponent->SelectWeaponSlot(Slot);
					}
				}
			}
		}
	}

	if (!FirstPersonCamera)
	{
		return;
	}

	// Camera orientation = control rotation + procedural movement roll / pitch offset.
	FRotator ViewRotation = GetControlRotation();
	if (const UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		ViewRotation.Roll = Move->GetProceduralCameraRoll();
		ViewRotation.Pitch = FMath::UnwindDegrees(ViewRotation.Pitch + Move->GetProceduralCameraPitchOffset());
	}
	else
	{
		ViewRotation.Roll = 0.f;
	}
	// Explosion camera shake: random rotation offsets that fade out over ShakeDuration (local player only).
	if (ShakeTimeLeft > 0.f)
	{
		ShakeTimeLeft = FMath::Max(0.f, ShakeTimeLeft - DeltaSeconds);
		const float Alpha = ShakeTimeLeft / FMath::Max(ShakeDuration, 0.01f);
		const float Kick = ShakeStrength * Alpha * Alpha;
		ViewRotation.Pitch += FMath::FRandRange(-Kick, Kick);
		ViewRotation.Yaw += FMath::FRandRange(-Kick, Kick);
		ViewRotation.Roll += FMath::FRandRange(-Kick, Kick) * 0.6f;
	}
	FirstPersonCamera->SetWorldRotation(ViewRotation);

	// Keep the eye at a constant distance below the capsule top (standing and prone).
	// The transform is written only when the capsule height changed (prone transitions).
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	if (!FMath::IsNearlyEqual(HalfHeight, LastCameraHalfHeight, 0.01f))
	{
		LastCameraHalfHeight = HalfHeight;
		FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, HalfHeight - EyeOffsetFromTop));
	}
}

void APDCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, DefaultMappingPriority);
			}
		}
	}
	AddGamepadMappingContext();
}

void APDCharacter::AddGamepadMappingContext()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UEnhancedInputLocalPlayerSubsystem* Subsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (Subsystem == nullptr)
	{
		return;
	}
	if (GamepadMappingContext == nullptr)
	{
		GamepadMappingContext = NewObject<UInputMappingContext>(this, TEXT("PDGamepadMappingContext"));
		UInputMappingContext* Context = GamepadMappingContext;
		// 1D stick axes on 2D actions: swizzle YXZ moves the axis value to Y; stick up is positive.
		auto AddStick = [Context](UInputAction* Action, const FKey& XKey, const FKey& YKey)
		{
			if (Action == nullptr)
			{
				return;
			}
			Context->MapKey(Action, XKey);
			FEnhancedActionKeyMapping& YMap = Context->MapKey(Action, YKey);
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			YMap.Modifiers.Add(Swizzle);
		};
		auto AddButton = [Context](UInputAction* Action, const FKey& Key)
		{
			if (Action != nullptr)
			{
				Context->MapKey(Action, Key);
			}
		};
		AddStick(IA_Move, EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY);
		AddStick(IA_Look, EKeys::Gamepad_RightX, EKeys::Gamepad_RightY);
		AddButton(IA_Jump, EKeys::Gamepad_FaceButton_Bottom);
		AddButton(IA_Sprint, EKeys::Gamepad_LeftThumbstick);
		AddButton(IA_Slide, EKeys::Gamepad_FaceButton_Right);
		AddButton(IA_Dive, EKeys::Gamepad_DPad_Right);
		AddButton(IA_Prone, EKeys::Gamepad_DPad_Down);
		AddButton(IA_Fire, EKeys::Gamepad_RightTrigger);
		AddButton(IA_Aim, EKeys::Gamepad_LeftTrigger);
		AddButton(IA_Reload, EKeys::Gamepad_FaceButton_Left);
		AddButton(IA_Tactical, EKeys::Gamepad_LeftShoulder);
		AddButton(IA_Lethal, EKeys::Gamepad_RightShoulder);
		AddButton(IA_SwapWeapon, EKeys::Gamepad_FaceButton_Top);
	}
	Subsystem->AddMappingContext(GamepadMappingContext, DefaultMappingPriority);
}

bool APDCharacter::RebindInputKey(const FName& ActionName, const FKey& OldKey, const FKey& NewKey)
{
	UInputAction* Action = nullptr;
	if (ActionName == FName(TEXT("Lethal"))) { Action = IA_Lethal; }
	else if (ActionName == FName(TEXT("Tactical"))) { Action = IA_Tactical; }
	else if (ActionName == FName(TEXT("Prone"))) { Action = IA_Prone; }
	else if (ActionName == FName(TEXT("Dive"))) { Action = IA_Dive; }
	else if (ActionName == FName(TEXT("Slide"))) { Action = IA_Slide; }
	else if (ActionName == FName(TEXT("Reload"))) { Action = IA_Reload; }
	if (Action == nullptr || DefaultMappingContext == nullptr)
	{
		return false;
	}
	// The mapping context is a shared asset: a new pawn may apply a key that is already mapped, so skip duplicates.
	const bool bAlreadyMapped = DefaultMappingContext->GetMappings().ContainsByPredicate(
		[Action, &NewKey](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Action == Action && Mapping.Key == NewKey; });
	DefaultMappingContext->UnmapKey(Action, OldKey);
	if (!bAlreadyMapped)
	{
		DefaultMappingContext->MapKey(Action, NewKey);
	}
	// Re-add the context so the Enhanced Input subsystem rebuilds its mapping table.
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->RemoveMappingContext(DefaultMappingContext);
			Subsystem->AddMappingContext(DefaultMappingContext, DefaultMappingPriority);
		}
	}
	UE_LOG(LogPD, Log, TEXT("PDCharacter: rebound action %s from %s to %s."), *ActionName.ToString(), *OldKey.GetDisplayName().ToString(), *NewKey.GetDisplayName().ToString());
	return true;
}

void APDCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	RefreshWeaponViewModel();
}

void APDCharacter::RefreshWeaponViewModel()
{
	if (WeaponViewModel)
	{
		WeaponViewModel->RefreshForOwner();
	}
}

void APDCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		UE_LOG(LogPD, Warning, TEXT("APDCharacter: Enhanced Input component is missing. Check DefaultInput.ini."));
		return;
	}

	if (IA_Move)
	{
		EIC->BindAction(IA_Move, ETriggerEvent::Triggered, this, &APDCharacter::Input_Move);
		EIC->BindAction(IA_Move, ETriggerEvent::Completed, this, &APDCharacter::Input_MoveCompleted);
		EIC->BindAction(IA_Move, ETriggerEvent::Canceled, this, &APDCharacter::Input_MoveCompleted);
	}
	if (IA_Look)
	{
		EIC->BindAction(IA_Look, ETriggerEvent::Triggered, this, &APDCharacter::Input_Look);
	}
	if (IA_Jump)
	{
		EIC->BindAction(IA_Jump, ETriggerEvent::Started, this, &APDCharacter::Input_JumpStarted);
		EIC->BindAction(IA_Jump, ETriggerEvent::Completed, this, &APDCharacter::Input_JumpCompleted);
	}
	if (IA_Sprint)
	{
		EIC->BindAction(IA_Sprint, ETriggerEvent::Started, this, &APDCharacter::Input_SprintStarted);
		EIC->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &APDCharacter::Input_SprintCompleted);
	}
	if (IA_Slide)
	{
		EIC->BindAction(IA_Slide, ETriggerEvent::Started, this, &APDCharacter::Input_Slide);
	}
	if (IA_Dive)
	{
		EIC->BindAction(IA_Dive, ETriggerEvent::Started, this, &APDCharacter::Input_Dive);
	}
	if (IA_Prone)
	{
		EIC->BindAction(IA_Prone, ETriggerEvent::Started, this, &APDCharacter::Input_Prone);
	}
	if (IA_Fire)
	{
		EIC->BindAction(IA_Fire, ETriggerEvent::Started, this, &APDCharacter::Input_FireStarted);
		EIC->BindAction(IA_Fire, ETriggerEvent::Completed, this, &APDCharacter::Input_FireCompleted);
	}
	if (IA_Aim)
	{
		EIC->BindAction(IA_Aim, ETriggerEvent::Started, this, &APDCharacter::Input_AimStarted);
		EIC->BindAction(IA_Aim, ETriggerEvent::Completed, this, &APDCharacter::Input_AimCompleted);
	}
	if (IA_Reload)
	{
		EIC->BindAction(IA_Reload, ETriggerEvent::Started, this, &APDCharacter::Input_Reload);
	}
	if (IA_Tactical)
	{
		EIC->BindAction(IA_Tactical, ETriggerEvent::Started, this, &APDCharacter::Input_Tactical);
	}
	if (IA_Lethal)
	{
		EIC->BindAction(IA_Lethal, ETriggerEvent::Started, this, &APDCharacter::Input_Lethal);
	}
	if (IA_SwapWeapon)
	{
		EIC->BindAction(IA_SwapWeapon, ETriggerEvent::Started, this, &APDCharacter::Input_SwapWeapon);
	}
}

// ------------------------------------------------------------------ Damage

float APDCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (HealthComponent && DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		if (HealthComponent->HandlePointDamage(DamageAmount, PointEvent.HitInfo.ImpactPoint, DamageCauser, PointEvent.HitInfo.BoneName))
		{
			// The health component applied the hit with its zone multiplier. Do not call Super,
			// because AActor::TakeDamage would broadcast OnTakeAnyDamage and apply it a second time.
			return DamageAmount;
		}
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

// ------------------------------------------------------------------ Component accessors

UPDCharacterMovementComponent* APDCharacter::GetPDMovement() const
{
	return Cast<UPDCharacterMovementComponent>(GetCharacterMovement());
}

UPDWeaponComponent* APDCharacter::GetWeaponComponent() const
{
	return WeaponComponent;
}

UPDHealthComponent* APDCharacter::GetHealthComponent() const
{
	return HealthComponent;
}

UPDEquipmentComponent* APDCharacter::GetEquipmentComponent() const
{
	return EquipmentComponent;
}

UPDAudioManagerComponent* APDCharacter::GetAudioManager() const
{
	return AudioManagerComponent;
}

UCameraComponent* APDCharacter::GetFirstPersonCamera() const
{
	return FirstPersonCamera;
}

UPDWeaponViewModel* APDCharacter::GetWeaponViewModel() const
{
	return WeaponViewModel;
}

FVector APDCharacter::GetFirstPersonCameraLocation() const
{
	return FirstPersonCamera ? FirstPersonCamera->GetComponentLocation() : GetActorLocation();
}

FRotator APDCharacter::GetFirstPersonCameraRotation() const
{
	return FirstPersonCamera ? FirstPersonCamera->GetComponentRotation() : GetActorRotation();
}

// ------------------------------------------------------------------ State getters

EPDMovementState APDCharacter::GetMovementState() const
{
	const UPDCharacterMovementComponent* Move = GetPDMovement();
	return Move ? Move->GetMovementState() : EPDMovementState::Idle;
}

bool APDCharacter::IsSliding() const
{
	const UPDCharacterMovementComponent* Move = GetPDMovement();
	return Move && Move->IsSliding();
}

bool APDCharacter::IsDiving() const
{
	const UPDCharacterMovementComponent* Move = GetPDMovement();
	return Move && Move->IsDiving();
}

bool APDCharacter::IsMantling() const
{
	const UPDCharacterMovementComponent* Move = GetPDMovement();
	return Move && Move->IsMantling();
}

bool APDCharacter::IsAiming() const
{
	return WeaponComponent && WeaponComponent->IsAiming();
}

bool APDCharacter::IsDead() const
{
	return bIsDead || (HealthComponent && HealthComponent->IsDead());
}

// ------------------------------------------------------------------ Input handlers

void APDCharacter::Input_Move(const FInputActionValue& Value)
{
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->SetMoveInput(Value.Get<FVector2D>());
	}
}

void APDCharacter::Input_MoveCompleted(const FInputActionValue& Value)
{
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->SetMoveInput(FVector2D::ZeroVector);
	}
}

void APDCharacter::AddCameraShake(float Strength, float Duration)
{
	if (Strength <= 0.f || Duration <= 0.f)
	{
		return;
	}
	// A stronger or fresh shake replaces the old one; weak tails never shorten a big shake.
	const float NewLeft = FMath::Clamp(Duration, 0.05f, 3.f);
	if (Strength * NewLeft >= ShakeStrength * ShakeTimeLeft)
	{
		ShakeStrength = Strength;
		ShakeDuration = NewLeft;
		ShakeTimeLeft = NewLeft;
	}
}

void APDCharacter::Input_Look(const FInputActionValue& Value)
{
	// IA_Look: X = look right, Y = look up (the mapping negates mouse Y as needed).
	if (bIsDead)
	{
		return;
	}
	FVector2D Look = Value.Get<FVector2D>();
	// Input options from the player controller: mouse sensitivity and invert-Y (console commands PDSensitivity / PDInvertY).
	if (const APDPlayerController* PC = Cast<APDPlayerController>(GetController()))
	{
		Look *= PC->GetLookSensitivity();
		if (PC->IsLookYInverted())
		{
			Look.Y = -Look.Y;
		}
	}
	AddControllerYawInput(Look.X);
	AddControllerPitchInput(Look.Y);
}

void APDCharacter::Input_JumpStarted(const FInputActionValue& Value)
{
	if (!bIsDead)
	{
		Jump();
	}
}

void APDCharacter::Input_JumpCompleted(const FInputActionValue& Value)
{
	StopJumping();
}

void APDCharacter::Input_SprintStarted(const FInputActionValue& Value)
{
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->SetSprintHeld(true);
	}
}

void APDCharacter::Input_SprintCompleted(const FInputActionValue& Value)
{
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->SetSprintHeld(false);
	}
}

void APDCharacter::Input_Slide(const FInputActionValue& Value)
{
	if (bIsDead)
	{
		return;
	}
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->TrySlide();
	}
}

void APDCharacter::Input_Dive(const FInputActionValue& Value)
{
	if (bIsDead)
	{
		return;
	}
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->TryDive();
	}
}

void APDCharacter::Input_Prone(const FInputActionValue& Value)
{
	if (bIsDead)
	{
		return;
	}
	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->ToggleProne();
	}
}

void APDCharacter::Input_FireStarted(const FInputActionValue& Value)
{
	if (WeaponComponent && !bIsDead)
	{
		WeaponComponent->StartFire();
	}
}

void APDCharacter::Input_FireCompleted(const FInputActionValue& Value)
{
	if (WeaponComponent)
	{
		WeaponComponent->StopFire();
	}
}

void APDCharacter::Input_AimStarted(const FInputActionValue& Value)
{
	if (WeaponComponent && !bIsDead)
	{
		WeaponComponent->StartAim();
	}
}

void APDCharacter::Input_AimCompleted(const FInputActionValue& Value)
{
	if (WeaponComponent)
	{
		WeaponComponent->StopAim();
	}
}

void APDCharacter::Input_Reload(const FInputActionValue& Value)
{
	if (WeaponComponent && !bIsDead)
	{
		WeaponComponent->Reload();
	}
}

void APDCharacter::Input_Tactical(const FInputActionValue& Value)
{
	if (EquipmentComponent && !bIsDead)
	{
		EquipmentComponent->UseTactical();
	}
}

void APDCharacter::Input_Lethal(const FInputActionValue& Value)
{
	if (EquipmentComponent && !bIsDead)
	{
		EquipmentComponent->UseLethal();
	}
}

void APDCharacter::Input_SwapWeapon(const FInputActionValue& Value)
{
	if (WeaponComponent && !bIsDead)
	{
		WeaponComponent->NextWeapon();
	}
}

void APDCharacter::Input_MOABStarted(const FInputActionValue& Value)
{
	if (bIsDead)
	{
		return;
	}
	UE_LOG(LogPD, Verbose, TEXT("PDCharacter: MOAB key pressed."));
	if (APDGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<APDGameMode>() : nullptr)
	{
		GameMode->RequestMOAB(this);
	}
}

// ------------------------------------------------------------------ Component delegate handlers

void APDCharacter::NotifyWeaponMovementState(EPDMovementState State)
{
	if (!WeaponComponent)
	{
		return;
	}

	const bool bSprint = (State == EPDMovementState::Sprinting);
	const bool bSlide = (State == EPDMovementState::Sliding);
	const bool bAir = (State == EPDMovementState::Airborne || State == EPDMovementState::Diving);
	WeaponComponent->NotifyMovementStateChanged(bSprint, bSlide, bAir);
}

void APDCharacter::HandleMovementStateChanged(EPDMovementState NewState)
{
	NotifyWeaponMovementState(NewState);

	if (AudioManagerComponent)
	{
		if (NewState == EPDMovementState::Sliding)
		{
			AudioManagerComponent->PlayCue(EPDAudioCue::Slide, GetActorLocation());
		}
		else if (NewState == EPDMovementState::Mantling)
		{
			AudioManagerComponent->PlayCue(EPDAudioCue::Mantle, GetActorLocation());
		}
	}
}

void APDCharacter::HandleFootstep()
{
	if (!AudioManagerComponent)
	{
		return;
	}

	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	const FVector FeetLocation = GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	const UPDCharacterMovementComponent* Move = GetPDMovement();
	const bool bSprinting = Move && Move->IsSprinting();
	AudioManagerComponent->PlayFootstep(FeetLocation, bSprinting);
}

void APDCharacter::HandleLand(float ImpactSpeed)
{
	if (AudioManagerComponent)
	{
		AudioManagerComponent->PlayLand(GetActorLocation(), ImpactSpeed);
	}
	OnCharacterLanded(ImpactSpeed);
}

void APDCharacter::HandleDeath(AActor* Killer)
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;

	if (WeaponComponent)
	{
		WeaponComponent->StopFire();
		WeaponComponent->StopAim();
		WeaponComponent->SetHolstered(true);
		WeaponComponent->NotifyMovementStateChanged(false, false, false);
		// Dead pawns have no weapon feel: stop the sway / ADS / recoil tick.
		WeaponComponent->SetComponentTickEnabled(false);
	}

	if (UPDCharacterMovementComponent* Move = GetPDMovement())
	{
		Move->SetMoveInput(FVector2D::ZeroVector);
		Move->SetSprintHeld(false);
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}

	OnCharacterDied(Killer);

	// Player pawns return to the arena after a short delay so the firing range stays playable.
	if (IsPlayerControlled() && GetWorld())
	{
		GetWorldTimerManager().SetTimer(RespawnTimerHandle, this, &APDCharacter::HandleRespawn, PlayerRespawnDelay, false);
	}
}

void APDCharacter::HandleRespawn()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	APDGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<APDGameMode>() : nullptr;
	if (PlayerController != nullptr && GameMode != nullptr && GameMode->GetMatchPhase() != EPDMatchPhase::Ended)
	{
		GameMode->RespawnPlayer(PlayerController);
	}
}
