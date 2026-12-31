#include "Weapons/PDWeaponCatalog.h"

namespace
{
	constexpr int32 PDWeaponCount = 17;

	const FLinearColor BrassCasing(0.75f, 0.52f, 0.12f, 1.f);
	const FLinearColor ShotgunHullCasing(0.45f, 0.06f, 0.04f, 1.f);

	FPDWeaponConfig& AddWeapon(TArray<FPDWeaponConfig>& Out, const TCHAR* Id, const TCHAR* Name)
	{
		FPDWeaponConfig& W = Out.AddDefaulted_GetRef();
		W.WeaponId = FName(Id);
		W.DisplayName = FString(Name);
		return W;
	}
}

int32 PDWeaponCatalog::GetWeaponCount()
{
	return PDWeaponCount;
}

void PDWeaponCatalog::BuildDefaultLoadout(TArray<FPDWeaponConfig>& OutWeapons)
{
	OutWeapons.Reset();
	OutWeapons.Reserve(PDWeaponCount);

	// ------------------------------------------------------------------ 0: AR_PD_Default (M4A1-style 5.56 rifle)
	// Original tuned defaults: 24 damage, 720 RPM, 30/150, 2.0 s reload, 0.5 deg base spread. Bots fire slot 0.
	{
		FPDWeaponConfig& AR = AddWeapon(OutWeapons, TEXT("AR_PD_Default"), TEXT("M4A1 Assault Rifle"));
		AR.BulletSpeed = 46000.f;
		AR.TracerScale = 1.0f;
		AR.MuzzleFlashScale = 1.0f;
		AR.CasingLength = 4.6f;
		AR.CasingRadius = 0.95f;
		AR.CasingColor = BrassCasing;
		AR.EjectOffset = FVector(22.f, 9.f, -8.f);
	}

	// ------------------------------------------------------------------ 1: SMG_PD_MP5 (9 mm submachine gun)
	{
		FPDWeaponConfig& SMG = AddWeapon(OutWeapons, TEXT("SMG_PD_MP5"), TEXT("MP5 Submachine Gun"));
		SMG.FireMode = EPDWeaponFireMode::FullAuto;
		SMG.BallisticMode = EPDBallisticMode::Hitscan;
		SMG.Damage = 18.f;
		SMG.FireRateRPM = 850.f;
		SMG.MaxRange = 9000.f;
		SMG.DamageFalloffStart = 1200.f;
		SMG.DamageFalloffEnd = 6500.f;
		SMG.MinDamageFraction = 0.35f;
		SMG.SoundClass = EPDWeaponSoundClass::SMG;
		SMG.MuzzleOffset = FVector(38.f, 6.f, -10.f);
		SMG.MagazineSize = 30;
		SMG.ReserveAmmo = 120;
		SMG.ReloadTime = 1.9f;
		SMG.ADSFieldOfView = 65.f;
		SMG.ADSInterpSpeed = 18.f;
		SMG.BaseSpreadDegrees = 0.7f;
		SMG.AdsSpreadMultiplier = 0.4f;
		SMG.BloomPerShot = 0.16f;
		SMG.MaxBloom = 1.8f;
		SMG.MaxSpreadDegrees = 5.5f;
		SMG.RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.5f, 0.8f);
		SMG.RecoilHorizontal = FPDRecoilCurve::MakeZigzag(1.0f, 0.8f);
		SMG.RecoilVerticalKick = 0.26f;
		SMG.RecoilHorizontalKick = 0.16f;
		SMG.RecoilRiseSpeed = 34.f;
		SMG.RecoilRecoverySpeed = 12.f;
		SMG.SwayLookScale = 0.04f;
		SMG.BulletSpeed = 36000.f;
		SMG.TracerScale = 0.8f;
		SMG.MuzzleFlashScale = 0.9f;
		SMG.CasingLength = 3.4f;
		SMG.CasingRadius = 0.9f;
		SMG.CasingColor = BrassCasing;
		SMG.EjectOffset = FVector(16.f, 7.f, -6.f);
	}

	// ------------------------------------------------------------------ 2: SG_PD_M870 (12 gauge pump shotgun)
	// 9 pellets x 12 damage in a 3.2 deg cone, 75 RPM.
	{
		FPDWeaponConfig& SG = AddWeapon(OutWeapons, TEXT("SG_PD_M870"), TEXT("M870 Pump Shotgun"));
		SG.FireMode = EPDWeaponFireMode::SemiAuto;
		SG.BallisticMode = EPDBallisticMode::Hitscan;
		SG.Damage = 12.f;
		SG.PelletCount = 9;
		SG.PelletSpreadDegrees = 3.2f;
		SG.FireRateRPM = 75.f;
		SG.MaxRange = 3500.f;
		SG.DamageFalloffStart = 500.f;
		SG.DamageFalloffEnd = 3200.f;
		SG.MinDamageFraction = 0.12f;
		SG.SoundClass = EPDWeaponSoundClass::Shotgun;
		SG.MuzzleOffset = FVector(48.f, 6.f, -10.f);
		SG.MagazineSize = 6;
		SG.ReserveAmmo = 24;
		SG.ReloadTime = 2.8f;
		SG.ADSFieldOfView = 70.f;
		SG.BaseSpreadDegrees = 0.5f;
		SG.AdsSpreadMultiplier = 0.6f;
		SG.BloomPerShot = 0.f;
		SG.MaxBloom = 0.f;
		SG.MaxSpreadDegrees = 6.f;
		SG.RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.8f, 0.8f);
		SG.RecoilVerticalKick = 1.4f;
		SG.RecoilHorizontalKick = 0.5f;
		SG.RecoilRiseSpeed = 24.f;
		SG.RecoilRecoverySpeed = 8.f;
		SG.RecoilRecoveryDelay = 0.2f;
		SG.RecoilResetTime = 0.6f;
		SG.BulletSpeed = 28000.f;
		SG.TracerScale = 0.6f;
		SG.MuzzleFlashScale = 1.7f;
		SG.CasingLength = 5.6f;
		SG.CasingRadius = 1.15f;
		SG.CasingColor = ShotgunHullCasing;
		SG.EjectOffset = FVector(20.f, 8.f, -7.f);
	}

	// ------------------------------------------------------------------ 3: DMR_PD_Mk14 (7.62 mm semi-auto marksman rifle)
	{
		FPDWeaponConfig& DMR = AddWeapon(OutWeapons, TEXT("DMR_PD_Mk14"), TEXT("Mk14 Marksman Rifle"));
		DMR.FireMode = EPDWeaponFireMode::SemiAuto;
		DMR.BallisticMode = EPDBallisticMode::Hitscan;
		DMR.Damage = 55.f;
		DMR.FireRateRPM = 300.f;
		DMR.MaxRange = 15000.f;
		DMR.DamageFalloffStart = 5000.f;
		DMR.DamageFalloffEnd = 15000.f;
		DMR.MinDamageFraction = 0.75f;
		DMR.SoundClass = EPDWeaponSoundClass::Rifle;
		DMR.MuzzleOffset = FVector(55.f, 8.f, -12.f);
		DMR.MagazineSize = 20;
		DMR.ReserveAmmo = 80;
		DMR.ReloadTime = 2.4f;
		DMR.ADSFieldOfView = 42.f;
		DMR.ADSInterpSpeed = 14.f;
		DMR.BaseSpreadDegrees = 0.35f;
		DMR.AdsSpreadMultiplier = 0.25f;
		DMR.BloomPerShot = 0.45f;
		DMR.MaxBloom = 2.2f;
		DMR.MaxSpreadDegrees = 6.f;
		DMR.RecoilVerticalKick = 0.85f;
		DMR.RecoilHorizontalKick = 0.3f;
		DMR.RecoilRiseSpeed = 26.f;
		DMR.RecoilRecoverySpeed = 9.f;
		DMR.RecoilRecoveryDelay = 0.15f;
		DMR.RecoilResetTime = 0.5f;
		DMR.BulletSpeed = 62000.f;
		DMR.TracerScale = 1.3f;
		DMR.MuzzleFlashScale = 1.3f;
		DMR.CasingLength = 5.2f;
		DMR.CasingRadius = 1.05f;
		DMR.CasingColor = BrassCasing;
		DMR.EjectOffset = FVector(22.f, 9.f, -8.f);
	}

	// ------------------------------------------------------------------ 4: Pistol_PD_M9 (9 mm service pistol)
	{
		FPDWeaponConfig& Pistol = AddWeapon(OutWeapons, TEXT("Pistol_PD_M9"), TEXT("M9 Service Pistol"));
		Pistol.FireMode = EPDWeaponFireMode::SemiAuto;
		Pistol.BallisticMode = EPDBallisticMode::Hitscan;
		Pistol.Damage = 32.f;
		Pistol.FireRateRPM = 450.f;
		Pistol.MaxRange = 8000.f;
		Pistol.DamageFalloffStart = 1000.f;
		Pistol.DamageFalloffEnd = 6500.f;
		Pistol.MinDamageFraction = 0.40f;
		Pistol.SoundClass = EPDWeaponSoundClass::Pistol;
		Pistol.MuzzleOffset = FVector(30.f, 6.f, -8.f);
		Pistol.MagazineSize = 15;
		Pistol.ReserveAmmo = 45;
		Pistol.ReloadTime = 1.5f;
		Pistol.ADSFieldOfView = 70.f;
		Pistol.ADSInterpSpeed = 20.f;
		Pistol.BaseSpreadDegrees = 0.6f;
		Pistol.AdsSpreadMultiplier = 0.4f;
		Pistol.BloomPerShot = 0.25f;
		Pistol.MaxBloom = 1.6f;
		Pistol.MaxSpreadDegrees = 5.f;
		Pistol.RecoilVerticalKick = 0.5f;
		Pistol.RecoilHorizontalKick = 0.22f;
		Pistol.RecoilRiseSpeed = 34.f;
		Pistol.RecoilRecoverySpeed = 14.f;
		Pistol.RecoilResetTime = 0.25f;
		Pistol.BulletSpeed = 32000.f;
		Pistol.TracerScale = 0.7f;
		Pistol.MuzzleFlashScale = 0.8f;
		Pistol.CasingLength = 3.0f;
		Pistol.CasingRadius = 0.82f;
		Pistol.CasingColor = BrassCasing;
		Pistol.EjectOffset = FVector(14.f, 6.f, -4.f);
	}

	// ------------------------------------------------------------------ 5: AR_PD_AKM (7.62 mm assault rifle, wood furniture)
	{
		FPDWeaponConfig& AK = AddWeapon(OutWeapons, TEXT("AR_PD_AKM"), TEXT("AKM Assault Rifle"));
		AK.FireMode = EPDWeaponFireMode::FullAuto;
		AK.Damage = 30.f;
		AK.FireRateRPM = 600.f;
		AK.MaxRange = 15000.f;
		AK.DamageFalloffStart = 3000.f;
		AK.DamageFalloffEnd = 12000.f;
		AK.MinDamageFraction = 0.55f;
		AK.SoundClass = EPDWeaponSoundClass::Rifle;
		AK.MuzzleOffset = FVector(50.f, 8.f, -12.f);
		AK.MagazineSize = 30;
		AK.ReserveAmmo = 150;
		AK.ReloadTime = 2.5f;
		AK.ADSFieldOfView = 55.f;
		AK.BaseSpreadDegrees = 0.8f;
		AK.AdsSpreadMultiplier = 0.35f;
		AK.BloomPerShot = 0.28f;
		AK.MaxBloom = 2.2f;
		AK.MaxSpreadDegrees = 6.f;
		AK.RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.6f, 0.85f);
		AK.RecoilHorizontal = FPDRecoilCurve::MakeZigzag(1.0f, 0.82f);
		AK.RecoilVerticalKick = 0.62f;
		AK.RecoilHorizontalKick = 0.34f;
		AK.RecoilRiseSpeed = 28.f;
		AK.RecoilRecoverySpeed = 9.f;
		AK.RecoilRecoveryDelay = 0.14f;
		AK.RecoilResetTime = 0.4f;
		AK.BulletSpeed = 41000.f;
		AK.TracerScale = 1.1f;
		AK.MuzzleFlashScale = 1.15f;
		AK.CasingLength = 4.8f;
		AK.CasingRadius = 1.1f;
		AK.CasingColor = BrassCasing;
		AK.EjectOffset = FVector(22.f, 9.f, -8.f);
	}

	// ------------------------------------------------------------------ 6: BR_PD_M16A4 (5.56 mm three-round burst rifle)
	{
		FPDWeaponConfig& M16 = AddWeapon(OutWeapons, TEXT("BR_PD_M16A4"), TEXT("M16A4 Burst Rifle"));
		M16.FireMode = EPDWeaponFireMode::Burst;
		M16.BurstCount = 3;
		M16.Damage = 33.f;
		M16.FireRateRPM = 900.f;
		M16.MaxRange = 15000.f;
		M16.DamageFalloffStart = 4000.f;
		M16.DamageFalloffEnd = 13000.f;
		M16.MinDamageFraction = 0.60f;
		M16.SoundClass = EPDWeaponSoundClass::Rifle;
		M16.MuzzleOffset = FVector(50.f, 8.f, -12.f);
		M16.MagazineSize = 30;
		M16.ReserveAmmo = 150;
		M16.ReloadTime = 2.2f;
		M16.ADSFieldOfView = 55.f;
		M16.BaseSpreadDegrees = 0.45f;
		M16.AdsSpreadMultiplier = 0.3f;
		M16.BloomPerShot = 0.3f;
		M16.MaxBloom = 2.2f;
		M16.MaxSpreadDegrees = 6.f;
		M16.RecoilVerticalKick = 0.42f;
		M16.RecoilHorizontalKick = 0.2f;
		M16.RecoilRiseSpeed = 30.f;
		M16.RecoilRecoverySpeed = 11.f;
		M16.RecoilResetTime = 0.4f;
		M16.BulletSpeed = 48000.f;
		M16.TracerScale = 1.0f;
		M16.MuzzleFlashScale = 1.05f;
		M16.CasingLength = 4.6f;
		M16.CasingRadius = 0.95f;
		M16.CasingColor = BrassCasing;
		M16.EjectOffset = FVector(22.f, 9.f, -8.f);
	}

	// ------------------------------------------------------------------ 7: SMG_PD_Vector (.45 ACP low-recoil SMG)
	{
		FPDWeaponConfig& Vec = AddWeapon(OutWeapons, TEXT("SMG_PD_Vector"), TEXT("Vector Submachine Gun"));
		Vec.FireMode = EPDWeaponFireMode::FullAuto;
		Vec.Damage = 20.f;
		Vec.FireRateRPM = 1100.f;
		Vec.MaxRange = 9000.f;
		Vec.DamageFalloffStart = 1200.f;
		Vec.DamageFalloffEnd = 6500.f;
		Vec.MinDamageFraction = 0.35f;
		Vec.SoundClass = EPDWeaponSoundClass::SMG;
		Vec.MuzzleOffset = FVector(38.f, 6.f, -10.f);
		Vec.MagazineSize = 25;
		Vec.ReserveAmmo = 125;
		Vec.ReloadTime = 1.8f;
		Vec.ADSFieldOfView = 60.f;
		Vec.ADSInterpSpeed = 19.f;
		Vec.BaseSpreadDegrees = 0.75f;
		Vec.AdsSpreadMultiplier = 0.4f;
		Vec.BloomPerShot = 0.12f;
		Vec.MaxBloom = 1.6f;
		Vec.MaxSpreadDegrees = 5.2f;
		Vec.RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.45f, 0.8f);
		Vec.RecoilHorizontal = FPDRecoilCurve::MakeZigzag(1.0f, 0.78f);
		Vec.RecoilVerticalKick = 0.18f;
		Vec.RecoilHorizontalKick = 0.12f;
		Vec.RecoilRiseSpeed = 38.f;
		Vec.RecoilRecoverySpeed = 14.f;
		Vec.RecoilResetTime = 0.25f;
		Vec.BulletSpeed = 34000.f;
		Vec.TracerScale = 0.75f;
		Vec.MuzzleFlashScale = 0.9f;
		Vec.CasingLength = 3.2f;
		Vec.CasingRadius = 0.88f;
		Vec.CasingColor = BrassCasing;
		Vec.EjectOffset = FVector(16.f, 7.f, -6.f);
	}

	// ------------------------------------------------------------------ 8: SMG_PD_P90 (5.7 mm bullpup PDW, 50-round magazine)
	{
		FPDWeaponConfig& P90 = AddWeapon(OutWeapons, TEXT("SMG_PD_P90"), TEXT("P90 Personal Defense Weapon"));
		P90.FireMode = EPDWeaponFireMode::FullAuto;
		P90.Damage = 20.f;
		P90.FireRateRPM = 900.f;
		P90.MaxRange = 10000.f;
		P90.DamageFalloffStart = 1400.f;
		P90.DamageFalloffEnd = 7500.f;
		P90.MinDamageFraction = 0.38f;
		P90.SoundClass = EPDWeaponSoundClass::SMG;
		P90.MuzzleOffset = FVector(36.f, 6.f, -10.f);
		P90.MagazineSize = 50;
		P90.ReserveAmmo = 150;
		P90.ReloadTime = 2.6f;
		P90.ADSFieldOfView = 60.f;
		P90.ADSInterpSpeed = 18.f;
		P90.BaseSpreadDegrees = 0.8f;
		P90.AdsSpreadMultiplier = 0.4f;
		P90.BloomPerShot = 0.14f;
		P90.MaxBloom = 1.8f;
		P90.MaxSpreadDegrees = 5.5f;
		P90.RecoilVerticalKick = 0.2f;
		P90.RecoilHorizontalKick = 0.14f;
		P90.RecoilRiseSpeed = 36.f;
		P90.RecoilRecoverySpeed = 13.f;
		P90.BulletSpeed = 40000.f;
		P90.TracerScale = 0.8f;
		P90.MuzzleFlashScale = 0.95f;
		P90.CasingLength = 3.4f;
		P90.CasingRadius = 0.88f;
		P90.CasingColor = BrassCasing;
		P90.EjectOffset = FVector(16.f, 7.f, -6.f);
	}

	// ------------------------------------------------------------------ 9: LMG_PD_M249 (5.56 mm belt-fed light machine gun)
	{
		FPDWeaponConfig& LMG = AddWeapon(OutWeapons, TEXT("LMG_PD_M249"), TEXT("M249 Light Machine Gun"));
		LMG.FireMode = EPDWeaponFireMode::FullAuto;
		LMG.Damage = 32.f;
		LMG.FireRateRPM = 750.f;
		LMG.MaxRange = 16000.f;
		LMG.DamageFalloffStart = 4000.f;
		LMG.DamageFalloffEnd = 13000.f;
		LMG.MinDamageFraction = 0.60f;
		LMG.SoundClass = EPDWeaponSoundClass::LMG;
		LMG.MuzzleOffset = FVector(55.f, 8.f, -12.f);
		LMG.MagazineSize = 100;
		LMG.ReserveAmmo = 200;
		LMG.ReloadTime = 5.5f;
		LMG.ADSFieldOfView = 58.f;
		LMG.ADSInterpSpeed = 13.f;
		LMG.BaseSpreadDegrees = 1.1f;
		LMG.AdsSpreadMultiplier = 0.4f;
		LMG.BloomPerShot = 0.14f;
		LMG.MaxBloom = 2.6f;
		LMG.MaxSpreadDegrees = 6.5f;
		LMG.RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.6f, 0.9f);
		LMG.RecoilVerticalKick = 0.5f;
		LMG.RecoilHorizontalKick = 0.32f;
		LMG.RecoilRiseSpeed = 26.f;
		LMG.RecoilRecoverySpeed = 8.f;
		LMG.RecoilRecoveryDelay = 0.14f;
		LMG.BulletSpeed = 45000.f;
		LMG.TracerScale = 1.15f;
		LMG.MuzzleFlashScale = 1.5f;
		LMG.CasingLength = 6.0f;
		LMG.CasingRadius = 1.2f;
		LMG.CasingColor = BrassCasing;
		LMG.EjectOffset = FVector(24.f, 10.f, -9.f);
	}

	// ------------------------------------------------------------------ 10: SR_PD_AWM (.338 bolt-action sniper rifle)
	{
		FPDWeaponConfig& AWM = AddWeapon(OutWeapons, TEXT("SR_PD_AWM"), TEXT("AWM Sniper Rifle"));
		AWM.FireMode = EPDWeaponFireMode::SemiAuto;
		AWM.Damage = 180.f;
		AWM.FireRateRPM = 40.f;
		AWM.MaxRange = 25000.f;
		AWM.DamageFalloffStart = 12000.f;
		AWM.DamageFalloffEnd = 25000.f;
		AWM.MinDamageFraction = 0.90f;
		AWM.SoundClass = EPDWeaponSoundClass::Sniper;
		AWM.MuzzleOffset = FVector(70.f, 8.f, -12.f);
		AWM.MagazineSize = 5;
		AWM.ReserveAmmo = 25;
		AWM.ReloadTime = 3.2f;
		AWM.ADSFieldOfView = 18.f;
		AWM.ADSInterpSpeed = 12.f;
		AWM.BaseSpreadDegrees = 0.15f;
		AWM.AdsSpreadMultiplier = 0.1f;
		AWM.BloomPerShot = 0.9f;
		AWM.MaxBloom = 3.0f;
		AWM.MaxSpreadDegrees = 6.f;
		AWM.RecoilVertical = FPDRecoilCurve::MakeRamp(1.0f, 0.85f, 0.8f);
		AWM.RecoilVerticalKick = 2.2f;
		AWM.RecoilHorizontalKick = 0.5f;
		AWM.RecoilRiseSpeed = 20.f;
		AWM.RecoilRecoverySpeed = 7.f;
		AWM.RecoilRecoveryDelay = 0.25f;
		AWM.RecoilResetTime = 1.2f;
		AWM.SwayLookScale = 0.03f;
		AWM.BulletSpeed = 85000.f;
		AWM.TracerScale = 1.9f;
		AWM.MuzzleFlashScale = 1.7f;
		AWM.CasingLength = 6.6f;
		AWM.CasingRadius = 1.3f;
		AWM.CasingColor = BrassCasing;
		AWM.EjectOffset = FVector(24.f, 9.f, -8.f);
	}

	// ------------------------------------------------------------------ 11: SG_PD_AA12 (auto shotgun, 8 pellets x 10 damage)
	{
		FPDWeaponConfig& AA12 = AddWeapon(OutWeapons, TEXT("SG_PD_AA12"), TEXT("AA-12 Auto Shotgun"));
		AA12.FireMode = EPDWeaponFireMode::FullAuto;
		AA12.Damage = 10.f;
		AA12.PelletCount = 8;
		AA12.PelletSpreadDegrees = 4.0f;
		AA12.FireRateRPM = 300.f;
		AA12.MaxRange = 3500.f;
		AA12.DamageFalloffStart = 500.f;
		AA12.DamageFalloffEnd = 3200.f;
		AA12.MinDamageFraction = 0.12f;
		AA12.SoundClass = EPDWeaponSoundClass::Shotgun;
		AA12.MuzzleOffset = FVector(46.f, 6.f, -10.f);
		AA12.MagazineSize = 8;
		AA12.ReserveAmmo = 32;
		AA12.ReloadTime = 3.0f;
		AA12.ADSFieldOfView = 70.f;
		AA12.BaseSpreadDegrees = 0.5f;
		AA12.AdsSpreadMultiplier = 0.6f;
		AA12.BloomPerShot = 0.f;
		AA12.MaxBloom = 0.f;
		AA12.MaxSpreadDegrees = 6.f;
		AA12.RecoilVerticalKick = 0.9f;
		AA12.RecoilHorizontalKick = 0.4f;
		AA12.RecoilRiseSpeed = 26.f;
		AA12.RecoilRecoverySpeed = 10.f;
		AA12.RecoilRecoveryDelay = 0.18f;
		AA12.RecoilResetTime = 0.5f;
		AA12.BulletSpeed = 28000.f;
		AA12.TracerScale = 0.6f;
		AA12.MuzzleFlashScale = 1.6f;
		AA12.CasingLength = 5.6f;
		AA12.CasingRadius = 1.15f;
		AA12.CasingColor = ShotgunHullCasing;
		AA12.EjectOffset = FVector(20.f, 8.f, -7.f);
	}

	// ------------------------------------------------------------------ 12: Pistol_PD_Deagle (.50 AE hand cannon)
	{
		FPDWeaponConfig& Deagle = AddWeapon(OutWeapons, TEXT("Pistol_PD_Deagle"), TEXT("Desert Eagle .50"));
		Deagle.FireMode = EPDWeaponFireMode::SemiAuto;
		Deagle.Damage = 65.f;
		Deagle.FireRateRPM = 240.f;
		Deagle.MaxRange = 9000.f;
		Deagle.DamageFalloffStart = 1800.f;
		Deagle.DamageFalloffEnd = 8500.f;
		Deagle.MinDamageFraction = 0.50f;
		Deagle.SoundClass = EPDWeaponSoundClass::Magnum;
		Deagle.MuzzleOffset = FVector(32.f, 6.f, -8.f);
		Deagle.MagazineSize = 7;
		Deagle.ReserveAmmo = 28;
		Deagle.ReloadTime = 1.9f;
		Deagle.ADSFieldOfView = 62.f;
		Deagle.ADSInterpSpeed = 18.f;
		Deagle.BaseSpreadDegrees = 0.55f;
		Deagle.AdsSpreadMultiplier = 0.35f;
		Deagle.BloomPerShot = 0.5f;
		Deagle.MaxBloom = 2.0f;
		Deagle.MaxSpreadDegrees = 5.5f;
		Deagle.RecoilVerticalKick = 1.3f;
		Deagle.RecoilHorizontalKick = 0.45f;
		Deagle.RecoilRiseSpeed = 30.f;
		Deagle.RecoilRecoverySpeed = 12.f;
		Deagle.RecoilRecoveryDelay = 0.16f;
		Deagle.RecoilResetTime = 0.35f;
		Deagle.BulletSpeed = 36000.f;
		Deagle.TracerScale = 0.95f;
		Deagle.MuzzleFlashScale = 1.35f;
		Deagle.CasingLength = 3.6f;
		Deagle.CasingRadius = 1.05f;
		Deagle.CasingColor = BrassCasing;
		Deagle.EjectOffset = FVector(14.f, 6.f, -4.f);
	}

	// ------------------------------------------------------------------ 13: Revolver_PD_357 (.357 magnum revolver)
	{
		FPDWeaponConfig& Revolver = AddWeapon(OutWeapons, TEXT("Revolver_PD_357"), TEXT(".357 Revolver"));
		Revolver.FireMode = EPDWeaponFireMode::SemiAuto;
		Revolver.Damage = 85.f;
		Revolver.FireRateRPM = 180.f;
		Revolver.MaxRange = 10000.f;
		Revolver.DamageFalloffStart = 2000.f;
		Revolver.DamageFalloffEnd = 9000.f;
		Revolver.MinDamageFraction = 0.55f;
		Revolver.SoundClass = EPDWeaponSoundClass::Magnum;
		Revolver.MuzzleOffset = FVector(36.f, 6.f, -8.f);
		Revolver.MagazineSize = 6;
		Revolver.ReserveAmmo = 30;
		Revolver.ReloadTime = 2.4f;
		Revolver.ADSFieldOfView = 55.f;
		Revolver.ADSInterpSpeed = 17.f;
		Revolver.BaseSpreadDegrees = 0.4f;
		Revolver.AdsSpreadMultiplier = 0.3f;
		Revolver.BloomPerShot = 0.6f;
		Revolver.MaxBloom = 2.2f;
		Revolver.MaxSpreadDegrees = 5.5f;
		Revolver.RecoilVerticalKick = 1.7f;
		Revolver.RecoilHorizontalKick = 0.4f;
		Revolver.RecoilRiseSpeed = 28.f;
		Revolver.RecoilRecoverySpeed = 11.f;
		Revolver.RecoilRecoveryDelay = 0.18f;
		Revolver.RecoilResetTime = 0.5f;
		Revolver.BulletSpeed = 38000.f;
		Revolver.TracerScale = 1.0f;
		Revolver.MuzzleFlashScale = 1.5f;
		Revolver.CasingLength = 3.2f;
		Revolver.CasingRadius = 1.15f;
		Revolver.CasingColor = BrassCasing;
		Revolver.EjectOffset = FVector(14.f, 6.f, -4.f);
	}

	// ------------------------------------------------------------------ 14: Pistol_PD_G18 (full-auto machine pistol)
	{
		FPDWeaponConfig& G18 = AddWeapon(OutWeapons, TEXT("Pistol_PD_G18"), TEXT("Glock 18 Machine Pistol"));
		G18.FireMode = EPDWeaponFireMode::FullAuto;
		G18.Damage = 16.f;
		G18.FireRateRPM = 1100.f;
		G18.MaxRange = 7000.f;
		G18.DamageFalloffStart = 900.f;
		G18.DamageFalloffEnd = 5500.f;
		G18.MinDamageFraction = 0.30f;
		G18.SoundClass = EPDWeaponSoundClass::Pistol;
		G18.MuzzleOffset = FVector(30.f, 6.f, -8.f);
		G18.MagazineSize = 17;
		G18.ReserveAmmo = 68;
		G18.ReloadTime = 1.6f;
		G18.ADSFieldOfView = 72.f;
		G18.ADSInterpSpeed = 20.f;
		G18.BaseSpreadDegrees = 1.0f;
		G18.AdsSpreadMultiplier = 0.45f;
		G18.BloomPerShot = 0.2f;
		G18.MaxBloom = 2.0f;
		G18.MaxSpreadDegrees = 5.5f;
		G18.RecoilVerticalKick = 0.3f;
		G18.RecoilHorizontalKick = 0.16f;
		G18.RecoilRiseSpeed = 36.f;
		G18.RecoilRecoverySpeed = 15.f;
		G18.RecoilResetTime = 0.25f;
		G18.BulletSpeed = 32000.f;
		G18.TracerScale = 0.65f;
		G18.MuzzleFlashScale = 0.85f;
		G18.CasingLength = 3.0f;
		G18.CasingRadius = 0.82f;
		G18.CasingColor = BrassCasing;
		G18.EjectOffset = FVector(14.f, 6.f, -4.f);
	}

	// ------------------------------------------------------------------ 15: RL_PD_RPG7 (rocket launcher, explosive round)
	{
		FPDWeaponConfig& RPG = AddWeapon(OutWeapons, TEXT("RL_PD_RPG7"), TEXT("RPG-7 Rocket Launcher"));
		RPG.FireMode = EPDWeaponFireMode::SemiAuto;
		RPG.BallisticMode = EPDBallisticMode::Projectile;
		RPG.Damage = 140.f;
		RPG.ExplosionRadius = 550.f;
		RPG.ExplosionDamage = 260.f;
		RPG.FireRateRPM = 20.f;
		RPG.MaxRange = 20000.f;
		RPG.DamageFalloffStart = 20000.f;
		RPG.DamageFalloffEnd = 20000.f;
		RPG.MinDamageFraction = 1.0f;
		RPG.SoundClass = EPDWeaponSoundClass::Launcher;
		RPG.MuzzleOffset = FVector(75.f, 8.f, -12.f);
		RPG.MagazineSize = 1;
		RPG.ReserveAmmo = 4;
		RPG.ReloadTime = 3.0f;
		RPG.ADSFieldOfView = 55.f;
		RPG.ADSInterpSpeed = 14.f;
		RPG.BaseSpreadDegrees = 0.2f;
		RPG.AdsSpreadMultiplier = 0.2f;
		RPG.BloomPerShot = 0.f;
		RPG.MaxBloom = 0.f;
		RPG.MaxSpreadDegrees = 3.f;
		RPG.RecoilVerticalKick = 2.5f;
		RPG.RecoilHorizontalKick = 0.6f;
		RPG.RecoilRiseSpeed = 18.f;
		RPG.RecoilRecoverySpeed = 6.f;
		RPG.RecoilRecoveryDelay = 0.3f;
		RPG.RecoilResetTime = 1.0f;
		RPG.BulletSpeed = 4500.f;
		RPG.TracerScale = 3.5f;
		RPG.MuzzleFlashScale = 2.6f;
		RPG.CasingLength = 0.f;
		RPG.CasingRadius = 0.f;
		RPG.EjectOffset = FVector(20.f, 8.f, -8.f);
	}

	// ------------------------------------------------------------------ 16: GL_PD_M32 (six-shot grenade launcher, gravity arc)
	{
		FPDWeaponConfig& GL = AddWeapon(OutWeapons, TEXT("GL_PD_M32"), TEXT("M32 Grenade Launcher"));
		GL.FireMode = EPDWeaponFireMode::SemiAuto;
		GL.BallisticMode = EPDBallisticMode::Projectile;
		GL.Damage = 30.f;
		GL.ExplosionRadius = 420.f;
		GL.ExplosionDamage = 160.f;
		GL.BulletGravity = 0.55f;
		GL.FireRateRPM = 100.f;
		GL.MaxRange = 8000.f;
		GL.DamageFalloffStart = 8000.f;
		GL.DamageFalloffEnd = 8000.f;
		GL.MinDamageFraction = 1.0f;
		GL.SoundClass = EPDWeaponSoundClass::Launcher;
		GL.MuzzleOffset = FVector(46.f, 6.f, -10.f);
		GL.MagazineSize = 6;
		GL.ReserveAmmo = 12;
		GL.ReloadTime = 3.5f;
		GL.ADSFieldOfView = 62.f;
		GL.ADSInterpSpeed = 15.f;
		GL.BaseSpreadDegrees = 0.5f;
		GL.AdsSpreadMultiplier = 0.25f;
		GL.BloomPerShot = 0.3f;
		GL.MaxBloom = 1.5f;
		GL.MaxSpreadDegrees = 4.f;
		GL.RecoilVerticalKick = 1.1f;
		GL.RecoilHorizontalKick = 0.3f;
		GL.RecoilRiseSpeed = 24.f;
		GL.RecoilRecoverySpeed = 9.f;
		GL.RecoilRecoveryDelay = 0.2f;
		GL.RecoilResetTime = 0.6f;
		GL.BulletSpeed = 7500.f;
		GL.TracerScale = 1.6f;
		GL.MuzzleFlashScale = 1.7f;
		GL.CasingLength = 0.f;
		GL.CasingRadius = 0.f;
		GL.EjectOffset = FVector(20.f, 8.f, -8.f);
	}
}
