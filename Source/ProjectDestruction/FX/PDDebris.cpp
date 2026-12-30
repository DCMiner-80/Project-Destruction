#include "FX/PDDebris.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FX/PDFX.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "PDCoreTypes.h"
#include "ProjectDestruction.h"

APDDebris::APDDebris()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DebrisMesh"));
	SetRootComponent(MeshComp);
	MeshComp->SetMobility(EComponentMobility::Movable);
	MeshComp->SetGenerateOverlapEvents(false);
	// Moving mesh without this makes the dynamic navmesh rebuild tiles.
	MeshComp->SetCanEverAffectNavigation(false);
	MeshComp->SetCastShadow(false);
	MeshComp->bReceivesDecals = false;
	MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	MeshComp->SetCollisionObjectType(ECC_PhysicsBody);
	MeshComp->SetCollisionResponseToAllChannels(ECR_Block);
	MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	MeshComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	// Chunks must never stop bullets, grenades, bot sight or mantle probes; physics still collides with the world.
	MeshComp->SetCollisionResponseToChannel(PDChannels::WeaponTrace, ECR_Ignore);
	MeshComp->SetCollisionResponseToChannel(PDChannels::ProjectileTrace, ECR_Ignore);
	MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
}

void APDDebris::InitializeDebris(const FVector& InVelocity, float SizeCm, const FLinearColor& Color, float LifeSeconds)
{
	if (MeshComp == nullptr)
	{
		return;
	}
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		MeshComp->SetStaticMesh(Cube);
	}
	const float SizeM = FMath::Clamp(SizeCm, 6.f, 60.f) / 100.f;
	MeshComp->SetRelativeScale3D(FVector(SizeM, SizeM * 0.8f, SizeM * 0.65f));
	if (UMaterialInstanceDynamic* NewMID = FPDFX::MakeBasicMID(this, Color, 0.9f))
	{
		MID = NewMID;
		MeshComp->SetMaterial(0, MID);
	}

	MeshComp->SetSimulatePhysics(true);
	MeshComp->SetEnableGravity(true);
	MeshComp->SetPhysicsLinearVelocity(InVelocity);
	// Concrete-like density (~2400 kg/m3) so chunk mass scales with volume.
	MeshComp->SetMassOverrideInKg(NAME_None, FMath::Max(0.4f, SizeM * SizeM * SizeM * 2400.f), true);

	const uint32 Hash = GetTypeHash(FMath::RoundToInt(InVelocity.X) * 73856093) ^ GetTypeHash(FMath::RoundToInt(InVelocity.Y) * 19349663);
	FRandomStream SpinStream(static_cast<int32>(Hash ^ 0x51ed27u));
	MeshComp->SetPhysicsAngularVelocityInDegrees(SpinStream.VRand() * SpinStream.FRandRange(220.f, 560.f));

	SetLifeSpan(FMath::Max(2.f, LifeSeconds));
}
