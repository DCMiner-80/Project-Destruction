#pragma once

#include "CoreMinimal.h"
#include "PDCoreTypes.h"
#include "PDWeaponTypes.generated.h"

/**
 * Deterministic recoil curve. Samples are precomputed and fixed-size.
 * No RNG is used here: the sample at a normalized shot index is a pure O(1) lookup.
 */
USTRUCT(BlueprintType)
struct FPDRecoilCurve
{
	GENERATED_BODY()

	static constexpr int32 SampleCount = 16;

	/** Curve samples across the magazine, normally in the range 0..1 (signed for horizontal curves). */
	UPROPERTY(EditDefaultsOnly, Category = "PD|Weapons|Recoil")
	float Samples[16] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };

	/** Deterministic O(1) linear sample. NormalizedTime is clamped to 0..1. (Plain C++: UFUNCTION is not allowed in a USTRUCT.) */
	float Sample(float NormalizedTime) const
	{
		const float T = FMath::Clamp(NormalizedTime, 0.f, 1.f);
		const float Scaled = T * static_cast<float>(SampleCount - 1);
		const int32 Index = FMath::Clamp(FMath::FloorToInt(Scaled), 0, SampleCount - 1);
		const int32 NextIndex = FMath::Min(Index + 1, SampleCount - 1);
		const float Alpha = Scaled - static_cast<float>(Index);
		return FMath::Lerp(Samples[Index], Samples[NextIndex], Alpha);
	}

	/** Fill the curve from StartValue to EndValue with an optional power shaping. */
	void InitializeRamp(float StartValue, float EndValue, float Power = 1.f)
	{
		const float P = FMath::Max(Power, KINDA_SMALL_NUMBER);
		for (int32 i = 0; i < SampleCount; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(SampleCount - 1);
			Samples[i] = FMath::Lerp(StartValue, EndValue, FMath::Pow(T, P));
		}
	}

	/** Alternating-sign pattern with exponential decay (horizontal recoil). */
	void InitializeZigzag(float Amplitude, float Decay = 0.85f)
	{
		for (int32 i = 0; i < SampleCount; ++i)
		{
			const float Sign = (i & 1) ? -1.f : 1.f;
			Samples[i] = Sign * Amplitude * FMath::Pow(Decay, static_cast<float>(i));
		}
	}

	static FPDRecoilCurve MakeRamp(float StartValue, float EndValue, float Power = 1.f)
	{
		FPDRecoilCurve Curve;
		Curve.InitializeRamp(StartValue, EndValue, Power);
		return Curve;
	}

	static FPDRecoilCurve MakeZigzag(float Amplitude, float Decay = 0.85f)
	{
		FPDRecoilCurve Curve;
		Curve.InitializeZigzag(Amplitude, Decay);
		return Curve;
	}
};

/** Full configuration for one weapon slot. Runtime ammo lives in UPDWeaponComponent. */
USTRUCT(BlueprintType)
struct FPDWeaponConfig
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons")
	FName WeaponId = FName("AR_PD_Default");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons")
	EPDWeaponFireMode FireMode = EPDWeaponFireMode::FullAuto;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons")
	EPDBallisticMode BallisticMode = EPDBallisticMode::Hitscan;

	/** Base body damage. Hit-zone multipliers are applied by UPDHealthComponent. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float Damage = 24.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float FireRateRPM = 720.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	int32 BurstCount = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float ProjectileSpeed = 24000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float MaxRange = 15000.f;

	/** Full damage up to this distance (cm). Beyond it the bullet loses energy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics", meta = (ClampMin = "0.0"))
	float DamageFalloffStart = 3500.f;

	/** Distance (cm) where bullet damage has fallen to MinDamageFraction of full damage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics", meta = (ClampMin = "0.0"))
	float DamageFalloffEnd = 12000.f;

	/** Remaining damage multiplier at DamageFalloffEnd and beyond (0..1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinDamageFraction = 0.55f;

	/** Gunshot sound family: selects the gunshot wave played on every shot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Feel")
	EPDWeaponSoundClass SoundClass = EPDWeaponSoundClass::Rifle;

	/** Number of hitscan traces per trigger pull (shotgun pellets). 1 = one bullet. Projectile weapons always fire one projectile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics", meta = (ClampMin = "1", ClampMax = "32"))
	int32 PelletCount = 1;

	/** Full cone angle in degrees for the extra pellets, around the primary shot direction (same convention as spread). Used only when PelletCount > 1. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float PelletSpreadDegrees = 0.f;

	/** Muzzle offset in view space (X forward, Y right, Z up). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	FVector MuzzleOffset = FVector(45.f, 8.f, -12.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	int32 MagazineSize = 30;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	int32 ReserveAmmo = 150;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	float ReloadTime = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	bool bAutoReloadOnEmpty = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|ADS")
	float ADSFieldOfView = 55.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|ADS")
	float ADSInterpSpeed = 16.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float BaseSpreadDegrees = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float AdsSpreadMultiplier = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float SprintSpreadPenalty = 1.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float SlideSpreadPenalty = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float AirSpreadPenalty = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float BloomPerShot = 0.22f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float MaxBloom = 2.0f;

	/** Bloom recovered per second. Kept below BloomPerShot / fire interval at 720 RPM so sustained fire opens the spread. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float BloomRecoveryPerSecond = 0.9f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Spread")
	float MaxSpreadDegrees = 6.0f;

	/** Vertical recoil shape (0..1 samples) multiplied by RecoilVerticalKick. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	FPDRecoilCurve RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.55f, 0.8f);

	/** Horizontal recoil shape (signed samples) multiplied by RecoilHorizontalKick. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	FPDRecoilCurve RecoilHorizontal = FPDRecoilCurve::MakeZigzag(1.0f, 0.85f);

	/** Degrees of pitch kick per shot at curve sample 1.0. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	float RecoilVerticalKick = 0.42f;

	/** Degrees of yaw kick per shot at curve sample 1.0. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	float RecoilHorizontalKick = 0.22f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	float RecoilRiseSpeed = 30.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	float RecoilRecoverySpeed = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	float RecoilRecoveryDelay = 0.12f;

	/** A pause longer than this resets the deterministic shot index. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Recoil")
	float RecoilResetTime = 0.35f;

	/** Spring-damper stiffness for first-person weapon sway. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Feel")
	float SwayStiffness = 90.f;

	/** Spring-damper damping. Default equals critical damping for Stiffness (2 * sqrt(90)). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Feel")
	float SwayDamping = 19.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Feel")
	float SwayLookScale = 0.05f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Feel")
	float SwayMaxAngle = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Feel")
	float SwayAdsMultiplier = 0.35f;

	/** Human-readable weapon name shown on the HUD. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons")
	FString DisplayName = TEXT("M4A1 Assault Rifle");

	/** Bullet travel speed in cm/s (every weapon fires a real travelling bullet). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float BulletSpeed = 42000.f;

	/** Gravity multiplier for the bullet (0 = flat, 0.55 = grenade launcher arc). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float BulletGravity = 0.f;

	/** Explosion radius in cm. > 0 turns the round into an exploding rocket / grenade round. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float ExplosionRadius = 0.f;

	/** Radial explosion damage at the centre of an exploding round. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float ExplosionDamage = 0.f;

	/** Tracer size multiplier. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float TracerScale = 1.f;

	/** Muzzle flash size multiplier. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	float MuzzleFlashScale = 1.f;

	/** Shell casing length in cm (0 = no casing, e.g. rocket launchers). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	float CasingLength = 4.5f;

	/** Shell casing radius in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	float CasingRadius = 0.95f;

	/** Shell casing colour (linear RGB). Default is brass; shotgun hulls are dark red. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ammo")
	FLinearColor CasingColor = FLinearColor(0.75f, 0.52f, 0.12f, 1.f);

	/** Shell ejection port offset in view space (X forward, Y right, Z up), cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Weapons|Ballistics")
	FVector EjectOffset = FVector(20.f, 9.f, -8.f);

	/** Seconds between shots. */
	float GetFireInterval() const
	{
		return FireRateRPM > KINDA_SMALL_NUMBER ? 60.f / FireRateRPM : 0.1f;
	}
};
