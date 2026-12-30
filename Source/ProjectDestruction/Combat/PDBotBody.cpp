#include "Combat/PDBotBody.h"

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
	const TCHAR* const PDBotBodyCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const PDBotBodySpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const PDBotBodyCylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	/** Creates one visual part on the bot. No collision (shots use the pawn capsule), no nav influence. */
	UStaticMeshComponent* PDBotBodyAddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, UMaterialInterface* Material, bool bCastShadow)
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
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(bCastShadow);
		Part->bReceivesDecals = false;
		Part->SetCanEverAffectNavigation(false);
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

	/** Box of SizeCm (X depth, Y width, Z height), centre at Center. */
	UStaticMeshComponent* PDBotBodyAddBox(AActor* Owner, USceneComponent* Parent, UStaticMesh* Cube, const FVector& Center, const FVector& SizeCm, const FRotator& Rotation, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotBodyAddPart(Owner, Parent, Cube, Center, Rotation, SizeCm / 100.f, Material, bCastShadow);
	}

	/** Ellipsoid with full sizes SizeCm (X, Y, Z). */
	UStaticMeshComponent* PDBotBodyAddBall(AActor* Owner, USceneComponent* Parent, UStaticMesh* Sphere, const FVector& Center, const FVector& SizeCm, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotBodyAddPart(Owner, Parent, Sphere, Center, FRotator::ZeroRotator, SizeCm / 100.f, Material, bCastShadow);
	}

	/** Vertical cylinder (engine cylinder is 100 cm tall along Z). */
	UStaticMeshComponent* PDBotBodyAddTubeZ(AActor* Owner, USceneComponent* Parent, UStaticMesh* Cylinder, const FVector& Center, float DiameterCm, float LengthCm, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotBodyAddPart(Owner, Parent, Cylinder, Center, FRotator::ZeroRotator, FVector(DiameterCm / 100.f, DiameterCm / 100.f, LengthCm / 100.f), Material, bCastShadow);
	}

	/** Cylinder laid along X (pitch 90), e.g. ring ports and valves facing forward. */
	UStaticMeshComponent* PDBotBodyAddTubeX(AActor* Owner, USceneComponent* Parent, UStaticMesh* Cylinder, const FVector& Center, float DiameterCm, float LengthCm, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotBodyAddPart(Owner, Parent, Cylinder, Center, FRotator(90.f, 0.f, 0.f), FVector(DiameterCm / 100.f, DiameterCm / 100.f, LengthCm / 100.f), Material, bCastShadow);
	}

	/** Cylinder laid along Y (roll 90), e.g. discs on the outer side of a joint. */
	UStaticMeshComponent* PDBotBodyAddTubeY(AActor* Owner, USceneComponent* Parent, UStaticMesh* Cylinder, const FVector& Center, float DiameterCm, float LengthCm, UMaterialInterface* Material, bool bCastShadow)
	{
		return PDBotBodyAddPart(Owner, Parent, Cylinder, Center, FRotator(0.f, 0.f, 90.f), FVector(DiameterCm / 100.f, DiameterCm / 100.f, LengthCm / 100.f), Material, bCastShadow);
	}

	/** Cylinder between points A and B (limbs and hoses). */
	UStaticMeshComponent* PDBotBodyAddBeam(AActor* Owner, USceneComponent* Parent, UStaticMesh* Cylinder, const FVector& A, const FVector& B, float DiameterCm, UMaterialInterface* Material, bool bCastShadow)
	{
		const FVector Delta = B - A;
		const float Length = Delta.Size();
		if (Length <= KINDA_SMALL_NUMBER)
		{
			return nullptr;
		}
		const FRotator Rotation = FRotationMatrix::MakeFromZ(Delta / Length).Rotator();
		return PDBotBodyAddPart(Owner, Parent, Cylinder, (A + B) * 0.5f, Rotation, FVector(DiameterCm / 100.f, DiameterCm / 100.f, Length / 100.f), Material, bCastShadow);
	}
}

void PDBotBody::Build(AActor* Owner, USceneComponent* Parent, int32 ArchetypeIndex)
{
	if (Owner == nullptr || Parent == nullptr)
	{
		return;
	}

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, PDBotBodyCubePath);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, PDBotBodySpherePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, PDBotBodyCylinderPath);
	if (Cube == nullptr || Sphere == nullptr || Cylinder == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDBotBody: basic shape meshes unavailable, bot body skipped."));
		return;
	}

	// Shared dynamic materials: one per colour, owned by the bot.
	UMaterialInstanceDynamic* DarkSteel = FPDFX::MakeBasicMID(Owner, FLinearColor(0.035f, 0.04f, 0.045f, 1.f), 0.45f);
	UMaterialInstanceDynamic* Gunmetal = FPDFX::MakeBasicMID(Owner, FLinearColor(0.10f, 0.11f, 0.12f, 1.f), 0.35f);
	UMaterialInstanceDynamic* Brass = FPDFX::MakeBasicMID(Owner, FLinearColor(0.60f, 0.40f, 0.12f, 1.f), 0.30f);
	UMaterialInstanceDynamic* BrassBright = FPDFX::MakeBasicMID(Owner, FLinearColor(0.82f, 0.58f, 0.20f, 1.f), 0.25f);
	UMaterialInstanceDynamic* BronzeDark = FPDFX::MakeBasicMID(Owner, FLinearColor(0.22f, 0.14f, 0.06f, 1.f), 0.55f);
	UMaterialInstanceDynamic* OliveSkin = FPDFX::MakeBasicMID(Owner, FLinearColor(0.42f, 0.36f, 0.16f, 1.f), 0.50f);
	UMaterialInstanceDynamic* LeatherDark = FPDFX::MakeBasicMID(Owner, FLinearColor(0.07f, 0.065f, 0.05f, 1.f), 0.70f);

	// Fallback: a failed MID uses the first valid one so no part turns default grey.
	UMaterialInstanceDynamic* AllMats[] = { DarkSteel, Gunmetal, Brass, BrassBright, BronzeDark, OliveSkin, LeatherDark };
	UMaterialInstanceDynamic* AnyMat = nullptr;
	for (UMaterialInstanceDynamic* Mat : AllMats)
	{
		if (Mat != nullptr)
		{
			AnyMat = Mat;
			break;
		}
	}
	if (AnyMat != nullptr)
	{
		for (UMaterialInstanceDynamic*& Mat : AllMats)
		{
			if (Mat == nullptr)
			{
				Mat = AnyMat;
			}
		}
		DarkSteel = AllMats[0];
		Gunmetal = AllMats[1];
		Brass = AllMats[2];
		BrassBright = AllMats[3];
		BronzeDark = AllMats[4];
		OliveSkin = AllMats[5];
		LeatherDark = AllMats[6];
	}

	// ---- Pelvis (2 parts) ----
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(0.f, 0.f, -2.f), FVector(20.f, 30.f, 14.f), FRotator::ZeroRotator, LeatherDark, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(10.4f, 0.f, -1.f), 7.5f, 2.2f, Brass, false); // belt valve

	// ---- Torso core and chest plates (3 parts) ----
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(0.f, 0.f, 22.f), FVector(20.f, 30.f, 40.f), FRotator::ZeroRotator, LeatherDark, true);
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(11.f, -7.2f, 28.f), FVector(4.f, 12.6f, 22.f), FRotator::ZeroRotator, Gunmetal, true);
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(11.f, 7.2f, 28.f), FVector(4.f, 12.6f, 22.f), FRotator::ZeroRotator, Gunmetal, true);

	// ---- Chest brass ring ports and central valve (5 parts) ----
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(13.3f, -7.2f, 30.5f), 8.f, 2.4f, Brass, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(14.3f, -7.2f, 30.5f), 4.2f, 1.4f, DarkSteel, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(13.3f, 7.2f, 30.5f), 8.f, 2.4f, Brass, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(14.3f, 7.2f, 30.5f), 4.2f, 1.4f, DarkSteel, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(12.8f, 0.f, 34.f), 6.2f, 2.6f, BrassBright, false);

	// ---- Crossing chest straps (2 parts) ----
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(13.2f, 0.f, 19.f), FVector(2.f, 32.f, 3.4f), FRotator(0.f, 0.f, 30.f), BronzeDark, false);
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(13.f, 0.f, 19.f), FVector(2.f, 32.f, 3.4f), FRotator(0.f, 0.f, -30.f), BronzeDark, false);

	// ---- Ribbed torso hoses left and right (4 parts) ----
	{
		const FVector LeftA(12.f, -12.5f, 35.f);
		const FVector LeftB(14.f, -15.f, 22.f);
		const FVector LeftC(11.5f, -11.5f, 7.f);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, LeftA, LeftB, 2.8f, BronzeDark, false);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, LeftB, LeftC, 2.8f, Brass, false);

		const FVector RightA(12.f, 12.5f, 35.f);
		const FVector RightB(14.f, 15.f, 22.f);
		const FVector RightC(11.5f, 11.5f, 7.f);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, RightA, RightB, 2.8f, BronzeDark, false);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, RightB, RightC, 2.8f, Brass, false);
	}

	// ---- Neck, throat disc and side pistons (4 parts, top ends at Z=+50) ----
	PDBotBodyAddTubeZ(Owner, Parent, Cylinder, FVector(0.f, 0.f, 46.f), 11.f, 8.f, DarkSteel, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(6.f, 0.f, 46.f), 6.5f, 2.2f, Brass, false);
	PDBotBodyAddTubeZ(Owner, Parent, Cylinder, FVector(0.f, -5.8f, 46.f), 2.2f, 9.f, Gunmetal, false);
	PDBotBodyAddTubeZ(Owner, Parent, Cylinder, FVector(0.f, 5.8f, 46.f), 2.2f, 9.f, Gunmetal, false);

	// ---- Shoulders: olive masses, gunmetal plates, brass ring ports (8 parts) ----
	PDBotBodyAddBall(Owner, Parent, Sphere, FVector(0.f, -26.f, 40.f), FVector(22.f, 20.f, 20.f), OliveSkin, true);
	PDBotBodyAddBall(Owner, Parent, Sphere, FVector(0.f, 26.f, 40.f), FVector(22.f, 20.f, 20.f), OliveSkin, true);
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(0.f, -29.f, 46.5f), FVector(17.f, 15.f, 5.2f), FRotator(0.f, 0.f, 14.f), Gunmetal, true);
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(0.f, 29.f, 46.5f), FVector(17.f, 15.f, 5.2f), FRotator(0.f, 0.f, -14.f), Gunmetal, true);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(10.4f, -28.f, 41.f), 8.f, 3.f, Brass, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(11.5f, -28.f, 41.f), 4.2f, 1.4f, DarkSteel, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(10.4f, 28.f, 41.f), 8.f, 3.f, Brass, false);
	PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(11.5f, 28.f, 41.f), 4.2f, 1.4f, DarkSteel, false);

	// ---- Arms: olive upper arms, gunmetal joints and forearms, brass elbow discs, hands (10 parts) ----
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sign = (Side == 0) ? -1.f : 1.f;
		const FVector Shoulder(0.f, 30.f * Sign, 38.f);
		const FVector Elbow(0.f, 32.5f * Sign, 14.f);
		const FVector Wrist(3.f, 32.5f * Sign, -10.f);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, Shoulder, Elbow, 9.5f, OliveSkin, true);
		PDBotBodyAddBall(Owner, Parent, Sphere, Elbow, FVector(10.f), Gunmetal, false);
		PDBotBodyAddTubeY(Owner, Parent, Cylinder, FVector(0.f, 37.8f * Sign, 14.f), 5.6f, 2.2f, Brass, false);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, Elbow, Wrist, 8.f, Gunmetal, true);
		PDBotBodyAddBox(Owner, Parent, Cube, FVector(4.f, 32.5f * Sign, -17.f), FVector(8.f, 5.5f, 11.f), FRotator::ZeroRotator, DarkSteel, false);
	}

	// ---- Legs: leather thighs, gunmetal knees and shins, brass knee discs, dark boots (10 parts) ----
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sign = (Side == 0) ? -1.f : 1.f;
		const FVector Hip(0.f, 11.f * Sign, -4.f);
		const FVector Knee(1.f, 12.f * Sign, -46.f);
		const FVector Ankle(0.f, 12.f * Sign, -80.f);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, Hip, Knee, 12.5f, LeatherDark, true);
		PDBotBodyAddBall(Owner, Parent, Sphere, Knee, FVector(11.f), Gunmetal, false);
		PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(6.8f, 12.f * Sign, -46.f), 5.2f, 2.f, Brass, false);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, Knee, Ankle, 10.5f, Gunmetal, true);
		// Boot: bottom at Z = -83 - 5 = -88 (feet touch the ground), toe points +X.
		PDBotBodyAddBox(Owner, Parent, Cube, FVector(4.f, 12.f * Sign, -83.f), FVector(24.f, 14.f, 10.f), FRotator::ZeroRotator, DarkSteel, true);
	}

	// ---- Backpack: frame, two brass tanks, ribbed hose to the left shoulder (5 parts) ----
	PDBotBodyAddBox(Owner, Parent, Cube, FVector(-13.f, 0.f, 26.f), FVector(8.f, 22.f, 26.f), FRotator::ZeroRotator, Gunmetal, true);
	PDBotBodyAddTubeZ(Owner, Parent, Cylinder, FVector(-19.f, -6.f, 27.f), 6.5f, 20.f, Brass, false);
	PDBotBodyAddTubeZ(Owner, Parent, Cylinder, FVector(-19.f, 6.f, 27.f), 6.5f, 20.f, Brass, false);
	{
		const FVector HoseA(-15.f, -9.f, 38.f);
		const FVector HoseB(-10.f, -16.f, 43.f);
		const FVector HoseC(-4.f, -22.f, 42.f);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, HoseA, HoseB, 2.8f, BronzeDark, false);
		PDBotBodyAddBeam(Owner, Parent, Cylinder, HoseB, HoseC, 2.8f, Brass, false);
	}

	// ---- Archetype accent (0 or 1 part): the core body stays identical for all archetypes ----
	const int32 Arch = ((ArchetypeIndex % 4) + 4) % 4;
	if (Arch == 1)
	{
		// SMG: auxiliary brass valve on the lower chest.
		PDBotBodyAddTubeX(Owner, Parent, Cylinder, FVector(12.7f, 0.f, 22.f), 5.5f, 2.4f, Brass, false);
	}
	else if (Arch == 2)
	{
		// LMG: extra heavy plate on the left shoulder.
		PDBotBodyAddBox(Owner, Parent, Cube, FVector(0.f, -29.f, 50.2f), FVector(18.f, 16.f, 3.6f), FRotator(0.f, 0.f, 14.f), Gunmetal, true);
	}
	else if (Arch == 3)
	{
		// Sniper: short brass antenna on the right backpack tank (stays below Z=+50).
		PDBotBodyAddTubeZ(Owner, Parent, Cylinder, FVector(-16.f, 7.f, 42.f), 2.8f, 14.f, BrassBright, false);
	}

	// 53 base parts + 1 accent part for archetypes 1..3.
	UE_LOG(LogPD, Log, TEXT("PDBotBody: built %d parts (archetype %d)."), Arch == 0 ? 53 : 54, Arch);
}
