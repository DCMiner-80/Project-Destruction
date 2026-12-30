#include "Combat/PDBotSkull.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FX/PDFX.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "ProjectDestruction.h"

namespace
{
	// Engine basic shape assets (100 cm): cube 100x100x100, sphere 100 diameter, cylinder 100 tall / 100 diameter.
	const TCHAR* const PDBotSkullCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const PDBotSkullSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const PDBotSkullCylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	// Palette from the cybernetic skull reference image (linear colour, roughness).
	// Warm aged ivory bone (a slightly darker, rougher tone for cheekbones and recesses).
	const FLinearColor PDBotSkullBoneColor(0.86f, 0.76f, 0.55f);
	const float PDBotSkullBoneRoughness = 0.55f;
	const FLinearColor PDBotSkullCheekColor(0.70f, 0.60f, 0.42f);
	const float PDBotSkullCheekRoughness = 0.65f;
	const FLinearColor PDBotSkullTeethColor(0.92f, 0.86f, 0.68f);
	const float PDBotSkullTeethRoughness = 0.35f;
	const FLinearColor PDBotSkullDarkSteelColor(0.035f, 0.04f, 0.045f);
	const float PDBotSkullDarkSteelRoughness = 0.45f;
	const FLinearColor PDBotSkullGunmetalColor(0.10f, 0.11f, 0.12f);
	const float PDBotSkullGunmetalRoughness = 0.35f;
	const FLinearColor PDBotSkullBrassColor(0.60f, 0.40f, 0.12f);
	const float PDBotSkullBrassRoughness = 0.30f;
	const FLinearColor PDBotSkullBrassBrightColor(0.82f, 0.58f, 0.20f);
	const float PDBotSkullBrassBrightRoughness = 0.25f;
	const FLinearColor PDBotSkullBronzeDarkColor(0.22f, 0.14f, 0.06f);
	const float PDBotSkullBronzeDarkRoughness = 0.55f;
	const FLinearColor PDBotSkullRubberColor(0.02f, 0.02f, 0.02f);
	const float PDBotSkullRubberRoughness = 0.70f;
	const FLinearColor PDBotSkullPupilColor(0.01f, 0.01f, 0.008f);
	const float PDBotSkullPupilRoughness = 0.20f;

	// Head layout in HeadRoot-local cm (HeadRoot origin = jaw bottom, +X = face side).
	constexpr float PDBotSkullEyeY = 6.6f;
	constexpr float PDBotSkullEyeZ = 24.8f;
	constexpr float PDBotSkullGearZ = 36.5f;
	constexpr float PDBotSkullJawPivotZ = 10.0f;

	// Eye stack depths along X (the bone face front is at X ~13.1):
	// dark socket disc front ~13.4, brass ring front ~13.6, amber eyeball front ~14.8, pupil front ~15.1.
	constexpr float PDBotSkullSocketX = 12.6f;
	constexpr float PDBotSkullRingX = 12.8f;
	constexpr float PDBotSkullEyeballX = 12.5f;
	constexpr float PDBotSkullPupilX = 14.15f;

	/** Creates one visual-only basic shape part under Parent. Scale is in mesh units (size in cm / 100). */
	UStaticMeshComponent* PDBotSkullAddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, UMaterialInterface* Material, bool bCastShadow)
	{
		if (Owner == nullptr || Parent == nullptr || Mesh == nullptr)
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
		// Visual only: shots and movement use the capsule; a moving nav-relevant mesh would rebuild the navmesh.
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(bCastShadow);
		Part->bReceivesDecals = false;
		Part->SetupAttachment(Parent);
		Part->RegisterComponent();
		Part->SetRelativeLocationAndRotation(Location, Rotation);
		Part->SetRelativeScale3D(Scale);
		if (Material != nullptr)
		{
			Part->SetMaterial(0, Material);
		}
		return Part;
	}

	/** Box with size in cm. */
	UStaticMeshComponent* PDBotSkullAddBox(AActor* Owner, USceneComponent* Parent, UStaticMesh* CubeMesh, const FVector& Center, const FVector& SizeCm, UMaterialInterface* Material, bool bCastShadow, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		return PDBotSkullAddPart(Owner, Parent, CubeMesh, Center, Rotation, SizeCm / 100.f, Material, bCastShadow);
	}

	/** Cylinder with its axis along +X (engine cylinder is 100 cm tall along local Z: pitch 90 lays it along X). */
	UStaticMeshComponent* PDBotSkullAddTubeX(AActor* Owner, USceneComponent* Parent, UStaticMesh* CylinderMesh, const FVector& Center, float DiameterCm, float LengthCm, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotSkullAddPart(Owner, Parent, CylinderMesh, Center, FRotator(90.f, 0.f, 0.f), FVector(DiameterCm / 100.f, DiameterCm / 100.f, LengthCm / 100.f), Material, bCastShadow);
	}

	/** Sphere with per-axis diameter in cm. */
	UStaticMeshComponent* PDBotSkullAddBall(AActor* Owner, USceneComponent* Parent, UStaticMesh* SphereMesh, const FVector& Center, const FVector& DiameterCm, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotSkullAddPart(Owner, Parent, SphereMesh, Center, FRotator::ZeroRotator, DiameterCm / 100.f, Material, bCastShadow);
	}

	/** Point on a quadratic bezier curve. */
	FVector PDBotSkullBezier(const FVector& P0, const FVector& P1, const FVector& P2, float T)
	{
		const float U = 1.f - T;
		return P0 * (U * U) + P1 * (2.f * U * T) + P2 * (T * T);
	}

	/**
	 * Ribbed hose / cable: Segments short cylinders along a quadratic bezier curve from P0 over P1 to P2.
	 * Segments alternate MaterialEven / MaterialOdd and overlap slightly so the hose reads as ribbed metal.
	 */
	void PDBotSkullAddHose(AActor* Owner, USceneComponent* Parent, UStaticMesh* CylinderMesh, const FVector& P0, const FVector& P1, const FVector& P2, float DiameterCm, int32 Segments, UMaterialInterface* MaterialEven, UMaterialInterface* MaterialOdd)
	{
		if (CylinderMesh == nullptr || Segments <= 0)
		{
			return;
		}
		FVector Prev = PDBotSkullBezier(P0, P1, P2, 0.f);
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const float T = static_cast<float>(Segment + 1) / static_cast<float>(Segments);
			const FVector Next = PDBotSkullBezier(P0, P1, P2, T);
			const FVector Delta = Next - Prev;
			const float Length = static_cast<float>(Delta.Size());
			if (Length > 0.5f)
			{
				const FVector Direction = Delta / Length;
				const FVector Mid = (Prev + Next) * 0.5f;
				// Rotate the cylinder's local Z axis onto the segment direction.
				const FRotator Rot = FRotationMatrix::MakeFromZ(Direction).Rotator();
				UMaterialInterface* Mat = (Segment % 2 == 0) ? MaterialEven : MaterialOdd;
				PDBotSkullAddPart(Owner, Parent, CylinderMesh, Mid, Rot, FVector(DiameterCm / 100.f, DiameterCm / 100.f, (Length * 1.12f) / 100.f), Mat, false);
			}
			Prev = Next;
		}
	}
}

FPDBotSkullParts PDBotSkull::Build(AActor* Owner, USceneComponent* Parent, int32 ArchetypeIndex)
{
	FPDBotSkullParts Result;
	if (Owner == nullptr || Parent == nullptr)
	{
		return Result;
	}

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, PDBotSkullCubePath);
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, PDBotSkullSpherePath);
	UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, PDBotSkullCylinderPath);
	if (CubeMesh == nullptr || SphereMesh == nullptr || CylinderMesh == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDBotSkull: basic shape meshes are missing, skull head not built."));
		return Result;
	}

	// One dynamic material per colour per bot (all owned by Owner, so they live as long as the bot).
	UMaterialInstanceDynamic* BoneMID = FPDFX::MakeBasicMID(Owner, PDBotSkullBoneColor, PDBotSkullBoneRoughness);
	UMaterialInstanceDynamic* CheekMID = FPDFX::MakeBasicMID(Owner, PDBotSkullCheekColor, PDBotSkullCheekRoughness);
	UMaterialInstanceDynamic* TeethMID = FPDFX::MakeBasicMID(Owner, PDBotSkullTeethColor, PDBotSkullTeethRoughness);
	UMaterialInstanceDynamic* DarkSteelMID = FPDFX::MakeBasicMID(Owner, PDBotSkullDarkSteelColor, PDBotSkullDarkSteelRoughness);
	UMaterialInstanceDynamic* GunmetalMID = FPDFX::MakeBasicMID(Owner, PDBotSkullGunmetalColor, PDBotSkullGunmetalRoughness);
	UMaterialInstanceDynamic* BrassMID = FPDFX::MakeBasicMID(Owner, PDBotSkullBrassColor, PDBotSkullBrassRoughness);
	UMaterialInstanceDynamic* BrassBrightMID = FPDFX::MakeBasicMID(Owner, PDBotSkullBrassBrightColor, PDBotSkullBrassBrightRoughness);
	UMaterialInstanceDynamic* BronzeDarkMID = FPDFX::MakeBasicMID(Owner, PDBotSkullBronzeDarkColor, PDBotSkullBronzeDarkRoughness);
	UMaterialInstanceDynamic* RubberMID = FPDFX::MakeBasicMID(Owner, PDBotSkullRubberColor, PDBotSkullRubberRoughness);
	UMaterialInstanceDynamic* PupilMID = FPDFX::MakeBasicMID(Owner, PDBotSkullPupilColor, PDBotSkullPupilRoughness);

	// Amber glowing eyeballs: additive unlit material. Brightness 1.4 keeps the glow amber-gold;
	// higher values saturate to white under the daylight tone mapper.
	FLinearColor EyeColor(1.0f, 0.46f, 0.04f, 1.f);
	if (ArchetypeIndex == 1)
	{
		EyeColor = FLinearColor(1.0f, 0.50f, 0.05f, 1.f);
	}
	else if (ArchetypeIndex == 2)
	{
		EyeColor = FLinearColor(1.0f, 0.42f, 0.03f, 1.f);
	}
	else if (ArchetypeIndex == 3)
	{
		EyeColor = FLinearColor(1.0f, 0.38f, 0.02f, 1.f);
	}
	UMaterialInstanceDynamic* EyeGlowMID = FPDFX::MakeFXMID(Owner, true, EyeColor, 1.4f, 1.0f);
	UMaterialInterface* EyeMat = EyeGlowMID != nullptr ? static_cast<UMaterialInterface*>(EyeGlowMID) : static_cast<UMaterialInterface*>(BrassBrightMID);

	// Head pivot at the neck top (world Z +50 in capsule space).
	USceneComponent* HeadRoot = NewObject<USceneComponent>(Owner, TEXT("PDBotHeadRoot"), RF_Transient);
	if (HeadRoot == nullptr)
	{
		return Result;
	}
	HeadRoot->SetMobility(EComponentMobility::Movable);
	HeadRoot->SetupAttachment(Parent);
	HeadRoot->RegisterComponent();
	HeadRoot->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	Result.HeadRoot = HeadRoot;
	Result.EyeGlow = EyeGlowMID;

	// Lower jaw pivot near the ears: the jaw hangs below it and can rotate around this point.
	USceneComponent* JawRoot = NewObject<USceneComponent>(Owner, TEXT("PDBotJaw"), RF_Transient);
	if (JawRoot != nullptr)
	{
		JawRoot->SetMobility(EComponentMobility::Movable);
		JawRoot->SetupAttachment(HeadRoot);
		JawRoot->RegisterComponent();
		JawRoot->SetRelativeLocation(FVector(0.f, 0.f, PDBotSkullJawPivotZ));
		Result.Jaw = JawRoot;
	}

	// ---- Cranium and face (aged ivory bone) ----
	// Round cranium dome: 30 x 29 x 27 cm centred at (-2.5, 0, 33.5), spans Z 20..47. The forehead
	// above the face plate is this round bone dome, not a flat box.
	PDBotSkullAddBall(Owner, HeadRoot, SphereMesh, FVector(-2.5f, 0.f, 33.5f), FVector(30.f, 29.f, 27.f), BoneMID, true);
	// Narrower face plate: forehead, eye band, cheeks and upper jaw front (width 17, front at X 13.1, Z 8..31.5).
	PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(9.0f, 0.f, 19.75f), FVector(8.2f, 17.0f, 23.5f), BoneMID, true);

	// Angled brow ridges over each eye, sloping down toward the nose.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float SideF = static_cast<float>(Side);
		const FRotator BrowRot(0.f, 0.f, -10.f * SideF);
		PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(11.8f, PDBotSkullEyeY * SideF, 31.2f), FVector(4.2f, 8.6f, 2.6f), BoneMID, false, BrowRot);
	}

	// ---- Eyes: two separate dark sockets, brass rings, amber eyeballs and black pupils ----
	// A bone nasal bridge separates the sockets (no black bar across the face).
	PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(12.6f, 0.f, 24.5f), FVector(3.0f, 2.6f, 10.0f), BoneMID, false);
	const float EyeRingDia = (ArchetypeIndex == 3) ? 10.2f : 9.6f;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float SideY = PDBotSkullEyeY * static_cast<float>(Side);
		// Dark recessed socket disc; its 0.6 cm rim stays visible around the brass ring.
		PDBotSkullAddTubeX(Owner, HeadRoot, CylinderMesh, FVector(PDBotSkullSocketX, SideY, PDBotSkullEyeZ), 10.8f, 1.6f, RubberMID, false);
		// Brass socket ring sitting proud of the bone face (front at X ~13.6).
		PDBotSkullAddTubeX(Owner, HeadRoot, CylinderMesh, FVector(PDBotSkullRingX, SideY, PDBotSkullEyeZ), EyeRingDia, 1.6f, BrassMID, false);
		// Glowing amber iris bulging out of the ring (front at X ~14.8).
		PDBotSkullAddBall(Owner, HeadRoot, SphereMesh, FVector(PDBotSkullEyeballX, SideY, PDBotSkullEyeZ), FVector(4.6f, 5.2f, 5.0f), EyeMat, false);
		// Small black pupil on the front of the eyeball (front at X ~15.1).
		PDBotSkullAddBall(Owner, HeadRoot, SphereMesh, FVector(PDBotSkullPupilX, SideY, PDBotSkullEyeZ), FVector(1.9f, 1.9f, 1.9f), PupilMID, false);
	}

	// ---- Cheekbones (darker bone) and dark temple hollows beside the face ----
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float SideF = static_cast<float>(Side);
		PDBotSkullAddBall(Owner, HeadRoot, SphereMesh, FVector(10.0f, 9.0f * SideF, 14.5f), FVector(7.5f, 7.5f, 7.5f), CheekMID, true);
		PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(8.5f, 9.3f * SideF, 22.0f), FVector(2.0f, 2.0f, 8.0f), RubberMID, false);
	}

	// ---- Nose: dark diamond-shaped hollow ----
	PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(13.0f, 0.f, 16.2f), FVector(1.8f, 4.4f, 4.4f), RubberMID, false, FRotator(0.f, 0.f, 45.f));

	// ---- Upper jaw and teeth (narrower than the first version) ----
	PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(10.2f, 0.f, 10.6f), FVector(7.0f, 14.0f, 5.4f), BoneMID, true);
	// Dark mouth cavity behind the teeth (closes the gap between the open jaws).
	PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(10.6f, 0.f, 4.9f), FVector(3.4f, 10.5f, 6.6f), RubberMID, false);
	for (int32 Tooth = 0; Tooth < 5; ++Tooth)
	{
		const float ToothY = (static_cast<float>(Tooth) - 2.f) * 2.6f;
		PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(13.2f, ToothY, 7.4f), FVector(2.2f, 2.4f, 2.8f), TeethMID, false);
	}

	// ---- Lower jaw (separate pivot near the ears, slightly open) with a tapered chin ----
	if (JawRoot != nullptr)
	{
		const FVector JawOffset(0.f, 0.f, -PDBotSkullJawPivotZ);
		const float JawScale = (ArchetypeIndex == 2) ? 1.12f : 1.0f;
		PDBotSkullAddBox(Owner, JawRoot, CubeMesh, FVector(10.0f, 0.f, 1.1f) + JawOffset, FVector(7.2f, 13.4f * JawScale, 3.4f * JawScale), BoneMID, true);
		for (int32 Tooth = 0; Tooth < 5; ++Tooth)
		{
			const float ToothY = (static_cast<float>(Tooth) - 2.f) * 2.2f;
			PDBotSkullAddBox(Owner, JawRoot, CubeMesh, FVector(13.2f, ToothY, 2.9f) + JawOffset, FVector(2.0f, 2.1f, 2.6f), TeethMID, false);
		}
		// Chin block under the front of the lower jaw so the jaw tapers instead of ending square.
		PDBotSkullAddBox(Owner, JawRoot, CubeMesh, FVector(11.4f, 0.f, -1.2f) + JawOffset, FVector(3.2f, 7.0f, 3.0f), BoneMID, false);
	}

	// ---- Forehead brass gear (cog): body, eight teeth around the rim and a dark hub ----
	PDBotSkullAddTubeX(Owner, HeadRoot, CylinderMesh, FVector(12.6f, 0.f, PDBotSkullGearZ), 8.8f, 2.6f, BrassMID, true);
	for (int32 Tooth = 0; Tooth < 8; ++Tooth)
	{
		const float Angle = (2.f * PI / 8.f) * static_cast<float>(Tooth);
		const float ToothY = FMath::Cos(Angle) * 4.8f;
		const float ToothZ = PDBotSkullGearZ + FMath::Sin(Angle) * 4.8f;
		const FRotator ToothRot(0.f, 0.f, FMath::RadiansToDegrees(Angle));
		PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(12.6f, ToothY, ToothZ), FVector(2.4f, 2.2f, 2.0f), BrassBrightMID, false, ToothRot);
	}
	PDBotSkullAddTubeX(Owner, HeadRoot, CylinderMesh, FVector(13.2f, 0.f, PDBotSkullGearZ), 3.0f, 2.0f, DarkSteelMID, false);

	// ---- Dark metal cap set back on the cranium, with two short pipes leaning back ----
	PDBotSkullAddBox(Owner, HeadRoot, CubeMesh, FVector(-7.5f, 0.f, 44.2f), FVector(16.0f, 22.0f, 3.0f), GunmetalMID, true, FRotator(-12.f, 0.f, 0.f));
	PDBotSkullAddPart(Owner, HeadRoot, CylinderMesh, FVector(-13.0f, 4.2f, 48.5f), FRotator(-30.f, 0.f, 0.f), FVector(0.028f, 0.028f, 0.11f), BrassMID, false);
	PDBotSkullAddPart(Owner, HeadRoot, CylinderMesh, FVector(-9.0f, -6.2f, 48.2f), FRotator(-42.f, 0.f, 12.f), FVector(0.022f, 0.022f, 0.10f), DarkSteelMID, false);

	// ---- Round brass hose ports on the cheeks, near the jaw ----
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float SideY = 10.8f * static_cast<float>(Side);
		PDBotSkullAddTubeX(Owner, HeadRoot, CylinderMesh, FVector(11.8f, SideY, 9.5f), 3.8f, 3.2f, BrassMID, false);
	}

	// ---- Ribbed bronze/brass hoses and cables from the head down to the shoulders ----
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float SY = static_cast<float>(Side);
		// Inner hose: from the temple area, bowing outward to the top of the shoulder (5 ribs).
		PDBotSkullAddHose(Owner, HeadRoot, CylinderMesh,
			FVector(-6.f, 12.f * SY, 28.f), FVector(-10.f, 26.f * SY, 14.f), FVector(-2.f, 22.f * SY, -10.f),
			3.0f, 5, BronzeDarkMID, BrassBrightMID);
		// Outer hose: from the back of the skull in a wider loop to the shoulder pad (5 ribs).
		PDBotSkullAddHose(Owner, HeadRoot, CylinderMesh,
			FVector(-11.f, 9.f * SY, 25.f), FVector(-18.f, 26.f * SY, 6.f), FVector(-6.f, 27.f * SY, -10.f),
			2.8f, 5, BronzeDarkMID, BrassMID);
		// Thin dark cable with brass couplers hanging in a wide loop on the outer side.
		PDBotSkullAddHose(Owner, HeadRoot, CylinderMesh,
			FVector(-14.f, 6.f * SY, 34.f), FVector(-26.f, 20.f * SY, 16.f), FVector(-10.f, 29.f * SY, -10.f),
			1.4f, 3, RubberMID, BrassMID);
	}

	return Result;
}
