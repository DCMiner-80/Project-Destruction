# Project Destruction — Gameplay Architecture Knowledge Base

UE5 first-person arena shooter. Design reference: Call of Duty: Black Ops 6 / Black Ops 7
(omnimovement, snappy gunplay, fast TTK). Target: locked 60+ FPS on mid-range hardware.

---

## 1. Project Identity

| Item | Value |
|------|-------|
| Project name | `Project Destruction` |
| UProject file | `Project Destruction.uproject` |
| C++ module | `ProjectDestruction` (Runtime) |
| Module folder | `Source/ProjectDestruction/` |
| Engine target | UE 5.5 (source compatible with 5.4+, C++20) |
| Performance budget | 60+ FPS locked (16.6 ms frame), zero per-frame heap allocations in gameplay tick paths |

**Folder naming note:** UnrealBuildTool requires module names to be valid C++ identifiers.
The module is `ProjectDestruction`, so the source folder is `Source/ProjectDestruction/`.
All requested gameplay folders live under it: `Movement/`, `Weapons/`, `Combat/`, `UI/`, `Audio/`.

---

## 2. Folder & Module Structure

```
Project Destruction.uproject
knowledge.md
Config/
  DefaultEngine.ini        # collision trace channels, GameMode, Enhanced Input stack
  DefaultGame.ini
  DefaultInput.ini
Source/
  ProjectDestruction.Target.cs
  ProjectDestructionEditor.Target.cs
  ProjectDestruction/
    ProjectDestruction.Build.cs
    ProjectDestruction.h / .cpp              # module entry + LogPD category
    PDCoreTypes.h                             # shared enums and trace channel aliases
    PDGameMode.h / .cpp                       # greybox arena game mode, test bot spawning
    PDPlayerController.h / .cpp               # HUD creation + bind glues
    Movement/
      PDCharacterMovementComponent.h / .cpp   # omnimovement state machine
      PDCharacter.h / .cpp                    # ACharacter, Enhanced Input, camera feel
    Weapons/
      PDWeaponTypes.h                         # weapon enums, config structs, recoil curve sampling
      PDWeaponComponent.h / .cpp              # sway, ADS, ballistics, recoil, reload FSM
      PDProjectile.h / .cpp                   # hybrid projectile path
    Combat/
      PDHealthComponent.h / .cpp              # health, delayed regen, hit-zone multipliers
      PDEquipmentComponent.h / .cpp           # tactical / lethal equipment FSM
      PDBotAIController.h / .cpp              # strafing TTK test bots
      PDBotAppearance.h / .cpp                # skull-cyborg bot look: assembly + idle sway / eye pulse
      PDBotSkull.h / .cpp                     # bot head: skull, amber eyes, gears, cap, hoses
      PDBotBody.h / .cpp                      # bot body: neck, torso, shoulders, arms, legs
      BTTask_PDSelectStrafePoint.h / .cpp     # BT task: choose strafe point around target
      BTTask_PDStrafeToTarget.h / .cpp        # BT task: move to strafe point
      BTTask_PDFireAtTarget.h / .cpp          # BT task: burst fire at target
    UI/
      PDHUDWidget.h / .cpp                    # UUserWidget base, delegate-bound HUD
    Audio/
      PDAudioManagerComponent.h / .cpp        # spatial audio cue manager
```

### Dependency layers (strictly acyclic)

```
Layer 0: PDCoreTypes.h          (no project includes)
Layer 1: Audio/, Combat/        (Core, Engine, Audio may be included by Combat)
Layer 2: Weapons/               (may include Audio/, Combat/)
Layer 3: Movement/              (may include Weapons/, Combat/, Audio/)
Layer 4: UI/                    (may include Movement/, Weapons/, Combat/, Audio/)
Root:    PDGameMode, PDPlayerController (may include everything)
```

**Rule:** a lower layer never includes a higher layer.
`Combat/` never includes `Weapons/`, `Movement/` or `UI/`.
`Weapons/` never includes `Movement/` or `UI/`.
Decoupling is done through the standard UE damage pipeline (`AActor::OnTakeAnyDamage`) and
through `FindComponentByClass` lookups on the owning actor.

---

## 3. Module Dependencies (`ProjectDestruction.Build.cs`)

Public: `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, `AIModule`,
`GameplayTasks`, `NavigationSystem`, `UMG`, `Slate`, `SlateCore`, `Niagara`.
Private: `RenderCore`, `PhysicsCore`.

- `GameplayTasks` is required for `UBTTaskNode` / `UBTTask_BlackboardBase`.
- `NavigationSystem` is required for `UNavigationSystemV1` queries in AI code.
- `Niagara` is declared for Blueprint-driven VFX hooks (`UNiagaraComponent` references in
  Blueprint-exposed properties); C++ gameplay code must not spawn Niagara actors per frame.
- `EnhancedInput` provides `UEnhancedInputComponent`, `UInputAction`, `UInputMappingContext`.

---

## 4. Coding Conventions

### 4.1 Reflection macros and headers

- **Export macro:** every `UCLASS` is exported with `PROJECTDESTRUCTION_API`:
  `class PROJECTDESTRUCTION_API UPD... : public ...`. UnrealBuildTool generates this macro
  for the `ProjectDestruction` module (uppercase module name + `_API`).
- Never use spaces in C++ folder names, module names, file names or `UCLASS` names.
- Every UObject-derived header starts with `#pragma once` and ends with
  `#include "<FileName>.generated.h"` as the **last** include.
- Every `UCLASS`, `USTRUCT`, `UENUM` has a matching macro and lives in a header that includes
  its own `.generated.h`.
- `UCLASS()` on every reflected class. `BlueprintType` on data structs and enums used in
  Blueprint. `Blueprintable` on classes that Blueprints must derive from (`UPDHUDWidget`).
- `UPROPERTY()` on every UObject pointer that the object owns or references (GC safety).
  - Prefer `TObjectPtr<T>` for UPROPERTY members.
  - Use `TWeakObjectPtr<T>` for non-owning runtime references that must not keep an actor alive.
  - Never store a raw `UObject*` member without `UPROPERTY`.
- Non-reflected members are prefixed `b` for bools, plain PascalCase otherwise.

### 4.2 Naming

- Classes: `UPD...` (UObject), `APD...` (Actor), `FPD...` (struct), `EPD...` (enum),
  `IPD...` (interface). Files match the class name without the prefix letter.
- Gameplay tags / component names: `"WeaponComponent"`, `"HealthComponent"`,
  `"EquipmentComponent"`, `"AudioManagerComponent"`, `"FirstPersonCamera"`.
- Delegate typedefs: `FPDOnXxx`.

### 4.3 Blueprint exposure

- Use `BlueprintCallable` for gameplay actions, `BlueprintPure` for getters,
  `BlueprintImplementableEvent` for visual/audio hooks that Blueprints implement,
  `BlueprintAssignable` for multicast delegates that UMG / Blueprint bind to.
- Use `Category = "PD|<Area>"` (e.g. `"PD|Movement"`, `"PD|Weapons"`, `"PD|Combat"`,
  `"PD|HUD"`, `"PD|Audio"`) on every exposed function and property.
- Do not expose raw pointers in Blueprint signatures; use `TObjectPtr`/references or values.

### 4.4 Enhanced Input

- All player input goes through the Enhanced Input System.
- `APDPlayerController` / `APDCharacter` hold `UInputMappingContext*` and `UInputAction*`
  assets as `UPROPERTY(EditDefaultsOnly)` (assets created in the Editor, referenced by Blueprint).
- Bind in `SetupPlayerInputComponent` with `UEnhancedInputComponent::BindAction`.
- Blueprint-side input is not allowed for gameplay actions. UMG only receives delegate events.

### 4.5 GAS vs ActorComponent decision

- **Chosen pattern: modular `UActorComponent`s** (`UPDWeaponComponent`, `UPDHealthComponent`,
  `UPDEquipmentComponent`, `UPDAudioManagerComponent`, `UPDCharacterMovementComponent`).
- Reason: the 60+ FPS budget and tiny vertical slice do not justify GAS overhead (ability
  system ticking, prediction plumbing, attribute sets). Components are tick-free unless
  required and have direct, readable C++ call paths.
- GAS migration path: component APIs and delegates are kept small and event-based, so
  weapons can later become `UGameplayAbility`s without changing HUD or AI callers.

### 4.6 Damage pipeline

- Weapons and bot AI apply damage with `UGameplayStatics::ApplyPointDamage` (or
  `ApplyRadialDamage`) using hit bone name. `UPDHealthComponent` binds `Owner->OnTakeAnyDamage`
  and computes the final value with hit-zone multipliers (head / torso / limb).
- No direct include from `Weapons/` or `Combat/AI` into `PDHealthComponent.h` is needed for
  applying damage. Hit confirmation is reported by the shooter's own trace result.

### 4.7 Custom trace channels

Defined in `Config/DefaultEngine.ini`:

| Alias | Engine channel | Name | Type |
|-------|----------------|------|------|
| `PDWeaponTraceChannel` | `ECC_GameTraceChannel1` | `Weapon` | Trace |
| `PDWorldStaticChannel` | `ECC_GameTraceChannel2` | `Projectile` | Trace (reserved) |

`PDWeaponTraceChannel` is declared in `PDCoreTypes.h`. Use it for weapon hitscan, projectile
sweeps and bot fire. Ignore the owner actor.

---

## 5. C++-first rule

1. **Core physics, movement, ballistics, damage, state machines and camera feel are C++.**
   Blueprint must not implement movement, shooting, recoil, reload timing or health logic.
2. **No Blueprint tick logic.** Blueprint classes and Animation Blueprints only read values and
   react to events. No `Event Tick` in gameplay Widget Blueprints; UMG updates come from
   delegates (`OnAmmoChanged`, `OnHealthChanged`, ...) and `BlueprintImplementableEvent` hooks.
3. **Every C++ system exposes two kinds of hooks:**
   - `UFUNCTION(BlueprintCallable)` / `BlueprintPure` getters for Animation Blueprint and UI reads.
   - `UFUNCTION(BlueprintImplementableEvent)` events for cosmetic reactions (camera shake, muzzle
     flash, VFX, animation montages, audio visuals).
4. **Animation Blueprint integration is pull-based:** AnimBP reads `GetPDMovement()->GetMovementState()`,
   `GetProceduralCameraRoll()`, `IsSliding()`, etc. in its own update, or binds to native delegates.
   No AnimBP event graph writes gameplay state (read-only).
5. Per-frame gameplay math stays in C++ tick paths and avoids heap allocation (`TArray` reuse,
   fixed-size arrays, `FMath`, no `FString` formatting in tick).

---

## 6. Component API Contract (exact signatures)

All agents implement these exact names and signatures. Root-layer glue and other agents call them.
Every class below is `UCLASS()`; public functions are `UFUNCTION(BlueprintCallable)` or
`UFUNCTION(BlueprintPure)` unless noted. Delegates are `DECLARE_DYNAMIC_MULTICAST_DELEGATE_*`
and exposed as `UPROPERTY(BlueprintAssignable, Category = "...")`.

### 6.1 `Weapons/PDWeaponComponent.h` — `UPDWeaponComponent : public UActorComponent`

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPDOnAmmoChanged, int32, CurrentAmmo, int32, ReserveAmmo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnHitConfirmed, bool, bHeadshot, bool, bKilled, FVector, ImpactPoint);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnSpreadChanged, float, SpreadDegrees);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnReloadStateChanged, bool, bIsReloading);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnAdsStateChanged, bool, bIsAiming);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnWeaponChanged, FName, WeaponId, int32, CurrentAmmo, int32, ReserveAmmo);
```

| Function | Notes |
|----------|-------|
| `void StartFire();` / `void StopFire();` | Trigger held / released. Handles fire mode, fire-rate timer, auto reload on empty mag. |
| `void StartAim();` / `void StopAim();` | ADS enter/exit with FOV interpolation and spread change. |
| `void Reload();` | Starts reload FSM if not reloading, not full, has reserve ammo. |
| `void NextWeapon();` | Cycles weapon slot (array of `FPDWeaponConfig`), cancels reload, broadcasts ammo + weapon changed. |
| `void SetHolstered(bool bHolstered);` | Blocks fire/aim/reload while true; cancels ADS. |
| `void NotifyMovementStateChanged(bool bSprinting, bool bSliding, bool bInAir);` | Called by `APDCharacter`; recomputes crosshair spread and broadcasts `OnSpreadChanged` if it changed. |
| `bool IsReloading() const;` `bool IsAiming() const;` | `BlueprintPure`. |
| `int32 GetCurrentAmmo() const;` `int32 GetReserveAmmo() const;` `int32 GetMagazineSize() const;` | `BlueprintPure`. |
| `float GetCurrentSpread() const;` | `BlueprintPure`. |

Delegate properties: `OnAmmoChanged`, `OnHitConfirmed`, `OnSpreadChanged`, `OnReloadStateChanged`,
`OnAdsStateChanged`, `OnWeaponChanged`.
Blueprint hooks: `BlueprintImplementableEvent` `OnWeaponFired(FVector MuzzleLocation)`,
`OnReloadStarted()`, `OnReloadFinished()`, `OnWeaponEquipped(FName WeaponId)`.
Audio: finds `UPDAudioManagerComponent` on the owner via `FindComponentByClass` and calls
`PlayGunfire` / `PlayShellCasing` / `PlayHeadshotChime` / `PlayCue(EPDAudioCue::Reload, ...)`.
Camera: finds the owner's `UCameraComponent` (`FindComponentByClass`) and interpolates FOV on ADS.
Hit confirm: `bHeadshot` when the hit bone is a head bone; `bKilled` when the hit target died
(health <= 0 after damage, or damage target `OnDeath` delegate); plays headshot chime.
Additive helpers present in code: `IsHolstered()`, `GetCurrentWeaponId()`, `GetSwayOffset()`,
`GetAdsAlpha()`, static `IsHeadshotBoneName(const FName&)`, `NotifyProjectileHit(bool, bool, FVector)`,
Blueprint hook `OnShotImpact(FVector ImpactPoint, FVector ImpactNormal, bool bHeadshot)`.
Tick policy: the component tick runs for player-controlled pawns only. `BeginPlay` disables it when
the owner controller is not a player controller (AI bots), and `APDCharacter::HandleDeath` disables it.

### 6.2 `Combat/PDHealthComponent.h` — `UPDHealthComponent : public UActorComponent`

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPDOnHealthChanged, float, NewHealth, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnDamaged, float, DamageAmount, FVector, SourceLocation, bool, bLethal);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPDOnDeath, AActor*, Killer);
```

| Function | Notes |
|----------|-------|
| `float GetHealth() const;` `float GetMaxHealth() const;` `bool IsDead() const;` | `BlueprintPure`. |
| `void Heal(float Amount);` | Clamped, revives only if not dead. |
| `void ApplyDirectDamage(float Amount, FVector HitLocation, AActor* Causer, FName BoneName = NAME_None);` | Applies zone multiplier, no recursion into TakeDamage. |
| `bool HandlePointDamage(float Damage, FVector HitLocation, AActor* DamageCauser, FName BoneName);` | Applies the zone multiplier for an `FPointDamageEvent` and returns true. `APDCharacter::TakeDamage` forwards point damage here and returns early, so `OnTakeAnyDamage` does not apply the hit twice. |
| `static float GetZoneMultiplierForBone(FName BoneName, float Head, float Torso, float Limb);` | Bone-name mapping: `head` -> Head; `spine`, `pelvis`, `clavicle`, `neck` -> Torso; `upperarm`, `lowerarm`, `hand`, `thigh`, `calf`, `foot` (any prefix match) -> Limb; unknown -> Torso. |

Properties (EditDefaultsOnly): `MaxHealth = 100`, `HeadMultiplier = 1.5`, `TorsoMultiplier = 1.0`,
`LimbMultiplier = 0.75`, `bEnableRegen = true`, `RegenDelay = 5.0`, `RegenRate = 20.0` (hp/s),
`bInvulnerable = false`. Binds `Owner->OnTakeAnyDamage` in `BeginPlay`. Regen starts after
`RegenDelay` since last damage; implemented with timer/accumulator in `TickComponent` only while
active (set `PrimaryComponentTick.bCanEverTick = true` and enable tick only while regenerating).
`SourceLocation` for `OnDamaged`: instigator/causer location if available, else hit location.
Delegates: `OnHealthChanged`, `OnDamaged`, `OnDeath`. Blueprint hooks: `OnDamagedBP(float Amount, FVector SourceLocation)`
not required; Blueprint binds delegates.

### 6.3 `Combat/PDEquipmentComponent.h` — `UPDEquipmentComponent : public UActorComponent`

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnEquipmentChanged, EPDEquipmentType, Type, EPDEquipmentState, State, int32, ChargesLeft);
```

| Function | Notes |
|----------|-------|
| `void UseTactical();` `void UseLethal();` | State FSM Ready -> Equipping -> Active -> Cooldown -> Ready using timers. |
| `int32 GetTacticalCharges() const;` `int32 GetLethalCharges() const;` | `BlueprintPure`. |
| `bool IsEquipmentActive() const;` | `BlueprintPure`. |

Properties: `TacticalCharges = 2`, `LethalCharges = 1`, `EquipTime = 0.35`, `Cooldown = 1.0`.
Delegates: `OnEquipmentChanged`. Blueprint hooks: `BlueprintImplementableEvent`
`OnEquipmentDeployed(EPDEquipmentType Type, FVector Origin, FVector ThrowDirection)` for BP VFX/audio.
Charges are not consumed if 0 charges or a throw is already active.
Extra members in code: `GetCurrentState()`, `GetActiveEquipmentType()`, `ActiveDuration` (default 0.15 s
in the Active state between Equipping and Cooldown).

### 6.4 `Audio/PDAudioManagerComponent.h` — `UPDAudioManagerComponent : public UActorComponent`

```cpp
UENUM(BlueprintType)
enum class EPDAudioCue : uint8 { Footstep, Land, ShellCasing, Gunfire, HeadshotChime, Reload, Slide, Mantle };

USTRUCT(BlueprintType)
struct FPDAudioCueSettings
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
    TObjectPtr<USoundBase> Sound = nullptr;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
    float VolumeMultiplier = 1.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
    float MinPitch = 1.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
    float MaxPitch = 1.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
    float MinRetriggerInterval = 0.02f;
};
```

| Function | Notes |
|----------|-------|
| `void PlayCue(EPDAudioCue Cue, FVector Location, float VolumeMultiplier = 1.f, float PitchMultiplier = 1.f);` | Core entry. Uses `UGameplayStatics::SpawnSoundAtLocation` with the shared `DefaultAttenuation` (3D spatialized). |
| `void PlayFootstep(FVector Location, bool bSprinting);` | Footstep cue; louder pitch/volume when sprinting. |
| `void PlayLand(FVector Location, float ImpactSpeed);` | Landing thud scaled by impact. |
| `void PlayShellCasing(FVector Location);` | Shell casing cue. |
| `void PlayGunfire(FVector Location, bool bFirstPerson);` | Gunfire cue. |
| `void PlayHeadshotChime(FVector Location);` | Headshot confirm chime (2D/attached to owner locally for feedback). |

Properties: `UPROPERTY(EditDefaultsOnly) TMap<EPDAudioCue, FPDAudioCueSettings> CueSettings;`
and `UPROPERTY(EditDefaultsOnly) TObjectPtr<USoundAttenuation> DefaultAttenuation;`. The constructor creates
`DefaultAttenuation` once with `CreateDefaultSubobject<USoundAttenuation>(TEXT("DefaultAttenuation"))`: a sphere
with 300 cm full-volume radius, linear falloff over 2700 cm (silent at 30 m). It lives on the class defaults,
so every audio manager shares one object (no per-pawn allocation, no new asset). Only `PlayHeadshotChime`
is 2D (`SpawnSound2D`) and does not use attenuation.
Zero allocation in the play path: retrigger check uses a fixed-size array indexed by `static_cast<uint8>(Cue)`
(`float LastPlayTime[PDAudioCues::Count]`, `Count = static_cast<int32>(EPDAudioCue::Mantle) + 1`) and `GetWorld()->GetTimeSeconds()`; no `TMap` inserts at runtime.
Delegates: none required. BlueprintCallable on all play functions.

### 6.5 `Movement/PDCharacter.h` — `APDCharacter : public ACharacter` (owns the glue)

```cpp
static const FName WeaponComponentName;        // "WeaponComponent"
static const FName HealthComponentName;        // "HealthComponent"
static const FName EquipmentComponentName;     // "EquipmentComponent"
static const FName AudioManagerComponentName;  // "AudioManagerComponent"
static const FName CameraComponentName;        // "FirstPersonCamera"
```

| Function | Notes |
|----------|-------|
| `UPDCharacterMovementComponent* GetPDMovement() const;` | `FindComponentByClass` cached or typed `CharacterMovement` cast. |
| `UPDWeaponComponent* GetWeaponComponent() const;` | |
| `UPDHealthComponent* GetHealthComponent() const;` | |
| `UPDEquipmentComponent* GetEquipmentComponent() const;` | |
| `UPDAudioManagerComponent* GetAudioManager() const;` | |
| `UCameraComponent* GetFirstPersonCamera() const;` | |
| `FVector GetFirstPersonCameraLocation() const;` `FRotator GetFirstPersonCameraRotation() const;` | Used by weapon traces and bot aim. |
| `EPDMovementState GetMovementState() const;` `bool IsSliding() const;` `bool IsDiving() const;` `bool IsMantling() const;` | `BlueprintPure`; AnimBP reads these. |
| `bool IsAiming() const;` | `BlueprintPure`; reads weapon state. |
| `virtual float TakeDamage(...) override;` | Forwards `FPointDamageEvent` to `UPDHealthComponent::HandlePointDamage` so head/torso/limb multipliers apply through the standard damage pipeline. Other damage types fall through to `Super::TakeDamage` (generic damage through `OnTakeAnyDamage`). |

Enhanced Input actions (EditDefaultsOnly `UInputAction*` / `UInputMappingContext*`):
`IA_Move` (Axis2D), `IA_Look` (Axis2D), `IA_Jump` (bool), `IA_Sprint` (bool, hold), `IA_Slide` (bool),
`IA_Dive` (bool), `IA_Prone` (bool), `IA_Fire` (bool), `IA_Aim` (bool), `IA_Reload` (bool),
`IA_Tactical` (bool), `IA_Lethal` (bool), `IA_SwapWeapon` (bool). `DefaultMappingContext` added in
`BeginPlay` (server + owning client) or `PawnClientRestart`.

Input forwarding: `IA_Fire` -> weapon `StartFire`/`StopFire`; `IA_Aim` -> `StartAim`/`StopAim`;
`IA_Reload` -> `Reload`; `IA_SwapWeapon` -> `NextWeapon`; `IA_Tactical`/`IA_Lethal` -> equipment.
Movement input -> `UPDCharacterMovementComponent` (`SetMoveInput`, `SetSprintHeld`, `TrySlide`,
`TryDive`, `TryMantle`, `ToggleProne`). Character calls `Weapon->NotifyMovementStateChanged(...)`
on every movement state transition, and calls `AudioManager->PlayFootstep/PlayLand/PlaySlide` from
movement events. Character tick is allowed only for minimal camera/posture update; all movement
math lives in `UPDCharacterMovementComponent::TickComponent`.

### 6.6 `Movement/PDCharacterMovementComponent.h` — `UPDCharacterMovementComponent : public UCharacterMovementComponent`

- `EPDMovementState GetMovementState() const;` (`BlueprintPure`)
- `bool IsSliding() const;` `bool IsDiving() const;` `bool IsMantling() const;` `bool IsProne() const;`
- `void SetMoveInput(const FVector2D& InMoveInput);` (world-space or local-space per character design)
- `void SetSprintHeld(bool bHeld);`
- `void TrySlide();` `void TryDive();` `void TryMantle();` `void ToggleProne();`
- `float GetProceduralCameraRoll() const;` (`BlueprintPure`) — degrees, applied by `APDCharacter` to the camera.
- `float GetProceduralCameraPitchOffset() const;` (`BlueprintPure`)
- `float GetCurrentSpeedNormalized() const;` (`BlueprintPure`) — 0..1 for spread / AnimBP.
- Delegates (non-dynamic native or dynamic, agent's choice, but Character uses them):
  `OnMovementStateChanged(EPDMovementState NewState)`, `OnFootstep()`, `OnLand(float ImpactSpeed)`.
- `BlueprintImplementableEvent` hooks: none needed here (AnimBP reads getters).

Required behavior:
1. 360-degree directional sprint: forward, lateral (strafe), backward sprint with separate max speeds,
   direction chosen from move input relative to control rotation; sprinting blocked while aiming,
   reloading is allowed (weapon decides), sliding, mantling, diving, prone.
2. Slide: impulse from current velocity, momentum-preserving (no hard velocity clamp above slide max),
   low-friction slide curve that decays with `DeltaTime`; slide ends when speed < threshold or timer
   expires; **slide cancel into sprint** transfers remaining speed to sprint without losing momentum.
3. Ledge mantle: forward capsule sweeps (2-3 sweeps: low wall, mid wall, high wall) to detect a
   ledge with free space above it; converts to a scripted lerp/movement over `MantleDuration`
   (no teleport), restores movement mode safely, cancels slide/dive.
4. Mid-air dive: on `TryDive()` while airborne (or jumping), applies directional impulse based on
   move input (360 degrees) plus slight upward lift, rotates capsule toward supine (lying on back)
   with smooth interpolation, procedural camera roll/tilt, and transitions into prone on landing.
   Dive-to-prone: landing while diving enters `EPDMovementState::Prone` without getting stuck;
   prone can be cancelled by jump/sprint/move.
5. Prone: lower capsule height, slower speed, no sprint.
6. All movement math uses `DeltaTime` / `GetWorld()->GetDeltaSeconds()` correctly (no per-frame constants),
   no allocations in tick (no `FString`, no `TArray::Add` growth, reuse member scratch arrays).
7. Edge cases: sprint input during slide cancels into sprint; slide into jump; dive into wall
   (sweep stops before wall); mantle while airborne.
8. Extra helpers present in code: `GetDiveAlpha()` (0..1 supine blend for AnimBP), `IsSprinting()`,
   `StandingHalfHeight` and `HasRoomForCapsule()` (prone exit headroom check).

### 6.7 `UI/PDHUDWidget.h` — `UPDHUDWidget : public UUserWidget`

```cpp
UFUNCTION(BlueprintCallable, Category = "PD|HUD")
void BindToCharacter(APDCharacter* InCharacter);
UFUNCTION(BlueprintCallable, Category = "PD|HUD")
void UnbindFromCharacter();
```

BlueprintImplementableEvents (Widget Blueprint implements visuals; no UMG tick):
`UpdateAmmo(int32 CurrentAmmo, int32 ReserveAmmo)`, `UpdateHealth(float NewHealth, float MaxHealth)`,
`UpdateCrosshairSpread(float SpreadDegrees)`, `UpdateReloadState(bool bIsReloading)`,
`UpdateAdsState(bool bIsAiming)`, `UpdateEquipment(EPDEquipmentType Type, EPDEquipmentState State, int32 ChargesLeft)`,
`ShowHitMarker(bool bHeadshot, bool bKilled)`, `ShowDamageIndicator(FVector SourceLocation)`, `ShowDeath()`.

Also `BlueprintCallable` getters for direct reads if needed. Native code must not override
`NativeTick` (zero polling). Bind in `BindToCharacter`; unbind in `UnbindFromCharacter` / `NativeDestruct`.
Use `TWeakObjectPtr<APDCharacter>` for the bound character.

### 6.8 `Combat/PDBotAIController.h` — `APDBotAIController : public AAIController`

- Runs a Behavior Tree asset (`UPROPERTY(EditDefaultsOnly) TObjectPtr<UBehaviorTree> BehaviorTreeAsset`)
  in `OnPossess` via `RunBehaviorTree`.
- Handles perception (sight) using `UAIPerceptionComponent` + `UAISenseConfig_Sight`, target set in
  Blackboard keys: `TargetActor` (Object), `StrafePoint` (Vector), `LastKnownLocation` (Vector).
- Blackboard key names declared as `static const FName` in the header.
- Bot firing: BT tasks trace using `PDWeaponTraceChannel` and call `UGameplayStatics::ApplyPointDamage`
  with a configurable `FireDamage` (default 20) and `FireInterval` (default 0.12) so TTK can be tested
  without depending on `Weapons/`.

### 6.9 BT task classes (`Combat/BTTask_*.h`)

- `UBTTask_PDSelectStrafePoint : public UBTTask_BlackboardBase`: picks a random nav reachable point
  around `TargetActor` at `StrafeRadius` (default 350), writes `StrafePoint`; optionally alternates
  strafe direction.
- `UBTTask_PDStrafeToTarget : public UBTTask_BlackboardBase`: moves pawn to `StrafePoint` using
  `MoveToLocation` / `MoveToActor` behavior (latent task or one-shot using `AAIController::MoveTo`).
- `UBTTask_PDFireAtTarget : public UBTTaskNode`: fires a burst (shots, interval) at `TargetActor`,
  applies damage with `PDWeaponTraceChannel`, returns Succeeded.
- All tasks set `NodeName` in constructors and use `UPROPERTY(EditAnywhere, Category = "PD|AI")` settings.
- Above 3 tasks use `OnPossess` BT; a default BT asset and Blackboard asset are created in the Editor.

---

## 7. Performance Rules (60+ FPS budget)

- **Tick flags:** `PrimaryActorTick.bCanEverTick = false` by default. Enable only for:
  - `APDCharacter` (camera roll/posture update; keep work minimal),
  - `UPDCharacterMovementComponent` (required for omnimovement state),
  - `UPDHealthComponent` only while regenerating (toggle `SetComponentTickEnabled`),
  - tasks/timers instead of tick for weapons, equipment, audio, HUD.
- **Zero per-frame heap allocation** in tick paths: no `FString`, no `TArray` growth, no `TMap::Find`
  with `FString` keys, no `NewObject`/`SpawnActor` in tick. Reuse member arrays. Use `FMath::*`,
  fixed-size arrays and `float` accumulators.
- **Weapon timers** use `FTimerHandle` / timer manager, not tick polling.
- **Recoil curves** are pre-sampled in `FPDRecoilCurve` (fixed `float Samples[16]` or similar) at
  init; per-shot sampling is a pure O(1) lookup, deterministic (no RNG in recoil; RNG allowed for
  spread with `FRandomStream` seeded at init, or deterministic hash).
- **Trace budgets:** weapon hitscan = one line trace per shot (plus optional spread trace).
  Sprint/lateral movement uses `GetCharacterVelocity()` only, no per-frame traces.
- **Audio:** `SpawnSoundAtLocation` only on events (not per frame); retrigger guard per cue.
- **AI:** BT tasks run on behavior tree frequency, not tick. `APDBotAIController` keeps the engine
  `AAIController` tick default (needed for focus / control rotation) and binds its perception delegate
  in `BeginPlay` (not the constructor). Dead bots stop firing in `BTTask_PDFireAtTarget`
  (`UPDHealthComponent::IsDead()` check).
- **Niagara:** no C++ per-frame spawning; VFX driven by BlueprintImplementableEvent hooks only.

---

## 8. Greybox Vertical Slice (Editor content, not C++)

C++ can compile and the GameMode can spawn bots without assets, but the playable slice needs these
Editor assets (create after compiling, or via Blueprint):

1. Map `PD_FiringRange`: greybox floor 40m x 20m, 3 lanes, target bots, cover blocks, a 3m wall
   for mantle tests, a raised platform for dive tests, and a `PD_OmniCourse` lane with wall runs/ledges.
   Place `PlayerStart`. Set World Settings GameMode = `PDGameMode`.
2. Blueprint subclass of `APDCharacter` (`BP_PDPlayer`) with the 13 Enhanced Input actions +
   `IMC_Default` mapping context assigned on the class defaults, first-person arms mesh if available.
3. Blueprint subclass of `APDCharacter` for bots (`BP_PDBot`) with bot mesh + `APDBotAIController`
   as AIController Class; a `BB_PDBot` Blackboard and `BT_PDBot` Behavior Tree with the 3 tasks.
4. Widget Blueprint `WBP_PD_HUD` derived from `UPDHUDWidget` implementing the `Update*`/`Show*` events.
5. Sound cues / wave assets assigned to `UPDAudioManagerComponent.CueSettings`.

In `APDPlayerController`: `HUDWidgetClass = WBP_PD_HUD` (the controller creates the widget and
binds it to the possessed `APDCharacter`). In `APDGameMode`: `DefaultPawnClass = BP_PDPlayer`,
`PlayerControllerClass = APDPlayerController`; optional `SpawnTestBots()` spawns `BotClass` pawns
in a fan `BotSpawnRadius` away from the first `APlayerStart`, facing it, with `APDBotAIController`.

### 8.1 Generated assets (UE 5.5, on disk)

| Asset | Path | Notes |
|-------|------|-------|
| Map | `/Game/PD/Maps/PD_FiringRange` | Greybox floor 44m x 22m, perimeter walls, lane dividers, cover blocks, 3m mantle wall, 1.5m dive platform + step, Omni ledges, `NavMeshBoundsVolume`, lights, `PlayerStart` at (0,0,100). World Settings GameMode = `PDGameMode`. Set as `GameDefaultMap` / `EditorStartupMap` in `Config/DefaultEngine.ini`. |
| Enhanced Input | `/Game/PD/Input/IA_*` (13), `IMC_Default` | `IA_Move` / `IA_Look` are Axis2D, the others are Boolean. `IMC_Default` holds 16 mappings with modifiers (W/S/A/D, mouse look, Jump, Sprint, Slide, Dive, Prone, Fire, Aim, Reload, Tactical, Lethal, SwapWeapon). |
| Player Blueprint | `/Game/PD/Blueprints/BP_PDPlayer` | Subclass of `APDCharacter`. Input assets are loaded by hardcoded path in the C++ constructor, so stale Blueprint defaults do not break input. |
| Bot Blueprint | `/Game/PD/Blueprints/BP_PDBot` | Subclass of `APDCharacter`, AI Controller Class = `PDBotAIController`. `APDGameMode::SpawnBotAtTransform` builds the skull-cyborg look with `PDBotAppearance::Attach` at spawn (section 18); the early greybox cube body is gone. |
| Blackboard | `/Game/PD/AI/BB_PDBot` | Keys: `TargetActor` (Object), `StrafePoint` (Vector), `LastKnownLocation` (Vector), plus `SelfActor`. |
| Behavior Tree | `/Game/PD/AI/BT_PDBot` | Empty template: Python cannot set `RootNode` / `BlackboardAsset`. When `RootNode` is null, `APDBotAIController::OnPossess` makes a transient per-controller copy (`DuplicateObject<UBehaviorTree>(BehaviorTreeAsset, this)` in `RuntimeBehaviorTree`, never saved, never changes the loaded asset) and `BuildRuntimeBehaviorTree(Tree)` fills the copy: Selector -> Sequence [`SelectStrafePoint`, `StrafeToTarget`, `FireAtTarget`, `Wait` 0.5s] and fallback Sequence [`FireAtTarget`, `Wait` 0.5s]. The copy loads `BB_PDBot` when `BlackboardAsset` is null. |
| HUD | `/Game/PD/UI/WBP_PD_HUD` | Widget Blueprint, class `WBP_PD_HUD_C`, empty layout. `UPDHUDWidget::NativePaint` draws the HUD itself: crosshair with gap that follows weapon spread (4 px per spread degree; hip gap 7 px + 4 px/deg, base 0.5 deg = 9 px, max 2.5 deg = 17 px; ADS reticle: 3 px gap + spread, 7 px ticks instead of 11 px), center dot, hit marker (white hit, yellow headshot, red kill; 0.25 s), dimmed crosshair + yellow `RELOADING` text while reloading, health bar + `HP cur / max` (bottom-left), ammo `cur / reserve` (bottom-right), and a `YOU DIED` / `Respawning...` screen while dead. Values come from the gameplay delegates; no tick, the widget repaints on Invalidate. Add UMG widgets in the Blueprint only to extend it; the `Update*` / `Show*` events still fire. |
| Audio | `/Game/PD/Audio/SW_*` (8), `SC_*` (8) | Synthesized placeholder waves and sound cues. `UPDAudioManagerComponent::BeginPlay` loads `SC_<Name>` for the 8 cue slots when `CueSettings` is empty. |

Runtime notes:
- Navmesh: `Config/DefaultEngine.ini` sets `[/Script/NavigationSystem.NavigationData] RuntimeGeneration=Dynamic` so the navmesh is built at runtime from the bounds volume. The bot body meshes (originally the greybox cube `PDBotBodyMesh`, now every part built by `PDBotAppearance::Attach`) have `NoCollision`, no overlap events and `SetCanEverAffectNavigation(false)`: before this fix the moving nav-relevant mesh made the runtime navmesh rebuild tiles every frame (784 tile builds per run, 120 of 150 `MoveToLocation` calls failed). After the fix: 4 tile builds, 255 of 259 moves succeeded (the 4 failures happen at spawn while the first tiles build).
- Direct steer fallback: if `MoveToLocation` fails, `UBTTask_PDStrafeToTarget` calls `APDBotAIController::StartDirectMove`, which accepts only a destination whose capsule is free and whose straight line from the bot is clear (`ECC_Pawn`); otherwise the task fails and the tree's fire-in-place branch runs. `Tick` stops direct steering when the line becomes blocked or the pawn dies. The geometric fallback in `BTTask_PDSelectStrafePoint` validates candidates the same way and returns `Failed` when none is clear.
- Dead bots: `BTTask_PDStrafeToTarget`, `BTTask_PDSelectStrafePoint` and `BTTask_PDFireAtTarget` fail at once for a dead pawn; `BTTask_PDFireAtTarget` also fails for a dead target. `APDBotAIController::Tick` stops direct steering and aborts the nav path (`StopMovement`) while the pawn is dead. `StartDirectMove` refuses a dead pawn.
- Audio attenuation: 3D cues play through the shared `DefaultAttenuation` sphere (300 cm radius, linear falloff to 2700 cm). The 2D headshot chime is unchanged. There is no menu, menu map, menu widget, or menu audio asset in the project; audio assets are loaded once and shared (8-entry `TMap` per audio manager, a few KB per character).
- Weapon config copies: `BeginPlay`, `BeginFireCycle`, `HandleFireTimer`, `StartReloadInternal`, `HandleReloadFinished` and `NextWeapon` copy `FPDWeaponConfig` by value because they broadcast delegates or call Blueprint hooks that can change `Weapons`. `ApplyHitscanShot` and `PDProjectile::ProcessSweep` re-check `IsValid(HitActor)` and re-read the health component after damage (no raw health pointer across damage calls).
- Health: `UPDHealthComponent::ApplyDamageInternal` sets `bDead = true` and calls `StopRegen()` before `OnHealthChanged` / `OnDamaged` / `OnDeath`. `OnDeath` broadcasts only if the owner is still dead after the earlier broadcasts.
- Equipment: `UPDEquipmentComponent::TryUseEquipment` and `FinishEquip` refuse dead owners (`IsOwnerDead()`). `EndPlay` sets `bShuttingDown`; every `SetTimer` is guarded by a `bShuttingDown` check after its broadcast/hook, so a listener that destroys the owner cannot re-arm a timer. `BeginPlay` resets `bShuttingDown` and `CurrentState`. Charge rule on owner death: a charge is refunded when the owner dies while `Equipping` (before the `Active` state is broadcast, no deploy). A charge is not refunded once the equipment reached `Active` or `Cooldown` (the item was deployed).
- Projectiles call `OnShotImpact` through `UPDWeaponComponent::OnShotImpact` in `PDProjectile::ProcessSweep` (same hook as hitscan). `APDGameMode::SpawnTestBots` logs a warning when the map has no `PlayerStart` and spawns the bots around the world origin.
- Live checks (temporary harness `-PDLowTest`, then removed): a real `APDProjectile` flying into the floor dispatched `OnShotImpact` on the player's weapon component (temporary default body logged the point and normal; reverted to `BlueprintImplementableEvent`). Dying in the same frame as `UseTactical()` (state `Equipping`, charges 2 -> 1) refunded the charge at `FinishEquip` (charges 2, state `Ready`, never `Active`, log `owner died while equipping; charge refunded`). On a fresh pawn, dying in `Active` (charges 2 -> 1) left the charge spent (state `Ready`, charges 1 after cooldown). A temporary copy of `PD_FiringRange` without `PlayerStart` (`PD_TestNoStart`, deleted after the test) logged `APDGameMode::SpawnTestBots: no PlayerStart in PD_TestNoStart; spawning test bots around the world origin.` and spawned 3 bots.
- Project settings: removed the unused `Niagara` plugin and module dependency, and the leftover `[/Script/AndroidFileServerEditor.AndroidFileServerRuntimeSettings]` block (with `SecurityToken`) from `Config/DefaultEngine.ini`. `PythonScriptPlugin` and `EditorScriptingUtilities` stay enabled for the asset-regeneration commandlets.
- Player respawn: `APDCharacter::HandleDeath` starts a 3 s timer for player-controlled pawns; `APDGameMode::RespawnPlayer` destroys the old pawn and calls `RestartPlayer`. The HUD rebinds on the new pawn.
- HUD crosshair states (verified live with a temporary `-PDHUDTest2` harness, then removed): ADS spread 0.17 (compact reticle, gap ~3.7 px), sprint spread 1.70 (gap ~14 px), slide spread 2.00 (gap 15 px), jump/airborne spread 1.50 (gap 13 px). Base state is 0.50 deg (gap 9 px).
- Player movement input: `UPDCharacterMovementComponent::SetMoveInput` only stores the stick input; `TickComponent` feeds it with `CharacterOwner->AddMovementInput(GetWorldMoveDirection(), 1.f)` (skipped while sliding, mantling or diving, where the input vector is drained). Without this call the player had no ground acceleration and could not move or start a slide.
- Sprint latch: `SetSprintHeld(false)` clears `bSprintPressedLatch` and `EnterProne()` clears it. `UpdateSlide` cancels a slide only on a new sprint press (latch), not on held sprint, so the normal Shift+W -> Ctrl slide is not cancelled after `SlideMinCancelTime` (0.1 s).
- Hit markers: `ApplyHitscanShot` and `PDProjectile::ProcessSweep` broadcast `OnHitConfirmed` only when the hit actor has a `UPDHealthComponent`; `bKilled` requires the target to be alive before the hit. Walls, floors and corpses no longer show hit markers. `BTTask_PDFireAtTarget` skips dead targets and other bots (no bot friendly fire, no shooting corpses).
- HUD death overlay clears in `HandleHealthChanged` when health becomes > 0 (direct revive). ADS state (`bHUDAiming`) drives the compact ADS reticle in `NativePaint`.
- Weapon bloom: `FPDWeaponConfig::BloomRecoveryPerSecond` default is 0.9/s (was 4.0/s). At 4.0/s the recovery between full-auto shots (720 RPM) cancelled `BloomPerShot` 0.22, so the spread never grew and the HUD crosshair stayed at its base gap. With 0.9/s sustained fire opens the spread from 0.5 to about 2.5 deg and the HUD crosshair gap visibly widens.
- Editor launch: if Incredibuild (XGE) is installed on the PC, the Editor hangs at shader compile (`Using XGE Controller for Shader Compilation`, no local workers). Start `UnrealEditor.exe` with `-noxgecontroller` to compile shaders locally.
- To regenerate assets, run the Unreal Python commandlets with `UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<file> -unattended -nosplash -nopause`.

---

## 9. Pre-flight Verification, Build Command & Constraints

Pre-flight checks (run on the chat workspace, because this Linux cloud VM cannot see `C:\`):

| Check | Result |
|-------|--------|
| UProject file with the exact name `Project Destruction.uproject` | Present |
| `Source/ProjectDestruction/` C++ module folder | Present |
| `Source/ProjectDestruction.Target.cs` + `Source/ProjectDestructionEditor.Target.cs` | Present |
| `Source/ProjectDestruction/ProjectDestruction.Build.cs` + module entry | Present |

The project is a C++ project, not a Blueprint-only project. Do not create a dummy class.

Build command (Windows, UE 5.5 installed at `C:\Users\Dcimi\Epic Games\UE_5.5`):

```
"C:\Users\Dcimi\Epic Games\UE_5.5\Engine\Build\BatchFiles\Build.bat" ProjectDestructionEditor Win64 Development -Project="C:\Users\Dcimi\Project Destruction\Project Destruction.uproject" -WaitMutex -FromMsBuild
```

- **UnrealBuildTool is not available in the Linux cloud VM.** Compilation is verified by static
  audit only (headers, macros, includes, UPROPERTY, module deps). Run the command above on the
  Windows machine to compile and fix any engine-version API mismatch.
- Second Compilation & Edge-Case audit (UE 5.5 API): fixes applied to
  `PDCharacterMovementComponent.cpp` (`SweepSingleByChannel` now takes the collision shape before
  the query params), `BTTask_PDSelectStrafePoint.h` and `BTTask_PDStrafeToTarget.h`
  (`BehaviorTree/Tasks/BTTask_BlackboardBase.h`), `PDWeaponTypes.h` (`Samples[16]` has no Blueprint
  flag, because UHT rejects Blueprint-exposed static C arrays), `PDWeaponComponent.h` and
  `PDAudioManagerComponent.h` (`Math/RandomStream.h` include), `PDAudioManagerComponent.cpp`
  (`SpawnSoundAtLocation` / `SpawnSound2D` use the default trailing arguments), `PDWeaponComponent.cpp`
  (`FireShot` re-fetches runtime state after delegate broadcasts), `BTTask_PDFireAtTarget.h`
  (`uint16` cast) and `FMath` calls with `static_cast<float>` around `FVector` / `FVector2D`
  results. `ProjectDestruction.Build.cs` dependencies are sufficient; all 14 UCLASS types export
  `PROJECTDESTRUCTION_API`.
- Editor assets from Section 8 exist under `Content/PD/` (see Section 8.1). Build and headless
  `-game` runs pass; the Editor launches with `-noxgecontroller`. The HUD is drawn natively by
  `UPDHUDWidget::NativePaint` (WBP_PD_HUD itself stays empty). BT_PDBot is an empty template filled
  at runtime by C++; edit it in the Editor if you want a saved tree asset.

---

## 10. Live Real-Input Verification (Dec 29, 2026)

- **Bug fixed:** `APDPlayerController` constructor had `PrimaryActorTick.bCanEverTick = false`.
  `APlayerController::TickActor -> PlayerTick -> TickPlayerInput -> PlayerInput->ProcessInputStack`
  only runs when the controller ticks, so mapped keys and mouse buttons never fired from real input.
  The constructor now sets `PrimaryActorTick.bCanEverTick = true` (do not turn it off; HUD logic is
  still event driven).
- **How it was tested:** `UnrealEditor-Cmd.exe <uproject> /Game/PD/Maps/PD_FiringRange -game -windowed`
  driven by real OS keyboard/mouse events (mouse drags, key presses) from the desktop tool, with
  temporary log lines in `PDCharacter.cpp` / `PDPlayerController.cpp` and HUD screenshots. All
  temporary test code was removed afterwards and the game was rebuilt clean.
- **Observed results (real input):**
  - Move: W/A/S/D fire `IA_Move` as (1,0)/(-1,0)/(0,-1)/(0,1); the pawn walks and moves in the
    correct world direction.
  - Look: mouse right -> yaw increases; mouse up -> pitch increases (not inverted).
  - Fire: left mouse hold -> fire started, ammo 30 -> 24, spread blooms 0.50 -> 0.71 then decays.
  - Aim: right mouse hold -> aiming=1, spread 0.50 -> 0.17; release restores 0.50.
  - Sprint: Shift+W -> sprint started, movement state Sprinter (2), spread 1.70.
  - Slide: move (speed >= 250) then Ctrl -> `TrySlide` starts, movement state 3 (Sliding),
    speed 363 cm/s (325 + 150 boost, capped by walk-speed momentum), spread 2.00, ends back to walking.
  - Reload: R -> HUD "RELOADING" for ~2 s, ammo 25/150 -> 30/145.
- **Automation notes:** cua-driver background `press_key` (PostMessage) holds a key ~8 ms; at
  `t.MaxFPS 8` one caught key frame reaches 325 cm/s (enough to slide). Long Shift/Ctrl holds need
  a foreground drag with `modifier`. Foreground SendInput hotkeys are atomic (<1 ms) and Enhanced
  Input loses them when key down + up fall in the same frame.

---

## 11. Battle Map PD_BattleMap, Realistic Weapon Loadout, Bot Swarm (Dec 29, 2026)

### 11.1 Map asset
- `/Game/PD/Maps/PD_BattleMap` (`Content/PD/Maps/PD_BattleMap.umap`, 709 actors, 31 material
  instances `Content/PD/Materials/M_*.uasset`). Now the project default map
  (`GameDefaultMap` / `EditorStartupMap` in `Config/DefaultEngine.ini`); `PD_FiringRange` stays.
- Layout: 90 x 70 m city street. Buildings with windows/doors/awnings/signs/AC units/parapets,
  warehouse with wide doorways, pillars and crates, 3 vehicles, 8 containers, 8 jersey barriers,
  4 sandbag walls, crates/barrels/dumpsters/pallets/rubble/cones/bins, 8 street lamps, 2 market
  stalls, plaza fountain/planters/benches. Actors in folders `Env/*`, `Props/*`, `Lighting`,
  `Navigation`, `Spawns`.
- Spawns: 9 `APlayerStart` actors. 1 untagged player start at (-3900, -200, 100) yaw 0; 8 starts
  tagged `Bot` (inside the warehouse, on the plaza corners and along the street). NavMeshBoundsVolume
  covers z 0..500 over the whole footprint (RuntimeGeneration=Dynamic).
- Lighting: DirectionalLight "Sun" 9 lux, SkyLight (real-time capture) 1.0, SkyAtmosphere,
  HeightFog 0.006, unbound PostProcessVolume with `auto_exposure_bias = -1.0` (the default 0 EV
  looked washed out; -2 EV looked like night).
- Visuals are engine `BasicShapes` (Cube/Sphere/Cylinder/Cone/Plane) with flat-colour material
  instances (Colour + Roughness on `BasicShapeMaterial`). No external art assets, no first-person
  weapon meshes: the look is stylised low-poly, not photoreal.
- Generator: `Tools/pd_battlemap.py` (editor Python, run with
  `UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=Tools\pd_battlemap.py -unattended`).
  It rebuilds the map from scratch and prints its own report to
  `%TEMP%\pd_mapgen_out.txt` (`STATUS SAVED`, actor counts). Run it only with the Editor closed.

### 11.2 Weapon loadout (C++, `UPDWeaponComponent::BuildDefaultLoadout`)
- Built in the constructor and again in `BeginPlay` when the list is empty or still holds only the
  old single `AR_PD_Default` entry (old Blueprint defaults keep working). Index 0 is unchanged.
  - 0 `AR_PD_Default` — FullAuto, 24 dmg, 720 RPM, 30/150, reload 2.0 s.
  - 1 `SMG_PD_MP5` — FullAuto, 18 dmg, 850 RPM, 30/120, reload 1.9 s, ADS 65, spread 0.7,
    recoil 0.26/0.16.
  - 2 `SG_PD_M870` — SemiAuto, `PelletCount` 9 x 12 dmg, `PelletSpreadDegrees` 3.2, 75 RPM,
    6/24, reload 2.8 s, MaxRange 3500, ADS FOV 70, recoil 1.4/0.5.
  - 3 `DMR_PD_Mk14` — SemiAuto, 55 dmg, 300 RPM, 20/80, reload 2.4 s, ADS 42, spread 0.35,
    recoil 0.85/0.3.
  - 4 `Pistol_PD_M9` — SemiAuto, 32 dmg, 450 RPM, 15/45, reload 1.5 s, ADS 70, recoil 0.5/0.22.
- `FPDWeaponConfig` has `PelletCount` (default 1) and `PelletSpreadDegrees` (default 0). `FireShot`
  fires the first pellet as the normal spread shot and the extra pellets through
  `SpreadStream.VRandCone(ShotDirection, PelletHalfAngleRad)` with `ApplyHitscanShot`. Ammo,
  recoil, bloom, audio and timers are applied once per trigger pull.
- `NextWeapon()` cycles 0 -> 1 -> 2 -> 3 -> 4 -> 0. Respawn creates a fresh pawn, so the HUD goes
  back to AR 30/150.

### 11.3 Bot swarm (`PDGameMode`)
- `APDGameMode::ChoosePlayerStart_Implementation` returns the first `APlayerStart` without the
  `Bot` tag that does not encroach blocking geometry.
- `SpawnTestBots` collects all `PlayerStart` actors. If any carry the `Bot` tag it spawns
  `TestBotCount` bots (default 8) round-robin at those starts, Z + `BotSpawnZOffset`, facing the
  untagged start; extra bots are offset +/-120 cm sideways. Without tagged starts the old fan-out
  logic runs unchanged. Logs: `APDGameMode: spawning %d bots at %d 'Bot' PlayerStarts.` and
  `PDGameMode spawned %d test bots.`
- Swarm strength: 8 bots deal 20 damage per hit (5 hits kill 100 HP); an idle player dies about
  0.7-1.5 s after each respawn and respawns every ~4 s.

### 11.4 Live verification (game mode on PD_BattleMap, real mouse input on the desktop)
- Log: `LoadMap: /Game/PD/Maps/PD_BattleMap`, `Game class is 'PDGameMode'`, 8 bots at 8 Bot
  PlayerStarts, 0 `Error:` lines from LogPD.
- Screenshots: street with coloured buildings, windows, awning, market stall, containers, jersey
  barriers, cones, car, plaza fountain, street lamp; HUD HP 100/100 and ammo.
- Real mouse wheel (`SendInput`, desktop scope) cycles weapons: HUD `30 / 120` (SMG), `6 / 24`
  (shotgun), `20 / 80` (DMR). Shotgun fired once per press: 300 ms left-button drag took 6 -> 5
  (semi-auto holds one shot per press).
- Not verified live: pellet spread/hit pattern, pistol selection, a full 5 -> 0 -> 1 wrap, bot
  navigation quality in the warehouse, and the 4 remaining weapon models (none exist).
- **Test-environment note:** the `-game` window opens in the foreground. Real mouse clicks and
  movements of the person at the PC then land in the game (IA_Fire / mouse-look), which makes the
  player pawn shoot, turn and die to the bots during "idle" runs. Observed HUD ammo (e.g. 22/150,
  23/150, 30/110) was caused by those real clicks, not by a bug. Temporary debug logging used to
  confirm this was removed and the project rebuilt clean.

---

## 12. Realistic Look Upgrade + First-Person View Models (Dec 30, 2026)

### 12.1 Textures and materials
- `Tools/pd_textures.py` (host Python, numpy + PIL) writes 20 seamless 512x512 textures by FFT
  noise into `Tools/tex_src/T_*.png` (Asphalt, Sidewalk, Concrete, ConcreteDark, BrickRed,
  BrickBrown, Plaster, PlasterGrey, MetalBrushed, Corrugated, Wood, WoodDark, Rubber, Grass, Sand,
  Paint, Water, Glass, LampGlow, Rust).
- `Tools/pd_textures_import.py` (editor Python commandlet) imports them to `/Game/PD/Textures/T_*`,
  builds master material `/Game/PD/Materials/M_PD_Surface` and 31 instances
  `/Game/PD/Materials/M_T_<Name>` (one per key of `MAT_DEFS` in `Tools/pd_battlemap.py`).
- `M_PD_Surface` is a hand-built triplanar world-aligned sampler (WorldPosition / `WorldSizeCm`
  -> X/Y/Z texture samples blended by the vertex normal weight, multiplied by `Tint`; normal maps and
  cavity shading were added later in section 32). Parameters:
  `BaseColorTex`, `WorldSizeCm`, `Tint`, `Roughness`, `Metallic`, `Specular`, `EmissiveColor`,
  `EmissiveStrength`. `WorldAlignedTexture` is not exposed to UE Python, so the graph is built from
  WorldPosition masks. No normal maps: all textures are albedo. Re-running the importer deletes and
  recreates the `M_T_*` instances; re-run the map generator afterwards.
- The map generator resolves `/Game/PD/Materials/M_T_<Name>` first and falls back to the old flat
  `M_<Name>` when the textured instance is missing.

### 12.2 Map v2 (`Tools/pd_battlemap.py`, 1157 actors, up from 709)
- Lighting: Sun pitch -34 / yaw 32, 11.5 lux, colour (255,235,208); SkyLight 0.95 real-time
  capture; SkyAtmosphere mie 0.006 / mie absorption 0.0006 / rayleigh 0.038 / aerial perspective
  1.4; HeightFog density 0.0042, start 2600, falloff 0.22, max opacity 0.85. Unbound
  PostProcessVolume: auto exposure bias -0.55, bloom 0.28, AO 0.80 / radius 130, contrast 1.07,
  saturation 0.94, gain (1.03, 1.0, 0.955), vignette 0.35, film grain 0.12, sharpen 0.45.
- Extra lights: warehouse `WH_Light_1..3`, north door `WH_DoorN`, 3 ceiling strip lights
  (`LampGlow` emissive). Lighting folder: 17 actors.
- Extra geometry: curbs, zebra crossings / stop lines / parking ticks / road patches, puddles,
  manholes, 6 power poles with cross arms and 8 overhead cables, plaza bollards, trash bags,
  graffiti panels, rubble piles, warehouse racks with boxes; per building: plinth, window lintels
  and mullions, drain pipe, door posters, roof vent / water tank, flue pipe.
- Spawns unchanged: 1 untagged player start, 8 `Bot` starts, NavMeshBounds z 0..500,
  WorldSettings game mode `/Script/ProjectDestruction.PDGameMode`. Generator runs in ~2 s.

### 12.3 First-person weapon models (`Weapons/PDWeaponViewModel.h/.cpp`)
- `UPDWeaponViewModel : USceneComponent`, child of `FirstPersonCamera` (APDCharacter). Builds gun
  silhouettes from `/Engine/BasicShapes` Cube / Cylinder / Sphere parts with dynamic instances of
  `BasicShapeMaterial` (`Color` + `Roughness`): AR 15 parts, SMG 11, shotgun 12, DMR 18 (scope),
  pistol 8. Dark gunmetal / polymer / wood / olive / steel / brass colours (linear ~0.007-0.085;
  the first 0.115 gunmetal read as cream under the map lighting, so it was darkened).
- Parts exist only for a player-controlled pawn and show only while alive (bots show nothing).
  Hip pose `HipOffset` (21, 13, -14.5) cm, yaw -2, roll -3. `TickComponent` follows
  `GetCurrentWeaponId()`, blends to a per-gun ADS height when aiming, adds weapon sway, walk bob
  and a small raise dip after a swap and reload dip.
- No external mesh assets: the models are box/cylinder assemblies.

### 12.4 Game options and logs
- `APDGameMode::InitGame` reads the map URL option `?Bots=N` (0..16) and overrides `TestBotCount`
  for that session (`?Bots=0` = no bots; default stays 8). Logs
  `APDGameMode: Bots option 'N' -> TestBotCount=N.`
- `FireShot` logs each extra shotgun pellet at Verbose: `PDWeapon SG_PD_M870 pellet i/9 offAxis=..
  deg (cone half-angle 1.60 deg)`. Run with `-LogCmds="LogPD Verbose"` to see them.

### 12.5 Live verification (game mode on PD_BattleMap)
- Run 1 (8 bots): map renders with textured brick, plaster, pavers, asphalt, corrugated
  containers, wood, overhead cables, lamp glow and a dark AR view model; 0 errors in the log.
- Run 2 (`?Bots=0`, verbose log) with real mouse wheel (`SendInput`, desktop scope). One wheel
  tick = one weapon switch, HUD log in order: `30/120` SMG -> `6/24` SG -> `20/80` DMR -> `15/45`
  pistol -> `0/0` AR (spread 0.50; the AR/SG were already empty from earlier real firing) ->
  `30/120` SMG -> `6/24` SG. This covers the full 0 -> 1 -> 2 -> 3 -> 4 -> 0 -> 1 cycle.
- Pistol: one 220 ms real left click took `15/45 -> 14/45` (exactly one line, semi-auto).
- Shotgun: one 220 ms real left click took `6/24 -> 5/24` and logged 8 extra pellets (2/9..9/9)
  at 1.22, 0.52, 0.63, 0.92, 1.54, 0.84, 1.08, 0.59 degrees off axis, all inside the 1.60 degree
  half-angle cone (9 pellets + primary shot).
- Screenshots: pistol and shotgun view models visible lower-right; AR view model dark gunmetal.
- Desktop input notes: `computer_click` desktop coords are raw screen pixels; scroll/drag desktop
  coords are in the 1600x900 grid and are scaled by 2.4. Mouse wheel goes to the focused window,
  so the game window must be focused first (click its title bar). The map window position changes
  when the user drags it, so read `computer_list_windows` bounds before clicking.
- Not verified: shooting a wall close-up to count pellet impact decals, ADS sight alignment on
  screen, texture look in the warehouse interior, normal-map detail (none exists).

---

## 13. Combat FX, 17 Weapons, Throwables, Air Support / MOAB, Vehicles (Dec 30, 2026)

### 13.1 FX layer (`Source/ProjectDestruction/FX/`)
- `PDFX.h/.cpp`: `FPDFX::SpawnMuzzleFlash / SpawnShellCasing / SpawnImpact / SpawnExplosion /
  SpawnScorch / DestroyDestructiblesInRadius`, plus `MakeFXMID` (additive / translucent FX materials)
  and `MakeBasicMID` (`BasicShapeMaterial` + `Color` / `Roughness`). All calls are safe with a null
  world. `DestroyDestructiblesInRadius(World, Origin, Radius, MaxBoundsRadius, Ignore)` destroys
  actors tagged `PDDestructible` whose bounds centre is inside Radius, skips `PDEnduring`, pawns
  and controllers, and (when MaxBoundsRadius > 0) actors with a larger bounding sphere.
- `PDFXActors.h/.cpp`: `APDTransientFX` base (parts with per-part life, velocity, gravity, scale,
  opacity fade; actor destroys itself) and `APDMuzzleFlashFX`, `APDImpactFX`, `APDExplosionFX`.
  Old orphan `PDTransientFX.h/.cpp` was deleted.
- `PDShellCasing.h/.cpp`: `APDShellCasing` physical casing (gravity, bounce on `PDChannels::WeaponTrace`,
  rests, 8 s life). `PDBullet.h/.cpp`: `APDBullet` travelling tracer round: damage on arrival, headshot
  multiplier, explosion radius for RPG-7 / M32, wall impact FX and decals.
- FX assets in `/Game/PD/Materials`: `M_PD_FX_Add`, `M_PD_FX_Trans`, `M_PD_Decal_Hole`,
  `M_PD_Decal_Scorch` (+ textures `T_FX_BulletHole`, `T_FX_Scorch`).
- Every weapon and every bot shot now spawns a real `APDBullet` (bots: `BTTask_PDFireAtTarget`,
  OwningWeapon null). `UPDWeaponComponent::FireShot` calls `SpawnShotFX` (muzzle flash + casing)
  and `SpawnBulletShot` (primary + one per shotgun pellet). Logs: `PDWeapon <id> fired ammo=../..
  speed=.. casing=1`, `PDFX: casing spawned/bounced`, `PDBullet: hit ... dist=... flight=... pawn=`.

### 13.2 17-weapon loadout (`Weapons/PDWeaponCatalog.h/.cpp`)
- Slots: 0 AR_PD_Default (M4A1), 1 SMG_PD_MP5, 2 SG_PD_M870, 3 DMR_PD_Mk14, 4 Pistol_PD_M9,
  5 AR_PD_AKM, 6 BR_PD_M16A4, 7 SMG_PD_Vector, 8 SMG_PD_P90, 9 LMG_PD_M249, 10 SR_PD_AWM,
  11 SG_PD_AA12, 12 Pistol_PD_Deagle, 13 Revolver_PD_357, 14 Pistol_PD_G18, 15 RL_PD_RPG7,
  16 GL_PD_M32. Slots 0-4 keep the original tuning.
- New `FPDWeaponConfig` fields: `DisplayName`, `BulletSpeed`, `BulletGravity`, `ExplosionRadius`,
  `ExplosionDamage`, `TracerScale`, `MuzzleFlashScale`, `CasingLength`, `CasingRadius`,
  `CasingColor`, `EjectOffset` (launchers have casing 0).
- `PDWeaponViewModel.cpp`: 17 layouts (indices 0..16, `GetWeaponIndexForId` maps the 17 ids),
  `AddTubeY`, colours `Chrome`, `WoodRed`, `RedAccent`, per-index ADS heights.
- HUD (`UI/PDHUDWidget`): weapon name + slot `[n/17]` (log `PDHUDWidget weapon '<name>' [n/17]
  ammo x/y`), equipment line `G FRAG x<n>    Q STICKY MINE x<n>    6/B MOAB BOMBER`.

### 13.3 Secondary weapons (`Combat/PDThrowable.h/.cpp`, `Combat/PDEquipmentComponent`)
- Lethal (key G) = frag grenade: 2 charges, throw 1350 cm/s + up 210, gravity 980, restitution 0.38,
  fuse 2.6 s, radius 650, damage 180. Tactical (key Q) = sticky mine: 2 charges, throw 1700 cm/s,
  sticks to the first surface it touches, 6.0 s fuse with a blinking red light, radius 750,
  damage 280. Props destroyed up to bounds extent 300 cm. Cooldown 1.2 s, active 0.10 s.
- Logs: `PDEquipment: deployed frag_grenade|sticky_mine ... charges left=n`, `PDThrowable: frag
  spawned / bounce n at ... speed=.. / exploded at ... radius=.. damage=.. damagedPawns=..
  killedPawns=.. destroyedProps=..`, `PDThrowable: sticky_mine spawned / stuck to <actor> at ... /
  exploded ...`.

### 13.4 Air support: bomber + MOAB (`Air/PDAirSupport.h/.cpp`, `Air/PDMOAB.h/.cpp`)
- `APDGameMode::RequestMOAB(APDCharacter* Caller)` (cooldown `MOABCooldown` 30 s; logs
  `PDGameMode: RequestMOAB called by <pawn>.` at Verbose and `MOAB request refused, cooldown ..s`).
  Target = ground point under the aim ray (else 12 m ahead), clamped to the map footprint, then
  projected to the ground.
- `APDAirSupport` spawns at Target + (-6500, 0, 4200), flies +X at 3200 cm/s, releases the bomb at
  Target.X - 700 with the velocity needed to hit Target in ~0.2 s, leaves after 6500 cm and
  destroys itself. Logs `PDAirSupport: bomber active / dropping MOAB ... flightTime=..s / left the
  area ... despawning`.
- `APDMOAB`: falls ballistically, explodes on first surface hit (or after MaxFallTime):
  `MOABBlastRadius = 2250` cm = 25.2 % of the 9000 x 7000 cm map footprint, `MOABBlastDamage = 5000`
  with falloff 1.0 -> 0.25, destroys every `PDDestructible` actor in radius (never `PDEnduring`,
  never pawns), damages/kills pawns. Logs `PDMOAB: released at (...) vel=(...) blastRadius=2250cm`,
  `PDMOAB: detonating (impact) at (...)`, `PDMOAB: exploded at (...), radius=2250cm, covers 25.2%
  of map footprint, destroyed=N map actors, damagedPawns=.. killedPawns=..`.
- Input: keys `6` (top-row digit) and `B`. The trigger is a direct key poll in `APDCharacter::Tick`
  (`PC->WasInputKeyJustPressed(EKeys::Six) || EKeys::B` -> `Input_MOABStarted` -> `RequestMOAB`),
  gated on `!bIsDead && IsLocallyControlled()`. Verbose log: `PDCharacter: MOAB key pressed.`
  The polling pawn needs real keyboard focus: a synthetic click on the game window first (or a
  real click) is needed, `bring_to_front` alone was not enough in one run.
- The IA_MOAB Enhanced Input path was removed: the two IA_MOAB mappings were taken out of
  `/Game/PD/Input/IMC_Default` (18 -> 16 mappings, the original 16 wrappers untouched) and
  `APDCharacter` lost its `IA_MOAB` property, `PD_FIND_INPUT_ACTION` entry, runtime LoadObject
  fallback and `BindAction`. The `/Game/PD/Input/IA_MOAB` asset file still exists but nothing loads
  it (BP_PDPlayer's saved `ia_moab` override is ignored; the pawn loads fine without warnings).
  History: the mappings were added with `Tools/pd_input_moab_b.py` (array replace +
  `save_loaded_asset(imc, False)`; `imc.map_key()` does not persist; use
  `unreal.EnhancedActionKeyMapping()` constructors, `unreal.Key()` wrappers alias one struct).
  `QueryKeysMappedToAction` reported 2 mapped keys, yet the IMC never called the action in any
  live run (no `MOAB key pressed.` without the poll, no cooldown refusal line), so the mappings
  were dead config and were removed. `Tools/pd_input_moab_b.py` is obsolete.
- Test hook: map URL option `?MOAB=<seconds>` calls `RequestMOAB` on the player that many seconds
  after StartPlay (log `APDGameMode: MOAB option '4' -> air support test in 4.0s.`). URL options are
  separated with `?`: `/Game/PD/Maps/PD_BattleMap?Bots=0?MOAB=4` (`&` is not a separator here).

### 13.5 Vehicles and destruction tags (`Tools/pd_battlemap.py`)
- 13 ground vehicles (264 parts in `Cover/Vehicles`, total actors 1393, up from 1157): sedans, SUVs,
  pickups, box truck, city bus, APC (8 wheels), forklift, delivery vans; new materials `CarBlack`,
  `CarYellow`, `CarGreen`, `CarSilver`, `Military`, `Forklift` (flat fallback; no texture instance).
- Tags: `Env/Ground` and `Block_*` geometry -> `PDEnduring`; everything else spawned by `spawn()`
  (and `add_point_light`) -> `PDDestructible`. Explosions and the MOAB destroy `PDDestructible`
  actors only; the ground and the map boundary blocks never disappear.

### 13.6 Live verification (game mode, real input)
- AR fire: `PDWeapon AR_PD_Default fired ...`, `PDFX: casing spawned/bounced`, `PDBullet: hit ...`;
  screenshot showed brass casings and tracers. Wheel cycle 1/17 -> 2/17 MP5 -> 3/17 M870 with the
  matching view models on screen.
- Sticky mine (Q): spawned, `sticky mine stuck to StaticMeshActor_0 at (-2902,-100,0)`, exploded at
  6 s (`damagedPawns=1 killedPawns=1 destroyedProps=48`). Frag (G): spawned, bounce 1 and 2,
  exploded 2.6 s after spawn (`destroyedProps=43`, second frag `14`).
- MOAB: `?MOAB=4` run and two real desktop key presses (`6` and `B`, game window foreground) all
  produced the full chain: key/RequestMOAB -> bomber active -> released -> detonating (impact) ->
  exploded `covers 25.2% of map footprint, destroyed=492 / 567 / 446 map actors`, bomber left the
  area. 0 `Error:` lines in all logs. Screenshot after the blast: central buildings gone, street
  open to the far end, player respawned at 100 HP.
- Not verified: MOAB key through the IMC mapping alone (see 13.4); physical keyboard (all key
  tests used synthetic SendInput).

---

## 14. Sub-Agent Review Fixes, Bot Seek AI, Second Verification Round (Dec 30, 2026)

### 14.1 Bugs found by review sub-agents and fixed
- `FX/PDBullet.cpp` `HandleHit`: a bot-fired bullet skips damage on non-player-controlled pawns
  (`bFriendlyPawn`), so bots never hurt each other (the old hitscan task had the same rule). Player
  bullets are never friendly. Impact FX and bullet destroy are unchanged.
- `Air/PDMOAB.cpp` `Explode`: removed `Destroy()` after `SetLifeSpan(4.f)`. The spent bomb case now
  stays 4 s in the crater and is then removed by the engine (tick off, `bExploded` guards re-entry).
- `Combat/PDThrowable.cpp` `StickTo`: `AttachToActor(HitActor, KeepWorld, false)` after placing the
  mine, so a mine stuck to a moving pawn moves with it. `Explode()` uses `GetActorLocation()` (world).
- `PDGameMode.cpp` `RequestMOAB`: `LastMOABTime = Now` now runs only after the bomber spawned, so a
  failed spawn does not start the 30 s cooldown.
- `Combat/BTTask_PDFireAtTarget.h`: comments updated (travelling `APDBullet`, damage on arrival,
  no bot-vs-bot damage).
- `FX/PDBullet.h/.cpp`: the unused `APDBullet::DestroyTracer` was removed.

### 14.2 Bot AI seek fix (`Combat/PDBotAIController.h/.cpp`)
- Root cause of idle bots: the sight sense has `SightRadius = 2500` cm, and the only code that sets
  `TargetActor` is the perception callback. The runtime tree tasks all fail fast while `TargetActor`
  is null, so with `?Bots=4` (starts `BotStart_0..3`, 33-76 m from the player start) the bots never
  saw the player and stood idle forever. No asset or setup error.
- Fix: in `APDBotAIController::Tick`, after the dead-bot check: while `GetTargetActor()` is invalid,
  every `SeekRetryTime` (0.75 s) and when the path following is `Idle`, call
  `MoveToLocation(PlayerPawn->GetActorLocation(), 150.f, true, true, false, true, nullptr, true)`
  for the living player. When perception sets the target, the BT tasks take over; when sight is
  lost the seek resumes. Logs at Verbose: `PDBotAIController: <ctrl> seeking player, MoveToLocation
  result=N.` (0 = not ready at world start, 2 = request successful).

### 14.3 Verified live this round
- Bots (`?Bots=4`, Verbose): 4 bots seek (`result=0` on frame 1, `result=2` after), close in, the
  first strafe+fire at about 8 s: `BTTask_PDStrafeToTarget: PDBotAIController_2 MoveToLocation(...)
  result=2`, `BTTask_PDFireAtTarget: BP_PDBot_C_2 fired a bullet toward BP_PDPlayer_C_0`, `PDBullet:
  hit BP_PDPlayer_C_0 ... dist=999cm pawn=1`. 33 bot bullets fired, 37 bullet hits (34 on pawns),
  the player died (`PDHUDWidget death screen shown.`), respawned (`PDCharacter: IA_MOAB bound.`), a
  frag killed 3 bots (`damagedPawns=4 killedPawns=3`), 0 `Error:` lines.
- Explosion FX on screen: `?Bots=0?MOAB=2 -ExecCmds="slomo 0.25"` slows world time 4x. A window
  capture taken right after `PDMOAB: detonating` shows the blast: huge dark smoke mass with a bright
  orange core, `YOU DIED / Respawning...`, brass casings in the air, HP 0/100. A later capture shows
  the respawned player (100 HP, 30/150) in the partly destroyed street. 0 `Error:` lines.
- Key tests with real desktop presses on the foreground game window (a real click in the window
  first gives keyboard focus): `6` and `B` each gave `PDCharacter: MOAB key pressed.` -> one
  `RequestMOAB called` -> full chain. In the diagnostic run (`6`): exploded at (4200,607,17),
  destroyed=251 map actors. That run logged `IA_MOAB mapped keys=2.` yet the IMC binding never
  called the action (no second request, no cooldown refusal line) -> IMC mappings removed (14.4).
- `?Bots=0` MOAB test run before the key press: `destroyed=332 map actors`, 0 errors.
- Not verified: a frag stuck on a moving pawn (sticky-follow fix) was not exercised; the bots' seek
  path was not watched on screen (log only); physical keyboard not used.

### 14.4 Cleanup: DestroyTracer + IA_MOAB removal (Dec 30, 2026)
- Removed `APDBullet::DestroyTracer` (PDBullet.h/.cpp) and the dead IA_MOAB Enhanced Input plumbing
  in `APDCharacter` (property, finder entry, runtime fallback, BindAction, `IA_MOAB bound.`,
  `IA_MOAB mapped keys=` check, `MOAB key poll fired.` log). `Input_MOABStarted` stays and is
  called only by the Tick poll.
- Commandlet edit of `/Game/PD/Input/IMC_Default` (editor GUI closed first): filtered out the two
  `IA_MOAB` wrappers, `save_loaded_asset(imc, False)`; fresh-load dump: `count=16`, no IA_MOAB,
  Move/Look modifiers intact (trig/mod counts unchanged), IA_Tactical/IA_Lethal/IA_SwapWeapon kept.
- Rebuild `BUILD_EXIT=0`. Game run `?Bots=0` (Verbose): one real `6` and one real `B` press (after
  the 30 s cooldown) both worked: `MOAB key pressed.` -> `RequestMOAB called` -> bomber ->
  released -> detonating (impact) -> exploded `covers 25.2 %`, destroyed=386 (`6`) and 351 (`B`),
  bomber left the area; 0 `Error:` lines. Editor GUI reopened: `Engine is initialized`, 0 errors.

## 15. All 15 Follow-Up Suggestions + Full Code Review (Dec 30, 2026)

### 15.1 Implemented (all 15)
1. Perf baseline: `APDGameMode::Tick` always on; every 5 s Verbose `PDPerf: window=.. frames=.. avg=.. max=.. min=.. fps=..`.
2. Weapons test hook: `?WeaponsTest=1` (Tick state machine: `SelectWeaponSlot(i)` -> `StartFire()` -> 0.18 s -> `StopFire()` -> 0.55 s; pauses while dead; logs `PDGameMode: WeaponsTest done, fired all 17 slots.`). New `UPDWeaponComponent::SelectWeaponSlot(int32)` (shared `EquipWeapon`) and `RefillAllAmmo()`.
3. Budgeted destruction: `FX/PDDestructionPump.h/.cpp` `APDDestructionPump` (max 16 destroys/frame, self-destroys when empty, logs `PDDestructionPump: queue empty after %.2fs, destroyed %d of %d queued actors.`). `FPDFX::QueueDestructiblesInRadius` (shared `CollectDestructiblesInRadius` selection; skips pump/debris actors). Used by MOAB, throwables and explosive bullets.
4. Bots after destruction: seek block tracks `bFleeing` (<1 s after a flee/dodge order) and `MoveToLocation == Failed` falls back to `StartDirectMove(player, 150)`.
5. Bot waves/balance: `APDGameMode` `FPDBotSlot` (transform, archetype, pawn, respawn timer, counted-dead), `SpawnBotAtTransform`, `BotRespawnDelay = 5 s`, `ProcessDeadBots` (kills, ammo refill, respawn), `GetPlayerKills()`. `APDBotAIController::ConfigureArchetype(int32)` profiles stored as members + `ApplyArchetypeToTasks()` (called from `ConfigureArchetype` and `BuildRuntimeBehaviorTree`; log ends `tasks=N`): 0 Rifle 12/3/0.16 s/5000, 1 SMG 8/5/0.09/3800, 2 LMG 10/6/0.11/5200, 3 Sniper 30/1/0.6/8000.
6. Score + ammo HUD: `KILLS n` top-right above the weapon name; hint line ends with `6/B MOAB READY` (yellow) or `6/B MOAB <n>s` (dim); 0.25 s timer in `NativeConstruct` -> `Invalidate(EInvalidateWidgetReason::Paint)`, cleared in `NativeDestruct`.
7. Bots react: `UpdateThreatReaction` (0.45 s scan, max one flee per 0.9 s): short-fuse throwable (<= 2 s, within 900 cm) -> flee 800 cm away; incoming bomber (`APDAirSupport::HasDroppedMOAB() == false`, within 2250+400 cm of `GetTargetPoint()`) -> flee to blast radius + 700 cm; `OnDamaged` -> `StartDodge()` sideways 350 cm, max once per 0.6 s. Aim spread: `GetBotAimSpreadDegrees()` 0.4 (Sniper) / 1.4 others, applied with `FMath::VRandCone` in `UBTTask_PDFireAtTarget::FireSingleShot`.
8. Explosion look: `APDExplosionFX::SetupExplosion`: flash core 26x, 6 brighter fireballs (15x, life 0.85-1.5 s + 0.15*S), lingering inner burst, 7/4 smoke at opacity 0.36 lighter grey, ring 0.4; fake cube chunks removed. `FPDFX::SpawnExplosion` plays `/Game/PD/Audio/SW_Explosion` (new 1.8 s 44.1 kHz WAV in `Tools/audio_src/`, imported) through a shared transient `USoundAttenuation` (falloff 8000 cm, volume `clamp(Radius/700, 0.45, 1.8)`), and spawns `APDDebris`.
9. Casings: `FPDFX::SpawnShellCasing` scales length/radius by 0.72; `APDShellCasing` now pooled per world (`Acquire` / `ReleaseToPool`, pool 48, 4.5 s lifetime timer, hidden + tick off when pooled, `EndPlay` clears timer + pool entry). Casing eject offset unchanged from earlier tuning? (SpawnShotFX eject stays as before).
10. Debris: `FX/PDDebris.h/.cpp` `APDDebris` (engine cube, gray/brown MID, physics, mass from size, spin, lifespan 14 s, no shadows/collision with pawns/camera/WeaponTrace/ProjectileTrace/Visibility, no nav). `FPDFX::SpawnDebris` caps live chunks at 24; big blasts (Radius >= 800) throw 7, small 2.
11. Input options: `APDPlayerController` loads `MouseSensitivity` (0.1..5) and `InvertLookY` from `[PD.Input]` in GameUserSettings; `Exec` `PDSensitivity <f>` (rejects non-finite) and `PDInvertY` save + log `PDInput: ...`. `APDCharacter::Input_Look` applies sensitivity + invert. Number keys `1..9, 0` select slots 0..9 except `6` (reserved for MOAB, so slot 5 has no digit key; comment in code).
12. Camera shake: `APDCharacter::AddCameraShake(Strength, Duration)` decays quadratically in Tick (pitch/yaw + 0.6 roll); `FPDFX::ShakeLocalPlayers` shake 5 deg (throwable, radius*2.4), 5 deg (explosive bullet, radius*2.2), 9 deg (MOAB, radius*1.6), falloff to 0.2.
13. Prop gunfire damage: `APDBullet::HandleHit` small `PDDestructible` props (extent <= 180) break on the 8th hit -> `Destroy()` + `SpawnDebris(..., 3, 12)` + Verbose log; hit map pruned > 512. Friendly skip logs `PDBullet: <pawn> bullet ignored friendly pawn <pawn>.`
14. Smoke/cleanup: `?AutoQuit=<sec>` (`QuitGame`), `?StickyTest=1` (sticky mine with 0.15 s lead at the first bot, velocity 1700), `Tools/pd_smoke_test.sh [sec]` (21 checks, PASS/FAIL, exit code). Asset cleanup: `BP_PDPlayer` resaved, `/Game/PD/Input/IA_MOAB` deleted, `Tools/pd_input_moab.py` and `pd_input_moab_b.py` deleted.

### 15.2 Full code review (4 read-only reviewers) and fixes applied
- Medium: `APDDebris` blocked `WeaponTrace`/`ProjectileTrace`/`ECC_Visibility` (bullets died on chunks, sticky/MOAB sweeps, bot sight, mantle probes) -> added three `ECR_Ignore` responses.
- Medium: bot spawned already dead was never counted (slot pawn assigned after `HandleBotDied`) -> `ProcessDeadBots()` after every slot pawn assignment.
- Medium: `SpawnTestBots` reset `BotSlots` without clearing respawn timers -> timers cleared first.
- Medium: `ConfigureArchetype` before possession / without runtime tasks silently dropped the profile -> profile stored in members, `ApplyArchetypeToTasks()` in `ConfigureArchetype` + `BuildRuntimeBehaviorTree` (`tasks=2` in log).
- Medium: seek fallback overwrote a fresh flee order -> seek skipped for 1 s after a flee/dodge.
- Low fixed: MOAB line "request ignored" log; MOAB test hook caps at 20 attempts and retries every 1 s while player dead (it had fired while the player was dead and silently returned); ammo refill no longer skipped when the killer is dead; bot MOAB flee ignores bombers that already dropped (`HasDroppedMOAB`); `PDBullet` logs saved `HitName` (no name read after `Destroy`); `PDThrowable::SpawnThrowable` sets `FuseTime` for sticky at spawn; `PDEquipmentComponent::FinishEquip` refunds the charge when the owner dies after `Active`; MOAB timeout explodes at Z=0 under its X/Y; `PDMoAB` timeout; `PDSensitivity` rejects NaN; explosion wave load guarded (one retry, warning); `PDExplosionFX` `MaxLife` starts at 0; casing settle condition simplified; comments fixed (`PDSensitivity` / `PDInvertY`).
- Not changed (review notes): shell casing pool is single-world (game is single world); HUD 4 Hz repaint is cheap; key poll uses `WasInputKeyJustPressed` (accepted pattern from earlier rounds); `PDBullet` hit map is process-global with pruning.

### 15.3 Verification (Dec 30, 2026)
- Build `BUILD_EXIT=0` (after fixing `FConfigCacheIni` 4-arg calls with `*GGameUserSettingsIni` filename and `FTimerHandle&` const loop).
- `Tools/pd_smoke_test.sh 45` (`?Bots=4?WeaponsTest=1?StickyTest=1?MOAB=8?AutoQuit=45`): **RESULT: PASS**, 21/21 checks: HUD paint, all 17 slots fired, explosive bullet, bots seek/fire, archetypes `tasks=2` for 0..3, kill #1, ammo refilled, wave respawn at slot 0, sticky spawned/stuck/exploded (killed the bot), MOAB released at -> exploded `covers 25.2 % destroyed=527` -> pump drained 527 in 0.87 s, debris 7 (MOAB), perf 34-40 fps (1280x720 windowed), AutoQuit quit, 0 `Error:` lines. Earlier failed checks were test-pattern text mismatches or MOAB hook firing while the player was dead (fixed).
- Real key test on the pre-review build (`?Bots=0`, desktop keys after click): `2` -> MP5 [2/17], `3` -> M870 [3/17], `4` -> Mk14 [4/17], `7` -> M16A4 [7/17], `6` -> RequestMOAB -> bomber active -> released -> detonating (impact) -> exploded `covers 25.2 % destroyed=234` -> bomber left. HUD screenshot shows `KILLS 0` above the weapon name and `G FRAG x0  Q STICKY MINE x2  6/B MOAB READY`.
- Not verified by eye: new explosion look (brighter fireballs, smoke), debris chunks on screen, casing pool visuals, camera shake, MOAB cooldown countdown text, explosion sound (no audio capture). Logs only.

## 16. Bot Realism, Weapon Switch Hints, Vehicles and Review (Dec 30, 2026)

- Bots: reaction delay 1.1 s per burst (0.7x-1.3x), pauses 1.5 s +- 0.6 s (`UBTTask_Wait::RandomDeviation`), at most 2 other bots firing in the last 1.2 s (`CanOpenFireNow`, per-world weak entries), per-archetype walk speed (Rifle 250, SMG 310, LMG 230, Sniper 210), seek stops 1200 cm from the player and retries every 1.5 s. Archetypes: Rifle 8/3/0.22/3200, SMG 5/4/0.12/1900, LMG 6/5/0.16/3600, Sniper 16/1/1.0/6000; spread 2.8/3.6/3.2/0.6. `FireSingleShot` returns EPDFireShotResult {Fired, Held, OutOfRange, Failed}: held shots are retried next tick without spending the bullet, out-of-range ends the burst. Removed unused `GetArchetypeIndex`.
- Keys: MOAB is B only; digits 1..9 and 0 select slots 0..9 (slot 6 works now). F enters the nearest vehicle within 500 cm / exits. HUD hint `G FRAG x<n>  Q STICKY x<n>  B MOAB READY|<n>s  WHEEL / 1-0: SWITCH GUN`; 2 s yellow `>> <weapon> [n/17]` flash on switch; Verbose log `PDWeapon: view model changed to <0..16>`.
- Vehicles: `Vehicles/PDVehicle.*` `APDVehicle : APawn` (chase camera, body/cabin/wings/wheels built from engine shapes, no health). APDGameMode::SpawnVehicles spawns a red car at player start + right 420 cm and a blue plane at - right 440 cm; default TestBotCount 4, BotRespawnDelay 8. Drive: W/S/A/D, ground trace; Fly: W/S/A/D + Space/Ctrl, Z 150..3400, X/Y clamped +-5200/+-4200. Map: 18 vehicles (5 new visible near spawn/street, APC moved to plaza); parts tagged PDDestructible + PDVehicle; PDMOAB spawns wreck debris for up to 6 vehicle clusters inside the blast.
- Review fixes: F cannot exit in the same frame as enter (0.2 s guard); driver character is hidden and loses collision while driving and is restored on exit; RespawnPlayer never destroys a vehicle; exit places the character on traced ground with right/left/behind capsule-fit fallback; plane exit is refused more than 300 cm above ground; parked car drops to the road in InitializeVehicle; FlyMinZ 150; removed unused IsFlyingVehicle/GetCurrentSpeed, GroundVehicle/FlyingVehicle, LoadBasicShape and redundant clamps.
- Verified: build 0; smoke test PASS 21/21 at 35 s; logs show new archetype values, view model 0..16 changes, both vehicles spawned, MOAB wreck debris. Not verified by eye: driving/flying controls, HUD flash look.

## 17. All Ten Follow-Up Ideas (Dec 30, 2026)

Work split across 6 parallel agents on separate files, then integrated and reviewed by 3 read-only agents.

1. Match loop: `EPDMatchPhase {Playing, Ended}` in PDGameMode. `MatchKillTarget` default 20 (`?Kills=N` 1..999), elapsed clock frozen at end, `EndMatch()` clears respawn timers and saves stats, kills after end are ignored (ProcessDeadBots skips counting in Ended), `RequestMOAB` refused in Ended, bots hold fire and skip seek in Ended. `RestartMatch()` clears timers, destroys bots AND their AI controllers, force-exits the driver, destroys all vehicles, resets kills/clock, respawns vehicles and `RequestedBotCount` bots. `?KillTest=1` kills one bot for the player at 2 s (test hook).
2. Pause/settings menu on Escape: keyboard (Up/Down or W/S, Left/Right or A/D, Enter/Space, Esc), `APDPlayerController::InputKey` consumes Escape and all keys while the menu is open (no engine quit), `UGameplayStatics::SetGamePaused`, PC ticks while paused (`bTickEvenWhenPaused`), world timers stop so pause changes call `NotifyPauseMenuChanged()` -> `RequestRepaint`. Rows: Resume, Sensitivity, Invert Y, Bots (1..8 next match), Difficulty, Restart Match, Quit Game. Key repeat ignored for value changes. `R` restarts on the end screen.
3. Vehicles: `APDVehicle` health car 200 / plane 150 / tank 400, `TakeDamage` -> `ApplyVehicleDamage` (ignored while bTestInput), `DestroyVehicle` force-exits the driver, explosion FX + debris + shake, 120 damage to non-player characters within 500 cm, dark wreck with no collision and no entry. Ground probe crash damage above 550 cm/s (`speed * 0.05`), run-over 60 damage to bots at >= 450 cm/s, plane low scrape 40 damage, tank `InitializeTank` + cannon (LeftMouseButton, 0.9 s cooldown, 8000 cm trace, 80 damage, explosion only on hit, log `tank fired hit=`). `ExitVehicleInternal(PC, bForce)`: `ForceExitVehicle` skips the plane 300 cm check and is used by DestroyVehicle, RespawnPlayer and RestartMatch (fixes hidden orphan driver and trapped pilot). Refused exit keeps airspeed. `UnPossessed` stops engine audio and clears the driver. `exit refused` log is Verbose.
4. Difficulty: `EPDDifficulty {Easy=0, Normal=1, Hard=2}` stored in `[PD.Game] Difficulty`; `?Difficulty=N` for one run; bots call `RefreshDifficulty()` (base values kept separate) on archetype apply and every burst: Easy reaction x1.4, spread x1.35, damage x0.70, pause x1.2; Hard reaction x0.70, spread x0.75, damage x1.25, pause x0.85; Normal unchanged. Bot count saved in `[PD.Game] BotCount` (`SetRequestedBotCount`, ?Bots overrides for the run).
5. Vehicle self-test: `APDVehicle::TickSelfTest` (GameMode `?VehicleTest=1`, 1 s delay). Enter car, drive 2 s (> 250 cm), exit, enter plane, climb, high exit refused, land at the traced ground spot and exit. Logs `PDVehicle: SELFTEST PASS` or `SELFTEST FAIL: <reason>`, cleanup on failure (never leaves the player in a vehicle). Test input ignores vehicle damage; static state resets on world change. Needs its own run because it takes over the player pawn: smoke script now has 3 runs, 27 checks (main 21, match 3 with `?Kills=1?KillTest=1`, vehicle 3 with `?VehicleTest=1`). Smoke script kills by MSYS pid first (`kill -9`) then `taskkill //IM`.
6. Engine sound: `SW_CarEngine`, `SW_PlaneEngine` added in Tools/pd_audio.py + pd_audio_import.py (`LOOP_NAMES`, looping waves imported without cues), `UAudioComponent` on the vehicle, volume/pitch follow speed, stops on exit/destroy/unpossess. Loop waves skip the fade-out (no click at the loop point).
7. Damage direction + hit markers: HandleDamaged stores up to 4 hits (world time + yaw relative to view); NativePaint draws red fading arcs for 1.2 s with a 0.05 s timer only while active. Existing hit marker draw checked and kept (white/yellow headshot/red kill, 0.25 s).
8. Stats: `UPDGameSave` (PDGameSave.h/.cpp, slot `PDGameSave`): BestKills, BestTimeSeconds, TotalKills, MatchesPlayed. Saved on match end; loaded on StartPlay; end screen shows kills/target, match time, NEW BEST, best kills, best time (floor seconds same as match clock), total kills, `Press R to restart`.
9. Tank spawned by `APDGameMode::SpawnVehicles` at PlayerStart + right 860 cm (`InitializeTank`, colour olive).
10. Perf/cleanup: HUD repaint signature (kills, elapsed second, MOAB second, phase, target, pause state, selected row, flash, dead, arc count): ~1 repaint/s while playing, none while paused/ended. Shell casing pool per world (`FPDCasingPoolEntry`, prune only on acquire/release/EndPlay, cached cylinder mesh). Perf measured: 4 bots 1280x720 windowed ~34-37 fps (avg 27-29 ms); 6 bots 1920x1080 windowed ~25-28 fps (avg 36-40 ms); 0 `Error:` lines.

### Review fixes applied after the build
- Kills after match end no longer change the score; MOAB refused after end.
- Restart/respawn while high in the plane: `ForceExitVehicle` restores the driver, `RespawnPlayer` destroys the old character; no hidden orphan.
- RestartMatch destroys old bot AI controllers.
- Pause Left/Right held no longer repeats value changes (Invert Y no longer flips rapidly).
- Vehicle destroyed in the air force-exits the pilot; UnPossessed stops engine audio; refused plane exit keeps airspeed; tank explosion FX only on hit; plane self-test robust.
- Loop wave fade removed and assets re-imported (SW_CarEngine/SW_PlaneEngine updated).
- Bots do not seek after the match ends.
- Unity-build collision fixed: PDMOAB.cpp path constants renamed MOABCubePath/MOABSpherePath/MOABCylinderPath (clashed with PDAirSupport.cpp).
- Perf log: path constants fixed; `PDPerf` still Verbose.

### Verified
- Build `BUILD_EXIT=0`.
- `Tools/pd_smoke_test.sh 45`: 27/27 PASS (main 21, match 3: match ended kills=1 time=2.0, vehicle 3: SELFTEST PASS, car drove 626 cm, high exit refused at 1349 cm); 0 `Error:` lines in all three logs.
- Perf run: 6 bots, 1920x1080 windowed, weapons test + MOAB: 0 errors; ~25-28 fps.
- Not verified by eye or ear: pause menu look and Escape behavior on the full-screen window (InputKey consumption untested by hand), end screen layout, damage arcs, tank driving and cannon in real play, difficulty feel, engine sound, restart via R/pause.

### Not done / known limits
- Explosive bullet splash (`APDBullet::HandleExplosiveHit`) only damages pawns with health components, so rockets/grenades do not damage vehicles; bullets, tank, crashes do.
- `?Bots=N` applies to the current run only: Restart Match then uses the saved menu count (1..8), so a `?Bots=0` run gets the saved count after a restart.
- Menu is keyboard only (no mouse clicks, cursor hidden).

## 18. Developer Mode and Skull-Cyborg Bot Look (Dec 30, 2026)

Work split across 5 parallel agents on separate files (dev-gameplay, dev-menu, bot-skull, bot-body, tests-docs) plus the lead (GameMode glue, appearance assembly, showcase screenshot hook). The read-only review sub-agents were not available on the account (HTTP 403), so the lead did the review and applied the fixes listed in 18.4.

### 18.1 Developer mode (pause menu setting)
- Setting: `[PD.Game] DeveloperMode` (bool, 1 = on, 0 = off) in `GameUserSettings.ini`, loaded in `APDGameMode::InitGame`. API: `APDGameMode::IsDeveloperMode()`, `SetDeveloperMode(bool)` (clamps nothing, saves the key, applies to the player, logs `PDGameMode: developer mode=1|0`), `ApplyDeveloperModeToPlayer()` (finds the first player controller's `APDCharacter`; while the player drives or flies, the pawn is the vehicle, so it applies to the hidden driver character through `APDVehicle::GetDriverCharacter()`, added for this). `SetDeveloperMode` calls `ApplyDeveloperModeToPlayer`; `APDPlayerController::CreateAndBindHUD` also calls it, so every possession, respawn and match restart re-applies the mode to the new pawn.
- Pause menu row: `Developer Mode: Off/On` between `Difficulty` and `Restart Match`. Rows: Resume, Mouse Sensitivity, Invert Y, Bots, Difficulty, Developer Mode, Restart Match, Quit Game (`PDRowCount = 8`). Left/Right calls `SetDeveloperMode(!IsDeveloperMode())`.
- Player effects while On (all in `ApplyDeveloperModeToPlayer`):
  - `UPDHealthComponent::SetInvulnerable(bool)` / `IsInvulnerable()` sets the existing `bInvulnerable` flag. Every damage path checks it (`ApplyDirectDamage`, `HandlePointDamage`, `ApplyDamageInternal`, and `HandleTakeAnyDamage` goes through `ApplyDamageInternal`), so bullets, explosions, sticky mines, MOAB blasts, vehicle blasts and fall damage are all ignored. A hurt (not dead) player is healed to full when the mode is applied.
  - `UPDWeaponComponent::SetInfiniteAmmo(bool)` / `IsInfiniteAmmo()`: enabling cancels a running reload, fills every weapon's magazine to its `MagazineSize` and its reserve to at least the configured `ReserveAmmo`, and broadcasts `OnAmmoChanged`; `FireShot` skips `--State->CurrentAmmo`; `StartReloadInternal` returns false (no reload needed). Logs `PDWeapon: infinite ammo=1|0`.
  - `UPDEquipmentComponent::SetInfiniteCharges(bool)` / `IsInfiniteCharges()`: enabling refills both slots from the maximum charges captured in `BeginPlay`; `TryUseEquipment` does not decrement charges and the death refunds do not add charges while infinite. Logs `PDEquipment: infinite charges=1|0`.
  - Starts with the M32 Grenade Launcher: `ApplyDeveloperModeToPlayer` calls `UPDWeaponComponent::SelectWeaponById(PDDevGrenadeLauncherId)` (`GL_PD_M32`, file-local constant in `PDGameMode.cpp`) only when another weapon is in hand. `SelectWeaponById` finds the slot by weapon id and equips it through `SelectWeaponSlot`, so the six-shot M32 grenade launcher (catalog slot 16, magazine 6, reserve 12) is in the player's hands each time the mode is on (toggle, spawn, respawn, match restart, and vehicle exit, which re-possesses the driver). `SetInfiniteAmmo(true)` already fills every magazine and tops up the reserve, so the apply does not call `RefillAllAmmo`. Logs `PDDev: equipped M32 Grenade Launcher.` only when it switches. The player can still switch to the other 16 weapons; turning the mode off does not change the current weapon. (Dec 30, 2026, user request.)
- HUD (`UI/PDHUDWidget.cpp`): when On, the ammo reserve reads `/ INF`, the equipment hint reads `G FRAG xINF   Q STICKY xINF`, and an amber line `DEV MODE: UNLIMITED AMMO + NO DEATH` is drawn top-left. The 0.25 s repaint signature includes the developer mode bit so the indicator appears and disappears at once.
- Test hooks: `?DevMode=1` turns developer mode on for that run only (not saved). `?DevTest=1` forces the run to start with developer mode off (not saved), then 2 s after StartPlay: enables it and checks that the M32 Grenade Launcher is equipped (`bDevTestGrenadeLauncher`, logs `PDDev: test enabled developer mode (health=... weapon=M32 Grenade Launcher)`), applies 500 direct damage (must stay at full health), switches to slot 0 (M4A1) and fires it for 1.6 s (its magazine 30 must stay at `MagazineSize`), disables it, applies 10 damage (health must drop from 100 to 90), then logs `PDDev: SELFTEST PASS health=... ammo=... magazine=... offcheck=100-90 grenade=1` or `PDDev: SELFTEST FAIL: damageBlocked=... ammoHeld=... offRestores=... grenade=...`. The run does not change the saved setting. The saved setting is loaded in `InitGame` and the final value is logged as `APDGameMode: init done, developer mode=0|1.`

### 18.2 Skull-cyborg bot look
- Reference: a photo of a bone skull cyborg with glowing amber eyes in brass rings, a brass gear on the forehead, a dark metal cap with pipes, ribbed brass/brown hoses running down to the shoulders, mechanical neck and dark shoulder armor over olive-yellow organic shoulders.
- Files: `Combat/PDBotAppearance.h/.cpp` (`PDBotAppearance::Attach(APDCharacter*, int32 ArchetypeIndex)` builds a root scene component, calls the skull and body builders, adds `UPDBotAppearanceComponent`, logs `PDBotAppearance: attached <N> parts (archetype <0-3>)`), `Combat/PDBotSkull.h/.cpp` (`PDBotSkull::Build` returns `FPDBotSkullParts` {HeadRoot, Jaw, EyeGlow}; head pivot at (0,0,50) above the capsule centre, head local Z 0..47 with pipes to ~53), `Combat/PDBotBody.h/.cpp` (`PDBotBody::Build`): neck, torso, shoulder armor, brass ports, arms, hands, pelvis, legs, boots and back frame. Parts are engine `BasicShapes` (Cube, Sphere, Cylinder, Cone) with cached per-bot MIDs from `FPDFX::MakeBasicMID` (palette: bone, dark steel, gunmetal, brass, bronze, olive skin, leather) and `FPDFX::MakeFXMID` additive amber for the eyes. Coordinates: capsule centre (0,0,0), half height 88, radius 36, forward +X, feet at Z = -88. Part counts after the second skull pass: body 53 (archetype 0) / 54 (archetypes 1-3), skull 73, total 126 / 127 components per bot.
- Skull look (second pass after the first screenshot): round bone cranium (warm ivory 0.86/0.76/0.55), narrower face plate, two separate dark eye socket discs with a bone nasal bridge between them, brass eye rings (outer 9.6 cm, Sniper 10.2 cm), recessed amber eyeballs (diameter ~4.6 cm) with 1.9 cm black pupils, angled brow ridges, cheekbones, dark temple hollows, narrower upper/lower jaw with 5 teeth each and a chin block, brass forehead cog (8 teeth, dark hub), gunmetal cap with two pipes, brass cheek hose ports and thicker ribbed bronze/brass hoses to the shoulders. The first eye material used additive brightness 6.0 and clipped to white; it now uses deep amber colour (1.0, 0.46, 0.04) at brightness 1.4.
- `UPDBotAppearanceComponent` (UActorComponent) ticks each frame: small sine sway of `HeadRoot` (yaw +-4.5, pitch +-2.5, roll +-1.5 degrees, per-bot phase) and an amber eye brightness pulse on the shared `EyeGlow` MID (1.4 +- 0.35, 2.6 rad/s).
- All parts: collision disabled, no overlap events, `SetCanEverAffectNavigation(false)`, movable; cast shadows only on the big parts (cranium, jaw, cap, torso, shoulders, limbs). `APDGameMode::SpawnBotAtTransform` replaces the old greybox cube block with `PDBotAppearance::Attach`.
- Test hook: `?BotShowcase=1` (with `?Bots=0`) spawns 4 static showcase bots in front of the player (one per archetype, no AI controller) at 150 / 300 / 300 / 420 cm, aims the player camera at the first bot's head, requests a lineup screenshot `Saved/Screenshots/PDBotShowcase.png`, then moves the player 85 cm in front of the first bot for a close-up screenshot `Saved/Screenshots/PDBotShowcaseClose.png` (both via `FScreenshotRequest`, UI hidden) and logs `PDBotShowcase: spawned` and both `PDBotShowcase: screenshot requested` lines. Use `-game -RenderOffscreen -ResX=1280 -ResY=720` for a headless run.

### 18.3 Smoke test
- `Tools/pd_smoke_test.sh` now has 4 runs and 32 checks: main 22 (adds `PDBotAppearance: attached [0-9]+ parts`), match 3, vehicle 3, dev 4 (`?Bots=2?DevTest=1?AutoQuit=16`, log `pd_smoke_dev.log`: `PDDev: SELFTEST PASS`, `PDGameMode: developer mode=1`, AutoQuit exit, no `Error:` lines). All four runs use `-game -RenderOffscreen -ResX=1280 -ResY=720` (no visible game window and no desktop input; the first visible-window showcase run was clicked/closed on the desktop, which fired shots and ended the process).

### 18.4 Review fixes applied by the lead
- Developer mode now also applies to the hidden driver character when the player turns it on while driving or flying (`APDVehicle::GetDriverCharacter()`).
- Unused includes `Components/StaticMeshComponent.h` and `Engine/StaticMesh.h` removed from `PDGameMode.cpp` after the greybox cube removal.
- `InitGame` logs the final developer mode value (`APDGameMode: init done, developer mode=0|1.`).
- Docs aligned with the code (DevTest fires 1.6 s, two showcase screenshots, archetype accents, 126/127 parts, `-RenderOffscreen`).
- Second review, fresh read of the developer mode code and the M32 start weapon change (Dec 30): no functional bug found in the toggle, save/load, damage, ammo, charge, respawn or menu paths. Cleanups applied: removed the extra `RefillAllAmmo()` call in `ApplyDeveloperModeToPlayer` (redundant with `SetInfiniteAmmo(true)`), dropped the unneeded `PlayerChar != nullptr` check there, `SelectWeaponById` now reuses `SelectWeaponSlot`, one file-local constant `PDDevGrenadeLauncherId` replaces two `GL_PD_M32` literals, `PDDev: equipped` logs only on a real switch (one line at start instead of four), removed the unused `PDPause: developer mode hint` log line, and updated the header comments (`IsDeveloperMode`, `ApplyDeveloperModeToPlayer`, `APDPlayerController`).
- Verified by review: `CancelReload` broadcasts `OnReloadStateChanged(false)`, so enabling infinite ammo during a reload clears the HUD RELOADING text; all damage paths go through `UPDHealthComponent` and check `bInvulnerable`; `?DevTest` never saves; the pause menu has 8 rows and wrap-around uses `PDRowCount`.
- Third review, fresh read of the whole commit `22f4fb7` (Dec 30): two bugs found. (a) Tank cannon: the shot traced flat from the barrel at 275 cm above the road (root 70 cm above the road + barrel 205 cm), 99 cm above a standing bot capsule (176 cm), so it missed bots. Fixed: the ray now starts at the hull front at torso height (`PDVehicleTankShotHeight = 95 cm` above the root). (b) Car and tank floated 70 cm above the road: the ground snap added `CastHalfHeight` (70) while the model wheel bottom is at relative Z 0. Fixed: root sits on the road (`GroundZ = ImpactPoint.Z`), `CastHalfHeight` removed, exit fallback uses the vehicle Z. Also fixed: kills count only when the killer is not a bot pawn (`HandleBotDied` calls `ProcessDeadBots(bCountForPlayer)`); the kill ammo refill also reaches the hidden driver via new `APDGameMode::GetPlayerCharacter()`; bots stop moving when the match ends (controller Tick and the strafe / select tasks); a failed vehicle self-test force-exits the player; the vehicle self-test now enters the tank and checks that the cannon hits a standing dummy (step 5, log `self-test tank cannon hit <before> -> <after> health`); showcase bots are removed 0.6 s after the close-up screenshot; `?Bots=N` no longer overwrites the saved menu count. Not built or run in this session: no Unreal Engine in the Linux workspace; the build and `Tools/pd_smoke_test.sh` must be run again on Windows.
- Tank cannon up/down aim (Dec 30, 2026, user request): the cannon keeps the torso-height ray start (`PDVehicleTankShotHeight = 95 cm`, hull front 260 cm) and aims with mouse Y while driving the tank: `APDVehicle::CannonPitch` in degrees (-12 .. +25, `PDVehicleTankPitchMin/Max`). The aim reads the character's own `IA_Look` Enhanced Input action (`APDVehicle::LookAction`, found in the constructor from `/Game/PD/Input/IA_Look.IA_Look` like the character's actions) through `UEnhancedPlayerInput::GetActionValue`: its Y is positive when the mouse moves up (the IMC negates MouseY), it is the same per-frame look delta in degrees that `APDCharacter::Input_Look` adds on foot (`InputPitchScale_DEPRECATED` is 1.0 in UE 5.5), and it is multiplied by `APDPlayerController::GetLookSensitivity()` and flipped by `IsLookYInverted()` the same way. The IMC is added to the local player subsystem in `APDCharacter::PawnClientRestart` and stays active in the tank, so the action value is still evaluated. `FireTankCannon` shoots along `FRotator(CannonPitch, ActorYaw, 0)`, the muzzle flash starts at the barrel center + aim direction x 160 cm, and the log adds `pitch=<deg>`. `UpdateCannonVisual()` rotates the barrel mesh around its rear end in the turret (pivot at relative X 30, Z 205) so the barrel follows the aim; `CannonPitch` is reset to 0 in `BuildVisuals`, after the self-test and in `Fail`. Self-test step 5 fires two shots in the same frame through one local `ShootDummy` lambda (it spawns a dummy, sets `LastTankFireTime = -1000` so the 0.9 s cooldown does not apply, fires and destroys the dummy): a flat shot (0 deg) at a standing dummy 330 cm ahead at torso height (log `PDVehicle: self-test tank cannon hit <before> -> <after> health.`), then a +25 deg shot at a dummy on the raised aim ray 375 cm from the ray start (~600 cm ahead, 253 cm above the road, capsule bottom 166 cm, clearly above the flat line; log `PDVehicle: self-test tank cannon aim hit <before> -> <after> health at pitch 25.`). The open-direction scan checks both the flat 700 cm line and the raised air line (345 cm, stopping 30 cm before the dummy). The self-test fails on either miss. `Tools/pd_smoke_test.sh` adds 2 vehicle checks (`tank cannon flat hit`, `tank cannon aim hit`): 35 checks total (22 main, 3 match, 5 vehicle, 5 dev). README controls and feature text updated.
- Tank cannon aim review (Dec 30, 2026): first pass used `APlayerController::GetInputMouseDelta` with `0.12` deg per unit. Engine source check (UE 5.5 `PlayerInput.cpp`): `GetInputMouseDelta` returns `KeyState->Value`, which is the legacy processed axis value, not raw counts: with the engine `BaseInput.ini` axis config MouseX/MouseY Sensitivity 0.07 and FOV scaling (FOVScale 0.01111 x 85 = 0.94, `bEnableFOVScaling=true` in the engine defaults, smoothing off in `Config/DefaultInput.ini`), 0.12 deg per unit was about 0.008 deg per raw mouse count, far too slow. Sign was correct: raw MouseY is positive when the mouse moves down, and the character mapping negates it so `IA_Look.Y` is positive for mouse up. Fixed: the tank now reads `IA_Look` from Enhanced Input (`GetActionValue`), which bypasses the legacy axis config and matches the on-foot look rate exactly; no extra sign or sensitivity constant is needed (`PDVehicleTankAimPerMouse` removed). Self-test simplified: one `ShootDummy` lambda replaces the two duplicated spawn/fire/measure blocks, the raised dummy position is computed on the aim ray (`ShotRayStart + ShotRaisedDir * 375`) instead of a separate tan() formula, the redundant pitch reset before entering the tank was removed, and the `TestTarget` static was removed (a target now lives only inside the single frame of its shot, so `Fail` cannot leave one behind). Not built or run in this session (no Unreal Engine in the Linux workspace).
- Whole-batch review before the Windows build (Dec 30): fresh read of all uncommitted changes. One latent self-test bug fixed: the `plane lost` guard ran for every step, so a plane destroyed after step 4 failed the tank step 5; it now runs only for steps 2..4. Simplified: showcase bot cleanup moved into `APDGameMode::DestroyShowcaseBots()` (called from `SpawnBotShowcase` and showcase phase 5), and the tank aim comment lost its historical note. No other bug found: the `IA_Look` value stays active in the tank (the character IMC is never removed), the self-test dummy is unregistered at once (`Destroy()` removes collision before the raised shot), the exit fallback Z matches the new root-on-road position, and `?Bots=N` leaves `RequestedBotCount` (and `RestartMatch`) on the saved menu count. Still not compiled or run.
- Windows build and smoke test after the review (Dec 30): `BUILD_EXIT=0`; `Tools/pd_smoke_test.sh 45` 35/35 PASS (main 22, match 3, vehicle 5, dev 5). The first run failed 4 checks and showed two problems from the root-on-road fix plus one script margin: (a) vehicle self-test: the red car stops at the parked `Car_Red_Start` 4.5 m ahead in the spawn lane now that the car sits on the road and its probe is at bumper height (45 cm; it was 115 cm while the car floated); the self-test now moves the test car to the open south alley (`(-3900, -2300, 2)`, facing +X) before the drive (car drove 1335 cm). (b) `ExitVehicleInternal` read `GetSimpleCollisionCylinder` on the hidden driver, which has collision off, so the count returned 0/0 and placed the character at ground + 12 cm with a zero-size fit test; it now reads the capsule component (radius 34, half height 88; exit Z 104..115). (c) the smoke script killed the main run at `DUR + 30` s; after a rebuild the map load took 31 s, so the 45 s AutoQuit never fired; the wait limits are now `DUR + 60`. Vehicle log: `PDVehicle: self-test tank cannon hit 100 -> 20 health.`, `PDVehicle: self-test tank cannon aim hit 100 -> 20 health at pitch 25.`, `PDVehicle: SELFTEST PASS`. Not checked by eye: in-game driving, tank mouse aim and the car/tank height look.

### Verification
- Dec 30 follow-up (M32 Grenade Launcher start weapon): build `BUILD_EXIT=0`; `Tools/pd_smoke_test.sh 45` 33/33 PASS (new check `dev starts with grenade launcher`), dev log: `PDDev: equipped M32 Grenade Launcher.`, `PDDev: test enabled developer mode (health=100 weapon=M32 Grenade Launcher)`, `PDDev: SELFTEST PASS health=90 ammo=30/150 magazine=30 offcheck=100-90 grenade=1`; passive run `?Bots=2?DevMode=1?AutoQuit=9` (offscreen): `PDWeapon equipped M32 Grenade Launcher [17/17] ammo 6/12` (catalog slot 16), `init done, developer mode=1.`, `AutoQuit timer fired`, 0 `Error:` lines. After the second-review cleanups the build, smoke test (33/33 PASS) and both runs above were repeated with the same results, and the passive `?DevMode=1` run logged one `PDDev: equipped M32 Grenade Launcher.` line (was four). Not checked by eye: HUD and first-person view model showing the M32 after a menu toggle (same `EquipWeapon` path as the number keys).
- Build: `BUILD_EXIT=0` (two builds: first skull pass, final skull + review fixes).
- `?BotShowcase=1` run (offscreen, 1280x720): `Saved/Screenshots/PDBotShowcase.png` and `PDBotShowcaseClose.png` saved (1280x720). The lead viewed both: round ivory skull, amber-gold eyes with black pupils in brass rings and dark sockets, brow ridges, cheekbones, teeth rows, forehead brass cog, cap and pipes, ribbed bronze/brass hoses to olive shoulders, dark torso with brass ports. First pass (white over-bright eyes, flat grey box face) was fixed by the second skull pass.
- Dev run: `PDDev: SELFTEST PASS health=90 ammo=30/150 magazine=30 offcheck=100-90`; logs show `PDHealth: invulnerable=1`, `PDWeapon: infinite ammo=1`, `PDEquipment: infinite charges=1`, `PDDev: applied dev=1`, `PDGameMode: developer mode=1`, 500 damage blocked at health 100, ammo held at 30/150 after 1.6 s of fire, then mode off (`invulnerable=0`, `infinite ammo=0`, `infinite charges=0`) and 10 damage drops health 100 -> 90; `AutoQuit timer fired`; 0 `Error:` lines.
- `Tools/pd_smoke_test.sh 45` (offscreen): 32/32 PASS (main 22, match 3, vehicle 3, dev 4), `RESULT: PASS`, 0 `Error:` lines in all four logs (main 2283 lines, match 1349, vehicle 1393, dev 1500).
- Perf run: `?Bots=6?WeaponsTest=1?MOAB=6?AutoQuit=28`, 1920x1080 offscreen, 6 bots x 126-127 parts: PDPerf windows 26 fps (avg 38.1-38.7 ms, max 43-274 ms on the first window), 0 `Error:` lines. Previous look: 25-28 fps at 1920x1080 windowed, so no measurable drop from the bot look.
- Setting load path: with `[PD.Game] DeveloperMode=True` added by hand to `Saved/Config/WindowsEditor/GameUserSettings.ini`, a run without URL options logged `APDGameMode: init done, developer mode=1.` and `PDDev: applied dev=1 ... (invulnerable=1 infiniteAmmo=1)`; the file was restored afterwards (no `[PD.Game]` section left).
- Live window runs (desktop capture, `?DevMode=1`): HUD showed the amber `DEV MODE: UNLIMITED AMMO + NO DEATH` badge, `HP 100/100`, `G FRAG xINF Q STICKY xINF`, reserve `/ INF`; Esc opened the pause overlay with rows Resume, Mouse Sensitivity: 1.0, Invert Y: Off, Bots (next match): 1, Difficulty: Normal, Developer Mode: On, Restart Match, Quit Game and the footer hints; `PDPause: menu opened`/`menu closed` logged. Window-scoped key presses with `computer_run_steps`/`computer_press_key` need `delivery_mode: "foreground"` for the game (background PostMessage does not reach it).
- Not verified by hand: toggling the `Developer Mode` row with Left/Right (desktop activity on the computer closed the test menu twice; the `SetDeveloperMode` write path, `GConfig->SetBool` + `Flush`, is the same pattern as Difficulty/BotCount and was checked by code review only), switching developer mode while driving or flying, and the look of the badge on the end screen.

## 19. All Ten Follow-Up Ideas (Dec 30, 2026)

### 19.1 What was built
1. **60 FPS**: measured offscreen 1280x720 with 4 bots: 36 fps (avg 27.5 ms). 640x360 gave 90 fps and 0 bots at 720p gave 36 fps, so the game was pixel-bound (not CPU/bot-bound). `sg.ShadowQuality 0` (35 fps) and `r.BloomQuality 0` (33 fps) changed nothing; `r.AntiAliasingMethod 1` (FXAA instead of the default TSR) gave 86 fps. Added `[/Script/Engine.RendererSettings] r.AntiAliasingMethod=1` to `Config/DefaultEngine.ini`. After the change: 95-98 fps idle in the main smoke run (`PDPerf` 5 s windows), 81-82 fps during the heavy FX/MOAB part.
2. **Explosions hurt vehicles**: `APDGameMode::DamageVehiclesInRadius(Origin, Radius, Damage, Causer)` calls `UGameplayStatics::ApplyDamage` on each `APDVehicle` in range (linear falloff), so it goes through `APDVehicle::TakeDamage`/`ApplyVehicleDamage`. Called from `PDBullet.cpp` (explosive rounds, 75% of `ExplosionDamage`), `PDThrowable.cpp` (frag / sticky, 75% of `BaseDamage`, causer = throwable), `PDMOAB.cpp` (75% of `MOABBlastDamage`), and the tank cannon blast (`PDVehicle.cpp`, 260 cm / 35 / causer = tank). Every site also calls `NotifyDestruction(props, vehicles)`. Logs: `PDBullet: explosive hit ... vehicles=%d`, `PDThrowable: ... destroyedProps=%d damagedVehicles=%d`, `PDMOAB: %d vehicles damaged in blast.`
3. **Tank cannon feedback**: `PDVehicle.cpp` logs `blastBots=/blastVehicles=/blastProps=`; `ShowVehicleHitMarker`; HUD cannon reticle (circle, pitch tick, `CANNON %+d deg LMB FIRE`) from `GetCannonPitch()`.
4. **Bots vs driven vehicles**: `APDVehicle::DestroyVehicle` hurts the driver for 40 (`PDVehicleWreckDriverDamage`); `BTTask_PDFireAtTarget` fails on a hidden target (the hidden character in a vehicle), aims +55 cm above a vehicle root and bots still target the vehicle pawn (it is the possessed, visible pawn).
5. **Survival**: `EPDGameModeType { KillTarget, Survival }`, saved `[PD.Game] GameMode`, URL `?Mode=0|1`. In Survival: no per-slot respawn, your death ends the match (`EndMatch`), all slots dead + counted -> 3 s timer -> `StartNextSurvivalWave` (wave++, all slots respawn). Logs: `survival wave %d cleared, next wave in 3.0s.`, `survival wave %d started (%d bots).`, EndMatch adds `mode=... wave=... score=...`, `newbest=`.
6. **Cover / flank / Rusher**: `GetFlankSide()` (+1/-1 from the controller's unique id); select-strafe-point samples the ring on the bot's flank side and prefers points with no `PDChannels::WeaponTrace` line of sight from the target's eye (+60) to the candidate (+100), fallback = first valid flank point. Archetype index 4 = Rusher (`MeleeDamage 12 * DamageMult`, `MeleeInterval 0.8 * PauseMult`, range 200, speed 440, no shots): `IsMelee()` makes both strafe tasks fail and the fire task succeed without firing; `UpdateMelee` in `Tick` takes the player pawn (or the driven vehicle) as target directly (no sight needed), steers with `StartDirectMove`, falls back to `MoveToLocation` when blocked, and applies `ApplyDirectDamage(12)` (x2 to a vehicle) every 0.8 s at <= 200 cm. Log: `PDBotAIController: %s melee hit on %s for %.0f.`
7. **Mouse pause menu, FOV, volume**: 12 rows (Resume, Sensitivity, InvertY, FOV 70-120 step 5, Volume 0-100% step 10, GameMode, Bots, Difficulty, DeveloperMode, Stats, Restart, Quit), shared layout `APDPlayerController::GetPauseMenuRowRect`, left click in `InputKey` (`GetMousePosition`), cursor + `FInputModeGameAndUI`, FOV saved `[PD.Input] FieldOfView` and `PDFOV`, volume via `FAudioDevice::SetTransientPrimaryVolume` (not saved).
8. **Score / combos / stats**: kills 100, props 10, vehicles 250, combo up to x10 when destroying within 3 s (multiplies prop/vehicle points). End screen: mode title, kills, time, score, bests, props/vehicles destroyed (`PropsDestroyed`, `VehiclesDestroyed` saved). `GetStatsLines` + stats page overlay; per-difficulty arrays `BestKills/Time/Wave/ScoreByDifficulty[3]` with legacy migration into the Normal slot.
9. **Smoke checks** (35 -> 51): vehicle run adds `car exit height ok` and `tank blast hurts car` (the self-test parks the test car 190 cm beside the flat dummy: 200 -> 177 health); new runs: showcase (4 checks), survival (4), RestartTest (3), melee Rusher (3).
10. **Docs**: this section and `README.md`.

### 19.2 Verification (Dec 30, 2026)
- Build: `BUILD_EXIT=0` (two builds; second after the melee targeting fix). First link failed with `LNK1104` because the earlier live game still held the DLL; closed it with `taskkill //IM UnrealEditor-Cmd.exe //F`.
- `bash Tools/pd_smoke_test.sh 45`: 51/51 PASS (`RESULT: PASS`), 8 runs: main 57 s, match 23 s, vehicle 27 s, dev 29 s, showcase 25 s, survival 27 s, restart 22 s, melee 31 s.
- Log evidence: `PDVehicle: self-test car exit height ok (Z=104).`, `PDVehicle: self-test tank blast hurt the car 200 -> 177 health.`, `PDVehicle: SELFTEST PASS`; `PDGameMode: survival wave 1 cleared, next wave in 3.0s.` -> `survival wave 2 started (1 bots).`; `RestartTest ok bots=4.`; `PDBotShowcase: showcase bots removed.`; `PDBotAIController_4 archetype 4 (Rusher) dmg=12 shots=1 interval=0.80 range=200 speed=440` (run `?Bots=6?AutoQuit=25`: 22 melee hits of 12 on `BP_PDPlayer_C_0`, first hit 8.2 s after start).
- Perf: see 19.1 item 1.
- Not verified by eye (no desktop view in this round): the new pause menu rows / mouse click / stats page layout, the FOV and volume sliders, the tank reticle and vehicle hit marker on the HUD, the Survival end screen, the score/combo HUD text, cover/flank position quality, and bot aiming at a driven vehicle. Code paths compile and the server-side logic is covered by the logs above.

## 20. UI Screenshot Test and Visual Verification (Dec 30, 2026)

### 20.1 Added
- `?UITest=1` (GameMode `UpdateUITest`, `APDPlayerController::OpenPauseMenuForTest/OpenStatsPageForTest/ClosePauseMenuForTest`): requests screenshots with UI (`FScreenshotRequest::RequestScreenshot(path, true, false)`) of the HUD, the pause menu, the stats page and the end screen (`Saved/Screenshots/PDUIHud.png`, `PDUIMenu.png`, `PDUIStats.png`, `PDUIEnd.png`), then calls `EndMatch()`. The GameMode sets `SetTickableWhenPaused(true)` for this hook so the sequence keeps running while the pause menu pauses the game. Logs `PDUITest: stats page open.`, `PDUITest: screenshot requested ...`, `PDUITest: done.`
- `?VehicleTest=1` now also saves `Saved/Screenshots/PDVehicleTank.png` (while the player drives the tank) and `PDVehicleBlast.png` (right after the flat shot and its blast on the test car).
- Smoke run 9 (`?Bots=1?Mode=1?KillTest=1?UITest=1?AutoQuit=16`): checks `ui stats page open`, `ui test done`, `survival end screen` (`PDGameMode: match ended mode=survival`), AutoQuit exit, no errors (56 checks total).
- **Bug found and fixed**: the stats page was drawn on top of the pause menu rows (title, rows and footer stayed visible under the stats lines). `PDHUDWidget.cpp` now draws the stats page instead of the menu rows (`if (IsStatsPageOpen()) {...} else {title + rows + hint}`).

### 20.2 Verified
- Build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 56/56 PASS (`RESULT: PASS`), 9 runs.
- Viewed the screenshots (PIL downscale, `read_files`):
  - `PDUIHud.png`: HUD shows `KILLS 0 WAVE 1 SCORE 0 TIME 0:01` (Survival wave and score in the kills line).
  - `PDUIMenu.png`: 12 rows, highlighted `> Resume <`, footer hint. (Viewed from the first UI test run, before the live-test values FOV 95 / Volume 90% were restored to the defaults in the settings file. After the stats page fix the UI test was run again; only the new `PDUIStats.png` was viewed, not the new menu shot.)
  - `PDUIStats.png` (after the fix): `STATS`, `Matches 18  Total kills 94`, `Props destroyed 0  Vehicles destroyed 0`, Easy / Normal / Hard lines with best kills / time / best wave / best score, `Press any key to return`; no menu text under it.
  - `PDUIEnd.png`: `SURVIVAL OVER`, `Wave 1  Kills 1`, `Score 100  Time 0:06`, `NEW BEST!`, `Best wave 1`, `Best score 100  Total kills 94`, `Press R to restart`.
  - `PDVehicleTank.png`: tank reticle drawn around the crosshair with pitch tick above and `CANNON +0 deg LMB FIRE`.
  - `PDVehicleBlast.png` (zoomed centre): white diagonal strokes of the hit marker around the crosshair; HUD shows `SCORE 390`.
- Live windowed run (`?Bots=3?AutoQuit=200`, 1600x900 window) with foreground key input: Esc opened the pause menu (`PDPause: menu opened`), 3 x Down highlighted Field of View, Right changed it (`PDInput: FieldOfView=95`, row shows `> Field of View: 95 <`), Down + Left changed volume (`PDInput: Volume=0.90`, row later showed `Volume: 90%`).
- Not confirmed: in the live window the pause menu closed by itself about 2 s after opening (3 times, `PDPause: menu closed`); the desktop was in active use during the test and the offscreen UI test kept the menu open while paused, so the cause is not known. Mouse-click handling on the windows was exercised but the click landed while the menu was already closed, so a real mouse click on a row is still not verified by hand.
- Not verified by hand: bot shooting at / melee hitting a driven vehicle, cover-point quality, and the FOV change seen on screen (the console/row change is logged and saved).

## 21. Bots vs Driven Vehicle, Cover Log and Pause Menu Auto-Close Cause (Dec 30, 2026)

### 21.1 Added
- **Vehicle self-test steps 6 and 7** (`PDVehicle.cpp`, `TickSelfTest`): after the 2 s car drive the car stays in normal drive mode (`bTestInput = false`) and the player keeps driving it.
  - Step 6 spawns a Rusher bot (archetype 4) on the first free side spot beside the car (`GetSimpleCollisionCylinder` radius + 45, clamped 110..190 cm, capsule overlap test on ECC_Pawn); the car must lose health within 4 s. Log: `PDVehicle: self-test melee bot hurt the driven car %.0f -> %.0f health.`
  - Step 7 spawns a Rifle bot (archetype 0) 480 cm from the car on the first side with a free capsule spot and a clear `PDChannels::WeaponTrace` line to the car (ignoring the car and the hidden player character); the car must lose health within 8 s. Log: `PDVehicle: self-test shooter bot hurt the driven car %.0f -> %.0f health.` Then the car is exited and the exit height is checked (same log as before). Self-test timeout raised 30 -> 45 s.
  - `APDGameMode::SpawnBotAtTransform` moved from private to public so the self-test can use it. Test bots are destroyed right after their check and are not part of `BotSlots`.
- **Cover point log**: `BTTask_PDSelectStrafePoint` now logs the chosen point with `kind=cover` (no line of sight from the target), `kind=flank` (first valid flank point, no cover found) or `kind=geometric` (ring fallback without navmesh).
- **Pause menu diagnostics** (`PDPlayerController.cpp`): `PDPause: click at (%.0f,%.0f) viewport %dx%d.`, `PDPause: activate row %d (%s).`, `PDPause: Escape close.`
- Smoke test: 2 new vehicle checks (`melee bot hurts driven car`, `shooter bot hurts driven car`), 58 checks total.

### 21.2 Verified (Dec 30, 2026)
- Build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 58/58 PASS (`RESULT: PASS`).
- Vehicle self-test log (`?Bots=0?VehicleTest=1?AutoQuit=45`): `PDBotAIController_0 melee hit on vehicle PDVehicle_0 for 24.`, `melee bot hurt the driven car 200 -> 176 health.`, `shooter bot hurt the driven car 176 -> 168 health.`, `car exit height ok (Z=104).`, then plane, tank, blast, aim, `SELFTEST PASS`.
- Cover run (`?Bots=4?AutoQuit=22`): 5 strafe points chosen, `kind=cover` 5, `kind=flank` 0, `kind=geometric` 0, `found no reachable or clear strafe point` 0.
- **Pause menu auto-close cause (found, not a game bug)**: the game window launched in the foreground and covered the desktop. With the menu open the log showed `PDPause: click at (759,124)` (above all rows, ignored, menu stayed open) and 1.7 s later `PDPause: click at (809,226)` -> `PDPause: activate row 0 (Resume).` -> `PDPause: menu closed`. A click at game y=226 is inside row 0 (214.7..248). So real mouse clicks on the foreground game window closed the menu; the code closes the menu only on Escape or on activating an action row.
- Real mouse click on the pause menu verified by the same log lines (row 0 Resume, and an above-rows click ignored). Click on a value row half (left/right changes a value) was not seen by hand: an attempted click landed on row 0 because the tool maps click pixels from its last capture frame; value changes were verified with the keyboard instead.
- Not verified by hand: bot shooting at a driven plane/tank (the same `APDVehicle` path is used), cover quality after destruction changes the navmesh.

### 21.3 Code review fixes (Dec 30, 2026)
- **Vehicle score counted hits, not destroyed vehicles**: blasts (bullet, throwable, MOAB, tank) passed the hit count of `DamageVehiclesInRadius` to `NotifyDestruction`, so each hit gave 250 points and added to `VehiclesDestroyedTotal`, and a vehicle destroyed by a blast scored again in `DestroyVehicle`. Blast callers now pass `0` vehicles; `DestroyVehicle` is the only place that reports a destroyed vehicle.
- **Restart from the pause menu left the cursor visible**: `APDPlayerController::RestartMatch` cleared the menu flag by hand and did not reset the mouse cursor, the stats page or the `GameAndUI` input mode (new with the clickable menu). It now calls `ClosePauseMenu()`.
- README: corrected the text (score is on the HUD, combo is not drawn; `[PD.Input]` keys are `MouseSensitivity`, `InvertLookY`, `FieldOfView`, `Volume`).
- Checked, no change needed: `Slot.bCountedDead` is set before the `bCountForPlayer` test, so Survival waves clear on bot-caused kills; Survival restart resets wave, score and player; `NotifyDestruction` ignores calls after the match ended.
- Build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 58/58 PASS.

## 22. Next improvements round (Dec 30, 2026)

Ten ranked ideas were implemented in one round.

1. **Health pickups** (`Combat/PDHealthPickup.h/.cpp`): every player kill spawns a green pickup where the bot fell (GameMode `SpawnHealthPickup`, max 6 alive, ground line trace down 400 cm, 25 s lifetime, 120 cm collect radius, heals 40 HP with `Heal`, ignored at full health, log `PDGameMode: health pickup spawned ...`, `PDHealthPickup: healed player X -> Y.`). Health regeneration (5 s delay, 20/s) already existed in `UPDHealthComponent`. Pickups are destroyed by `RestartMatch`.
2. **Survival wave scaling** (`StartNextSurvivalWave`): wave bots = `clamp(TestBotCount + wave - 1, 1, 8)`; archetype = `(index + wave - 1) % 5`; each bot spawns at a random `Bot` start from `BotSpawnPool` (prefers points the player cannot see: `IsLocationHiddenFromPlayer` line trace on `PDChannels::WeaponTrace` and at least 700 cm away), with a 140 cm random offset. Log `PDGameMode: survival wave %d started (%d bots).` unchanged in form.
3. **HUD combo and score popups**: `GetComboTimeRemaining()` (3 s window) and `GetScorePopups()` (`FPDScorePopup`: points, world location, time; max 10, 1.2 s). Popups are added by `NotifyDestruction` (now takes a `Location`), player kills (+100 at the bot) and drawn projected to screen in `NativePaint`. `COMBO xN` with a bar shows when the combo is x2 or more.
4. **Video settings rows**: `Render Scale` 50-100% step 10 (`r.ScreenPercentage`) and `FPS Limit` Off/30/60/90/120/144/240 (`t.MaxFPS`), saved in `[PD.Video]` (`RenderScale`, `FPSLimit`) in `GameUserSettings.ini`. Pause menu now has 15 rows (`PDRowCount = 15`, `PauseMenuRowCount = 15`).
5. **Alert audio cues**: `EPDAudioCue` adds `LowHealth`, `WaveStart`, `WaveClear`, `Pickup` (reuse `SC_HeadshotChime` and `SC_Reload` at other pitches) and `PlayCue2D`. Low health beep: `RefreshTimedHUD` when health < 35% (retrigger guard 1.0 s). Wave start/clear: GameMode `PlayPlayerCue2D`. Pickup: `APDHealthPickup`.
6. **Spawn safety**: slot bots get 0.5 s invulnerability after spawn (`SpawnBotAtTransform(..., bGiveSpawnProtection = true)`; protected flag is off for self-test dummies), and non-survival respawns (`RespawnBotSlot`) pick a random `Bot` start the player cannot see.
7. **Key rebinding** (`Controls` pause menu row): 8 bindings - Vehicle F, MOAB B, Frag G, Sticky Q, Prone Z, Dive C, Slide LeftCtrl, Reload R. Saved in `[PD.Input]` as `Key_Vehicle`, `Key_MOAB`, `Key_Frag`, `Key_Sticky`, `Key_Prone`, `Key_Dive`, `Key_Slide`, `Key_Reload`. Vehicle and MOAB are polled keys read from the controller (`GetVehicleKey`, `GetMOABKey`); the other six are Enhanced Input actions remapped in `APDCharacter::RebindInputKey` (UnmapKey/MapKey on the default mapping context, then remove/add the context). New key already in use swaps the two actions. Controls page: Up/Down select, Enter capture, next key binds (Esc cancels), Esc back.
8. **End-screen stats and lifetime totals**: `UPDHealthComponent::ApplyDamageInternal` reports player damage taken and bot damage dealt (causer = player character or player-driven vehicle) to the game mode; `UPDWeaponComponent::FireShot` calls `NotifyPlayerShot`; `APDBullet::HandleHit` calls `NotifyPlayerShotHit` when a player bullet hits a pawn. End screen rows: `Accuracy %d%%  Damage dealt  Damage taken`, `Props destroyed  Vehicles destroyed`. `PDGameSave` adds `TotalScore`, `TotalDamageTaken`; stats page adds the `Total score ... Damage taken` line. End-of-match log adds `accuracy= dealt= taken= props= vehicles=`.
9. **Review self-test `?ReviewTest=1`**: menu restart (menu, stats page, cursor, pause must be closed), vehicle blast scoring (250 once, second blast 0), key rebind Reload R -> T -> R, controls page open/close with screenshot `Saved/Screenshots/PDUIControls.png`. Logs `PDReview: SELFTEST PASS` or `PDReview: SELFTEST FAIL: ...`, then `PDReview: test done`. `StartPlay` sets `SetTickableWhenPaused(true)` for `UITest` and `ReviewTest` (the review test keeps running while the pause menu is open).
10. **Control hint line**: HUD draws `PDController->GetControlHintLine()` (current keys, F/B/G/Q/Z/C) in a dark box at the bottom centre for the first 12 s of a match while playing and alive.

### 22.1 Smoke test additions (65 checks)
- Main run: `health pickup spawned`. Survival run: `survival wave 2 scales to 2 bots` (`survival wave 2 started (2 bots)`).
- New review run (`?Bots=2?Mode=0?ReviewTest=1?AutoQuit=10`): review selftest pass, review test done, review key rebind (`PDCharacter: rebound action Reload from R to T`), review run exits by AutoQuit, review run no errors.

### 22.2 Verified (Dec 30, 2026)
- Build `BUILD_EXIT=0`. `bash Tools/pd_smoke_test.sh 45`: 65/65 PASS on the build before the review-test wait/screenshot step; after that test-only change the review run was rerun directly (`PDReview: SELFTEST PASS menu=1 score=1 rebind=1 controls=1`, `AutoQuit timer fired`, 0 errors) and the full smoke test was rerun on the final build.
- Screenshots viewed: `PDUIMenu.png` (15 rows fit), `PDUIHud.png` (control hint line with current keys), `PDUIEnd.png` (accuracy / damage dealt / damage taken / props / vehicles rows), `PDUIControls.png` (controls page, 8 bindings, selected row highlighted).
- Not checked by hand: combo label and floating popups in motion, health pickup model and heal in play, low-health / wave / pickup sounds, Render Scale and FPS Limit effect on frame rate, a custom key binding used in play (only Reload R -> T -> R in the review test).

### 22.3 Review fixes and final check (Dec 30, 2026)
- **Random bot spawns spawned 100 cm too high**: `BotSpawnPool` transforms already included `BotSpawnZOffset`, and `PickBotSpawnTransform` added it again. Removed the extra add.
- **Score popups and combo bar did not animate**: the HUD repaints only when its refresh signature changes, so popups froze and then vanished. The 0.05 s repaint timer (`DamageArcTimerHandle` / `UpdateDamageArcs`) now also runs while a score popup or a combo bar (`GetComboCount() >= 2`) is visible and clears when none is left (`RefreshTimedHUD` starts it when needed).
- **HUD control hint line**: it showed a fixed `CTRL` for Slide. `GetControlHintLine` now uses the current Slide key.
- **Duplicate key mapping on a new pawn**: the input mapping context is a shared asset, so `ApplyKeyBindingsToPawn` on a respawned pawn could map a saved key a second time. `APDCharacter::RebindInputKey` now checks `GetMappings()` and skips `MapKey` when the action already has that key.
- **Health pickup healed on the end screen**: `APDHealthPickup::Tick` now returns when the match phase is not Playing.
- **Cleanup**: removed the unreachable `default` in `UpdateReviewTest`, the duplicate popup lifetime (now `APDGameMode::ScorePopupLifetime`, used by the HUD too), the unused `bPreferHiddenFromPlayer` parameter of `PickBotSpawnTransform`, the `BotSpawnPool.Num() > 1` branch (an empty pool now returns the fallback facing the player), the per-frame `ActivePickups` cleanup in `APDGameMode::Tick` (the cleanup in `SpawnHealthPickup` keeps the list capped), the redundant HUD variable `bFlashActiveForSignature`, and the redundant `PlayerChar->IsDead()` check in the pickup. `NotifyDestruction` now requires a location (no default argument). Corrected the inverted doc comment on `IsLocationHiddenFromPlayer`.
- **Checked, no change needed**: rebind swap order (each action ends with one key), accuracy shot / hit hooks (`FireShot` runs once per shot for semi-auto, burst and auto; only player-controlled pawns count), review test restart, vehicle score, rebind and controls checks.
- **Final check (Dec 30, 2026)**: build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 65/65 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`; review log `PDReview: SELFTEST PASS menu=1 score=1 rebind=1 controls=1`, `PDReview: test done`, 0 errors.
- Not checked by hand: smooth on-screen motion of score popups and the combo bar after the repaint fix, and a saved key binding applied to a respawned player pawn.

## 23. Night Maps and Bot Visual Damage (Dec 30, 2026)

### 23.1 What was built

1. **Bot visual damage** (`Combat/PDBotAppearance.h/.cpp`): `Attach` now binds `UPDHealthComponent::OnDamaged` and collects the flat-shape part MIDs (parent = `/Engine/BasicShapes/BasicShapeMaterial`) with their base colors (`SetupDamage`). On damage (`HandleOwnerDamaged`): hit flash (part color lerp to (1, 0.78, 0.6) at 85% mix, 0.26 s), body flinch (tilt of `VisualRoot` around the capsule centre, 7 deg max, `FInterpTo` speed 10, clamped to 1.5x), scorch (`1 - healthPercent * 0.55` multiplies every part color, so the bot darkens as health drops) and one impact mark (`AddImpactMark`). Max 10 marks per bot (round-robin reuse). Each mark is a flattened engine Sphere (3.5 cm thick, 9-12 cm disc) with an additive FX material (`FPDFX::MakeFXMID(..., true, (1.0, 0.30, 0.06), 2.2, 1)`), attached to `VisualRoot`, placed on the chest plates / backpack / torso side that faces `SourceLocation` (front x = 13.6, rear x = -17.6, sides y = +-15.6, height 4..40 local, yaw jitter +-42 deg). First version used a pale lit material on a 22 cm radius and was invisible: the chest faces away from the moon light and the marks floated off the torso surface. Verbose log `PDBotAppearance: hit visual on %s (damage %.0f, marks=%d, lethal=%d).`
2. **Showcase damage test** (`PDGameMode.cpp`, `UpdateBotShowcase` phases 5..7): aims the camera at the chest (z +35), applies 3 x 25 damage (`ApplyDirectDamage`) to showcase bot 0 (health 100 -> 25), logs `PDBotShowcase: damaged bot 0 (health 25 / 100).`, requests `Saved/Screenshots/PDBotDamage.png` 0.03 s later, then removes the bots.
3. **Map row and map switch** (`PDPlayerController.h/.cpp`): pause menu has 16 rows (`PDRowMap = 8`, rows after it shifted); new row `Map (next match): Battle Street / Manhattan Night / Harbor Night`, saved as int `[PD.Game] Map`. `RestartMatch` compares the selected asset name with `World->GetMapName()` (`EndsWith`) and calls `UGameplayStatics::OpenLevel(this, FName("/Game/PD/Maps/<Name>"), true, TravelOptions)` when it differs, logging `PDMatch: loading map %s (was %s).`; otherwise the old in-place restart runs. Test helpers: `LoadMapSelection`, `SaveMapSelection`, `RestartWithMapForTest` (sets the index without saving, logs `PDMapTest: ...` and calls the private `RestartMatch`), plus `WrapMapIndex` to wrap indices into range.
4. **Night maps** (`Tools/pd_nightmaps.py`, run with the editor closed; report in `%TEMP%\pd_nightmaps_out.txt`): creates materials `M_N_*` (flat colors: tower stone/dark/glass/brick, taxi yellow, night metal, sign dark, awnings, steam white, bridge stone/steel, harbor wood, dark concrete) and `M_NE_*` (emissive from `/Game/PD/Materials/M_PD_Surface`: lit warm/cool windows, neon pink/cyan/amber/red, head/tail lights, red beacon), reuses 27 existing materials.
   - `PD_ManhattanNight` (1350 actors): 9000 x 7000 footprint, one-way avenue with two cross streets (zebra crossings, stop lines, lane marks, puddles, manholes), 16 towers (8-20 floors) on both sides with lit/dark window grids, storefronts, awnings, neon signs and blade signs, water towers, roof units, antennas and red beacons; a neon billboard plaza at the east end; taxis, bus, truck, van, pickup, SUV, sedan; containers, barriers, sandbags, crates, barrels, dumpsters, newsstands, hydrants, trash bags, subway entrance, steam vents, 8 street lamps with warm point lights, 2 traffic lights.
   - `PD_HarborNight` (911 actors): promenade and street, river south of a `Block_Seawall` with railing posts, 10 brick waterfront buildings, 11-tower skyline backdrop across the water (enduring bodies + glowing floor bands + red beacons), a bridge on the east side (stone towers, steel deck, cable lights), dockside crane with warning beacon, containers, benches, crates, barrels, dumpsters, 10 lamps, neon diner and warehouse signs, 3 vehicles types incl. taxi and bus.
   - Night lighting on both: weak bluish `Moon` DirectionalLight (0.55, `atmosphere_sun_light` off, shadows), shadowless bluish `CityGlow` DirectionalLight (0.5), dark `ExponentialHeightFog` (density 0.005-0.006), unbound `PostProcessVolume` (auto exposure bias -0.35, bloom 0.65, AO 0.85, contrast 1.06, saturation 1.02, blue gain, vignette 0.42, film grain 0.15, sharpen 0.45). Ground, water, `Block_` tower bodies/parapets, boundary walls and skyline bodies carry `PDEnduring`, so a MOAB does not erase them; windows, signs and props stay `PDDestructible`; vehicles also carry `PDVehicle`.
   - Player start (-3900, -200, 100) on Manhattan and (-3900, 200, 100) on Harbor with the drivable vehicle spawn area kept clear; 8 `Bot` starts per map (hidden from the player start); `NavMeshBoundsVolume` scaled to 4500 x 3500 and 4500 x 1700; World Settings GameMode = `PDGameMode`.
5. **`?MapTest=1` hook** (`PDGameMode.cpp`): after 2.5 s selects map index 1 with travel options `AutoQuit=6` and calls the restart path; logs `PDMapTest: map selection 1 (Manhattan Night), restart requested.`. `InitGame` log now includes the map name (`APDGameMode: init done, map=%s, developer mode=%d.`).
6. **Smoke test** (`Tools/pd_smoke_test.sh`): now 11 runs, 72 checks (+2 showcase: `PDBotAppearance: hit visual on `, `PDBotShowcase: damage screenshot requested`; +5 map run: map selection log, `PDMatch: loading map PD_ManhattanNight`, `APDGameMode: init done, map=PD_ManhattanNight`, exits by AutoQuit, no errors).

### 23.2 Verified (Dec 30, 2026)

- Map commandlet: `STATUS SAVED` for both maps, `existing materials in use: 27/27`, no material or script errors; nav bounds 4500 x 3500 (Manhattan) and 4500 x 1700 (Harbor).
- Build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 72/72 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`.
- Direct showcase run on `PD_ManhattanNight`: three hits logged `PDBotAppearance: hit visual on PDCharacter_0 (damage 25, marks=1..3, lethal=0)`, `PDBotShowcase: damaged bot 0 (health 25 / 100)`, damage screenshot requested, 0 errors.
- Direct map test run: `PDMapTest: map selection 1 (Manhattan Night), restart requested.`, `PDMatch: loading map PD_ManhattanNight (was PD_BattleMap).`, `LoadMap: /Game/PD/Maps/PD_ManhattanNight?AutoQuit=6`, `APDGameMode: init done, map=PD_ManhattanNight`, `AutoQuit timer fired`, 0 errors.
- Screenshots viewed: Manhattan showcase, close-up and damage (tall night towers with lit windows and neon signs, taxis, containers; damage shot shows the scorched chest with three glowing ember marks); Harbor showcase and damage (promenade, brick warehouse fronts, lit skyline bands); `PDUIMenu.png` (16 rows fit, `Map (next match): Battle Street` visible); `PDBotDamage.png` on BattleMap.
- Debug notes: marks were invisible at first because (a) the lit pale material sits in shadow on the chest side, (b) marks at fixed radius floated off the torso box, (c) the showcase camera looked at the skull so chest marks were below the frame. Fixed with the additive ember material, surface projection on the chest/backpack box, and the chest aim for the damage shot.
- Not checked by hand: a full match on each new map (bot pathing around the new cover, MOAB on the new maps, frame rate with 8 bots), changing the map with the mouse in the pause menu and the saved `[PD.Game] Map` value across sessions (the switch uses the same `RestartMatch` path that `?MapTest=1` logs), the hit flash / scorch / marks in live firefights (only the scripted showcase hits were seen), and marks on bots hit from the side or back.

### 23.3 Review cleanup and final check (Dec 30, 2026)

- **C++ cleanup**: moved `UpdateMapTest` below `UpdateReviewTest` (the review test comment had ended up above the map test). Replaced four map test hooks (`SetMapSelectionForTest`, `GetMapSelectionIndexForTest`, `GetMapSelectionLabelForTest`, `RestartWithSelectedMapForTest`) with one `RestartWithMapForTest(Index, TravelOptions)` that sets the index without saving, logs `PDMapTest: ...` and calls `RestartMatch`; added `WrapMapIndex` for the three index wraps; map test state is `bMapTestEnabled` / `bMapTestDone` / `MapTestTime`. `PDBotAppearance.cpp`: removed a redundant `%` on the mark reuse index, a redundant `PDBotFlashSeconds > 0` guard and an extra alpha write (the scorched color keeps alpha 1 before the lerp).
- **Generator cleanup** (`Tools/pd_nightmaps.py`): cut the window sill and shop frame boxes (`tower`: Manhattan buildings 1321 -> 806 actors, Harbor 476 -> 327), removed unused materials `M_N_DarkConcrete` and `M_N_HarborWood` (assets deleted), trimmed `TEX_MATS` from 37 to the 27 names the script uses, removed the unused `blade_sign` tower parameter, the `cyl` pitch parameter, the `Plane` mesh load and the world-settings actor search (`get_editor_world().get_world_settings()`); lighting defaults now match the values both maps used.
- **Placement edge cases fixed**: sidewalk props now start at z = 15 (sidewalk top) instead of 0.15 (Manhattan sandbags, barrels, dumpsters; street lamps and traffic-light poles on both maps). Moved props that stood in cross-street gaps or on the road with sidewalk height onto sidewalk segments: Newsstand_S, Hydrant_N2, Crates_N_Mid, one trash bag, two lamps (`-1350,-700` and `700,700`) and two traffic lights (`+-1560`) on Manhattan; Crates_East, one barrel, Container_Blue2 and one trash bag on Harbor. Harbor containers moved fully onto the promenade (y = -1200); crane legs and Manhattan bollards (y = +-530) start at road level. Bot starts moved off props: Manhattan `(-2400, 760)` -> `(-2750, 760)` and plaza `(4000, +-400)` -> `(3900, +-320)`; Manhattan sidewalk barrels moved clear of the bot start and the newsstand.
- **Final check (Dec 30, 2026)**: generator `STATUS SAVED` for both maps (Manhattan 1350 actors, Harbor 911 actors), `existing materials in use: 27/27`, 0 script errors; build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 72/72 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`; direct showcase runs on Manhattan and Harbor: 3 hits logged, damage screenshot requested, 0 errors. Screenshots viewed after the cleanup: Manhattan and Harbor showcase and Manhattan damage (towers, lit windows and neon look the same as before; the three ember marks are orange on the chest).
- Not checked by hand (same as 23.2): a full match on each new map, mouse map change and the saved `[PD.Game] Map` value across restarts, hit visuals in live fights, marks from side or back hits.

## 24. Realistic Weapon Sounds and Damage Model (Dec 31, 2026)

### 24.1 What was built

1. **Per-class gunfire sounds** (`Tools/pd_audio.py`, `Tools/pd_audio_import.py`, `Audio/PDAudioManagerComponent.*`, `Weapons/PDWeaponCatalog.cpp`, `Weapons/PDWeaponTypes.h`, `PDCoreTypes.h`):
   - New `EPDWeaponSoundClass` enum (Pistol, Magnum, SMG, Shotgun, Rifle, LMG, Sniper, Launcher) and `FPDWeaponConfig::SoundClass` set per weapon: pistol = M9, Glock 18; magnum = Desert Eagle, .357 Revolver; SMG = MP5, Vector, P90; shotgun = M870, AA-12; rifle = M4A1, AKM, M16A4, Mk14; LMG = M249; sniper = AWM; launcher = RPG-7, M32.
   - `gunshot(profile)` in `Tools/pd_audio.py` renders a layered shot: zero-phase FFT band-limited noise (supersonic crack, muzzle blast), falling-sine pressure boom, delayed mechanical action clack, and outdoor slap-back echoes (delayed low-passed noise that gets duller and quieter) with soft tanh saturation. Profiles per class: SMG short and dry (0.36 s), pistol 0.42 s, rifle 0.58 s, magnum 0.62 s, LMG 0.68 s, launcher 0.82 s (no crack, slow-attack exhaust whoosh), shotgun 0.86 s (pump clacks at 0.30/0.42 s), sniper 1.10 s (deep boom, bolt clacks at 0.40/0.52 s, long tail). Legacy `SW_Gunfire` is now the rifle profile.
   - 8 new waves imported to `/Game/PD/Audio/SW_Gunfire<Pistol|Magnum|SMG|Shotgun|Rifle|LMG|Sniper|Launcher>` (SoundWaves loaded directly; no new SoundCue). The existing 8 `SC_*` cues still point at the same waves.
   - `EPDAudioCue::Gunfire` replaced by 8 cues `GunfirePistol..GunfireLauncher`; default cue table has 19 entries (8 base + 8 gunfire + 4 alert cues reused from chime/reload), each gunfire class has its own volume and pitch range. `PlayGunfire(Location, bFirstPerson, SoundClass = Rifle)` logs `PDAudio: gunfire class=N firstPerson=B`; `BeginPlay` logs `PDAudio: default cue table entries=19`.
   - Bots had no gunshot sound before: `BTTask_PDFireAtTarget::FireSingleShot` now plays the rifle gunfire in 3D at the bot at every shot (through the player's audio manager, with the shared 300/2700 attenuation).
2. **Hit zones** (`Combat/PDHealthComponent.*`, `FX/PDBullet.cpp`, `PDCoreTypes.h` already had `EPDHitZone`):
   - `UPDHealthComponent::ClassifyHitZone(BoneName, HitLocation, HitActor)`: a named skeleton bone still wins (head / limb bones / else torso). Without a bone (shape-built bots, player) the impact height on the character capsule decides: top 24 % = Head, bottom 38 % = Limb, rest = Torso. The capsule is used, not actor bounds (the player's actor bounds include the view model and span 20 m; first version gave wrong zones for the player and was fixed).
   - `GetMultiplierForHit(BoneName, HitLocation)` used by `HandlePointDamage`; multipliers changed: Head 1.5 -> **2.0**, Torso 1.0, Limb 0.75 -> **0.65**. `GetZoneMultiplierForBone` now forwards to `ClassifyHitZone` (bone only). Point hits are logged at Verbose: `PDHealth: <actor> point hit zone=<zone> multiplier=<x> damage=<n> health_before=<h>`.
   - `APDBullet::HandleHit` uses `ClassifyHitZone` for the headshot flag (hit marker + 2D chime now fire on real head hits, also for bots); explosive hit handler unchanged.
3. **Distance falloff** (`Weapons/PDWeaponTypes.h`, `PDWeaponCatalog.cpp`, `FX/PDBullet.h/.cpp`, `BTTask_PDFireAtTarget.cpp`):
   - New config fields `DamageFalloffStart`, `DamageFalloffEnd`, `MinDamageFraction` copied into `FPDBulletParams`. Damage is full up to Start, then falls linearly to MinDamageFraction at End. Per weapon: M4A1 35/120/0.55 (default), AKM 30/120/0.55, M16A4 40/130/0.60, Mk14 50/150/0.75, AWM 120/250/0.90, M249 40/130/0.60, MP5 and Vector 12/65/0.35, P90 14/75/0.38, M9 10/65/0.40, Glock 18 9/55/0.30, Desert Eagle 18/85/0.50, .357 20/90/0.55, M870 and AA-12 5/32/0.12, RPG-7 and M32 no falloff (explosive radial falloff unchanged). Bot bullets: 15/50/0.55.
   - Bullet hit log now ends with `zone=<zone> falloff=<x> dmg=<n>`.
4. **Tests and hooks**: `?ZoneTest=1` (new, `UpdateZoneTest`) applies 10 point damage to the player at 0.88/0.55/0.15 of the capsule height without a bone, checks multipliers (20/10/6.5), restores health and invulnerability, logs `PDZoneTest: SELFTEST PASS/FAIL`. `?DevMode=0` now also turns the saved developer mode off for one run (it was saved On, which made the player invulnerable during smoke runs). `RestartFromMenuForTest` restarts on the current map without saving, so the saved `Map=2` (Harbor Night) no longer reloads another map in the middle of the review self-test. Smoke test: 75 checks (+3 main run: `hit zones and falloff`, `gunshots per sound class`, `sound cue table loaded`).

### 24.2 Verified (Dec 31, 2026)

- **Audio pipeline**: `python Tools/pd_audio.py` generated 18 waves (8 gunfire classes + legacy Gunfire + 9 others); durations 0.36-1.10 s for gunfire, peak 0.90; spectral centroid of the first 100 ms spreads from 1584 Hz (shotgun) / 1690 Hz (sniper) / 2289 Hz (magnum) to 3194 Hz (pistol) / 4050 Hz (SMG); late tail RMS (0.25-0.45 s) 0.002 (SMG) to 0.092 (shotgun). `Tools/pd_audio_import.py`: `import tasks: 18`, `waves+cues ok: 8 / 8, gun waves ok: 8 / 8, loops ok: 2 / 2, missing: none`, `STATUS OK`; all 8 `SC_*` cues still point at their waves.
- **Build**: `BUILD_EXIT=0` (after adding the missing `ProjectDestruction.h` include in `PDAudioManagerComponent.cpp`).
- **Smoke test**: `bash Tools/pd_smoke_test.sh 45`: 75/75 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`. New checks passed: `hit zones and falloff`, `gunshots per sound class`, `sound cue table loaded` (`PDAudio: default cue table entries=19`). Main log: gunfire classes 0,1,2,3,4,5,7 fired first-person by the weapons test, class 4 third-person (bots), 27 pawn hits classified torso and 33 world hits `zone=none` with falloff down to 0.79-0.91 at 52-74 m.
- **Review run fix**: first smoke after the change failed 4 review checks because the saved `Map=2` (Harbor Night) made the review self-test's menu Restart load another map and lose its state and AutoQuit. `RestartFromMenuForTest` now restarts on the current map without saving; direct review run: `PDReview: SELFTEST PASS menu=1 score=1 rebind=1 controls=1`, `AutoQuit timer fired`; full smoke 75/75 after the fix.
- **ZoneTest** (`?ZoneTest=1`): first version used actor bounds and the player bounds spanned 20 m (view model attached), so the capsule was used instead. Final: `probe=head zone=1 applied=20.0 expected=20.0 ok=1`, `probe=torso zone=2 applied=10.0 expected=10.0 ok=1`, `probe=limb zone=3 applied=6.5 expected=6.5 ok=1`, `PDZoneTest: SELFTEST PASS boundsZ=2..178`, 0 errors.
- **Live bot fire with `?DevMode=0`** (32 s, 4 bots): 38 bot shots each logged `PDAudio: gunfire class=4 firstPerson=0`, 24 pawn hits on the player (23 torso, 1 limb) with falloff 0.88-1.00 at 10-19 m and health drops: torso `multiplier=1.00 damage=7.4 health_before=100`, limb `multiplier=0.65 damage=4.6 health_before=77`; 6 bot-on-bot hits classified `zone=head headshot=1` (ignored friendly fire, no damage as before), 0 errors.
- Not checked: the sounds were not heard (no audio check by ear); only wave statistics, import state, cue table size and the per-class play logs were checked. Live headshots on bots or the player by the player were not fired in a test run (head multiplier covered by `?ZoneTest=1`; headshot flag and head classification on a bot covered by the bot-on-bot hits). Balance after falloff and the 2.0/0.65 multipliers was not played in a full match, and the new gunshot waves were not compared against the old sound in the running game.

### 24.3 Review cleanup (Dec 31, 2026)

- **Old gunfire assets removed**: `Content/PD/Audio/SC_Gunfire.uasset`, `Content/PD/Audio/SW_Gunfire.uasset` and `Tools/audio_src/SW_Gunfire.wav` deleted (nothing used them after the 8 class waves; the old cue file only referenced itself). `Gunfire` taken out of `SOUNDS` in `Tools/pd_audio.py` and out of `NAMES` in `Tools/pd_audio_import.py`. Importer re-run: `waves+cues ok: 7 / 7, gun waves ok: 8 / 8, loops ok: 2 / 2, missing: none`, `STATUS OK`; the commandlet log has 0 `SC_Gunfire` mentions. The `BINKA` decoder ensure in the commandlet log is pre-existing (it was in the first import log too).
- **Test hooks cut**: `?ZoneTest=1` (`UpdateZoneTest`, its state, option and README row) and the `?DevMode=0` override added for the live fire check are removed; `?DevMode=1` is back to its original form. `RestartFromMenuForTest` keeps its current-map fix (needed by the map select feature). The three new smoke checks and the two Verbose audio logs they read stay.
- **Code simplified**: `UPDHealthComponent::GetMultiplierForHit` removed (it classified the hit a second time); `HandlePointDamage` picks the multiplier from the zone it already classified. Unused `GameFramework/Character.h` include removed in `PDHealthComponent.cpp`. `BTTask_PDFireAtTarget` now plays the bot gunshot through the bot's own audio manager component (every character has one), instead of the local player's: bots stay audible when the player drives a vehicle (`GetPlayerCharacter` returns null then), and the `Movement/PDCharacter.h` include is gone. `Components/CapsuleComponent.h` include removed from `PDGameMode.cpp`.
- **Checks**: `python Tools/pd_audio.py` 17 waves; importer `STATUS OK`; build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 75/75 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`; main log still shows bot gunshots (`PDAudio: gunfire class=4 firstPerson=0`) through the bot's own audio manager.

## 25. Start Screen, Impacts, Gamepad, Hold Zone, Unlocks, Reset (Dec 31, 2026)

### 25.1 What was built
- **Start screen**: `APDPlayerController::OpenStartMenu` reuses the pause menu state (`bPauseMenuOpen`, `PauseMenuLines`, `PauseMenuItem`, same HUD paint and row rects) with `bStartMenuOpen` and 5 rows: Play, Map, Game Mode, Settings, Quit. `APDGameMode::WantsStartMenu()` is true when the map URL has no options or `?Start=1`; the controller opens it at the end of `BeginPlay`. Play and Esc/B close it (`CloseStartMenu` -> `ClosePauseMenu`); Settings flips `bStartMenuOpen` off and rebuilds the pause rows; Map/Game Mode change the saved values for the match that starts. `APDPlayerController::RestartMatch` appends `Start=0` to the travel options so a menu map change starts playing at once. Menu title: `GetPauseMenuTitle()` returns `PROJECT DESTRUCTION` on the start screen, `PAUSED` otherwise.
- **Impact sounds**: `SW_ImpactWall` (tick, grit, short ricochet ping) and `SW_ImpactFlesh` (dull thump, smack) in `Tools/pd_audio.py`; imported with the other waves. Cues `EPDAudioCue::ImpactWall` / `ImpactFlesh` (cue table now 21 entries) are played in 3D at the impact point through the shooter's audio manager in `APDBullet::HandleHit` (wall for any non-pawn hit, flesh for a pawn hit). `SW_AmbientNight` (4.0 s seamless loop, low city hum + traffic + wind, looping SoundWave) is loaded by `APDGameMode::StartNightAmbient` on map names that contain `Night` and played 2D at 0.35 volume for the whole map. `AmbientAudio` is a `UPROPERTY(Transient) TObjectPtr<UAudioComponent>` so the garbage collector keeps the playing component.
- **Reset Settings row**: 18 pause rows now (Start Weapon and Reset Settings added). `PDRowReset` calls `APDPlayerController::ResetAllSettings` (input, video, map and key bindings back to defaults and saved, then `APDGameMode::ResetGameSettings` for mode, difficulty, bots, start weapon, developer mode). Developer Mode row text is `On (player takes no damage)`.
- **Gamepad**: `APDCharacter::AddGamepadMappingContext` builds a runtime `UInputMappingContext` (no new asset) in `PawnClientRestart`: left stick -> IA_Move, right stick -> IA_Look (1D axes swizzled YXZ), RT fire, LT aim, A jump, B slide, X reload, Y switch weapon, RB lethal, LB tactical, L3 sprint, D-pad Up dive, Down prone, Left enter/exit vehicle (also polled in `PDCharacter::Tick` and `PDVehicle` exit check), View (Back) MOAB. Menus accept D-pad Up/Down/Left/Right, A confirm and B or Start back in `APDPlayerController::InputKey` (controls page included).
- **Hold Zone mode** (`EPDGameModeType::HoldZone = 2`, pause menu Game Mode now cycles 3 values, `?Mode=2`): `PickZoneCenter` traces down from the first bot start (or the player start) to the floor and logs `PDGameMode: hold zone at (x,y,z) radius 420`; the radius is the constant `APDGameMode::HoldZoneRadius` (420 cm); `UpdateHoldZone` (GameMode Tick) gives 5 points per second while the player pawn (vehicle included) is within 4.2 m, plays the WaveStart cue on entry and logs enter/leave; 150 points ends the match (`PDGameMode: zone held, score 150 / 150`). Bots respawn and count kills as in Kill Target, but only Hold Zone ends by score (`ProcessDeadBots` kill-target check is limited to `KillTarget`). `EndMatch` has a HoldZone branch (best score only). HUD: top-centre `HOLD THE ZONE  -  <distance or IN ZONE>  -  score / 150`, a diamond marker projected on the zone, right readout `ZONE n / 150`, end title `ZONE HELD` with `Zone score ... Kills ...`.
- **Start weapon and unlocks**: `UPDGameSave::TotalKills` drives unlocks (`GetUnlockedWeaponCount` / `GetWeaponUnlockKills`: slots 0-2 free, each later slot needs 20 more total kills, slot 16 at 280). `SelectedStartWeapon` is saved under `[PD.Game] StartWeapon`, clamped to the unlocked count in `StartPlay`, cycled in the pause row `Start Weapon: <name>  (n/17 unlocked)` and equipped by `ApplyStartWeaponToPlayer` (called from `CreateAndBindHUD`; skipped in Developer Mode, which keeps the M32). `StartPlay` logs `PDGameMode: start weapon slot=N (M/17 unlocked), total kills=K`. Stats page adds the unlocked count, the start weapon and the next unlock.

### 25.2 Verified (Dec 31, 2026)
- `python Tools/pd_audio.py`: 20 waves written (ImpactWall 0.220 s, ImpactFlesh 0.200 s, AmbientNight 4.000 s).
- Audio importer: `waves+cues ok: 7 / 7, gun waves ok: 8 / 8, extra waves ok: 2 / 2, loops ok: 3 / 3, missing: none`, `STATUS OK`.
- Build: `BUILD_EXIT=0`.
- Smoke test: see section 25.3.

### 25.3 Smoke test and limits
- `bash Tools/pd_smoke_test.sh 45`: 82/82 PASS, `RESULT: PASS`, `SMOKE_EXIT=0` (main run adds the start weapon log; map run adds the night ambient log; new start screen run `?Start=1`, the script waits up to 45 s for `PDStartMenu: start screen open` and then stops the game; Hold Zone run `?Mode=2?AutoQuit=8`).
- Night map perf run (`PD_ManhattanNight?Bots=8?AutoQuit=40`, offscreen 1280x720): 6 PDPerf windows, 60-71 fps (avg frame 14.1-16.6 ms, max 33 ms), 126 bot bullet hits, 126 bot gunfire logs, `night ambient started on PD_ManhattanNight`, `AutoQuit timer fired`, 0 errors. The idle player made 0 kills, so no full 20-kill match was played on the night maps.
- Not checked by ear: the impact sounds and the night ambient.
- Not checked on a real gamepad: no gamepad was connected; only the code path (binding build) is compiled and run without errors.
- Not checked by eye: the start screen look, the zone diamond marker and the `ZONE HELD` end screen layout (logs and screenshots only if taken).
- Balance pass: the weapon catalog numbers were not changed. Only the smoke runs and the perf run above were used; no human playtest happened.
- Hold Zone: the bots do not walk to the zone or contest it; they fight the player as in Kill Target. Only the player scores zone points.

### 25.4 Review cleanup (Dec 31, 2026)
- **Cut start-screen AutoQuit test code**: removed `StartMenuElapsed`, `bStartMenuQuitDone`, the GameMode Tick countdown and the `SetTickableWhenPaused` extension (it only existed because the paused world stops the AutoQuit timer). The smoke start run now waits for the start screen log line and stops the game itself (82 checks).
- **One mode label helper**: `PDGameModeLabel` (file-local) and `PDGameModeMenuLabel` (controller) merged into the exported `PDGetGameModeLabel` (declared in `PDGameMode.h`, defined in `PDGameMode.cpp` outside the anonymous namespace). The lower-case log name stays file-local (`PDGameModeLogName`).
- **Hold Zone radius**: member `ZoneRadius` plus the duplicate file-local `PDZoneRadius` replaced by the public constant `APDGameMode::HoldZoneRadius`.
- **Ambient sound lifetime**: `AmbientAudio` changed from `TWeakObjectPtr<UAudioComponent>` to `UPROPERTY(Transient) TObjectPtr<UAudioComponent>` (no GC surprise for the looping component).
- **HUD readout**: the nested `KillsText` ternary turned into an if/else chain (Survival, Hold Zone, Kill Target with target, Kill Target without).
- **Gamepad controls page**: Enter on the key-bindings page now also accepts gamepad A (`Gamepad_FaceButton_Bottom`), like the main menu rows. README fixed: D-pad Right is dive (was written as unused), D-pad Down prone, Left enter/exit vehicle.
- **Checks after cleanup**: `bash -n Tools/pd_smoke_test.sh` OK; build `BUILD_EXIT=0`; smoke run 1 found the start run killed the game after 8 s before the map finished loading (`FAIL start screen open`); the start run now waits for the log line (up to 45 s); quick run with `?Start=1` logged `PDStartMenu: start screen open rows=5.`; full smoke: 82/82 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`. The smoke output still prints a bash `Killed` job line from the stopped start-screen run (cosmetic).
- Still not checked by ear or eye, and still no real gamepad test (no hardware connected); no human playtest.

## 26. Procedural Noise: Ambient Loop and Screen Grain (Dec 31, 2026)

### 26.1 What was built
- **Procedural ambient noise on every map (sound)**: `Tools/pd_audio.py` gets `ambient_air()`: a 4.0 s seamless loop made of periodic-noise partials (soft wind 120-700 Hz with a slow 0.25 Hz swell, low rumble 35-140 Hz, faint hiss 1.4-3.6 kHz). Imported as the looping SoundWave `/Game/PD/Audio/SW_AmbientAir` (`LOOP_NAMES` and `loop_names` include `AmbientAir`). `APDGameMode::StartAmbientNoise` (called from `StartPlay` before `StartNightAmbient`) loads that wave and plays it 2D at 0.22 volume on every map; `AmbientAirAudio` is a `UPROPERTY(Transient) TObjectPtr<UAudioComponent>`. Night maps keep their own `AmbientNight` loop at 0.35, layered over the new air noise. Log lines: `PDGameMode: ambient noise started on <map>.` (warning `ambient noise wave missing: ...` when the asset is absent).
- **Procedural screen grain (visual)**: `UPDHUDWidget::BuildGrainTexture` (called from `NativeConstruct`, once) builds a 256x256 `UTexture2D` in C++ (`PF_B8G8R8A8`, bilinear, sRGB, never streamed): two octaves of tileable 8x8 lattice value noise (smooth steps, wrapped edges) plus per-pixel white grain, 0.5 + 0.24*cloud + 0.36*white. `nativePaint` draws it in 256x256 tiles over the whole screen at 6% alpha at the lowest HUD layer (above the 3D view, below the HUD marks and menus); `AdvanceGrain` moves the tile offset to a random position on a repeating 0.08 s timer (`GrainTimerHandle`) and repaints. No new asset, no new settings row. Log line: `PDHUDWidget: procedural grain texture built 256x256.`

### 26.2 Verified (Dec 31, 2026)
- `python Tools/pd_audio.py`: 21 waves written (AmbientAir 4.000 s, peak 0.900, rms -14.4 dB).
- Audio importer: `waves+cues ok: 7 / 7, gun waves ok: 8 / 8, extra waves ok: 2 / 2, loops ok: 4 / 4, missing: none`, `STATUS OK`; `SW_AmbientAir exists=1 looping=True`; `Content/PD/Audio/SW_AmbientAir.uasset` written.
- Build: `BUILD_EXIT=0` (two earlier link tries failed with `LNK1104` because an idle `UnrealEditor.exe` held the DLL; the user said to close it, then the link passed).
- Single game run (`PD_BattleMap?Bots=4?AutoQuit=14`, offscreen 1280x720): `PDHUDWidget: procedural grain texture built 256x256.`, `PDGameMode: ambient noise started on PD_BattleMap.`, `AutoQuit timer fired`, 0 `Error:` lines; PDPerf windows 281 frames avg 17.83 ms (56 fps) and 268 frames avg 18.70 ms (53 fps). The saved user setting `FPSLimit=60` was active (min frame 16.67 ms), so these numbers are under the 60 fps cap; the grain repaint cost was not measured with the cap off. Smoke main log windows: avg 19.4-19.8 ms, max 34.9-49.7 ms at 51-52 fps.
- `bash -n Tools/pd_smoke_test.sh` OK; `bash Tools/pd_smoke_test.sh 45`: 85/85 PASS, `RESULT: PASS`, `SMOKE_EXIT=0` (main run adds `procedural screen grain` and `ambient noise on all maps`; map run adds `ambient noise on new map`).
- Not checked by ear: the new `AmbientAir` loop (loudness or mix). Not checked by eye: the screen grain look, strength or flicker. No human playtest of the new noise yet.

## 27. GPU Particles for MOAB Blast and Bullet Hits (Dec 31, 2026)

### 27.1 What was built
- **Niagara plugin**: enabled in `Project Destruction.uproject` (`Niagara`), `Niagara` added to the private dependencies in `ProjectDestruction.Build.cs`.
- **Particle systems** (`Content/PD/FX`, made by `Tools/pd_fx_particles.py`): `NS_PD_MOABBurst` (copy of engine template `/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion`, 3 emitters) and `NS_PD_ImpactBurst` (copy of `DirectionalBurst`, 2 emitters). The template emitters are CPU simulation by default, so `UPDFXEditorLibrary::SetNiagaraSystemGpuSim` (`FX/PDFXEditorLibrary.h/.cpp`, editor build only) sets `SimTarget = GPUComputeSim` on every emitter, recompiles and saves the package. The script report: `NS_PD_MOABBurst gpu sim emitters changed=3`, `NS_PD_ImpactBurst gpu sim emitters changed=2`, `STATUS OK`.
- **MOAB blast**: `APDMOAB::Explode` calls `FPDFX::SpawnMOABParticles(World, Center + Normal * 80, Radius)` right after `SpawnExplosion`. It loads `NS_PD_MOABBurst` once and spawns it through `UNiagaraFunctionLibrary::SpawnSystemAtLocation` (auto destroy, auto release pool, pre-cull check on) at scale `Clamp(Radius / 500, 1, 8)` = 4.5 for the 2250 cm MOAB blast, random yaw. Log: `PDFX: MOAB GPU particles spawned at (x,y,z) radius=... scale=...`.
- **Bullet hits**: `FPDFX::SpawnImpact` (called from `APDBullet::HandleHit` for every weapon hit, wall or pawn) calls `FPDFX::SpawnImpactParticles(World, Location, N, Scale)`. It loads `NS_PD_ImpactBurst` once and spawns it at `Location + N * 2` with rotation `N.Rotation()` and scale `Clamp(Scale, 0.3, 3) * 0.5` (0.5 for a rifle hit, 0.3 for shotgun pellets). Log (Verbose): `PDFX: impact GPU particles spawned at (x,y,z) scale=...`.
- **Diagnostic log**: on first load of each system `LoadParticleSystem` logs the emitter count and each emitter's sim target (`PDFX: impact particles emitter 0 sim=GPU enabled=1`), under `WITH_EDITOR`.
- **API notes**: the Niagara headers are included as `NiagaraSystem.h`, `NiagaraComponent.h`, `NiagaraFunctionLibrary.h`, `NiagaraEmitter.h`, `NiagaraEmitterHandle.h`; the engine templates use the engine default Niagara materials (no project material override).

### 27.2 Verified (Dec 31, 2026)
- `Tools/pd_fx_particles.py`: `NS_PD_MOABBurst gpu sim emitters changed=3`, `NS_PD_ImpactBurst gpu sim emitters changed=2`, `systems ok: 2 / 2`, `STATUS OK`. Assets saved: `Content/PD/FX/NS_PD_ImpactBurst.uasset` (566 KB) and `NS_PD_MOABBurst.uasset` (1.48 MB, was 730 KB before the GPU compile data).
- Builds: `BUILD_EXIT=0` (after adding `PDFXEditorLibrary` too).
- Test run (`PD_BattleMap?Bots=4?WeaponsTest=1?MOAB=8?AutoQuit=16`, offscreen 1280x720, Verbose): `PDFX: impact particles emitter 0/1 sim=GPU enabled=1`, 32 `PDFX: impact GPU particles spawned` lines, `PDFX: MOAB particles emitter 0/1/2 sim=GPU enabled=1`, `PDFX: MOAB GPU particles spawned at (1263,-189,133) radius=2250 scale=4.50`, `PDMOAB: exploded`, 0 `Error:` lines, 0 Niagara warnings. PDPerf windows: 267 frames avg 18.75 ms (53 fps), 300 frames avg 16.68 ms (60 fps), 282 frames avg 17.77 ms (56 fps); max frame 21.7-335 ms (map load and MOAB window). The saved `FPSLimit=60` was active.
- `bash -n Tools/pd_smoke_test.sh` OK; `bash Tools/pd_smoke_test.sh 45`: 89/89 PASS, `RESULT: PASS`, `SMOKE_EXIT=0` (main run adds `impact particles on GPU`, `impact particles spawned`, `MOAB particles on GPU`, `MOAB particles spawned`).
- Not checked by eye: how the GPU bursts look (size, brightness, direction of the impact burst along the wall normal, overlap with the existing mesh FX). The template materials are the engine defaults, not the project `M_PD_FX_*` materials. No human playtest of the new particles yet.

## 28. Tone Mapping and Color Grading (Dec 31, 2026)

### 28.1 What was built
- **Runtime post process volume** (`FX/PDPostProcess.h/.cpp`, `FPDPostProcess::ApplyToWorld`): called once from `APDGameMode::StartPlay` (after `StartNightAmbient`). It skips when a volume tagged `PDPostProcess` already exists, else spawns an unbound `APostProcessVolume` at the origin with `Priority = 10` (the map `PostProcess` volume is priority 0) and `BlendWeight = 1`. No map asset is changed; bloom, AO, vignette, film grain, sharpen and exposure stay from the map volume because the new volume does not override them.
- **Tone mapping** (all maps): filmic film curve `FilmSlope 0.88`, `FilmToe 0.55`, `FilmShoulder 0.26`, `FilmBlackClip 0.0`, `FilmWhiteClip 0.04`, `ToneCurveAmount 1.0`, `ExpandGamut 1.0` (ACES-like look).
- **Color grading global**: `WhiteTemp`, `WhiteTint 0`, `ColorSaturation`, `ColorContrast`, `ColorGamma 1`, `ColorGain`, `ColorOffset`.
- **Color grading tonal ranges**: shadows (`ColorSaturationShadows 0.98`, `ColorContrastShadows`, `ColorGainShadows`), midtones (`ColorSaturationMidtones`, `ColorContrastMidtones`, `ColorGainMidtones 1`), highlights (`ColorSaturationHighlights 1.03`, `ColorContrastHighlights 1.01`, `ColorGainHighlights`).
- **Grades** (map name contains `Night` picks the night grade):
  - Day: temp 6700, contrast 1.06, saturation 1.05, gain (1.03, 1.00, 0.96), shadows gain (0.98, 1.00, 1.03), highlights gain (1.03, 1.00, 0.96), shadow contrast 1.02, midtone contrast 1.03, midtone saturation 1.04, offset 0.005.
  - Night: temp 6350, contrast 1.08, saturation 1.04, gain (0.97, 1.00, 1.08), shadows gain (0.94, 1.00, 1.10), highlights gain (1.05, 0.99, 1.04), shadow contrast 1.03, midtone contrast 1.04, midtone saturation 1.05, offset 0.004.
- **Log**: `PDPostProcess: tone mapping and color grade applied on <map> (grade=day|night priority=10 film=... temp=... contrast=... saturation=... gain=(...) offset=...)`.

### 28.2 Verified (Dec 31, 2026)
- Build: `BUILD_EXIT=0` (first try failed: `setActorLabel` is not a member of `APostProcessVolume`; line removed).
- Day run (`PD_BattleMap?Bots=0?AutoQuit=6`, offscreen): `PDPostProcess: tone mapping and color grade applied on PD_BattleMap (grade=day ...)`, 0 `Error:` lines. Night run (`PD_ManhattanNight?Bots=0?AutoQuit=6`): `... on PD_ManhattanNight (grade=night ...)`, 0 errors.
- `bash -n Tools/pd_smoke_test.sh` OK; `bash Tools/pd_smoke_test.sh 45`: 91/91 PASS, `RESULT: PASS`, `SMOKE_EXIT=0` (main run adds `tone mapping and grade`; map run adds `night grade on new map`).
- Not checked by eye: how the grade and tone mapping look on screen. Values are first-pass; adjust the constants in `FX/PDPostProcess.cpp`.

## 29. GPU Particle Realism Pass (Dec 31, 2026)

### 29.1 What was built
- **Colour textures** (`Tools/pd_fx_textures.py` -> `Tools/fx_src/`): `T_FX_ParticleFire.png` (256, white-yellow hot core, orange mid, red-orange edge, noise), `T_FX_ParticleSmoke.png` (256, grey-brown noise puff with darker rim), `T_FX_ParticleSpark.png` (128, wide hot streak, white-yellow core, orange glow). The engine template particle colour is plain white, so the colour must come from the texture.
- **Particle materials** (`Tools/pd_fx_import.py`, `build_particle_material`): unlit, additive for fire/sparks, translucent for smoke. Emissive = texture RGB * `Brightness`; Opacity = texture alpha * particle alpha * `Opacity` through DepthFade (soft particles). `used_with_niagara_sprites` = True. `M_PD_Particle_Fire_Burst` (5, 1.0, fade 30), `M_PD_Particle_Smoke_Burst` (1.0, 0.75, fade 90), `M_PD_Particle_Spark_Hit` (11, 1.0, fade 12), `M_PD_Particle_Dust_Hit` (1.1, 0.55, fade 45).
- **Sprite size**: the engine burst templates use tiny sprites (20-40 cm) and the sprite size does not follow the component scale (only the spawn spread does). `UPDFXEditorLibrary::SetParticleMaterialGrow(UMaterial*, GrowCm)` adds a World Position Offset graph: offset = (CameraRight * (u-0.5) + CameraUp * (v-0.5)) * `Grow` (nodes: TextureCoordinate, ComponentMask, Constant, Subtract, CameraPositionWS, WorldPosition, Normalize, Constant3Vector up, CrossProduct, Multiply, Add, ScalarParameter `Grow`). `Grow` = 300 cm fire, 360 cm smoke, 24 cm hit sparks, 55 cm hit dust. The Python material API has no `MP_WORLD_POSITION_OFFSET`, so the graph is built in C++.
- **Systems** (`Tools/pd_fx_particles.py`): 4 systems, every emitter GPU compute, ribbons/trails off, mesh arrow emitter off: `NS_PD_MOABBurst` (SimpleExplosion, fire + smoke materials), `NS_PD_MOABSmoke` (RadialBurst, smoke), `NS_PD_ImpactBurst` (SimpleExplosion, spark material - the DirectionalBurst template rendered almost nothing even with a bright test material), `NS_PD_ImpactSmoke` (RadialBurst, dust). `DescribeNiagaraSystem` now prints exposed user parameters (none on the templates).
- **Runtime** (`FX/PDFX.cpp`): MOAB scale `Clamp(Radius / 95, 1, 24)` = 23.7 for the 2250 blast; MOAB smoke cloud = 3 offset components, scale `Clamp(Radius / 330, 2, 9)` + 0.6 per layer, log `PDFX: MOAB smoke GPU particles spawned at (...) scale=...`. Impact: 2 rotated spark copies and 2 dust copies with random offsets and roll, scales 1.1x base (sparks) and 0.9x base (dust) times 0.85-1.15 per copy; logs `PDFX: impact GPU particles spawned`, `PDFX: impact dust GPU particles spawned`.
- **Test hook** (`PDGameMode`, `?FxShot=1`): waits 6 s (runtime shader compile), spawns an impact 4.8 m ahead / 1.5 m up (free air above the van at the player start), saves `PDFxImpact.png` at +0.07 s; then spawns the MOAB burst 14 m ahead / 5.2 m up (against the sky) and saves `PDFxMOAB.png`, `PDFxMOAB2.png`, `PDFxMOAB3.png` at +0.22 / 0.55 / 0.9 s. Delta time is capped at 0.034 s so a long frame cannot skip a window.
- **Cleanup**: removed unused `M_PD_Particle_Fire/Smoke/Spark`, `M_PD_FxTest_A/B/C`, `T_FX_ParticlePuff`.

### 29.2 Verified (Dec 31, 2026)
- `Tools/pd_fx_textures.py`: wrote 5 PNGs. `Tools/pd_fx_import.py`: `textures imported: 5 / 5`, 4 particle materials `OK`, `STATUS OK`, no LINK/CONNECT failures. `Tools/pd_fx_particles.py`: `systems ok: 4 / 4`, `STATUS OK`; all sprite renderers carry the new materials.
- Build `BUILD_EXIT=0`.
- FxShot offscreen runs (1280x720, 0 `Error:` lines; each material needs one warm-up run because the -game process compiles the material shaders at runtime on first use, the next run reuses the cache). Screenshots checked by eye (downscaled):
  - `PDFxMOAB.png`: large orange/yellow fireball puff cloud over the street with orange light spill on the buildings; `PDFxMOAB2.png`: fading fire puffs with grey-orange smoke haze; `PDFxMOAB3.png`: empty (fire/smoke lifetimes are about 1.5-2 s).
  - `PDFxImpact.png`: bright orange spark sprites radiating from the impact point; the earlier dust-only test showed one soft grey puff.
- `bash -n Tools/pd_smoke_test.sh` OK; `bash Tools/pd_smoke_test.sh 45`: 95/95 PASS, `RESULT: PASS`, `SMOKE_EXIT=0` (main run adds `impact dust on GPU`, `impact dust spawned`, `MOAB smoke on GPU`, `MOAB smoke spawned`).
- **Follow-up (same day): thinner hit sparks.** `T_FX_ParticleSpark.png` redrawn as a thin streak (core half-width 0.085, halo 0.30, hot line 0.035; alpha 1.35 core + 0.40 halo); `M_PD_Particle_Spark_Hit` brightness 14, `Grow` 20 cm; `M_PD_Particle_Dust_Hit` brightness 1.15, opacity 0.62, fade 45, `Grow` 38 cm. `FPDFX::SpawnImpactParticles` now spawns 1 spark copy (spread 0.9x base) and 2 dust copies (0.85x / 1.15x base). `?FxShot=1` now traces straight ahead and hits the van rear at 2.8 m (within 4 m), and saves `PDFxImpact.png` at +0.07 s and `PDFxImpact2.png` at +0.22 s. Verified: textures/import `STATUS OK`, build `BUILD_EXIT=0`, FxShot run 0 errors; both screenshots show a spray of thin orange streak sparks on the van rear, fewer and fading in the second frame. Dust puffs are faint against the blue van. `bash Tools/pd_smoke_test.sh 45`: 95/95 PASS, `RESULT: PASS`, `SMOKE_EXIT=0` (all four hit/MOAB particle checks pass). Not checked: live gameplay with bots, hit on walls at 1 m, GPU cost.
- **Cleanup (same day).** Removed the `?FxShot=1` test hook from `PDGameMode` (`UpdateFxShot`, 3 members, the URL option parse, the `PDMOAB.h` / `PDFX.h` includes). `PDFX.cpp`: `FParticleSystemCache` replaces the separate `TStrongObjectPtr` + `bool` statics; one spark spawn instead of a 1-iteration loop. `PDFXEditorLibrary`: dropped the exposed-parameter debug dump from `DescribeNiagaraSystem`; the `Grow` WPO graph uses `Constant2Vector` for the UV shift and no extra normalize on `CamUp` (camera-relative WPO stays on `CameraPositionWS` + `WorldPosition`: `CameraVectorWS` fails to compile in the vertex shader). `pd_fx_import.py`: additive fire/spark materials no longer get the unused `Opacity` parameter or `DepthFade`; material nodes 28 -> 23 (additive) / 26 (translucent). `pd_fx_particles.py`: MOAB fire material assigned only to `OmnidirectionalBurst`. Checked again with screenshots before the hook was removed: impact streaks and MOAB fire/smoke look the same, 0 errors, 0 material compile failures. After removing the hook: build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 95/95 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`.
- **Dust visibility fix (same day).** The dust puffs were invisible on the blue van for two reasons: they spawned only 3 cm off the wall and `M_PD_Particle_Dust_Hit` used `DepthFade` with a 45 cm fade distance, so the depth difference (about 3 cm) cut opacity to about 7%; and `NS_PD_ImpactSmoke` (RadialBurst template) showed no visible sprites even with the dust material. Changes: `NS_PD_ImpactSmoke` recreated as a copy of the SimpleExplosion template (mesh arrow emitter off, dust material on both sprite emitters); dust material brightness 1.15 -> 2.0, opacity 0.68, `DepthFade` 45 -> 12 cm, `Grow` 38 -> 42 cm; dust spawn offset `N * 3` -> `N * 12`; `ImpactSmokeBaseScale` 0.9 -> 0.6. A temporary `?FxShot=1` hook was added, used for the screenshots, then removed (`git checkout` of `PDGameMode.cpp/.h`); the local variable `Plane` at `PDGameMode.cpp` vehicle spawn was renamed `Flyer` (MSVC C4459 hides global declaration). Verified at 2.8 m on the van rear: frame 1 (+0.10 s) shows a clearly visible pale grey dust cloud around the hit, frame 2 (+0.40 s) shows the puffs drifting and fading; sparks unchanged; 0 errors, 0 material compile failures. `tools/pd_fx_particles.py`: `systems ok: 4 / 4`, `STATUS OK`. After the hook was removed: build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 95/95 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`.
- **Dust review (same day).** Tried one shared impact system: `NS_PD_ImpactBurst` alone with sparks on `OmnidirectionalBurst` and dust on `SimpleSpriteBurst`. Result: sparks render, but dust from `SimpleSpriteBurst` is almost invisible (only faint haze), so the two systems stay (`NS_PD_ImpactBurst` sparks, `NS_PD_ImpactSmoke` dust, both SimpleExplosion copies). Simplifications kept: the second dust copy and its scale ramp are gone (SimpleExplosion emits enough puffs from one copy), spark and dust share one spawn point, one rotation and one constant `ImpactSpawnOffsetCm = 12`, the spark offset jitter and the `* 0.9` / `1.1` / `0.6` factors collapse to `BaseScale` (sparks, 1x) and `ImpactDustScale = 0.6` (dust). Material values stay (brightness 2.0, opacity 0.68, DepthFade 12 cm, Grow 42 cm): each one covers a measured problem. Verified again at 2.8 m on the van rear: frame 1 (+0.10 s) shows grey puffs around the sparks on the blue van, frame 2 (+0.40 s) shows the puffs drifting and fading; 0 errors, 0 material compile failures.
- **Hit FX follow-up (same day), 10 parts.** (1) `NS_PD_MOABSmoke` rebuilt from the SimpleExplosion template (Smoke_Burst on both sprite emitters, arrow emitter off): `RadialBurst` had shown no visible sprites. (2) `EPDHitSurface` (Concrete / Metal / Wood) added to `SpawnImpact` / `SpawnImpactParticles`; `PDBullet` maps `APDVehicle` to Metal, `PDDestructible` props to Wood, the rest to Concrete. Mix: Metal sparks 1.25x / dust 0.7x, Wood sparks 0.3x / dust 1.3x, Concrete 1x / 1x. (3) Dust checked on day and night maps after the texture change. (4) Metal hits add a 900*S*S, 260 cm, 0.07 s warm point light in `APDImpactFX` (own Tick fade). (5) `FPDFX::SpawnDustBurst` (dust system only) used by `PDVehicle` at crash impacts and by `SpawnMOABParticles` for a 6-puff ground dust ring (scale radius / 300). (6) `T_FX_ParticleSmoke.png` made lighter and softer (shade 0.50 + 0.30 * core); `M_PD_Particle_Dust_Hit` brightness 1.2, opacity 0.70; `M_PD_Particle_Smoke_Burst` brightness 0.85. (7) Per-weapon hit size: `FPDBulletParams::ImpactScale` set from `Cfg.TracerScale` (pellets 0.6x); `PDBullet` uses it instead of the old rifle/shotgun branch. (8) Grazing metal hits (`Dot(travel, -normal) < 0.6`) turn the spark burst axis towards the reflected travel direction and scale sparks 1.15x; dust still goes along the normal. (9) Live GPU hit burst cap: 48 tracked components (`TWeakObjectPtr<UNiagaraComponent>` list, expired entries pruned); over the cap new hits skip GPU particles with a Verbose log. (10) Tracer length follows bullet speed (`SpeedFactor = clamp(speed / 30000, 0.7, 1.8)`). Temporary `?FxShot=1/2/3` hook screenshots: day van (metal + grazing metal + concrete ground + wood, +0.10 s / +0.40 s), night Manhattan (+0.10 s / +0.40 s), MOAB burst (+0.40 s / +1.50 s) all show the expected effects; 0 material compile failures, 0 errors. Hook removed; build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: 95/95 PASS, `RESULT: PASS`, `SMOKE_EXIT=0`. Not checked: live crash dust while driving, the burst cap under real heavy fire, tracer length in live play.
- **Hit FX review (same day).** Edge case fixed: auto-release Niagara components stay valid after they finish, so the burst cap now counts only active components (`IsActive()`), and it checks `Num + 2 > 48` so spark and dust are spawned together or not at all. Wood now applies only to small destructible props (bounds extent <= 180, same rule as gunfire breaking); large destructible structures stay concrete. Cleanup: shared file-scope particle caches (`MOABBurstCache`, `MOABSmokeCache`, `ImpactSparkCache`, `ImpactDustCache`) instead of five separate function statics; one `APDTransientFX::AddFlashLight` helper + light fade in the base Tick, so the duplicated light blocks and the two Tick overrides in `APDImpactFX` / `APDExplosionFX` are gone; removed the dead `bShotgunPellet` bullet field. Build `BUILD_EXIT=0`.


## 30. Epic Pass: Visuals, Audio, Onboarding, Modes and Bots (Dec 31, 2026)

### 30.1 What was built
- **Gun view models** (`Weapons/PDWeaponViewModel.cpp/.h`): detailed silhouette + gloved hands/sleeves for all 17 weapons; parts are built only for the equipped weapon and rebuilt on swap (37-52 components per gun); public API unchanged.
- **Dynamic music** (`Tools/pd_audio.py`, `Tools/pd_audio_import.py`, `Audio/PDAudioManagerComponent.h/.cpp`): three stereo synthesized waves `SW_MusicCalm` (8 s seamless loop), `SW_MusicCombat` (8 s seamless loop) and `SW_MusicSting` (3.8 s). The audio component crossfades calm/combat (combat when a match is live and a live bot character is within 15 m, or the player fired/dealt/took damage in the last 4 s; vehicles and dead bots are ignored), quiet calm on the start screen, freezes the mood in the pause menu, sting on match end. Cue enum and 21-entry cue table unchanged.
- **Campaign mode** (`PDGameMode.h/.cpp`): `EPDGameModeType::Campaign = 3` (`?Mode=3`), 5 chained missions in one match: kill 3 bots, destroy 6 props, hold the zone 10 s, kill 5 bots, defeat the boss. Logs `PDCampaign: mission N started/complete`, `PDCampaign: campaign complete`.
- **Survival boss wave** (`PDGameMode.h/.cpp`): every 5th wave adds one boss (LMG archetype, 4x max health, 1.25x body scale, flagged slot, no normal respawn). Logs `PDBoss: boss spawned wave=N hp=...`, `PDBoss: boss defeated`. Boss 1.6x damage is not implemented (bot controller damage fields are private).
- **HUD/title/tutorial** (`UI/PDHUDWidget.h/.cpp`, `PDPlayerController.h/.cpp`): kill feed (last 4 entries, 4.5 s fade), Campaign objective banner, Survival boss health bar, Campaign end-screen text; start screen text layout (large title, gold divider, tagline, version line, dark backing with top/bottom gradient bands; no title image); 20 s `TRAINING` checklist (move, fire, reload, throw, call MOAB, enter vehicle; the throw item ticks when the equipment component leaves Ready), Campaign mission 3 zone distance readout and diamond marker, Game Mode row cycles 4 options.
- **Bots** (`Combat/PDBotAIController.h/.cpp`, `BTTask_PD*.cpp`): strafe-point claims (180 cm spacing, 5 s expiry), squad push when player is <= 40 % health or reloading, low-health retreat to hidden cover at <= 30 % (no firing; the cover point is claimed in the same table so bots do not share it), sideways dodge from the incoming shot line. Logs `PD bots: ...`.
- **New assets**: `/Game/PD/Audio/SW_MusicCalm`, `SW_MusicCombat`, `SW_MusicSting` (imported from `Tools/audio_src/`). There is no title art image; the title screen is text only (the unused optional title-art texture code and docs mention were removed).

### 30.2 Verified (Dec 31, 2026)
- `python Tools/pd_audio.py` wrote the 3 music WAVs; `pd_audio_import.py` in the commandlet: `music ok: 3 / 3`, `STATUS OK` (the commandlet logs a handled `BINKA` decoder ensure during reimport; all 24 waves imported). Modified existing audio uassets restored to HEAD.
- Build: first try failed with `C2662` const `this` on `ClaimStrafePoint` in `BTTask_PDSelectStrafePoint.cpp` (fixed to non-const controller); second build `BUILD_EXIT=0`.
- `bash Tools/pd_smoke_test.sh 45`: `Checks passed: 95/95`, `RESULT: PASS`, `SMOKE_EXIT=0`.
- Match log: `PDAudio: music ready calm=1 combat=1 sting=1`, `PDAudio: music mood combat`, `PDAudio: music sting (match ended)`.
- Campaign run (`PD_BattleMap?Mode=3?DevMode=1?AutoQuit=30`, offscreen): `PDCampaign: mission 1 started (ELIMINATE 3 BOTS (0/3)).`, music ready, 0 errors. Missions 2-5 and campaign end were not reached in this run.
- **On-screen check (same day), offscreen 1280x720 screenshots with a temporary `?EpicShot` hook (hook removed):** title screen `PDEpicTitle.png` (clean text title, gold divider, tagline clear of the Play row, version line, no HUD behind), HUD `PDEpicHud.png` (kill feed top-right, BOSS bar top-centre with 72% fill, TRAINING list top-left, all readable), Campaign `PDEpicCampaign.png` (`MISSION 1/5: ELIMINATE 3 BOTS (0/3)` banner, kill feed, TRAINING list). 0 errors in all runs. Fixes made from the check: the start screen is now painted alone (no gameplay HUD behind it), the title block moved up so the tagline does not touch the selected row, and the boss bar moves down 20 px when the Campaign mission banner shows.
- Not verified live: a real Survival boss wave spawn/kill (the boss bar check used a forced 72% value in the temporary hook), kill feed from real combat, training checklist ticking from real player input, music sound quality, bot retreat/push/dodge behavior in combat, gun view models in first person (hands, ADS line, M32 drum).
- **Epic pass review (same day).** Fixed: the TRAINING throw item never ticked (now set when `UPDEquipmentComponent::IsEquipmentActive()`); combat music counted any nearby pawn as a bot, including vehicles (now only live non-player `APDCharacter` bots; `Bots=0` run stays calm, `Bots=4` run logs `music mood combat`); retreat cover points are now claimed in the strafe-claim table; `bCampaignBossDefeated` is set only in Campaign; Campaign mission 3 shows the zone distance readout and diamond marker (one line below the mission banner). Cut: unused music API (`SetMusicMood`, `SetMusicAuto`, `IsCombatMusicActive`, manual override fields). Docs: README music wording (start screen calm, pause keeps current music) and Campaign zone marker; view-model header comment no longer says all 17 guns are built at once. Build `BUILD_EXIT=0`; `bash Tools/pd_smoke_test.sh 45`: `Checks passed: 95/95`, `RESULT: PASS`, `SMOKE_EXIT=0`; quick runs `?Bots=0?AutoQuit=8` (0 errors, 0 combat mood) and `?Bots=4?AutoQuit=10` (0 errors, combat mood logged). Not re-viewed on screen: Campaign mission 3 zone readout/marker and the TRAINING throw tick with real input.

## 31. Standalone Windows Package (Dec 31, 2026)

### 31.1 What was built
- `Config/DefaultGame.ini`: new `[/Script/UnrealEd.ProjectPackagingSettings]` section with `+DirectoriesToAlwaysCook=(Path="/Game/PD")` and `+MapsToCook` for `PD_BattleMap`, `PD_FiringRange`, `PD_ManhattanNight`, `PD_HarborNight`. Reason: C++ loads audio waves, FX materials, Niagara systems and `BB_PDBot` by path at run time; the default cook only includes referenced assets and the first package was missing them.
- `.gitignore`: added `Packaged/` (the archived Shipping output folder).
- No source code change (a trial `bUseLoggingInShipping = true` in `ProjectDestruction.Target.cs` was rejected by UBT: not allowed with the shared installed-engine build environment, and was reverted).

### 31.2 Verified (Dec 31, 2026)
- Build command: `RunUAT.bat BuildCookRun -project="<repo>/Project Destruction.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -archive -archivedirectory="<repo>/Packaged" -AdditionalCookerOptions="-noxgecontroller" -utf8output -unattended -nocompileeditor`.
- Cook got stuck at 435/523 packages (`Cooker has been blocked from saving the current packages for 480 seconds`) because Incredibuild was detected but `XGEControlWorker.exe` was not on PATH. With `-AdditionalCookerOptions="-noxgecontroller"` local `ShaderCompileWorker` processes ran and the cook finished.
- First Development package (`Saved/DevBuild`) ran the match but logged 32 `Failed to find object` warnings (audio, `M_PD_FX_*`/decal materials, `NS_PD_*`, `BB_PDBot`): only 174 PD files had been cooked (referenced ones). After the packaging settings: 182 PD content files cooked, `BUILD SUCCESSFUL`, and the packaged run had 0 `Failed to find object` / `SkipPackage` lines.
- Development package run (`Saved/DevBuild/Windows/Project Destruction/Binaries/Win64/ProjectDestruction.exe "/Game/PD/Maps/PD_BattleMap?Bots=4?AutoQuit=14" -windowed -ResX=1280 -ResY=720 -abslog=...`): `Bots option '4' -> TestBotCount=4`, 4 bots spawned, map loaded, `AutoQuit timer fired`, `RUN_EXIT=0`. `?UITest=1?Bots=0?AutoQuit=16` saved `PDUIHud/Menu/Stats/End.png` in the staged `Saved/Screenshots`; viewed HUD and end screen screenshots: map, view model, HUD, TRAINING list and match-complete screen render correctly, 0 errors.
- Shipping package: `Packaged/Windows/ProjectDestruction.exe` (168 KB launcher) and `Packaged/Windows/Project Destruction/Binaries/Win64/ProjectDestruction-Win64-Shipping.exe` (147 MB); total 576 MB. Started through the launcher; the game window `Project Destruction` opened full screen (3840x2160), responsive. Window screenshots showed a live match: training list with MOVE ticked, HUD clock 0:08 -> 0:25 -> 0:50, weapon and ammo readout, first-person view model, then the player in the plane above the buildings. No editor process involved. The game was left running in the foreground.
- Shipping launch behavior: Shipping builds strip the command-line map URL in the engine (`appGetStartupMap`: `CommandLine = NULL` under `UE_BUILD_SHIPPING`), so `?Bots/?AutoQuit/?UITest/?Start=1` have no effect there. The engine loads `GameDefaultMap` with `Name=Player`; `Options.IsEmpty()` is false, so the match starts directly (start screen is not shown on a packaged launch). Development package keeps the hooks.
- Not verified: gamepad and keyboard input in the Shipping build, pause/quit menu in Shipping, a full match to the end screen in Shipping, Shipping logs (logging is compiled out).

## 32. Realism Pass: Normal Maps, Lighting and Lens Effects (Dec 31, 2026)

### 32.1 What was built
- **Normal maps**: `Tools/pd_textures.py` also writes `T_*_N.png` (512x512 tangent-space normal maps from the luminance height of each surface texture, periodic Sobel so they tile; brick is inverted because mortar is bright; per-texture strength in `NORMAL_DEFS`). 20 new files; `Tools/tex_src` has 40 PNGs.
- **Master material `M_PD_Surface`** (`Tools/pd_textures_import.py`): imports `_N` as normal-map textures (sRGB off, `TC_NORMALMAP`). The graph is world-space normal (`tangent_space_normal = False`): 3 extra `NormalTex` samples with the same triplanar UVs, decoded and swizzled to world axes, weighted by |world normal|, added to `VertexNormalWS * NormalStrength`, normalized and connected to Normal. The normal map B channel (cavity) is blended world-aligned: base color is multiplied by `0.65 + 0.35 * cavity` (darkening in grooves), roughness by `1 + RoughnessVariation * (1 - cavity)`. New params `NormalStrength` (1.0; 0.6 painted/car; 0.35 glass/water/lamp) and `RoughnessVariation` (0.35). 85 expressions, 31 instances, no link/connect failures.
- **Emissive night materials `M_NE_*`** (`Tools/pd_nightmaps.py`, lit windows, neon, head/tail lights): they share `M_PD_Surface`, so `make_materials` sets `NormalTex = T_Glass_N`, `NormalStrength 0.25` and `RoughnessVariation 0.0`; without this they fell back to the master default `T_Asphalt_N` and showed asphalt bumps.
- **Day map lighting** (`Tools/pd_battlemap.py`): sun pitch -28 / yaw 40, 11.0 lux, (255,226,192), shadow distance 12000, light source angle 1.1, volumetric scattering 1.5; SkyLight 1.0; HeightFog density 0.0075, start 900, falloff 0.28, max opacity 0.90; volumetric fog on (albedo 235/232/225, scattering distribution 0.65, extinction 1.4, view distance 12000). Map has 1489 actors (Lighting 16).
- **Night maps** (`Tools/pd_nightmaps.py`, `add_night_lighting(fog_density=0.008)`): moon pitch -38, 0.72 lux, (165,190,255); CityGlow 0.5; HeightFog density 0.008 on Manhattan and 0.005 on Harbor, start 700, falloff 0.20, max opacity 0.88; volumetric fog on (albedo 190/200/230, distribution 0.60, extinction 2.0, view distance 9000). Manhattan 1349 actors (Lighting 48), Harbor 910 (Lighting 34).
- **No map PostProcessVolume**: both map generators no longer create one. All post settings come from one place, `FX/PDPostProcess.cpp` (`FPDPostProcess::ApplyToWorld`, priority 10 unbound runtime volume), so the old map values (exposure -0.55/-0.35, bloom 0.28/0.65, AO, vignette, grain, sharpen, contrast) were dead and were removed.
- **Lens and image effects** (`FX/PDPostProcess.cpp`): tone mapping and grade as in section 28, plus exposure bias, bloom intensity, AO intensity, screen-space reflections (intensity/quality/max roughness), lens flare, chromatic fringe, motion blur, film grain and vignette. Shared by day and night: bloom threshold -0.10, AO radius 170, motion blur max 2.5, sharpen 0.55. Day: exposure -0.30, bloom 0.45, AO 0.95, SSR 70/75/0.6, flare 0.10, fringe 0.25, motion 0.22, grain 0.10, vignette 0.36. Night: exposure -0.15, bloom 0.95, AO 1.05, SSR 85/80/0.5, flare 0.22, fringe 0.35, motion 0.28, grain 0.14, vignette 0.46. New log line `PDPostProcess: lens effects applied on <map> (...)`.

### 32.2 Verified (Dec 31, 2026)
- `python Tools/pd_textures.py`: 40 PNGs. `pd_textures_import.py`: `textures imported: 40 / 40`, master 85 expressions, `instances made: 31 / 31`, `STATUS OK`. `pd_battlemap.py` and `pd_nightmaps.py`: `STATUS SAVED` for all three maps, no `ERR` lines in the reports.
- Build `BUILD_EXIT=0`.
- Offscreen UI runs (`?Bots=0?UITest=1?AutoQuit=22`, 1280x720, 0 `Error:` / missing-object / material-compile lines): day run logs the day grade + `lens effects applied ... exposure=-0.30 bloom=0.45 ao=0.95/170 ssr=70/75 flare=0.10 motion=0.22 sharpen=0.55`; Manhattan run logs the night grade + `exposure=-0.15 bloom=0.95 ao=1.05/170 ssr=85/80 ...`. PDPerf: 60 FPS capped on both runs.
- Screenshots viewed (downscaled): day HUD (bricks show mortar depth and relief, stronger warm light and haze), night HUD of Manhattan Night (neon bloom, asphalt reflections of taxis and lamps, colored haze; lit windows smooth after the `M_NE_*` normal fix).
- `bash Tools/pd_smoke_test.sh 45`: `Checks passed: 95/95`, `RESULT: PASS`, `SMOKE_EXIT=0`.
- **Review pass (same day)**: emissive `M_NE_*` normal fix, Harbor fog density kept at 0.005 (was overwritten to 0.008), unused `add_night_lighting` parameters removed, map PostProcessVolume blocks removed from both generators, shared lens constants extracted in `PDPostProcess.cpp`, header comment updated. After the changes: all maps regenerated (`STATUS SAVED`, no `ERR`), build `BUILD_EXIT=0`, short offscreen runs with 0 errors on all four maps (`PD_FiringRange`, `PD_HarborNight`, `PD_ManhattanNight`, `PD_BattleMap`), day and night lens log lines as above, PDPerf 58-60 FPS in 5 s windows including one startup spike per run. `PD_FiringRange` uses no `M_T_*`/`M_PD_Surface` material (no normal maps there); it only gets the runtime grade and lens effects.
- Tried and removed earlier: VolumetricCloud actor on the day map with the engine default cloud material (`/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst`). Clouds were not visible in the checked view, one sample-scale property name did not exist (`reflection_view_sample_count_scale`), and the last day perf window dropped to 58 FPS, so the block was removed.
- **Shipping rebuild (same day)**: `RunUAT BuildCookRun ... -clientconfig=Shipping ... -AdditionalCookerOptions="-noxgecontroller"` -> `BUILD SUCCESSFUL`, `PACK_SHIP_EXIT=0`, `Packaged/Windows` 581 MB, manifest lists the new `T_*_N` assets and `M_PD_Surface`. Launched `Packaged/Windows/ProjectDestruction.exe` outside the editor (launcher PID 26908 -> `ProjectDestruction-Win64-Shipping.exe` PID 15656, full screen 3840x2160); window screenshots showed a live match with the new look (brick relief, warm light and haze, M4A1 view model, HUD) and the clock moved 0:30 -> 1:01. No editor process ran.
- Not verified: close-up look (walls at 1 m), FPS in the Shipping build with 8 bots and many FX at 4K.
