#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "PDCoreTypes.generated.h"

/** Body zone used for damage multipliers. */
UENUM(BlueprintType)
enum class EPDHitZone : uint8
{
	None,
	Head,
	Torso,
	Limb
};

/** High-level omnimovement state. AnimBP reads this. */
UENUM(BlueprintType)
enum class EPDMovementState : uint8
{
	Idle,
	Walking,
	Sprinting,
	Sliding,
	Mantling,
	Diving,
	Prone,
	Airborne
};

/** Weapon trigger mode. */
UENUM(BlueprintType)
enum class EPDWeaponFireMode : uint8
{
	SemiAuto,
	FullAuto,
	Burst
};

/** Ballistic path for a weapon shot. */
UENUM(BlueprintType)
enum class EPDBallisticMode : uint8
{
	Hitscan,
	Projectile
};

/** Gunshot sound family. Selects the gunshot wave (sound layers, length and weight). */
UENUM(BlueprintType)
enum class EPDWeaponSoundClass : uint8
{
	Pistol,
	Magnum,
	SMG,
	Shotgun,
	Rifle,
	LMG,
	Sniper,
	Launcher
};

/** Tactical or lethal equipment slot. */
UENUM(BlueprintType)
enum class EPDEquipmentType : uint8
{
	Tactical,
	Lethal
};

/** Equipment state machine state. */
UENUM(BlueprintType)
enum class EPDEquipmentState : uint8
{
	Ready,
	Equipping,
	Active,
	Cooldown
};

/** Custom trace channel aliases. Keep in sync with Config/DefaultEngine.ini. */
namespace PDChannels
{
	inline constexpr ECollisionChannel WeaponTrace = ECC_GameTraceChannel1;
	inline constexpr ECollisionChannel ProjectileTrace = ECC_GameTraceChannel2;
}
