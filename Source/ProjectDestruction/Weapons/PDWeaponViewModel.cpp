#include "Weapons/PDWeaponViewModel.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Movement/PDCharacter.h"
#include "ProjectDestruction.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	/** Engine basic shape assets (100 cm cubes, 100 cm tall cylinders, 100 cm spheres). */
	const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* const SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const ShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	/** BasicShapeMaterial parameter names. */
	const FName ColorParamName(TEXT("Color"));
	const FName RoughnessParamName(TEXT("Roughness"));

	/** View model layout index for each weapon slot. */
	constexpr int32 ViewModel_AR = 0;
	constexpr int32 ViewModel_SMG = 1;
	constexpr int32 ViewModel_Shotgun = 2;
	constexpr int32 ViewModel_DMR = 3;
	constexpr int32 ViewModel_Pistol = 4;
	constexpr int32 ViewModel_AKM = 5;
	constexpr int32 ViewModel_M16 = 6;
	constexpr int32 ViewModel_Vector = 7;
	constexpr int32 ViewModel_P90 = 8;
	constexpr int32 ViewModel_LMG = 9;
	constexpr int32 ViewModel_AWM = 10;
	constexpr int32 ViewModel_AA12 = 11;
	constexpr int32 ViewModel_Deagle = 12;
	constexpr int32 ViewModel_Revolver = 13;
	constexpr int32 ViewModel_G18 = 14;
	constexpr int32 ViewModel_RPG = 15;
	constexpr int32 ViewModel_M32 = 16;

	/** Gun finishes (linear colours for BasicShapeMaterial, tuned to read under the dusk map lighting). */
	const FLinearColor Gunmetal(0.024f, 0.025f, 0.028f, 1.f);
	const FLinearColor GunmetalDark(0.010f, 0.011f, 0.012f, 1.f);
	const FLinearColor Polymer(0.007f, 0.007f, 0.008f, 1.f);
	const FLinearColor Wood(0.085f, 0.04f, 0.016f, 1.f);
	const FLinearColor Olive(0.022f, 0.028f, 0.014f, 1.f);
	const FLinearColor Steel(0.05f, 0.052f, 0.056f, 1.f);
	const FLinearColor Brass(0.18f, 0.12f, 0.03f, 1.f);
	const FLinearColor GlassBlue(0.006f, 0.022f, 0.05f, 1.f);
	const FLinearColor Chrome(0.16f, 0.17f, 0.18f, 1.f);
	const FLinearColor RedAccent(0.22f, 0.025f, 0.02f, 1.f);
	const FLinearColor WoodDark(0.045f, 0.020f, 0.008f, 1.f);
	const FLinearColor TanFDE(0.085f, 0.062f, 0.034f, 1.f);
	const FLinearColor ShellRed(0.32f, 0.038f, 0.022f, 1.f);
	const FLinearColor LensGreen(0.004f, 0.032f, 0.012f, 1.f);
	const FLinearColor WhiteMark(0.30f, 0.30f, 0.28f, 1.f);
	const FLinearColor GloveBlack(0.014f, 0.014f, 0.016f, 1.f);
	const FLinearColor GlovePad(0.030f, 0.026f, 0.019f, 1.f);
	const FLinearColor GloveCuff(0.006f, 0.006f, 0.007f, 1.f);
	const FLinearColor Sleeve(0.020f, 0.026f, 0.018f, 1.f);
}

UPDWeaponViewModel::UPDWeaponViewModel()
{
	// Tick poses the gun in camera space (ADS, sway, bob, reload / swap dips). Float math only.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

int32 UPDWeaponViewModel::GetWeaponIndexForId(const FName& WeaponId)
{
	static const FName Ids[17] = {
		FName(TEXT("AR_PD_Default")), FName(TEXT("SMG_PD_MP5")), FName(TEXT("SG_PD_M870")),
		FName(TEXT("DMR_PD_Mk14")), FName(TEXT("Pistol_PD_M9")), FName(TEXT("AR_PD_AKM")),
		FName(TEXT("BR_PD_M16A4")), FName(TEXT("SMG_PD_Vector")), FName(TEXT("SMG_PD_P90")),
		FName(TEXT("LMG_PD_M249")), FName(TEXT("SR_PD_AWM")), FName(TEXT("SG_PD_AA12")),
		FName(TEXT("Pistol_PD_Deagle")), FName(TEXT("Revolver_PD_357")), FName(TEXT("Pistol_PD_G18")),
		FName(TEXT("RL_PD_RPG7")), FName(TEXT("GL_PD_M32"))
	};
	for (int32 i = 0; i < 17; ++i)
	{
		if (WeaponId == Ids[i])
		{
			return i;
		}
	}
	return ViewModel_AR;
}

float UPDWeaponViewModel::GetAdsHeight(int32 InWeaponIndex) const
{
	// View model Z offset while aiming so the sight line sits on the camera axis
	// (iron sights, scope tube or bead of that layout).
	switch (InWeaponIndex)
	{
	case ViewModel_SMG:
		return -3.8f;
	case ViewModel_Shotgun:
		return -3.6f;
	case ViewModel_DMR:
		return -5.4f;
	case ViewModel_Pistol:
		return -3.6f;
	case ViewModel_AKM:
		return -4.6f;
	case ViewModel_M16:
		return -7.0f;
	case ViewModel_Vector:
		return -4.4f;
	case ViewModel_P90:
		return -7.2f;
	case ViewModel_LMG:
		return -6.0f;
	case ViewModel_AWM:
		return -6.2f;
	case ViewModel_AA12:
		return -5.0f;
	case ViewModel_Deagle:
		return -4.2f;
	case ViewModel_Revolver:
		return -4.2f;
	case ViewModel_G18:
		return -3.8f;
	case ViewModel_RPG:
		return -4.8f;
	case ViewModel_M32:
		return -7.4f;
	case ViewModel_AR:
	default:
		return -4.2f;
	}
}

void UPDWeaponViewModel::RefreshForOwner()
{
	APDCharacter* Char = Cast<APDCharacter>(GetOwner());
	if (Char == nullptr)
	{
		return;
	}

	if (Char->IsPlayerControlled())
	{
		if (!bPartsBuilt)
		{
			if (const UPDWeaponComponent* Weapon = Char->GetWeaponComponent())
			{
				ActiveWeaponIndex = GetWeaponIndexForId(Weapon->GetCurrentWeaponId());
			}
			BuildParts();
		}
	}
	else
	{
		SetShownWeapon(ActiveWeaponIndex, false);
	}
}

void UPDWeaponViewModel::EnsureBaseAssets()
{
	if (CubeMesh == nullptr)
	{
		CubeMesh = LoadObject<UStaticMesh>(nullptr, CubePath);
	}
	if (CylinderMesh == nullptr)
	{
		CylinderMesh = LoadObject<UStaticMesh>(nullptr, CylinderPath);
	}
	if (SphereMesh == nullptr)
	{
		SphereMesh = LoadObject<UStaticMesh>(nullptr, SpherePath);
	}
	if (ShapeMaterial == nullptr)
	{
		ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, ShapeMaterialPath);
	}
}

UStaticMeshComponent* UPDWeaponViewModel::CreatePart(int32 InWeaponIndex, UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, float Roughness)
{
	AActor* Owner = GetOwner();
	if (Mesh == nullptr || Owner == nullptr)
	{
		return nullptr;
	}

	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
	if (Part == nullptr)
	{
		return nullptr;
	}

	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCastShadow(false);
	Part->bReceivesDecals = false;
	Part->SetCanEverAffectNavigation(false);
	Part->SetupAttachment(this);
	Part->RegisterComponent();
	Part->SetRelativeLocationAndRotation(Location, Rotation);
	Part->SetRelativeScale3D(Scale);

	UMaterialInterface* BaseMaterial = ShapeMaterial.Get();
	if (BaseMaterial == nullptr)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr, ShapeMaterialPath);
	}
	if (BaseMaterial != nullptr)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMaterial, this))
		{
			MID->SetVectorParameterValue(ColorParamName, Color);
			MID->SetScalarParameterValue(RoughnessParamName, Roughness);
			Part->SetMaterial(0, MID);
			PartMIDs.Add(MID);
		}
	}

	Part->SetHiddenInGame(false);
	Part->SetVisibility(false);

	Parts.Add(Part);
	PartWeaponIndex.Add(InWeaponIndex);
	return Part;
}

void UPDWeaponViewModel::DestroyParts()
{
	for (const TObjectPtr<UStaticMeshComponent>& Part : Parts)
	{
		if (UStaticMeshComponent* Comp = Part.Get())
		{
			Comp->DestroyComponent();
		}
	}
	Parts.Reset();
	PartMIDs.Reset();
	PartWeaponIndex.Reset();
	bPartsBuilt = false;
	bPartsVisible = false;
	VisibleWeaponIndex = -1;
}

void UPDWeaponViewModel::AddRightHand(int32 InWeaponIndex, const FVector& GripCenter, float GripPitch)
{
	const FRotator GripRot(GripPitch, 0.f, 0.f);
	const float Rough = 0.85f;

	// Palm behind the grip (right side of the gun) and a knuckle pad on its back.
	AddBox(InWeaponIndex, GripCenter + GripRot.RotateVector(FVector(0.6f, 2.0f, 0.2f)), FVector(8.6f, 2.8f, 7.4f), GloveBlack, Rough, GripRot);
	AddBox(InWeaponIndex, GripCenter + GripRot.RotateVector(FVector(0.4f, 3.5f, 0.6f)), FVector(5.6f, 0.7f, 4.6f), GlovePad, 0.70f, GripRot);

	// Four fingers wrap around the front of the grip; the thumb lies on the left side.
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector FingerOffset(2.7f, -0.7f, 2.7f - 1.8f * static_cast<float>(i));
		AddBox(InWeaponIndex, GripCenter + GripRot.RotateVector(FingerOffset), FVector(2.1f, 5.4f, 1.7f), GloveBlack, Rough, GripRot);
	}
	AddBox(InWeaponIndex, GripCenter + GripRot.RotateVector(FVector(-0.4f, -2.4f, 2.8f)), FVector(5.0f, 1.6f, 1.9f), GloveBlack, Rough, GripRot);

	// Cuff and forearm sleeve run back to the lower right (off screen).
	const FVector Wrist = GripCenter + GripRot.RotateVector(FVector(-3.2f, 1.8f, -1.4f));
	const FVector Dir(-0.78f, 0.30f, -0.55f);
	const FRotator SleeveRot(-33.4f, 158.9f, 0.f);
	AddBox(InWeaponIndex, Wrist + Dir * 2.2f, FVector(5.0f, 8.8f, 8.8f), GloveCuff, 0.80f, SleeveRot);
	AddBox(InWeaponIndex, Wrist + Dir * 16.f, FVector(34.f, 8.0f, 8.0f), Sleeve, 0.90f, SleeveRot);
}

void UPDWeaponViewModel::AddSupportHand(int32 InWeaponIndex, const FVector& SupportCenter, float HalfWidth, float HalfHeight)
{
	const float Rough = 0.85f;
	const float LeftY = SupportCenter.Y - HalfWidth;

	// Palm under the handguard, slightly to the left side of the gun, with a knuckle strip.
	AddBox(InWeaponIndex, FVector(SupportCenter.X + 0.4f, LeftY - 1.1f, SupportCenter.Z - HalfHeight - 1.6f), FVector(7.6f, 3.0f, 3.6f), GloveBlack, Rough, FRotator(-6.f, 0.f, 0.f));
	AddBox(InWeaponIndex, FVector(SupportCenter.X + 2.0f, LeftY - 2.7f, SupportCenter.Z - HalfHeight - 2.0f), FVector(4.4f, 0.7f, 2.6f), GlovePad, 0.70f);

	// Four fingers wrap up the left side of the handguard; the thumb reaches across the right side.
	const float FingerHeight = 2.f * HalfHeight + 1.8f;
	for (int32 i = 0; i < 4; ++i)
	{
		AddBox(InWeaponIndex, FVector(SupportCenter.X + 3.1f - 2.05f * static_cast<float>(i), LeftY - 0.7f, SupportCenter.Z - 0.2f), FVector(1.8f, 2.2f, FingerHeight), GloveBlack, Rough);
	}
	AddBox(InWeaponIndex, FVector(SupportCenter.X + 1.6f, SupportCenter.Y + HalfWidth + 0.6f, SupportCenter.Z - HalfHeight - 0.6f), FVector(4.8f, 1.6f, 2.0f), GloveBlack, Rough, FRotator(-8.f, 0.f, 0.f));

	// Cuff and forearm sleeve run back to the lower left (off screen).
	const FVector Wrist(SupportCenter.X - 2.2f, LeftY - 2.0f, SupportCenter.Z - HalfHeight - 2.4f);
	const FVector Dir(-0.86f, -0.25f, -0.45f);
	const FRotator SleeveRot(-26.7f, -163.8f, 0.f);
	AddBox(InWeaponIndex, Wrist + Dir * 2.2f, FVector(5.0f, 8.2f, 8.2f), GloveCuff, 0.80f, SleeveRot);
	AddBox(InWeaponIndex, Wrist + Dir * 15.f, FVector(30.f, 7.4f, 7.4f), Sleeve, 0.90f, SleeveRot);
}

UStaticMeshComponent* UPDWeaponViewModel::AddBox(int32 InWeaponIndex, const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, float Roughness, const FRotator& Rotation)
{
	EnsureBaseAssets();
	return CreatePart(InWeaponIndex, CubeMesh, Center, Rotation, SizeCm / 100.f, Color, Roughness);
}

UStaticMeshComponent* UPDWeaponViewModel::AddTubeX(int32 InWeaponIndex, const FVector& Center, float DiameterCm, float LengthCm, const FLinearColor& Color, float Roughness)
{
	EnsureBaseAssets();
	// Engine cylinder is 100 cm tall along local Z: pitch 90 lays it along the barrel (+X).
	return CreatePart(InWeaponIndex, CylinderMesh, Center, FRotator(90.f, 0.f, 0.f), FVector(DiameterCm / 100.f, DiameterCm / 100.f, LengthCm / 100.f), Color, Roughness);
}

UStaticMeshComponent* UPDWeaponViewModel::AddTubeZ(int32 InWeaponIndex, const FVector& Center, float DiameterCm, float HeightCm, const FLinearColor& Color, float Roughness)
{
	EnsureBaseAssets();
	return CreatePart(InWeaponIndex, CylinderMesh, Center, FRotator::ZeroRotator, FVector(DiameterCm / 100.f, DiameterCm / 100.f, HeightCm / 100.f), Color, Roughness);
}

UStaticMeshComponent* UPDWeaponViewModel::AddTubeY(int32 InWeaponIndex, const FVector& Center, float DiameterCm, float WidthCm, const FLinearColor& Color, float Roughness)
{
	EnsureBaseAssets();
	// Engine cylinder is 100 cm tall along local Z: roll 90 lays it along Y.
	return CreatePart(InWeaponIndex, CylinderMesh, Center, FRotator(0.f, 0.f, 90.f), FVector(DiameterCm / 100.f, DiameterCm / 100.f, WidthCm / 100.f), Color, Roughness);
}

UStaticMeshComponent* UPDWeaponViewModel::AddBall(int32 InWeaponIndex, const FVector& Center, float DiameterCm, const FLinearColor& Color, float Roughness)
{
	EnsureBaseAssets();
	return CreatePart(InWeaponIndex, SphereMesh, Center, FRotator::ZeroRotator, FVector(DiameterCm / 100.f), Color, Roughness);
}

void UPDWeaponViewModel::BuildParts()
{
	if (bPartsBuilt || GetOwner() == nullptr)
	{
		return;
	}
	EnsureBaseAssets();
	bPartsBuilt = true;

	// Local space: +X muzzle direction, +Y right, +Z up; cm. The pivot sits at the camera's
	// lower-right (HipOffset) and each gun is modelled around that pivot.

	// ---------------------------------------------------------------- 0: AR_PD_Default (M4-style rifle)
	if (ActiveWeaponIndex == ViewModel_AR)
	{
		const int32 W = ViewModel_AR;
		AddBox(W, FVector(30.f, 0.f, 0.f), FVector(28.f, 4.2f, 5.0f), Gunmetal, 0.38f);                    // upper receiver
		AddBox(W, FVector(26.5f, 0.f, -3.8f), FVector(19.f, 3.8f, 4.4f), GunmetalDark, 0.45f);             // lower receiver
		AddBox(W, FVector(54.5f, 0.f, 0.4f), FVector(25.f, 4.0f, 4.2f), Polymer, 0.72f);                   // handguard
		AddBox(W, FVector(55.f, 0.f, 2.8f), FVector(24.f, 2.2f, 0.9f), Gunmetal, 0.38f);                   // top rail
		AddTubeX(W, FVector(77.5f, 0.f, 0.6f), 1.7f, 22.f, Steel, 0.30f);                                  // barrel
		AddTubeX(W, FVector(89.f, 0.f, 0.6f), 2.6f, 5.5f, GunmetalDark, 0.45f);                            // muzzle brake
		AddBox(W, FVector(72.f, 0.f, 3.8f), FVector(1.3f, 1.1f, 3.6f), Polymer, 0.72f);                    // front sight post
		AddBox(W, FVector(33.5f, 0.f, 3.6f), FVector(5.5f, 2.0f, 2.0f), GunmetalDark, 0.45f);              // rear sight base
		AddBox(W, FVector(33.5f, 0.f, 4.9f), FVector(1.0f, 1.6f, 0.8f), Polymer, 0.72f);                   // rear aperture
		AddBox(W, FVector(33.f, 0.f, -10.5f), FVector(6.2f, 2.6f, 13.5f), Polymer, 0.72f, FRotator(8.f, 0.f, 0.f));   // magazine
		AddBox(W, FVector(25.5f, 0.f, -7.0f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);             // trigger guard
		AddBox(W, FVector(18.5f, 0.f, -9.0f), FVector(5.4f, 3.0f, 10.5f), Polymer, 0.72f, FRotator(-16.f, 0.f, 0.f)); // pistol grip
		AddTubeX(W, FVector(10.5f, 0.f, 0.f), 3.0f, 16.f, GunmetalDark, 0.45f);                            // buffer tube
		AddBox(W, FVector(4.5f, 0.f, -0.4f), FVector(15.f, 3.6f, 5.4f), Polymer, 0.72f);                   // stock
		AddBox(W, FVector(-3.4f, 0.f, -1.0f), FVector(2.4f, 3.9f, 7.6f), Polymer, 0.72f);                  // butt pad

		// Detail pass: ejection port, forward assist, charging handle, rail slots, vents and small controls.
		AddBox(W, FVector(34.f, 2.12f, 1.2f), FVector(4.6f, 0.30f, 2.0f), GunmetalDark, 0.45f);            // ejection port
		AddBox(W, FVector(30.4f, 2.25f, 1.5f), FVector(2.4f, 0.8f, 2.2f), GunmetalDark, 0.45f);             // forward assist
		AddBox(W, FVector(18.5f, 0.f, 2.7f), FVector(3.0f, 2.8f, 0.9f), GunmetalDark, 0.45f);               // charging handle
		AddBox(W, FVector(46.f, 0.f, 3.32f), FVector(2.0f, 2.4f, 0.5f), GunmetalDark, 0.45f);               // rail slot
		AddBox(W, FVector(52.f, 0.f, 3.32f), FVector(2.0f, 2.4f, 0.5f), GunmetalDark, 0.45f);               // rail slot
		AddBox(W, FVector(58.f, 0.f, 3.32f), FVector(2.0f, 2.4f, 0.5f), GunmetalDark, 0.45f);               // rail slot
		AddBox(W, FVector(48.f, -2.12f, 0.6f), FVector(3.4f, 0.30f, 1.2f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(56.f, -2.12f, 0.6f), FVector(3.4f, 0.30f, 1.2f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(64.f, -2.12f, 0.6f), FVector(3.4f, 0.30f, 1.2f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(55.f, -2.16f, -1.2f), FVector(13.f, 0.5f, 1.6f), TanFDE, 0.72f);                  // FDE handguard panel
		AddBox(W, FVector(33.2f, -1.35f, -8.4f), FVector(6.2f, 0.30f, 0.9f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(33.7f, -1.35f, -12.0f), FVector(6.2f, 0.30f, 0.9f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(33.9f, 0.f, -17.2f), FVector(6.8f, 2.9f, 0.8f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine floor plate
		AddBox(W, FVector(24.6f, 0.f, -5.8f), FVector(1.2f, 0.6f, 2.2f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(26.6f, -2.0f, -3.4f), FVector(2.4f, 0.4f, 0.7f), GunmetalDark, 0.45f);            // selector
		AddBox(W, FVector(25.2f, -2.24f, -3.2f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);              // selector mark
		AddBall(W, FVector(22.f, -2.0f, -3.0f), 0.8f, Steel, 0.30f);                                        // receiver pin
		AddBall(W, FVector(30.f, -2.0f, -3.0f), 0.8f, Steel, 0.30f);                                        // receiver pin
		AddBox(W, FVector(4.5f, -1.86f, 0.4f), FVector(9.2f, 0.25f, 1.2f), GunmetalDark, 0.45f);            // stock side stripe

		AddRightHand(W, FVector(18.5f, 0.f, -9.0f), -16.f);
		AddSupportHand(W, FVector(54.5f, 0.f, 0.4f), 2.0f, 2.1f);
	}

	// ---------------------------------------------------------------- 1: SMG_PD_MP5 (compact submachine gun)
	if (ActiveWeaponIndex == ViewModel_SMG)
	{
		const int32 W = ViewModel_SMG;
		AddBox(W, FVector(21.f, 0.f, 0.f), FVector(26.f, 3.8f, 4.8f), Gunmetal, 0.38f);                    // receiver
		AddBox(W, FVector(20.f, 0.f, -3.4f), FVector(16.f, 3.4f, 3.2f), GunmetalDark, 0.45f);              // lower
		AddTubeX(W, FVector(42.f, 0.f, 0.3f), 4.6f, 20.f, Polymer, 0.72f);                                 // handguard
		AddTubeX(W, FVector(55.5f, 0.f, 0.4f), 1.5f, 8.f, Steel, 0.30f);                                   // barrel
		AddTubeZ(W, FVector(51.f, 0.f, 3.9f), 2.4f, 2.6f, GunmetalDark, 0.45f);                            // front sight hood
		AddBox(W, FVector(26.f, 0.f, 3.3f), FVector(3.2f, 1.8f, 1.5f), GunmetalDark, 0.45f);               // rear sight
		AddBox(W, FVector(34.5f, 0.f, -9.0f), FVector(4.4f, 2.2f, 13.0f), GunmetalDark, 0.45f, FRotator(6.f, 0.f, 0.f)); // magazine
		AddBox(W, FVector(19.5f, 0.f, -6.0f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);             // trigger guard
		AddBox(W, FVector(13.5f, 0.f, -7.6f), FVector(5.0f, 2.9f, 9.2f), Polymer, 0.72f, FRotator(-15.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(2.0f, 0.f, -0.6f), FVector(13.f, 3.0f, 4.4f), Polymer, 0.72f);                   // stock
		AddBox(W, FVector(-5.2f, 0.f, -1.2f), FVector(1.8f, 3.3f, 6.2f), Polymer, 0.72f);                  // butt pad

		// Detail pass: cocking handle, curved magazine, trigger, selector and vents.
		AddTubeX(W, FVector(46.5f, -2.35f, 1.2f), 1.2f, 4.5f, Steel, 0.30f);                               // cocking handle tube
		AddBall(W, FVector(44.2f, -2.55f, 1.2f), 1.7f, Steel, 0.30f);                                       // cocking handle knob
		AddBox(W, FVector(35.2f, 0.f, -15.6f), FVector(4.4f, 2.2f, 6.4f), GunmetalDark, 0.45f, FRotator(24.f, 0.f, 0.f)); // curved magazine lower
		AddBox(W, FVector(36.2f, 0.f, -18.9f), FVector(4.9f, 2.5f, 0.8f), GunmetalDark, 0.45f, FRotator(24.f, 0.f, 0.f)); // magazine floor plate
		AddBox(W, FVector(19.f, 0.f, -4.6f), FVector(1.2f, 0.6f, 2.0f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(22.6f, -1.86f, -2.5f), FVector(2.6f, 0.4f, 0.7f), GunmetalDark, 0.45f);           // selector
		AddBox(W, FVector(21.2f, -2.06f, -2.3f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);             // selector mark
		AddBox(W, FVector(24.2f, -2.06f, -2.3f), FVector(0.5f, 0.25f, 0.5f), WhiteMark, 0.6f);             // selector mark
		AddBox(W, FVector(38.f, -2.36f, 0.3f), FVector(2.2f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(42.f, -2.36f, 0.3f), FVector(2.2f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(46.f, -2.36f, 0.3f), FVector(2.2f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(25.4f, 0.f, -4.7f), FVector(1.0f, 1.6f, 1.8f), GunmetalDark, 0.45f);              // magazine release
		AddBall(W, FVector(26.f, -1.55f, 3.3f), 1.0f, Steel, 0.30f);                                        // rear sight drum knob
		AddBox(W, FVector(2.f, -1.56f, -0.4f), FVector(10.f, 0.25f, 1.0f), GunmetalDark, 0.45f);            // stock side stripe

		AddRightHand(W, FVector(13.5f, 0.f, -7.6f), -15.f);
		AddSupportHand(W, FVector(42.f, 0.f, 0.3f), 2.3f, 2.3f);
	}

	// ---------------------------------------------------------------- 2: SG_PD_M870 (pump shotgun, wood furniture)
	if (ActiveWeaponIndex == ViewModel_Shotgun)
	{
		const int32 W = ViewModel_Shotgun;
		AddBox(W, FVector(25.f, 0.f, 0.f), FVector(22.f, 3.8f, 5.2f), Gunmetal, 0.38f);                    // receiver
		AddBox(W, FVector(24.f, 0.f, -3.6f), FVector(16.f, 3.4f, 3.2f), GunmetalDark, 0.45f);              // lower
		AddTubeX(W, FVector(58.f, 0.f, 1.9f), 2.5f, 48.f, Gunmetal, 0.38f);                                // barrel
		AddTubeX(W, FVector(55.f, 0.f, -1.3f), 2.3f, 42.f, GunmetalDark, 0.45f);                           // magazine tube
		AddBox(W, FVector(58.f, 0.f, -1.6f), FVector(16.f, 4.2f, 4.0f), Wood, 0.62f);                      // pump forend
		AddBox(W, FVector(49.2f, 0.f, -1.6f), FVector(1.2f, 4.5f, 4.2f), Polymer, 0.72f);                  // forend ring
		AddBox(W, FVector(57.f, 0.f, -4.2f), FVector(15.f, 2.6f, 1.2f), Wood, 0.62f);                      // forend rib
		AddBox(W, FVector(6.5f, 0.f, -1.6f), FVector(19.f, 3.2f, 6.2f), Wood, 0.62f, FRotator(-3.f, 0.f, 0.f)); // stock
		AddBox(W, FVector(-4.6f, 0.f, -2.6f), FVector(2.2f, 3.6f, 8.4f), Polymer, 0.72f);                  // butt pad
		AddBox(W, FVector(15.5f, 0.f, -6.0f), FVector(5.0f, 2.8f, 6.0f), Wood, 0.62f, FRotator(-22.f, 0.f, 0.f)); // wrist grip
		AddBox(W, FVector(23.f, 0.f, -5.8f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);              // trigger guard
		AddBall(W, FVector(80.5f, 0.f, 3.4f), 1.3f, Brass, 0.35f);                                         // bead sight

		// Detail pass: side-saddle shells, top rib, action bar, forend grooves, trigger and pins.
		AddBox(W, FVector(19.f, -2.2f, -0.6f), FVector(9.4f, 0.35f, 5.6f), GunmetalDark, 0.45f);           // shell holder plate
		AddTubeZ(W, FVector(15.8f, -2.75f, -0.6f), 1.9f, 5.2f, ShellRed, 0.60f);                            // side-saddle shell
		AddTubeZ(W, FVector(18.0f, -2.75f, -0.6f), 1.9f, 5.2f, ShellRed, 0.60f);                            // side-saddle shell
		AddTubeZ(W, FVector(20.2f, -2.75f, -0.6f), 1.9f, 5.2f, ShellRed, 0.60f);                            // side-saddle shell
		AddTubeZ(W, FVector(22.4f, -2.75f, -0.6f), 1.9f, 5.2f, ShellRed, 0.60f);                            // side-saddle shell
		AddBox(W, FVector(58.5f, 0.f, 3.3f), FVector(43.f, 0.8f, 0.5f), GunmetalDark, 0.45f);              // barrel rib
		AddBox(W, FVector(51.5f, -2.45f, -1.4f), FVector(14.f, 0.4f, 0.8f), Steel, 0.30f);                  // pump action bar
		AddBox(W, FVector(52.5f, -2.15f, -1.6f), FVector(1.6f, 0.30f, 3.0f), WoodDark, 0.62f);             // forend groove
		AddBox(W, FVector(58.f, -2.15f, -1.6f), FVector(1.6f, 0.30f, 3.0f), WoodDark, 0.62f);              // forend groove
		AddBox(W, FVector(63.5f, -2.15f, -1.6f), FVector(1.6f, 0.30f, 3.0f), WoodDark, 0.62f);             // forend groove
		AddBox(W, FVector(23.f, 0.f, -5.1f), FVector(1.2f, 0.7f, 2.2f), Steel, 0.30f, FRotator(-12.f, 0.f, 0.f)); // trigger
		AddBall(W, FVector(21.5f, -1.96f, -1.2f), 0.8f, Steel, 0.30f);                                      // receiver pin
		AddBall(W, FVector(28.f, -1.96f, -1.2f), 0.8f, Steel, 0.30f);                                       // receiver pin
		AddBox(W, FVector(27.6f, -1.94f, -3.4f), FVector(2.4f, 0.35f, 0.8f), Steel, 0.30f);                // shell latch
		AddBox(W, FVector(6.5f, -1.72f, -1.2f), FVector(10.f, 0.25f, 1.0f), WoodDark, 0.62f);              // stock side groove

		AddRightHand(W, FVector(15.5f, 0.f, -6.0f), -22.f);
		AddSupportHand(W, FVector(58.f, 0.f, -1.6f), 2.1f, 2.0f);
	}

	// ---------------------------------------------------------------- 3: DMR_PD_Mk14 (marksman rifle with scope)
	if (ActiveWeaponIndex == ViewModel_DMR)
	{
		const int32 W = ViewModel_DMR;
		AddBox(W, FVector(29.f, 0.f, 0.f), FVector(32.f, 4.2f, 5.2f), Gunmetal, 0.38f);                    // receiver
		AddBox(W, FVector(27.f, 0.f, -3.8f), FVector(22.f, 3.8f, 4.0f), GunmetalDark, 0.45f);              // lower
		AddBox(W, FVector(55.f, 0.f, 0.2f), FVector(22.f, 3.8f, 4.4f), Olive, 0.68f);                      // handguard
		AddBox(W, FVector(56.f, 0.f, 2.6f), FVector(20.f, 1.8f, 0.8f), GunmetalDark, 0.45f);               // rail
		AddTubeX(W, FVector(77.5f, 0.f, 0.8f), 1.8f, 26.f, Steel, 0.30f);                                  // barrel
		AddTubeX(W, FVector(92.f, 0.f, 0.8f), 2.8f, 5.5f, GunmetalDark, 0.45f);                            // muzzle brake
		AddTubeX(W, FVector(37.f, 0.f, 5.4f), 3.2f, 26.f, GunmetalDark, 0.40f);                            // scope tube
		AddTubeX(W, FVector(51.5f, 0.f, 5.4f), 4.6f, 5.5f, GunmetalDark, 0.40f);                           // objective bell
		AddTubeX(W, FVector(22.f, 0.f, 5.4f), 4.0f, 4.5f, GunmetalDark, 0.40f);                            // eyepiece
		AddBox(W, FVector(19.6f, 0.f, 5.4f), FVector(0.3f, 3.5f, 3.5f), GlassBlue, 0.05f);                 // rear lens
		AddBox(W, FVector(29.f, 0.f, 3.5f), FVector(1.8f, 1.6f, 2.6f), GunmetalDark, 0.45f);               // rear scope mount
		AddBox(W, FVector(44.f, 0.f, 3.5f), FVector(1.8f, 1.6f, 2.6f), GunmetalDark, 0.45f);               // front scope mount
		AddBox(W, FVector(33.f, 0.f, -10.0f), FVector(5.6f, 2.6f, 13.0f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine
		AddBox(W, FVector(27.f, 0.f, -7.0f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);              // trigger guard
		AddBox(W, FVector(16.f, 0.f, -9.0f), FVector(5.2f, 3.0f, 10.0f), Polymer, 0.72f, FRotator(-17.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(6.5f, 0.f, -0.8f), FVector(15.f, 3.2f, 5.0f), Olive, 0.68f);                     // stock
		AddBox(W, FVector(8.5f, 0.f, 2.6f), FVector(11.f, 3.0f, 1.8f), Polymer, 0.72f);                    // cheek rest
		AddBox(W, FVector(-2.4f, 0.f, -1.6f), FVector(2.2f, 3.6f, 7.8f), Polymer, 0.72f);                  // butt pad

		// Detail pass: scope turrets and front lens, charging handle, magazine ribs, vents and bipod.
		AddTubeZ(W, FVector(37.f, 0.f, 7.7f), 2.2f, 2.6f, GunmetalDark, 0.40f);                             // scope elevation turret
		AddTubeY(W, FVector(37.f, -2.25f, 5.4f), 2.2f, 2.0f, GunmetalDark, 0.40f);                          // scope windage turret
		AddBox(W, FVector(54.35f, 0.f, 5.4f), FVector(0.30f, 3.4f, 3.4f), GlassBlue, 0.05f);                // front lens
		AddTubeX(W, FVector(47.f, 2.6f, 1.5f), 1.0f, 6.5f, Steel, 0.30f);                                   // charging handle
		AddBall(W, FVector(50.4f, 2.75f, 1.5f), 1.5f, Steel, 0.30f);                                        // charging handle knob
		AddBox(W, FVector(33.2f, -1.35f, -8.5f), FVector(5.8f, 0.30f, 0.9f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(33.6f, -1.35f, -11.5f), FVector(5.8f, 0.30f, 0.9f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(33.8f, 0.f, -16.5f), FVector(6.2f, 2.8f, 0.8f), GunmetalDark, 0.45f, FRotator(8.f, 0.f, 0.f)); // magazine floor plate
		AddBox(W, FVector(27.5f, 0.f, -5.8f), FVector(1.2f, 0.6f, 2.2f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(24.5f, -2.05f, -4.3f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);             // selector mark
		AddBox(W, FVector(48.f, -2.04f, 0.2f), FVector(2.6f, 0.30f, 0.9f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(54.f, -2.04f, 0.2f), FVector(2.6f, 0.30f, 0.9f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(60.f, -2.04f, 0.2f), FVector(2.6f, 0.30f, 0.9f), GunmetalDark, 0.45f);            // handguard vent
		AddTubeX(W, FVector(83.f, -2.5f, -1.8f), 1.0f, 20.f, GunmetalDark, 0.45f);                          // folded bipod leg
		AddTubeX(W, FVector(83.f, 2.5f, -1.8f), 1.0f, 20.f, GunmetalDark, 0.45f);                           // folded bipod leg
		AddBox(W, FVector(72.f, 0.f, -1.6f), FVector(3.2f, 3.0f, 1.8f), GunmetalDark, 0.45f);               // bipod mount

		AddRightHand(W, FVector(16.f, 0.f, -9.0f), -17.f);
		AddSupportHand(W, FVector(55.f, 0.f, 0.2f), 1.9f, 2.2f);
	}

	// ---------------------------------------------------------------- 4: Pistol_PD_M9 (service pistol)
	if (ActiveWeaponIndex == ViewModel_Pistol)
	{
		const int32 W = ViewModel_Pistol;
		AddBox(W, FVector(24.f, 0.f, 1.8f), FVector(21.f, 3.0f, 2.9f), Gunmetal, 0.38f);                   // slide
		AddBox(W, FVector(23.f, 0.f, -0.7f), FVector(18.f, 2.8f, 2.0f), GunmetalDark, 0.45f);              // frame
		AddTubeX(W, FVector(35.6f, 0.f, 1.8f), 1.4f, 2.6f, Steel, 0.30f);                                  // barrel tip
		AddBox(W, FVector(14.f, 0.f, -6.8f), FVector(5.8f, 2.8f, 10.6f), Polymer, 0.72f, FRotator(-14.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(19.5f, 0.f, -3.3f), FVector(4.6f, 0.7f, 0.7f), Polymer, 0.72f);                  // trigger guard
		AddBox(W, FVector(33.2f, 0.f, 3.6f), FVector(1.0f, 0.7f, 0.9f), GunmetalDark, 0.45f);              // front sight
		AddBox(W, FVector(15.2f, 0.f, 3.6f), FVector(1.2f, 1.8f, 0.9f), GunmetalDark, 0.45f);              // rear sight
		AddBox(W, FVector(24.f, 0.f, -1.9f), FVector(8.0f, 2.2f, 0.7f), GunmetalDark, 0.45f);              // under-barrel rail

		// Detail pass: slide serrations, ejection port, controls, hammer and grip details.
		AddBox(W, FVector(15.2f, -1.56f, 1.8f), FVector(0.9f, 0.30f, 2.2f), GunmetalDark, 0.45f);           // slide serration
		AddBox(W, FVector(16.8f, -1.56f, 1.8f), FVector(0.9f, 0.30f, 2.2f), GunmetalDark, 0.45f);           // slide serration
		AddBox(W, FVector(18.4f, -1.56f, 1.8f), FVector(0.9f, 0.30f, 2.2f), GunmetalDark, 0.45f);           // slide serration
		AddBox(W, FVector(26.f, 1.56f, 2.5f), FVector(3.6f, 0.30f, 1.6f), GunmetalDark, 0.45f);             // ejection port
		AddBox(W, FVector(21.f, -1.56f, -0.4f), FVector(3.0f, 0.4f, 0.8f), Steel, 0.30f);                   // takedown lever
		AddBox(W, FVector(16.8f, -1.56f, 0.6f), FVector(2.8f, 0.4f, 0.7f), Steel, 0.30f);                   // slide stop
		AddBox(W, FVector(12.6f, 0.f, -0.8f), FVector(1.4f, 1.0f, 2.2f), GunmetalDark, 0.45f, FRotator(-15.f, 0.f, 0.f)); // hammer
		AddBox(W, FVector(14.9f, 0.f, -11.7f), FVector(6.2f, 2.9f, 0.7f), GunmetalDark, 0.45f, FRotator(-14.f, 0.f, 0.f)); // magazine base plate
		AddBall(W, FVector(13.2f, -1.46f, -5.6f), 0.6f, Steel, 0.30f);                                      // grip screw
		AddBall(W, FVector(15.0f, -1.46f, -8.4f), 0.6f, Steel, 0.30f);                                      // grip screw
		AddBox(W, FVector(20.8f, 0.f, -2.3f), FVector(1.1f, 0.6f, 1.8f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(12.8f, 0.f, -10.6f), FVector(1.2f, 0.8f, 1.2f), Steel, 0.30f);                   // lanyard loop

		AddRightHand(W, FVector(14.f, 0.f, -6.8f), -14.f);
		AddSupportHand(W, FVector(15.2f, -0.2f, -5.4f), 1.7f, 3.0f);
	}

	// ---------------------------------------------------------------- 5: AR_PD_AKM (AKM assault rifle, wood furniture)
	if (ActiveWeaponIndex == ViewModel_AKM)
	{
		const int32 W = ViewModel_AKM;
		AddBox(W, FVector(29.f, 0.f, 0.f), FVector(30.f, 4.2f, 5.2f), Gunmetal, 0.38f);                      // receiver
		AddBox(W, FVector(26.f, 0.f, -3.8f), FVector(20.f, 3.8f, 4.2f), GunmetalDark, 0.45f);               // lower receiver
		AddBox(W, FVector(54.f, 0.f, -0.4f), FVector(24.f, 4.4f, 4.4f), Wood, 0.62f);                        // wooden handguard
		AddBox(W, FVector(52.f, 0.f, 2.6f), FVector(22.f, 2.0f, 1.8f), Steel, 0.30f);                        // gas tube
		AddTubeX(W, FVector(81.f, 0.f, 0.2f), 1.9f, 26.f, Steel, 0.30f);                                     // barrel
		AddTubeX(W, FVector(95.f, 0.f, 0.2f), 3.0f, 6.f, GunmetalDark, 0.45f);                               // muzzle brake
		AddBox(W, FVector(78.f, 0.f, 4.4f), FVector(1.2f, 1.0f, 4.4f), GunmetalDark, 0.45f);                 // front sight post
		AddBox(W, FVector(42.f, 0.f, 3.6f), FVector(5.0f, 1.8f, 1.8f), GunmetalDark, 0.45f);                 // rear sight
		AddBox(W, FVector(33.f, 0.f, -9.2f), FVector(6.0f, 2.8f, 10.5f), GunmetalDark, 0.45f, FRotator(12.f, 0.f, 0.f));  // magazine upper
		AddBox(W, FVector(36.5f, 0.f, -15.6f), FVector(6.0f, 2.8f, 8.0f), GunmetalDark, 0.45f, FRotator(26.f, 0.f, 0.f)); // magazine lower (curved)
		AddBox(W, FVector(25.5f, 0.f, -7.0f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);               // trigger guard
		AddBox(W, FVector(18.5f, 0.f, -9.0f), FVector(5.4f, 3.0f, 10.5f), Wood, 0.62f, FRotator(-18.f, 0.f, 0.f)); // wooden grip
		AddBox(W, FVector(7.5f, 0.f, -1.4f), FVector(19.f, 3.4f, 5.6f), Wood, 0.62f, FRotator(-7.f, 0.f, 0.f));    // wooden stock
		AddBox(W, FVector(-2.8f, 0.f, -2.6f), FVector(2.2f, 3.7f, 8.2f), GunmetalDark, 0.45f);               // butt plate

		// Detail pass: cleaning rod, gas block, vents, charging handle, magazine ribs, rivets and trigger.
		AddTubeX(W, FVector(79.f, 0.f, -1.6f), 0.8f, 30.f, Steel, 0.30f);                                   // cleaning rod
		AddBox(W, FVector(72.5f, 0.f, 2.0f), FVector(3.0f, 2.4f, 3.4f), GunmetalDark, 0.45f);               // gas block
		AddBox(W, FVector(49.f, -2.34f, 0.2f), FVector(2.4f, 0.30f, 1.0f), WoodDark, 0.62f);                // handguard vent
		AddBox(W, FVector(55.f, -2.34f, 0.2f), FVector(2.4f, 0.30f, 1.0f), WoodDark, 0.62f);                // handguard vent
		AddBox(W, FVector(61.f, -2.34f, 0.2f), FVector(2.4f, 0.30f, 1.0f), WoodDark, 0.62f);                // handguard vent
		AddTubeX(W, FVector(46.f, 2.65f, 1.6f), 1.0f, 6.f, Steel, 0.30f);                                    // charging handle
		AddBall(W, FVector(49.2f, 2.9f, 1.6f), 1.6f, Steel, 0.30f);                                         // charging handle knob
		AddBox(W, FVector(33.2f, -1.46f, -8.0f), FVector(6.0f, 0.30f, 0.8f), GunmetalDark, 0.45f, FRotator(12.f, 0.f, 0.f)); // magazine rib upper
		AddBox(W, FVector(36.8f, -1.46f, -14.4f), FVector(6.0f, 0.30f, 0.8f), GunmetalDark, 0.45f, FRotator(26.f, 0.f, 0.f)); // magazine rib lower
		AddBox(W, FVector(38.9f, 0.f, -19.6f), FVector(6.2f, 3.0f, 0.7f), GunmetalDark, 0.45f, FRotator(26.f, 0.f, 0.f)); // magazine floor plate
		AddBox(W, FVector(25.f, 0.f, -5.8f), FVector(1.2f, 0.6f, 2.2f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBall(W, FVector(20.f, -2.2f, -2.2f), 0.9f, Steel, 0.30f);                                        // receiver rivet
		AddBall(W, FVector(27.f, -2.2f, -2.2f), 0.9f, Steel, 0.30f);                                        // receiver rivet
		AddBall(W, FVector(32.5f, -2.2f, -2.2f), 0.9f, Steel, 0.30f);                                       // receiver rivet
		AddBox(W, FVector(16.f, -1.86f, 0.8f), FVector(1.8f, 0.4f, 0.8f), Steel, 0.30f);                   // sling loop

		AddRightHand(W, FVector(18.5f, 0.f, -9.0f), -18.f);
		AddSupportHand(W, FVector(54.f, 0.f, -0.4f), 2.2f, 2.2f);
	}

	// ---------------------------------------------------------------- 6: BR_PD_M16A4 (burst rifle with carry handle)
	if (ActiveWeaponIndex == ViewModel_M16)
	{
		const int32 W = ViewModel_M16;
		AddBox(W, FVector(29.f, 0.f, 0.f), FVector(30.f, 4.0f, 5.0f), Gunmetal, 0.38f);                      // upper receiver
		AddBox(W, FVector(26.5f, 0.f, -3.8f), FVector(19.f, 3.8f, 4.2f), GunmetalDark, 0.45f);               // lower
		AddBox(W, FVector(31.f, 0.f, 6.2f), FVector(24.f, 1.5f, 2.0f), Gunmetal, 0.38f);                      // carry handle
		AddBox(W, FVector(30.f, 0.f, 7.4f), FVector(3.0f, 1.7f, 1.0f), GunmetalDark, 0.45f);                 // rear sight
		AddBox(W, FVector(20.5f, 0.f, 5.4f), FVector(2.0f, 1.5f, 2.2f), GunmetalDark, 0.45f);                // handle rear post
		AddBox(W, FVector(42.5f, 0.f, 5.4f), FVector(2.0f, 1.5f, 2.2f), GunmetalDark, 0.45f);                // handle front post
		AddTubeX(W, FVector(59.f, 0.f, 0.2f), 4.4f, 28.f, Polymer, 0.70f);                                   // round handguard
		AddTubeX(W, FVector(88.f, 0.f, 0.2f), 1.6f, 32.f, Steel, 0.30f);                                     // long barrel
		AddTubeX(W, FVector(105.f, 0.f, 0.2f), 2.4f, 7.f, GunmetalDark, 0.45f);                              // flash hider
		AddBox(W, FVector(82.f, 0.f, 4.2f), FVector(1.4f, 1.2f, 4.2f), GunmetalDark, 0.45f);                 // front sight base
		AddBox(W, FVector(33.f, 0.f, -9.8f), FVector(5.4f, 2.4f, 13.0f), GunmetalDark, 0.45f, FRotator(6.f, 0.f, 0.f)); // magazine
		AddBox(W, FVector(25.5f, 0.f, -7.0f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);               // trigger guard
		AddBox(W, FVector(18.5f, 0.f, -9.0f), FVector(5.4f, 3.0f, 10.5f), Polymer, 0.72f, FRotator(-16.f, 0.f, 0.f)); // grip
		AddTubeX(W, FVector(10.5f, 0.f, 0.f), 3.0f, 16.f, GunmetalDark, 0.45f);                              // buffer tube
		AddBox(W, FVector(1.5f, 0.f, -0.6f), FVector(21.f, 3.6f, 6.0f), Polymer, 0.72f);                     // full stock
		AddBox(W, FVector(-9.2f, 0.f, -1.4f), FVector(2.2f, 3.9f, 8.4f), Polymer, 0.72f);                    // butt pad

		// Detail pass: carry handle knob, handguard ribs, delta ring, port, forward assist, magazine and controls.
		AddTubeY(W, FVector(31.f, -1.2f, 7.4f), 1.4f, 1.4f, Steel, 0.30f);                                   // rear sight knob
		AddBox(W, FVector(50.f, -2.12f, 0.2f), FVector(2.0f, 0.30f, 2.6f), GunmetalDark, 0.45f);            // handguard rib
		AddBox(W, FVector(56.f, -2.12f, 0.2f), FVector(2.0f, 0.30f, 2.6f), GunmetalDark, 0.45f);            // handguard rib
		AddBox(W, FVector(62.f, -2.12f, 0.2f), FVector(2.0f, 0.30f, 2.6f), GunmetalDark, 0.45f);            // handguard rib
		AddTubeX(W, FVector(45.2f, 0.f, 0.2f), 4.8f, 1.6f, GunmetalDark, 0.45f);                             // delta ring
		AddBox(W, FVector(33.f, 2.06f, 1.0f), FVector(4.6f, 0.30f, 2.0f), GunmetalDark, 0.45f);             // ejection port
		AddTubeX(W, FVector(27.5f, 2.25f, 1.4f), 1.2f, 2.6f, GunmetalDark, 0.45f);                           // forward assist
		AddBox(W, FVector(17.5f, 0.f, 2.8f), FVector(3.0f, 2.8f, 0.9f), GunmetalDark, 0.45f);               // charging handle
		AddBox(W, FVector(33.2f, -1.26f, -8.4f), FVector(5.2f, 0.30f, 0.8f), GunmetalDark, 0.45f, FRotator(6.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(33.5f, -1.26f, -11.4f), FVector(5.2f, 0.30f, 0.8f), GunmetalDark, 0.45f, FRotator(6.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(33.8f, 0.f, -16.4f), FVector(5.8f, 2.7f, 0.7f), GunmetalDark, 0.45f, FRotator(6.f, 0.f, 0.f)); // magazine floor plate
		AddBox(W, FVector(25.f, 0.f, -5.8f), FVector(1.2f, 0.6f, 2.2f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(24.5f, -2.05f, -4.2f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);             // selector mark
		AddBox(W, FVector(1.5f, -1.86f, 0.2f), FVector(16.f, 0.25f, 1.4f), GunmetalDark, 0.45f);            // stock side stripe

		AddRightHand(W, FVector(18.5f, 0.f, -9.0f), -16.f);
		AddSupportHand(W, FVector(59.f, 0.f, 0.2f), 2.2f, 2.2f);
	}

	// ---------------------------------------------------------------- 7: SMG_PD_Vector (blocky low-recoil SMG)
	if (ActiveWeaponIndex == ViewModel_Vector)
	{
		const int32 W = ViewModel_Vector;
		AddBox(W, FVector(24.f, 0.f, 0.4f), FVector(30.f, 4.4f, 5.0f), Gunmetal, 0.38f);                     // upper receiver
		AddBox(W, FVector(22.f, 0.f, -3.2f), FVector(20.f, 3.8f, 3.6f), GunmetalDark, 0.45f);                // lower
		AddBox(W, FVector(46.f, 0.f, 0.2f), FVector(16.f, 3.8f, 4.2f), TanFDE, 0.70f);                       // handguard
		AddBox(W, FVector(45.f, 0.f, 2.7f), FVector(14.f, 1.6f, 0.8f), GunmetalDark, 0.45f);                 // top rail
		AddTubeX(W, FVector(58.f, 0.f, 0.4f), 1.7f, 10.f, Steel, 0.30f);                                     // barrel
		AddTubeX(W, FVector(64.f, 0.f, 0.4f), 2.6f, 4.0f, GunmetalDark, 0.45f);                              // muzzle
		AddBox(W, FVector(26.f, 0.f, 3.8f), FVector(3.0f, 1.8f, 1.6f), GunmetalDark, 0.45f);                 // rear sight
		AddBox(W, FVector(53.f, 0.f, 3.6f), FVector(1.2f, 1.0f, 2.0f), GunmetalDark, 0.45f);                 // front sight
		AddBox(W, FVector(37.f, 0.f, -10.4f), FVector(4.8f, 2.6f, 13.0f), GunmetalDark, 0.45f, FRotator(16.f, 0.f, 0.f)); // long magazine
		AddBox(W, FVector(21.f, 0.f, -6.2f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard
		AddBox(W, FVector(15.f, 0.f, -8.2f), FVector(5.0f, 2.9f, 9.6f), Polymer, 0.72f, FRotator(-14.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(37.f, 0.f, -6.6f), FVector(4.2f, 2.4f, 4.4f), Polymer, 0.72f, FRotator(10.f, 0.f, 0.f));   // front angled grip
		AddBox(W, FVector(4.5f, 0.f, -0.4f), FVector(13.f, 1.4f, 1.8f), GunmetalDark, 0.45f);                // folding stock rail
		AddBox(W, FVector(-3.2f, 0.f, -1.2f), FVector(2.0f, 3.6f, 6.4f), Polymer, 0.72f);                    // butt plate

		// Detail pass: recoil shroud, rail slots, vents, magazine, controls and stock rod.
		AddBox(W, FVector(43.f, 0.f, -2.8f), FVector(10.f, 3.2f, 2.4f), GunmetalDark, 0.45f, FRotator(14.f, 0.f, 0.f)); // recoil shroud
		AddBox(W, FVector(40.f, 0.f, 3.25f), FVector(2.0f, 1.8f, 0.5f), GunmetalDark, 0.45f);               // rail slot
		AddBox(W, FVector(44.f, 0.f, 3.25f), FVector(2.0f, 1.8f, 0.5f), GunmetalDark, 0.45f);               // rail slot
		AddBox(W, FVector(48.f, 0.f, 3.25f), FVector(2.0f, 1.8f, 0.5f), GunmetalDark, 0.45f);               // rail slot
		AddBox(W, FVector(42.f, -2.04f, 0.8f), FVector(2.4f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(48.f, -2.04f, 0.8f), FVector(2.4f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // handguard vent
		AddBox(W, FVector(37.f, -1.36f, -8.4f), FVector(4.4f, 0.30f, 0.8f), GunmetalDark, 0.45f, FRotator(16.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(37.6f, -1.36f, -11.8f), FVector(4.4f, 0.30f, 0.8f), GunmetalDark, 0.45f, FRotator(16.f, 0.f, 0.f)); // magazine rib
		AddBox(W, FVector(38.4f, 0.f, -17.2f), FVector(5.2f, 3.0f, 0.7f), GunmetalDark, 0.45f, FRotator(16.f, 0.f, 0.f)); // magazine floor plate
		AddBox(W, FVector(24.f, -1.96f, -3.0f), FVector(2.4f, 0.4f, 0.7f), GunmetalDark, 0.45f);            // selector
		AddBox(W, FVector(22.8f, -2.16f, -2.8f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);             // selector mark
		AddBall(W, FVector(30.f, -1.96f, -1.0f), 0.8f, Steel, 0.30f);                                       // receiver pin
		AddBox(W, FVector(21.f, 0.f, -4.6f), FVector(1.2f, 0.6f, 2.0f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddTubeX(W, FVector(8.f, 0.f, -1.8f), 1.2f, 14.f, Steel, 0.30f);                                    // stock rod
		AddBox(W, FVector(12.5f, 0.f, -0.4f), FVector(2.0f, 2.2f, 2.4f), GunmetalDark, 0.45f);              // stock hinge

		AddRightHand(W, FVector(15.f, 0.f, -8.2f), -14.f);
		AddSupportHand(W, FVector(46.f, 0.f, 0.4f), 1.9f, 2.1f);
	}

	// ---------------------------------------------------------------- 8: SMG_PD_P90 (bullpup PDW, top magazine)
	if (ActiveWeaponIndex == ViewModel_P90)
	{
		const int32 W = ViewModel_P90;
		AddBox(W, FVector(22.f, 0.f, 0.f), FVector(44.f, 4.6f, 6.0f), Polymer, 0.70f);                       // main bullpup body
		AddBox(W, FVector(-0.5f, 0.f, -0.8f), FVector(10.f, 4.4f, 6.6f), Polymer, 0.70f);                    // thumbhole stock
		AddBox(W, FVector(-4.6f, 0.f, -1.2f), FVector(2.2f, 4.6f, 7.2f), GunmetalDark, 0.45f);               // butt pad
		AddBox(W, FVector(31.f, 0.f, 5.0f), FVector(28.f, 3.4f, 2.6f), GunmetalDark, 0.40f);                 // top-mounted magazine
		AddBox(W, FVector(31.f, 0.f, 6.5f), FVector(22.f, 2.0f, 0.6f), GlassBlue, 0.15f);                    // magazine window
		AddBox(W, FVector(25.f, 0.f, 7.4f), FVector(11.f, 2.2f, 2.4f), GunmetalDark, 0.40f);                 // optic housing
		AddBox(W, FVector(19.5f, 0.f, 7.4f), FVector(0.3f, 1.8f, 1.8f), GlassBlue, 0.05f);                   // optic lens
		AddTubeX(W, FVector(54.f, 0.f, 0.4f), 1.6f, 12.f, Steel, 0.30f);                                     // barrel
		AddTubeX(W, FVector(60.5f, 0.f, 0.4f), 2.4f, 4.0f, GunmetalDark, 0.45f);                             // muzzle
		AddBox(W, FVector(21.f, 0.f, -8.2f), FVector(5.2f, 2.8f, 9.4f), Polymer, 0.72f, FRotator(-12.f, 0.f, 0.f));  // grip
		AddBox(W, FVector(41.f, 0.f, -5.6f), FVector(4.2f, 2.6f, 5.4f), Polymer, 0.72f, FRotator(8.f, 0.f, 0.f));    // front grip
		AddBox(W, FVector(28.f, 0.f, -5.6f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard

		// Detail pass: optic front lens, magazine latches, charging handles, vents and controls.
		AddBox(W, FVector(30.8f, 0.f, 7.4f), FVector(0.30f, 1.8f, 1.8f), LensGreen, 0.05f);                  // optic front lens
		AddBox(W, FVector(16.2f, 0.f, 5.0f), FVector(1.6f, 3.6f, 2.9f), GunmetalDark, 0.45f);               // magazine front latch
		AddBox(W, FVector(45.8f, 0.f, 5.0f), FVector(1.6f, 3.6f, 2.9f), GunmetalDark, 0.45f);               // magazine rear latch
		AddBox(W, FVector(44.5f, -1.6f, 1.6f), FVector(2.4f, 1.0f, 1.0f), GunmetalDark, 0.45f);             // charging handle
		AddBox(W, FVector(44.5f, 1.6f, 1.6f), FVector(2.4f, 1.0f, 1.0f), GunmetalDark, 0.45f);              // charging handle
		AddBox(W, FVector(14.f, -2.36f, 1.6f), FVector(6.0f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // body vent
		AddBox(W, FVector(24.f, -2.36f, 1.6f), FVector(6.0f, 0.30f, 1.0f), GunmetalDark, 0.45f);            // body vent
		AddBox(W, FVector(0.f, -2.26f, -0.8f), FVector(5.0f, 0.30f, 3.0f), GunmetalDark, 0.45f);             // stock side rib
		AddBox(W, FVector(25.f, 0.f, -2.85f), FVector(38.f, 3.2f, 0.6f), GunmetalDark, 0.45f);              // lower body seam
		AddBox(W, FVector(25.f, 0.f, -4.6f), FVector(1.2f, 0.6f, 2.0f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBall(W, FVector(18.f, -2.36f, -0.8f), 0.9f, Steel, 0.30f);                                       // body pin
		AddBall(W, FVector(30.f, -2.36f, -0.8f), 0.9f, Steel, 0.30f);                                       // body pin

		AddRightHand(W, FVector(21.f, 0.f, -8.2f), -12.f);
		AddSupportHand(W, FVector(41.f, 0.f, -4.6f), 1.4f, 2.7f);
	}

	// ---------------------------------------------------------------- 9: LMG_PD_M249 (belt-fed light machine gun)
	if (ActiveWeaponIndex == ViewModel_LMG)
	{
		const int32 W = ViewModel_LMG;
		AddBox(W, FVector(28.f, 0.f, 0.f), FVector(38.f, 5.0f, 6.4f), Gunmetal, 0.38f);                      // receiver
		AddBox(W, FVector(27.f, 0.f, 4.2f), FVector(24.f, 4.4f, 1.8f), GunmetalDark, 0.45f);                 // feed cover
		AddBox(W, FVector(27.f, 0.f, -11.5f), FVector(17.f, 8.5f, 15.f), Polymer, 0.70f);                    // 100-round ammo box
		AddBox(W, FVector(27.f, 0.f, -4.4f), FVector(15.f, 5.0f, 2.0f), GunmetalDark, 0.45f);                // ammo feed chute
		AddTubeX(W, FVector(78.f, 0.f, 0.4f), 2.4f, 58.f, Steel, 0.30f);                                     // heavy barrel
		AddTubeX(W, FVector(64.f, 0.f, 0.4f), 4.2f, 30.f, GunmetalDark, 0.45f);                              // heat shield
		AddBox(W, FVector(60.f, 0.f, 7.4f), FVector(14.f, 1.4f, 1.2f), GunmetalDark, 0.45f);                 // carry handle
		AddBox(W, FVector(53.f, 0.f, 5.6f), FVector(1.6f, 1.2f, 2.8f), GunmetalDark, 0.45f);                 // carry handle post
		AddBox(W, FVector(67.f, 0.f, 5.6f), FVector(1.6f, 1.2f, 2.8f), GunmetalDark, 0.45f);                 // carry handle post
		AddBox(W, FVector(88.f, 4.2f, -3.0f), FVector(2.0f, 1.6f, 18.f), GunmetalDark, 0.45f, FRotator(0.f, 0.f, -24.f));  // bipod leg
		AddBox(W, FVector(88.f, -4.2f, -3.0f), FVector(2.0f, 1.6f, 18.f), GunmetalDark, 0.45f, FRotator(0.f, 0.f, 24.f));  // bipod leg
		AddBox(W, FVector(34.f, 0.f, 5.6f), FVector(3.0f, 1.8f, 1.6f), GunmetalDark, 0.45f);                 // rear sight
		AddBox(W, FVector(100.f, 0.f, 5.4f), FVector(1.2f, 1.0f, 3.4f), GunmetalDark, 0.45f);                // front sight
		AddTubeX(W, FVector(105.f, 0.f, 0.4f), 3.0f, 6.f, GunmetalDark, 0.45f);                              // muzzle brake
		AddBox(W, FVector(3.f, 0.f, -1.0f), FVector(20.f, 3.6f, 6.2f), Polymer, 0.72f);                      // stock
		AddBox(W, FVector(-7.8f, 0.f, -1.6f), FVector(2.4f, 3.9f, 8.2f), Polymer, 0.72f);                    // butt pad
		AddBox(W, FVector(12.f, 0.f, -8.4f), FVector(5.4f, 3.0f, 10.f), Polymer, 0.72f, FRotator(-15.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(19.5f, 0.f, -6.2f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);               // trigger guard

		// Detail pass: ammo belt, feed cover latch, heat shield holes, gas regulator and controls.
		AddBox(W, FVector(30.f, -2.95f, -8.8f), FVector(6.6f, 0.7f, 1.3f), Brass, 0.35f);                   // ammo belt round
		AddBox(W, FVector(30.f, -2.95f, -7.0f), FVector(6.6f, 0.7f, 1.3f), Brass, 0.35f);                   // ammo belt round
		AddBox(W, FVector(30.f, -2.95f, -5.4f), FVector(6.6f, 0.7f, 1.3f), Brass, 0.35f);                   // ammo belt round
		AddBox(W, FVector(38.2f, -2.55f, 4.0f), FVector(1.2f, 0.5f, 1.4f), Steel, 0.30f);                   // feed cover latch
		AddBox(W, FVector(52.f, -2.16f, 0.4f), FVector(2.2f, 0.30f, 1.4f), GunmetalDark, 0.45f);            // heat shield hole
		AddBox(W, FVector(58.f, -2.16f, 0.4f), FVector(2.2f, 0.30f, 1.4f), GunmetalDark, 0.45f);            // heat shield hole
		AddBox(W, FVector(64.f, -2.16f, 0.4f), FVector(2.2f, 0.30f, 1.4f), GunmetalDark, 0.45f);            // heat shield hole
		AddBox(W, FVector(70.f, -2.16f, 0.4f), FVector(2.2f, 0.30f, 1.4f), GunmetalDark, 0.45f);            // heat shield hole
		AddBox(W, FVector(84.f, 0.f, -1.8f), FVector(5.0f, 2.0f, 2.0f), GunmetalDark, 0.45f);               // gas regulator
		AddBall(W, FVector(24.f, -2.56f, 0.6f), 0.9f, Steel, 0.30f);                                        // receiver pin
		AddBall(W, FVector(34.f, -2.56f, 0.6f), 0.9f, Steel, 0.30f);                                        // receiver pin
		AddBox(W, FVector(19.5f, 0.f, -5.0f), FVector(1.2f, 0.7f, 2.2f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(22.f, -2.26f, 4.2f), FVector(6.0f, 0.30f, 0.8f), GunmetalDark, 0.45f);             // feed cover rib
		AddBox(W, FVector(32.f, -2.26f, 4.2f), FVector(6.0f, 0.30f, 0.8f), GunmetalDark, 0.45f);             // feed cover rib

		AddRightHand(W, FVector(12.f, 0.f, -8.4f), -15.f);
		AddSupportHand(W, FVector(60.f, 0.f, 0.4f), 2.0f, 2.1f);
	}

	// ---------------------------------------------------------------- 10: SR_PD_AWM (bolt-action sniper rifle)
	if (ActiveWeaponIndex == ViewModel_AWM)
	{
		const int32 W = ViewModel_AWM;
		AddBox(W, FVector(30.f, 0.f, 0.f), FVector(34.f, 4.4f, 5.4f), Gunmetal, 0.38f);                      // receiver
		AddBox(W, FVector(14.f, 0.f, -1.6f), FVector(52.f, 3.8f, 4.8f), Olive, 0.68f);                       // stock chassis
		AddBox(W, FVector(11.f, 0.f, 2.6f), FVector(18.f, 3.2f, 2.0f), Olive, 0.68f);                        // cheek rest
		AddBox(W, FVector(-5.6f, 0.f, -2.0f), FVector(2.8f, 3.8f, 7.8f), Polymer, 0.72f);                    // butt pad
		AddBox(W, FVector(14.f, 0.f, -8.0f), FVector(5.2f, 2.8f, 9.0f), Olive, 0.68f, FRotator(-16.f, 0.f, 0.f)); // thumbhole grip
		AddTubeX(W, FVector(88.f, 0.f, 1.0f), 2.0f, 58.f, Gunmetal, 0.32f);                                  // heavy fluted barrel
		AddTubeX(W, FVector(119.f, 0.f, 1.0f), 3.4f, 8.f, GunmetalDark, 0.45f);                              // muzzle brake
		AddTubeX(W, FVector(42.f, 0.f, 6.2f), 3.4f, 32.f, GunmetalDark, 0.40f);                              // scope tube
		AddTubeX(W, FVector(62.f, 0.f, 6.2f), 4.8f, 6.f, GunmetalDark, 0.40f);                               // objective bell
		AddTubeX(W, FVector(24.f, 0.f, 6.2f), 4.2f, 5.f, GunmetalDark, 0.40f);                               // eyepiece
		AddBox(W, FVector(21.6f, 0.f, 6.2f), FVector(0.3f, 3.6f, 3.6f), GlassBlue, 0.05f);                   // rear lens
		AddBox(W, FVector(65.2f, 0.f, 6.2f), FVector(0.3f, 4.2f, 4.2f), GlassBlue, 0.05f);                   // front lens
		AddBox(W, FVector(33.f, 0.f, 3.6f), FVector(1.8f, 1.6f, 2.8f), GunmetalDark, 0.45f);                 // scope mount
		AddBox(W, FVector(53.f, 0.f, 3.6f), FVector(1.8f, 1.6f, 2.8f), GunmetalDark, 0.45f);                 // scope mount
		AddTubeX(W, FVector(29.f, 2.8f, -0.4f), 1.2f, 5.f, Steel, 0.30f);                                    // bolt handle
		AddBall(W, FVector(29.f, 3.4f, -0.6f), 1.8f, Steel, 0.30f);                                          // bolt knob
		AddBox(W, FVector(33.f, 0.f, -9.0f), FVector(6.0f, 2.8f, 9.0f), GunmetalDark, 0.45f);                // magazine
		AddBox(W, FVector(27.f, 0.f, -6.6f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard
		AddTubeX(W, FVector(100.f, 0.f, -3.6f), 1.4f, 30.f, GunmetalDark, 0.45f);                            // folded bipod

		// Detail pass: scope turrets, magazine floor plate, trigger, stock screws, sling and bipod mount.
		AddTubeZ(W, FVector(42.f, 0.f, 8.0f), 2.2f, 2.6f, GunmetalDark, 0.40f);                              // scope elevation turret
		AddTubeY(W, FVector(42.f, -2.25f, 6.2f), 2.2f, 2.0f, GunmetalDark, 0.40f);                           // scope windage turret
		AddBox(W, FVector(33.f, 0.f, -13.7f), FVector(6.2f, 2.9f, 0.7f), GunmetalDark, 0.45f);              // magazine floor plate
		AddBox(W, FVector(27.f, 0.f, -5.8f), FVector(1.2f, 0.6f, 2.2f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBall(W, FVector(10.f, -1.66f, 2.6f), 0.7f, Steel, 0.30f);                                        // cheek rest screw
		AddBall(W, FVector(15.f, -1.66f, 2.6f), 0.7f, Steel, 0.30f);                                        // cheek rest screw
		AddBox(W, FVector(70.f, 0.f, -0.8f), FVector(1.6f, 1.2f, 1.0f), Steel, 0.30f);                     // sling loop
		AddBox(W, FVector(86.f, 0.f, -2.4f), FVector(3.0f, 2.0f, 2.6f), GunmetalDark, 0.45f);               // bipod mount
		AddBox(W, FVector(14.f, -1.96f, -1.6f), FVector(30.f, 0.25f, 1.0f), GunmetalDark, 0.45f);           // stock side stripe

		AddRightHand(W, FVector(14.f, 0.f, -8.0f), -16.f);
		AddSupportHand(W, FVector(32.f, 0.f, -1.6f), 1.9f, 2.4f);
	}

	// ---------------------------------------------------------------- 11: SG_PD_AA12 (full-auto drum shotgun)
	if (ActiveWeaponIndex == ViewModel_AA12)
	{
		const int32 W = ViewModel_AA12;
		AddBox(W, FVector(29.f, 0.f, 0.f), FVector(34.f, 5.2f, 6.2f), Gunmetal, 0.38f);                      // receiver
		AddBox(W, FVector(26.f, 0.f, -3.6f), FVector(22.f, 4.6f, 2.4f), GunmetalDark, 0.45f);                // lower frame
		AddBox(W, FVector(54.f, 0.f, 0.4f), FVector(22.f, 4.0f, 4.0f), Polymer, 0.70f);                       // forend
		AddTubeX(W, FVector(75.f, 0.f, 1.0f), 2.8f, 20.f, Steel, 0.30f);                                     // barrel
		AddTubeX(W, FVector(86.f, 0.f, 1.0f), 3.6f, 5.f, GunmetalDark, 0.45f);                               // muzzle
		AddBox(W, FVector(70.f, 0.f, 5.2f), FVector(1.2f, 1.0f, 3.4f), GunmetalDark, 0.45f);                 // front sight
		AddBox(W, FVector(36.f, 0.f, 4.2f), FVector(3.0f, 1.8f, 1.8f), GunmetalDark, 0.45f);                  // rear sight
		AddTubeY(W, FVector(20.f, 0.f, 9.0f), 8.0f, 7.5f, GunmetalDark, 0.40f);                              // top rail (picatinny)
		AddBox(W, FVector(22.f, 0.f, -12.0f), FVector(13.f, 13.f, 12.f), GunmetalDark, 0.42f);               // 20-round drum
		AddTubeX(W, FVector(22.f, 0.f, -12.0f), 13.4f, 3.0f, Gunmetal, 0.35f);                               // drum band
		AddBox(W, FVector(30.f, 0.f, -8.4f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard
		AddBox(W, FVector(21.f, 0.f, -8.4f), FVector(5.4f, 3.0f, 10.f), Polymer, 0.72f, FRotator(-14.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(9.f, 0.f, -1.0f), FVector(20.f, 3.8f, 6.4f), Polymer, 0.72f);                       // fixed stock
		AddBox(W, FVector(-1.8f, 0.f, -1.6f), FVector(2.4f, 4.1f, 8.6f), Polymer, 0.72f);                     // butt pad

		// Detail pass: drum ribs, ejection port, charging handle, pins, trigger and selector.
		AddBox(W, FVector(22.f, -6.7f, -12.f), FVector(10.5f, 0.30f, 1.2f), GunmetalDark, 0.45f, FRotator(0.f, 0.f, 45.f)); // drum rib
		AddBox(W, FVector(22.f, -6.7f, -12.f), FVector(10.5f, 0.30f, 1.2f), GunmetalDark, 0.45f, FRotator(0.f, 0.f, -45.f)); // drum rib
		AddBox(W, FVector(34.f, 2.66f, 1.2f), FVector(4.4f, 0.30f, 1.8f), GunmetalDark, 0.45f);             // ejection port
		AddTubeX(W, FVector(36.f, -2.9f, 1.0f), 1.2f, 4.5f, Steel, 0.30f);                                  // charging handle
		AddBall(W, FVector(38.4f, -3.0f, 1.0f), 1.6f, Steel, 0.30f);                                        // charging handle knob
		AddBall(W, FVector(27.f, -2.66f, 1.2f), 0.9f, Steel, 0.30f);                                        // receiver pin
		AddBall(W, FVector(33.f, -2.66f, 1.2f), 0.9f, Steel, 0.30f);                                        // receiver pin
		AddBox(W, FVector(30.f, 0.f, -6.6f), FVector(1.2f, 0.7f, 2.4f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(24.f, -2.66f, -1.6f), FVector(2.6f, 0.4f, 0.8f), GunmetalDark, 0.45f);            // selector
		AddBox(W, FVector(22.8f, -2.86f, -1.4f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);             // selector mark
		AddBox(W, FVector(9.f, -1.96f, -0.4f), FVector(15.f, 0.25f, 1.2f), GunmetalDark, 0.45f);            // stock side stripe

		AddRightHand(W, FVector(21.f, 0.f, -8.4f), -14.f);
		AddSupportHand(W, FVector(53.f, 0.f, 0.4f), 2.0f, 2.0f);
	}

	// ---------------------------------------------------------------- 12: Pistol_PD_Deagle (big silver hand cannon)
	if (ActiveWeaponIndex == ViewModel_Deagle)
	{
		const int32 W = ViewModel_Deagle;
		AddBox(W, FVector(11.f, 0.f, 2.6f), FVector(24.f, 3.2f, 4.2f), Chrome, 0.22f);                        // slide
		AddBox(W, FVector(10.f, 0.f, -0.4f), FVector(20.f, 2.9f, 2.2f), Chrome, 0.25f);                       // frame
		AddBox(W, FVector(22.6f, 0.f, 2.8f), FVector(1.6f, 1.6f, 3.6f), GunmetalDark, 0.45f);                 // muzzle face
		AddTubeX(W, FVector(24.6f, 0.f, 3.0f), 1.2f, 3.0f, GunmetalDark, 0.40f);                              // barrel tip
		AddBox(W, FVector(12.f, 0.f, 5.0f), FVector(20.f, 0.8f, 0.6f), GunmetalDark, 0.42f);                  // top rib
		AddBox(W, FVector(21.f, 0.f, 5.6f), FVector(1.0f, 1.0f, 1.4f), GunmetalDark, 0.42f);                  // front sight
		AddBox(W, FVector(1.6f, 0.f, 5.4f), FVector(1.6f, 2.2f, 1.6f), GunmetalDark, 0.42f);                  // rear sight
		AddBox(W, FVector(3.4f, 0.f, -6.6f), FVector(2.0f, 1.4f, 3.2f), GunmetalDark, 0.45f, FRotator(-18.f, 0.f, 0.f)); // hammer
		AddBox(W, FVector(9.f, 0.f, -7.2f), FVector(5.4f, 3.0f, 11.f), Polymer, 0.72f, FRotator(-17.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(15.5f, 0.f, -2.8f), FVector(4.2f, 0.8f, 0.8f), Chrome, 0.25f);                       // trigger guard

		// Detail pass: slide serrations, ejection port, safety, slide stop, grip screws and magazine plate.
		AddBox(W, FVector(1.5f, -1.66f, 2.6f), FVector(0.9f, 0.30f, 3.0f), GunmetalDark, 0.45f);             // slide serration
		AddBox(W, FVector(3.5f, -1.66f, 2.6f), FVector(0.9f, 0.30f, 3.0f), GunmetalDark, 0.45f);             // slide serration
		AddBox(W, FVector(5.5f, -1.66f, 2.6f), FVector(0.9f, 0.30f, 3.0f), GunmetalDark, 0.45f);             // slide serration
		AddBox(W, FVector(14.f, 1.66f, 3.2f), FVector(4.0f, 0.30f, 1.8f), GunmetalDark, 0.45f);             // ejection port
		AddBox(W, FVector(3.5f, -1.66f, 1.4f), FVector(2.6f, 0.4f, 0.8f), GunmetalDark, 0.45f);              // safety lever
		AddBox(W, FVector(2.2f, -1.86f, 1.4f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);               // safety mark
		AddBox(W, FVector(9.f, -1.66f, 0.4f), FVector(3.0f, 0.4f, 0.8f), Chrome, 0.25f);                    // slide stop
		AddBall(W, FVector(8.f, -1.56f, -6.2f), 0.7f, Steel, 0.30f);                                        // grip screw
		AddBall(W, FVector(9.8f, -1.56f, -8.6f), 0.7f, Steel, 0.30f);                                       // grip screw
		AddBox(W, FVector(11.2f, 0.f, -12.3f), FVector(6.4f, 3.1f, 0.8f), GunmetalDark, 0.45f, FRotator(-17.f, 0.f, 0.f)); // magazine base plate
		AddBox(W, FVector(15.f, 0.f, -3.6f), FVector(1.2f, 0.6f, 2.0f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(18.5f, -1.66f, 3.6f), FVector(1.2f, 0.30f, 0.5f), GunmetalDark, 0.45f);            // muzzle port
		AddBox(W, FVector(21.f, -1.66f, 3.6f), FVector(1.2f, 0.30f, 0.5f), GunmetalDark, 0.45f);             // muzzle port

		AddRightHand(W, FVector(9.f, 0.f, -7.2f), -17.f);
		AddSupportHand(W, FVector(10.2f, -0.2f, -5.8f), 1.7f, 3.2f);
	}

	// ---------------------------------------------------------------- 13: Revolver_PD_357 (.357 revolver, wood grip)
	if (ActiveWeaponIndex == ViewModel_Revolver)
	{
		const int32 W = ViewModel_Revolver;
		AddBox(W, FVector(9.f, 0.f, 0.4f), FVector(16.f, 2.8f, 3.0f), Chrome, 0.22f);                         // frame
		AddTubeX(W, FVector(16.f, 0.f, 1.6f), 3.0f, 5.6f, Chrome, 0.20f);                                     // cylinder
		AddTubeX(W, FVector(24.f, 0.f, 1.6f), 2.0f, 22.f, Steel, 0.28f);                                      // barrel
		AddBox(W, FVector(34.6f, 0.f, 3.2f), FVector(1.0f, 0.8f, 1.8f), GunmetalDark, 0.42f);                 // front sight
		AddBox(W, FVector(26.f, 0.f, 3.4f), FVector(18.f, 1.0f, 1.0f), Chrome, 0.25f);                        // vent rib
		AddTubeX(W, FVector(22.f, 0.f, -1.4f), 1.2f, 16.f, Steel, 0.28f);                                     // ejector rod
		AddBox(W, FVector(1.6f, 0.f, 2.8f), FVector(1.6f, 1.4f, 1.8f), GunmetalDark, 0.42f, FRotator(-20.f, 0.f, 0.f)); // hammer
		AddBox(W, FVector(1.6f, 0.f, 5.4f), FVector(1.4f, 2.0f, 1.4f), GunmetalDark, 0.42f);                  // rear sight
		AddBox(W, FVector(6.5f, 0.f, -6.6f), FVector(5.6f, 3.0f, 11.f), Wood, 0.58f, FRotator(-20.f, 0.f, 0.f)); // wooden grip
		AddBox(W, FVector(12.5f, 0.f, -2.6f), FVector(4.0f, 0.8f, 0.8f), Chrome, 0.25f);                      // trigger guard

		// Detail pass: cylinder flutes, release latch, sight ramp, underlug, medallion and trigger.
		AddBox(W, FVector(16.f, -1.4f, 2.2f), FVector(3.6f, 0.4f, 0.6f), GunmetalDark, 0.45f);               // cylinder flute
		AddBox(W, FVector(16.f, -1.4f, 1.0f), FVector(3.6f, 0.4f, 0.6f), GunmetalDark, 0.45f);               // cylinder flute
		AddBox(W, FVector(16.f, 0.f, 3.1f), FVector(3.6f, 0.6f, 0.4f), GunmetalDark, 0.45f);                 // cylinder flute
		AddBox(W, FVector(6.5f, -1.5f, 2.2f), FVector(2.4f, 0.4f, 0.9f), Steel, 0.30f);                      // cylinder release latch
		AddBox(W, FVector(33.f, 0.f, 2.9f), FVector(4.0f, 0.7f, 0.8f), GunmetalDark, 0.45f);                // front sight ramp
		AddBox(W, FVector(25.f, 0.f, -0.2f), FVector(18.f, 1.2f, 1.0f), Steel, 0.30f);                       // ejector rod underlug
		AddBall(W, FVector(6.2f, -1.56f, -6.2f), 1.4f, Brass, 0.35f);                                       // grip medallion
		AddBall(W, FVector(7.4f, -1.56f, -8.6f), 0.6f, Steel, 0.30f);                                       // grip screw
		AddBox(W, FVector(12.2f, 0.f, -1.6f), FVector(1.2f, 0.6f, 2.0f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger

		AddRightHand(W, FVector(6.5f, 0.f, -6.6f), -20.f);
		AddSupportHand(W, FVector(7.8f, -0.2f, -5.2f), 1.7f, 2.9f);
	}

	// ---------------------------------------------------------------- 14: Pistol_PD_G18 (compact full-auto pistol)
	if (ActiveWeaponIndex == ViewModel_G18)
	{
		const int32 W = ViewModel_G18;
		AddBox(W, FVector(10.f, 0.f, 2.2f), FVector(22.f, 3.0f, 3.6f), Gunmetal, 0.38f);                      // slide
		AddBox(W, FVector(9.4f, 0.f, -0.2f), FVector(19.f, 2.7f, 2.0f), GunmetalDark, 0.45f);                 // polymer frame
		AddBox(W, FVector(20.8f, 0.f, 2.4f), FVector(1.4f, 1.4f, 3.0f), GunmetalDark, 0.45f);                 // muzzle face
		AddTubeX(W, FVector(22.2f, 0.f, 2.6f), 1.0f, 2.4f, GunmetalDark, 0.40f);                              // threaded barrel
		AddBox(W, FVector(14.f, 0.f, 4.2f), FVector(6.0f, 2.4f, 2.4f), GunmetalDark, 0.42f);                  // optic housing
		AddBox(W, FVector(11.2f, 0.f, 4.2f), FVector(0.3f, 2.0f, 2.0f), GlassBlue, 0.05f);                    // optic lens
		AddBox(W, FVector(10.f, 0.f, 5.0f), FVector(0.8f, 0.8f, 1.2f), GunmetalDark, 0.42f);                  // front sight
		AddBox(W, FVector(0.8f, 0.f, 5.0f), FVector(1.4f, 2.0f, 1.4f), GunmetalDark, 0.42f);                  // rear sight
		AddBox(W, FVector(8.f, 0.f, -6.6f), FVector(5.0f, 2.9f, 10.5f), Polymer, 0.72f, FRotator(-15.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(15.5f, 0.f, -2.6f), FVector(4.2f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard
		AddBox(W, FVector(21.6f, 0.f, -7.6f), FVector(3.2f, 2.0f, 8.4f), GunmetalDark, 0.45f);                // extended 33-round magazine

		// Detail pass: slide serrations, ejection port, fire selector, slide stop, rail and grip ribs.
		AddBox(W, FVector(1.0f, -1.56f, 2.2f), FVector(0.8f, 0.30f, 2.4f), GunmetalDark, 0.45f);             // slide serration
		AddBox(W, FVector(2.8f, -1.56f, 2.2f), FVector(0.8f, 0.30f, 2.4f), GunmetalDark, 0.45f);             // slide serration
		AddBox(W, FVector(4.6f, -1.56f, 2.2f), FVector(0.8f, 0.30f, 2.4f), GunmetalDark, 0.45f);             // slide serration
		AddBox(W, FVector(11.f, 1.56f, 2.8f), FVector(3.4f, 0.30f, 1.4f), GunmetalDark, 0.45f);             // ejection port
		AddBox(W, FVector(6.5f, -1.56f, 1.0f), FVector(2.6f, 0.4f, 0.8f), GunmetalDark, 0.45f);              // fire selector
		AddBox(W, FVector(5.2f, -1.76f, 1.0f), FVector(0.6f, 0.25f, 0.6f), RedAccent, 0.5f);               // selector mark
		AddBox(W, FVector(9.f, -1.46f, 0.f), FVector(2.6f, 0.4f, 0.7f), Steel, 0.30f);                      // slide stop
		AddBox(W, FVector(14.f, 0.f, -1.5f), FVector(9.0f, 2.0f, 0.6f), GunmetalDark, 0.45f);               // accessory rail
		AddBox(W, FVector(7.4f, -1.52f, -5.6f), FVector(4.4f, 0.30f, 0.9f), GunmetalDark, 0.45f);            // grip rib
		AddBox(W, FVector(6.4f, -1.52f, -8.2f), FVector(4.4f, 0.30f, 0.9f), GunmetalDark, 0.45f);            // grip rib
		AddBox(W, FVector(21.6f, 0.f, -12.0f), FVector(3.6f, 2.3f, 0.7f), GunmetalDark, 0.45f);              // magazine base plate
		AddBox(W, FVector(15.2f, 0.f, -1.6f), FVector(1.1f, 0.6f, 1.8f), Steel, 0.30f, FRotator(-10.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(17.1f, 0.f, 4.2f), FVector(0.30f, 1.8f, 1.8f), LensGreen, 0.05f);                  // optic front lens

		AddRightHand(W, FVector(8.f, 0.f, -6.6f), -15.f);
		AddSupportHand(W, FVector(9.2f, -0.2f, -5.2f), 1.7f, 3.0f);
	}

	// ---------------------------------------------------------------- 15: RL_PD_RPG7 (shoulder rocket launcher)
	if (ActiveWeaponIndex == ViewModel_RPG)
	{
		const int32 W = ViewModel_RPG;
		AddTubeX(W, FVector(34.f, 0.f, 1.0f), 5.6f, 88.f, Olive, 0.60f);                                     // launch tube
		AddTubeX(W, FVector(3.0f, 0.f, 1.0f), 7.6f, 8.f, GunmetalDark, 0.45f);                                // rear bell
		AddTubeX(W, FVector(70.f, 0.f, 1.0f), 7.2f, 9.f, GunmetalDark, 0.45f);                               // front bell
		AddTubeX(W, FVector(80.f, 0.f, 1.0f), 6.0f, 12.f, Olive, 0.55f);                                     // loaded warhead
		AddBall(W, FVector(87.f, 0.f, 1.0f), 9.0f, Steel, 0.30f);                                            // warhead nose
		AddBox(W, FVector(27.f, 0.f, -4.4f), FVector(7.6f, 4.4f, 4.6f), Wood, 0.62f);                        // wooden heat shield / handguard
		AddTubeX(W, FVector(27.f, 0.f, -8.4f), 2.8f, 13.f, Wood, 0.62f);                                     // forward grip
		AddBox(W, FVector(24.f, 0.f, 8.2f), FVector(1.6f, 1.6f, 5.6f), GunmetalDark, 0.45f);                 // front sight
		AddBox(W, FVector(7.f, 0.f, 8.4f), FVector(2.6f, 1.8f, 6.0f), GunmetalDark, 0.45f);                  // rear sight
		AddBox(W, FVector(40.f, 0.f, -7.4f), FVector(4.6f, 2.6f, 9.0f), Wood, 0.62f, FRotator(-8.f, 0.f, 0.f)); // pistol grip
		AddBox(W, FVector(36.f, 0.f, -4.0f), FVector(4.2f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard
		AddBox(W, FVector(42.f, 0.f, 4.8f), FVector(4.0f, 2.0f, 2.6f), GunmetalDark, 0.45f);                 // optic mount

		// Detail pass: warhead collar, handguard vents, sight mounts, trigger, bands and sling loop.
		AddTubeX(W, FVector(78.f, 0.f, 1.0f), 6.6f, 1.5f, GunmetalDark, 0.45f);                              // warhead collar
		AddBox(W, FVector(24.4f, -2.34f, -4.4f), FVector(1.3f, 0.30f, 1.6f), WoodDark, 0.62f);              // handguard vent
		AddBox(W, FVector(27.f, -2.34f, -4.4f), FVector(1.3f, 0.30f, 1.6f), WoodDark, 0.62f);               // handguard vent
		AddBox(W, FVector(29.6f, -2.34f, -4.4f), FVector(1.3f, 0.30f, 1.6f), WoodDark, 0.62f);              // handguard vent
		AddBox(W, FVector(36.f, 0.f, -6.0f), FVector(1.2f, 0.7f, 2.6f), Steel, 0.30f, FRotator(-8.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(7.f, 0.f, 4.6f), FVector(1.6f, 1.6f, 3.6f), GunmetalDark, 0.45f);                 // rear sight mount
		AddBox(W, FVector(24.f, 0.f, 4.8f), FVector(1.6f, 1.6f, 3.4f), GunmetalDark, 0.45f);                // front sight mount
		AddTubeY(W, FVector(7.f, -1.6f, 8.4f), 2.2f, 1.6f, Steel, 0.30f);                                    // optic side knob
		AddBall(W, FVector(33.8f, 0.f, -8.4f), 3.0f, WoodDark, 0.62f);                                       // forward grip end cap
		AddBox(W, FVector(55.f, -3.0f, 1.0f), FVector(2.0f, 0.5f, 0.9f), Steel, 0.30f);                     // sling loop
		AddTubeX(W, FVector(12.f, 0.f, 1.0f), 5.9f, 1.2f, GunmetalDark, 0.45f);                              // tube band
		AddTubeX(W, FVector(58.f, 0.f, 1.0f), 5.9f, 1.2f, GunmetalDark, 0.45f);                               // tube band

		AddRightHand(W, FVector(40.f, 0.f, -7.4f), -8.f);
		AddSupportHand(W, FVector(27.f, 0.f, -4.4f), 2.2f, 2.3f);
	}

	// ---------------------------------------------------------------- 16: GL_PD_M32 (six-shot rotary grenade launcher)
	if (ActiveWeaponIndex == ViewModel_M32)
	{
		const int32 W = ViewModel_M32;
		// Six-shot drum: cylinder along the barrel axis, with bands and flutes.
		AddTubeX(W, FVector(20.f, 0.f, 0.f), 14.5f, 15.f, Gunmetal, 0.38f);                                  // revolving cylinder
		AddTubeX(W, FVector(27.7f, 0.f, 0.f), 13.2f, 1.2f, GunmetalDark, 0.45f);                             // cylinder front face
		AddTubeX(W, FVector(14.f, 0.f, 0.f), 15.2f, 1.5f, GunmetalDark, 0.45f);                              // rear band
		AddTubeX(W, FVector(25.6f, 0.f, 0.f), 15.2f, 1.5f, GunmetalDark, 0.45f);                             // front band
		AddBox(W, FVector(20.f, -6.3f, 1.8f), FVector(11.f, 1.0f, 1.2f), GunmetalDark, 0.45f);               // cylinder flute
		AddBox(W, FVector(20.f, -4.6f, -4.6f), FVector(11.f, 1.0f, 1.2f), GunmetalDark, 0.45f);              // cylinder flute
		AddBox(W, FVector(20.f, -1.3f, 6.4f), FVector(11.f, 1.2f, 1.0f), GunmetalDark, 0.45f);               // cylinder flute
		AddTubeX(W, FVector(35.f, 0.f, 0.f), 7.6f, 14.f, GunmetalDark, 0.42f);                               // barrel shroud
		AddBox(W, FVector(32.f, 0.f, -1.2f), FVector(12.f, 5.6f, 4.0f), Gunmetal, 0.38f);                    // frame
		AddBox(W, FVector(2.f, 0.f, 0.f), FVector(9.f, 4.0f, 4.6f), Gunmetal, 0.38f);                        // rear cap
		AddBox(W, FVector(11.f, 0.f, -8.4f), FVector(5.6f, 3.0f, 10.5f), Polymer, 0.72f, FRotator(-14.f, 0.f, 0.f)); // grip
		AddBox(W, FVector(20.f, 0.f, -7.4f), FVector(4.5f, 0.8f, 0.8f), GunmetalDark, 0.45f);                // trigger guard
		AddBox(W, FVector(1.f, 0.f, 7.4f), FVector(36.f, 1.8f, 2.2f), GunmetalDark, 0.40f);                  // folding ladder sight (deployed)
		AddBox(W, FVector(19.f, 0.f, 9.4f), FVector(0.6f, 1.8f, 3.6f), GunmetalDark, 0.40f);                 // rear sight notch
		AddBox(W, FVector(-2.f, 0.f, 1.0f), FVector(16.f, 3.6f, 5.0f), Polymer, 0.72f);                      // sliding stock
		AddBox(W, FVector(-10.4f, 0.f, 0.4f), FVector(2.6f, 4.0f, 7.0f), GunmetalDark, 0.45f);               // butt plate

		// Detail pass: receiver bar, shroud ring, sight parts, trigger, grip ribs, latch and sling loop.
		AddBox(W, FVector(9.f, 0.f, 0.6f), FVector(10.f, 4.6f, 5.2f), GunmetalDark, 0.45f);                  // receiver bar
		AddTubeX(W, FVector(41.5f, 0.f, 0.f), 8.2f, 1.4f, GunmetalDark, 0.45f);                              // barrel shroud ring
		AddBox(W, FVector(1.f, 0.f, 4.6f), FVector(2.4f, 2.0f, 4.0f), GunmetalDark, 0.45f);                  // ladder sight base
		AddTubeY(W, FVector(19.f, -1.3f, 9.4f), 1.6f, 1.0f, Steel, 0.30f);                                   // rear sight knob
		AddBox(W, FVector(20.f, 0.f, -5.4f), FVector(1.2f, 0.7f, 2.6f), Steel, 0.30f, FRotator(-8.f, 0.f, 0.f)); // trigger
		AddBox(W, FVector(10.2f, -1.56f, -7.4f), FVector(4.6f, 0.30f, 0.9f), GunmetalDark, 0.45f, FRotator(-14.f, 0.f, 0.f)); // grip rib
		AddBox(W, FVector(11.4f, -1.56f, -9.8f), FVector(4.6f, 0.30f, 0.9f), GunmetalDark, 0.45f, FRotator(-14.f, 0.f, 0.f)); // grip rib
		AddBox(W, FVector(31.f, -2.94f, 0.4f), FVector(4.0f, 0.5f, 1.2f), Steel, 0.30f);                    // cylinder latch
		AddBox(W, FVector(33.f, -2.94f, -1.2f), FVector(1.6f, 0.5f, 0.9f), Steel, 0.30f);                   // sling loop

		AddRightHand(W, FVector(11.f, 0.f, -8.4f), -14.f);
		AddSupportHand(W, FVector(35.f, 0.f, 0.f), 2.2f, 2.2f);
	}

	VisibleWeaponIndex = -1;
	bPartsVisible = false;
}

void UPDWeaponViewModel::SetShownWeapon(int32 InWeaponIndex, bool bShow)
{
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		if (UStaticMeshComponent* Part = Parts[i])
		{
			const bool bMatch = PartWeaponIndex.IsValidIndex(i) && PartWeaponIndex[i] == InWeaponIndex;
			Part->SetVisibility(bShow && bMatch);
		}
	}
	bPartsVisible = bShow;
	VisibleWeaponIndex = bShow ? InWeaponIndex : -1;
}

void UPDWeaponViewModel::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APDCharacter* Char = Cast<APDCharacter>(GetOwner());
	if (Char == nullptr)
	{
		return;
	}

	// Only the locally player-controlled pawn shows a gun; AI bots and remote pawns never do.
	if (!Char->IsPlayerControlled())
	{
		if (bPartsVisible)
		{
			SetShownWeapon(ActiveWeaponIndex, false);
		}
		return;
	}
	if (!bPartsBuilt)
	{
		if (const UPDWeaponComponent* CurrentWeapon = Char->GetWeaponComponent())
		{
			ActiveWeaponIndex = GetWeaponIndexForId(CurrentWeapon->GetCurrentWeaponId());
		}
		BuildParts();
	}

	const UPDWeaponComponent* Weapon = Char->GetWeaponComponent();
	if (Weapon == nullptr || Char->IsDead())
	{
		if (bPartsVisible)
		{
			SetShownWeapon(ActiveWeaponIndex, false);
		}
		return;
	}

	// Follow the equipped weapon (weapon swap = NextWeapon on the weapon component).
	const int32 NewIndex = GetWeaponIndexForId(Weapon->GetCurrentWeaponId());
	if (NewIndex != ActiveWeaponIndex)
	{
		ActiveWeaponIndex = NewIndex;
		SwapAlpha = 1.f;
		// Keep only the equipped weapon's parts on the pawn: drop the old gun and build the new one.
		DestroyParts();
		BuildParts();
	}
	else if (!bPartsBuilt)
	{
		BuildParts();
	}
	if (!bPartsVisible || VisibleWeaponIndex != ActiveWeaponIndex)
	{
		SetShownWeapon(ActiveWeaponIndex, true);
	}

	const float Ads = FMath::Clamp(Weapon->GetAdsAlpha(), 0.f, 1.f);

	// Hip -> aim-down-sights pose (the sight line moves onto the camera axis).
	FVector Location = FMath::Lerp(HipOffset, FVector(HipOffset.X, 0.f, GetAdsHeight(ActiveWeaponIndex)), Ads);
	FRotator Rotation = FMath::Lerp(HipRotation, FRotator::ZeroRotator, Ads);

	// Weapon sway spring from the weapon component (degrees): tilt and shift the gun slightly opposite.
	const FVector2D Sway = Weapon->GetSwayOffset();
	const float SwayAlpha = 1.f - 0.65f * Ads;
	Rotation.Yaw += Sway.X * 0.55f * SwayAlpha;
	Rotation.Pitch += Sway.Y * 0.55f * SwayAlpha;
	Location.Y -= Sway.X * 0.025f * SwayAlpha;
	Location.Z += Sway.Y * 0.025f * SwayAlpha;

	// Light walk bob (scaled down while aiming).
	const float Speed = Char->GetVelocity().Size2D();
	const float BobAlpha = FMath::Clamp(Speed / 600.f, 0.f, 1.f) * (1.f - 0.75f * Ads);
	BobTime += DeltaTime * (3.5f + 7.f * BobAlpha);
	Location.Z += FMath::Sin(BobTime * 2.f) * 0.45f * BobAlpha;
	Location.Y += FMath::Cos(BobTime) * 0.30f * BobAlpha;

	// Reload dip and short raise after a weapon swap.
	const float ReloadTarget = Weapon->IsReloading() ? 1.f : 0.f;
	ReloadAlpha = FMath::FInterpTo(ReloadAlpha, ReloadTarget, DeltaTime, 12.f);
	SwapAlpha = FMath::FInterpTo(SwapAlpha, 0.f, DeltaTime, 14.f);
	const float Dip = FMath::Clamp(ReloadAlpha + SwapAlpha, 0.f, 1.f);
	Location.Z -= 7.f * Dip;
	Location.Y += 1.5f * Dip;
	Rotation.Pitch -= 14.f * Dip;
	Rotation.Roll += 18.f * ReloadAlpha + 4.f * SwapAlpha;

	SetRelativeLocationAndRotation(Location, Rotation);
}
