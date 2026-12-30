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
| Bot Blueprint | `/Game/PD/Blueprints/BP_PDBot` | Subclass of `APDCharacter`, AI Controller Class = `PDBotAIController`. GameMode attaches a greybox cube body at spawn. |
| Blackboard | `/Game/PD/AI/BB_PDBot` | Keys: `TargetActor` (Object), `StrafePoint` (Vector), `LastKnownLocation` (Vector), plus `SelfActor`. |
| Behavior Tree | `/Game/PD/AI/BT_PDBot` | Empty template: Python cannot set `RootNode` / `BlackboardAsset`. When `RootNode` is null, `APDBotAIController::OnPossess` makes a transient per-controller copy (`DuplicateObject<UBehaviorTree>(BehaviorTreeAsset, this)` in `RuntimeBehaviorTree`, never saved, never changes the loaded asset) and `BuildRuntimeBehaviorTree(Tree)` fills the copy: Selector -> Sequence [`SelectStrafePoint`, `StrafeToTarget`, `FireAtTarget`, `Wait` 0.5s] and fallback Sequence [`FireAtTarget`, `Wait` 0.5s]. The copy loads `BB_PDBot` when `BlackboardAsset` is null. |
| HUD | `/Game/PD/UI/WBP_PD_HUD` | Widget Blueprint, class `WBP_PD_HUD_C`, empty layout. `UPDHUDWidget::NativePaint` draws the HUD itself: crosshair with gap that follows weapon spread (4 px per spread degree; hip gap 7 px + 4 px/deg, base 0.5 deg = 9 px, max 2.5 deg = 17 px; ADS reticle: 3 px gap + spread, 7 px ticks instead of 11 px), center dot, hit marker (white hit, yellow headshot, red kill; 0.25 s), dimmed crosshair + yellow `RELOADING` text while reloading, health bar + `HP cur / max` (bottom-left), ammo `cur / reserve` (bottom-right), and a `YOU DIED` / `Respawning...` screen while dead. Values come from the gameplay delegates; no tick, the widget repaints on Invalidate. Add UMG widgets in the Blueprint only to extend it; the `Update*` / `Show*` events still fire. |
| Audio | `/Game/PD/Audio/SW_*` (8), `SC_*` (8) | Synthesized placeholder waves and sound cues. `UPDAudioManagerComponent::BeginPlay` loads `SC_<Name>` for the 8 cue slots when `CueSettings` is empty. |

Runtime notes:
- Navmesh: `Config/DefaultEngine.ini` sets `[/Script/NavigationSystem.NavigationData] RuntimeGeneration=Dynamic` so the navmesh is built at runtime from the bounds volume. The greybox bot cube (`PDBotBodyMesh` in `SpawnTestBots`) has `NoCollision`, no overlap events and `SetCanEverAffectNavigation(false)`: before this fix the moving nav-relevant mesh made the runtime navmesh rebuild tiles every frame (784 tile builds per run, 120 of 150 `MoveToLocation` calls failed). After the fix: 4 tile builds, 255 of 259 moves succeeded (the 4 failures happen at spawn while the first tiles build).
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
  -> X/Y/Z texture samples blended by the vertex normal weight, multiplied by `Tint`). Parameters:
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
