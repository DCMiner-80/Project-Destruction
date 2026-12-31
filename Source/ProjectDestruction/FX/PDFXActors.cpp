#include "FX/PDFXActors.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FX/PDFX.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const TCHAR* const FXACubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const FXASpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const FXACylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	const FName FXAOpacityParam(TEXT("Opacity"));
}

APDTransientFX::APDTransientFX()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Rand.Initialize(1337);
}

UStaticMesh* APDTransientFX::GetCube()
{
	if (!CubeMesh)
	{
		CubeMesh = LoadObject<UStaticMesh>(nullptr, FXACubePath);
	}
	return CubeMesh;
}

UStaticMesh* APDTransientFX::GetSphere()
{
	if (!SphereMesh)
	{
		SphereMesh = LoadObject<UStaticMesh>(nullptr, FXASpherePath);
	}
	return SphereMesh;
}

UStaticMesh* APDTransientFX::GetCylinder()
{
	if (!CylinderMesh)
	{
		CylinderMesh = LoadObject<UStaticMesh>(nullptr, FXACylinderPath);
	}
	return CylinderMesh;
}

void APDTransientFX::AddFXPart(UStaticMesh* Mesh, const FVector& RelLocation, const FRotator& RelRotation, const FVector& SizeCm, const FLinearColor& Color, int32 MatMode, float Brightness, float Opacity, float Roughness, float LifeSeconds, float StartMul, float EndMul, float DelaySeconds, const FVector& VelocityCm, float GravityAccel, const FVector& AngularDegPerSec, bool bFade)
{
	if (!Mesh || !Root)
	{
		return;
	}

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	if (!Comp)
	{
		return;
	}
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(Mesh);
	Comp->SetupAttachment(Root);
	Comp->RegisterComponent();
	Comp->SetRelativeLocationAndRotation(RelLocation, RelRotation);
	Comp->SetRelativeScale3D(SizeCm / 100.f);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCastShadow(false);
	Comp->bReceivesDecals = false;
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetVisibility(false);

	UMaterialInstanceDynamic* MID = nullptr;
	if (MatMode == MatAdditive)
	{
		MID = FPDFX::MakeFXMID(this, true, Color, Brightness, Opacity);
	}
	else if (MatMode == MatTranslucent)
	{
		MID = FPDFX::MakeFXMID(this, false, Color, Brightness, Opacity);
	}
	else
	{
		MID = FPDFX::MakeBasicMID(this, Color, Roughness);
	}
	if (MID)
	{
		Comp->SetMaterial(0, MID);
		MIDs.Add(MID);
	}
	Parts.Add(Comp);

	FPartData Data;
	Data.Comp = Comp;
	Data.MID = MID;
	Data.BaseScale = SizeCm / 100.f;
	Data.Velocity = VelocityCm;
	Data.AngularDegPerSec = AngularDegPerSec;
	Data.Gravity = GravityAccel;
	Data.Delay = DelaySeconds;
	Data.Life = FMath::Max(0.02f, LifeSeconds);
	Data.StartMul = StartMul;
	Data.EndMul = EndMul;
	Data.Opacity = Opacity;
	Data.bFade = bFade;
	PartData.Add(Data);
}

void APDTransientFX::AddFlashLight(const FVector& RelLocation, float Intensity, float AttenuationRadius, float LightSeconds, const FLinearColor& Color)
{
	LightStartIntensity = Intensity;
	LightLife = FMath::Max(0.03f, LightSeconds);
	FlashLight = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	if (FlashLight)
	{
		FlashLight->SetMobility(EComponentMobility::Movable);
		FlashLight->SetupAttachment(Root);
		FlashLight->RegisterComponent();
		FlashLight->SetRelativeLocation(RelLocation);
		FlashLight->SetIntensity(LightStartIntensity);
		FlashLight->SetAttenuationRadius(AttenuationRadius);
		FlashLight->SetLightColor(Color);
		FlashLight->SetCastShadows(false);
	}
}

void APDTransientFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	if (FlashLight && FlashLight->IsVisible())
	{
		const float LightT = Age / LightLife;
		if (LightT >= 1.f)
		{
			FlashLight->SetVisibility(false);
		}
		else
		{
			FlashLight->SetIntensity(LightStartIntensity * (1.f - LightT));
		}
	}

	for (FPartData& Part : PartData)
	{
		if (!Part.Comp)
		{
			continue;
		}
		const float PartAge = Age - Part.Delay;
		if (PartAge < 0.f)
		{
			continue;
		}
		if (!Part.bStarted)
		{
			Part.bStarted = true;
			Part.Comp->SetVisibility(true);
		}
		const float Alpha = FMath::Clamp(PartAge / Part.Life, 0.f, 1.f);
		if (Alpha >= 1.f)
		{
			Part.Comp->SetVisibility(false);
			continue;
		}

		if (!Part.Velocity.IsNearlyZero() || !FMath::IsNearlyZero(Part.Gravity))
		{
			Part.Velocity.Z -= Part.Gravity * DeltaSeconds;
			FVector Loc = Part.Comp->GetRelativeLocation();
			Loc += Part.Velocity * DeltaSeconds;
			Part.Comp->SetRelativeLocation(Loc);
		}
		if (!Part.AngularDegPerSec.IsNearlyZero())
		{
			Part.Comp->AddLocalRotation(FRotator(Part.AngularDegPerSec.X * DeltaSeconds, Part.AngularDegPerSec.Y * DeltaSeconds, Part.AngularDegPerSec.Z * DeltaSeconds));
		}

		// Fast start, ease-out growth from StartMul to EndMul.
		const float Eased = 1.f - FMath::Square(1.f - Alpha);
		Part.Comp->SetRelativeScale3D(Part.BaseScale * FMath::Lerp(Part.StartMul, Part.EndMul, Eased));
		if (Part.MID && Part.bFade)
		{
			Part.MID->SetScalarParameterValue(FXAOpacityParam, Part.Opacity * (1.f - Alpha));
		}
	}

	if (Age >= Life)
	{
		Destroy();
	}
}

// ------------------------------------------------------------------ Muzzle flash

APDMuzzleFlashFX::APDMuzzleFlashFX()
{
	Rand.Initialize(4242);
}

void APDMuzzleFlashFX::SetupFlash(float Scale)
{
	const float S = FMath::Clamp(Scale, 0.2f, 4.f);
	float MaxLife = 0.05f;

	// Bright core flash (sphere right in front of the muzzle).
	const FLinearColor CoreColor(1.f, 0.86f, 0.55f, 1.f);
	AddFXPart(GetSphere(), FVector(9.f * S, 0.f, 0.f), FRotator::ZeroRotator, FVector(12.f * S), CoreColor, MatAdditive, 16.f, 1.f, 0.3f, 0.06f, 0.55f, 1.7f, 0.f, FVector::ZeroVector, 0.f, FVector::ZeroVector, true);
	MaxLife = 0.06f;

	// Forward flame tongue (cylinder along +X).
	AddFXPart(GetCylinder(), FVector(20.f * S, 0.f, 0.f), FRotator(90.f, 0.f, 0.f), FVector(5.5f * S, 5.5f * S, 30.f * S), FLinearColor(1.f, 0.6f, 0.24f, 1.f), MatAdditive, 11.f, 1.f, 0.3f, 0.055f, 0.8f, 1.45f, 0.f, FVector::ZeroVector, 0.f, FVector::ZeroVector, true);

	// Side flare (small hot-orange puff around the muzzle).
	AddFXPart(GetSphere(), FVector(3.f * S, 0.f, 0.f), FRotator::ZeroRotator, FVector(7.5f * S), FLinearColor(1.f, 0.5f, 0.16f, 1.f), MatAdditive, 9.f, 1.f, 0.3f, 0.05f, 0.7f, 1.35f, 0.f, FVector::ZeroVector, 0.f, FVector::ZeroVector, true);

	Life = MaxLife + 0.03f;
	SetLifeSpan(Life + 1.f);
}

// ------------------------------------------------------------------ Impact

APDImpactFX::APDImpactFX()
{
	Rand.Initialize(9182);
}

void APDImpactFX::SetupImpact(const FVector& Normal, const FLinearColor& SparkColor, float Scale, bool bMetalFlash)
{
	const float S = FMath::Clamp(Scale, 0.3f, 3.f);
	const FVector N = Normal.GetSafeNormal();
	const FVector Base = N * 3.f;
	float MaxLife = 0.45f;

	// Sparks: bright small slivers thrown out around the surface normal.
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector Dir = (N + Rand.VRand() * 0.7f).GetSafeNormal();
		const float Speed = Rand.FRandRange(180.f, 580.f) * S;
		const float SparkLife = Rand.FRandRange(0.2f, 0.44f);
		AddFXPart(GetCube(), Base + N * 2.f, Dir.Rotation(), FVector(2.4f * S, 2.4f * S, 8.f * S), SparkColor, MatAdditive, 14.f, 1.f, 0.3f, SparkLife, 1.f, 0.22f, 0.f, Dir * Speed, 900.f, Rand.VRand() * 720.f, true);
		MaxLife = FMath::Max(MaxLife, SparkLife);
	}

	// Dust puffs: translucent grey-brown spheres that grow and fade.
	for (int32 i = 0; i < 2; ++i)
	{
		const float Dia = Rand.FRandRange(10.f, 17.f) * S;
		const float PuffLife = Rand.FRandRange(0.45f, 0.7f);
		const FVector Vel = N * Rand.FRandRange(25.f, 80.f) * S + Rand.VRand() * 25.f * S;
		AddFXPart(GetSphere(), Base + N * Dia * 0.15f, FRotator::ZeroRotator, FVector(Dia), FLinearColor(0.36f, 0.33f, 0.29f, 1.f), MatTranslucent, 1.f, 0.55f, 0.9f, PuffLife, 0.45f, 2.1f, 0.f, Vel, -30.f, FVector::ZeroVector, true);
		MaxLife = FMath::Max(MaxLife, PuffLife);
	}

	// Metal hits get a short warm flash light so the sparks read on dark maps.
	if (bMetalFlash)
	{
		AddFlashLight(N * 8.f, 900.f * S * S, 260.f, 0.07f, FLinearColor(1.f, 0.72f, 0.4f));
	}

	Life = MaxLife + 0.05f;
	SetLifeSpan(Life + 1.f);
}

// ------------------------------------------------------------------ Explosion

APDExplosionFX::APDExplosionFX()
{
	Rand.Initialize(77123);
}

void APDExplosionFX::SetupExplosion(float Radius, const FLinearColor& Color)
{
	const float S = FMath::Clamp(Radius / 600.f, 0.5f, 4.f);
	float MaxLife = 0.f;

	// Fading flash light.
	AddFlashLight(FVector(0.f, 0.f, Radius * 0.14f), 35000.f * S * S, FMath::Max(1200.f, Radius * 3.5f), 0.55f, FLinearColor(1.f, 0.62f, 0.3f));

	// White-hot flash core: big, very bright, short lived.
	AddFXPart(GetSphere(), FVector(0.f, 0.f, Radius * 0.10f), FRotator::ZeroRotator, FVector(Radius * 0.62f), FLinearColor(1.f, 0.95f, 0.78f, 1.f), MatAdditive, 26.f, 1.f, 0.3f, 0.46f, 0.3f, 1.3f, 0.f, FVector::ZeroVector, 0.f, FVector::ZeroVector, true);
	MaxLife = 0.5f;

	// Fireballs: brighter, more of them and longer burning than before (warm yellow core to orange edge).
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector Off = Rand.VRand() * Radius * 0.18f + FVector(0.f, 0.f, Radius * 0.12f);
		const float Dia = Radius * Rand.FRandRange(0.24f, 0.38f);
		const float FireLife = Rand.FRandRange(0.85f, 1.5f) + 0.15f * S;
		const FVector Vel = (Rand.VRand() * 130.f + FVector(0.f, 0.f, 190.f)) * S;
		const FLinearColor FireColor = FMath::Lerp(Color, FLinearColor(1.f, 0.82f, 0.38f, 1.f), (i % 2 == 0) ? 0.35f : 0.f);
		AddFXPart(GetSphere(), Off, FRotator::ZeroRotator, FVector(Dia), FireColor, MatAdditive, 15.f, 1.f, 0.3f, FireLife, 0.45f, 1.3f, Rand.FRandRange(0.f, 0.05f), Vel, -70.f, FVector::ZeroVector, true);
		MaxLife = FMath::Max(MaxLife, FireLife);
	}

	// Lingering hot inner burst so the blast keeps a glowing heart after the first flash.
	AddFXPart(GetSphere(), FVector(0.f, 0.f, Radius * 0.16f), FRotator::ZeroRotator, FVector(Radius * 0.42f), FLinearColor(1.f, 0.66f, 0.26f, 1.f), MatAdditive, 11.f, 0.9f, 0.3f, 0.95f, 0.5f, 1.15f, 0.12f, FVector(0.f, 0.f, Radius * 0.08f), -40.f, FVector::ZeroVector, true);
	MaxLife = FMath::Max(MaxLife, 1.1f);

	// Sparks.
	for (int32 i = 0; i < 14; ++i)
	{
		const FVector Dir = Rand.VRand();
		const float Speed = Rand.FRandRange(0.3f, 1.05f) * Radius;
		const float SparkLife = Rand.FRandRange(0.6f, 1.4f);
		AddFXPart(GetCube(), FVector::ZeroVector, Dir.Rotation(), FVector(3.5f * S, 3.5f * S, 9.f * S), FLinearColor(1.f, 0.75f, 0.35f, 1.f), MatAdditive, 16.f, 1.f, 0.3f, SparkLife, 1.f, 0.15f, 0.f, Dir * Speed + FVector(0.f, 0.f, Radius * 0.15f), 980.f, Rand.VRand() * 540.f, true);
		MaxLife = FMath::Max(MaxLife, SparkLife);
	}

	// Smoke column: lighter, thinner and less opaque than before, so it reads as smoke and not as a black blob.
	const int32 SmokeCount = Radius >= 800.f ? 7 : 4;
	for (int32 i = 0; i < SmokeCount; ++i)
	{
		const float Dia = Radius * Rand.FRandRange(0.24f, 0.38f);
		const float Delay = Rand.FRandRange(0.08f, 0.30f);
		const float SmokeLife = Rand.FRandRange(2.0f, 3.2f) + 0.3f * S;
		const FVector Vel(Rand.FRandRange(-0.07f, 0.07f) * Radius, Rand.FRandRange(-0.07f, 0.07f) * Radius, Rand.FRandRange(0.12f, 0.28f) * Radius);
		const FVector Off(0.f, 0.f, Radius * 0.14f * Rand.FRandRange(0.f, 1.f));
		AddFXPart(GetSphere(), Off, FRotator::ZeroRotator, FVector(Dia), FLinearColor(0.17f, 0.16f, 0.15f, 1.f), MatTranslucent, 1.f, 0.36f, 0.95f, SmokeLife, 0.4f, 1.65f, Delay, Vel, -25.f, FVector::ZeroVector, true);
		MaxLife = FMath::Max(MaxLife, SmokeLife + Delay);
	}

	// Large blasts get a ground dust ring. Flying chunks are physical APDDebris actors from FPDFX::SpawnExplosion.
	if (Radius >= 800.f)
	{
		const float RingLife = 1.6f;
		AddFXPart(GetSphere(), FVector(0.f, 0.f, -Radius * 0.06f), FRotator::ZeroRotator, FVector(Radius * 1.5f, Radius * 1.5f, Radius * 0.08f), FLinearColor(0.36f, 0.32f, 0.27f, 1.f), MatTranslucent, 1.f, 0.4f, 0.95f, RingLife, 0.3f, 1.25f, 0.f, FVector::ZeroVector, 0.f, FVector::ZeroVector, true);
		MaxLife = FMath::Max(MaxLife, RingLife);
	}

	Life = MaxLife + 0.1f;
	SetLifeSpan(Life + 1.f);
}
