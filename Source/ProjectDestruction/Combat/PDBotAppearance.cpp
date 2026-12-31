#include "Combat/PDBotAppearance.h"

#include "Combat/PDBotBody.h"
#include "Combat/PDBotSkull.h"
#include "Combat/PDHealthComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FX/PDFX.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Movement/PDCharacter.h"
#include "ProjectDestruction.h"

namespace
{
	/** Material parameter name of the additive eye glow brightness (M_PD_FX_Add). */
	const FName PDBotAppearanceBrightnessParam(TEXT("Brightness"));

	/** Material parameter name of the flat-shape part color (BasicShapeMaterial). */
	const FName PDBotAppearanceColorParam(TEXT("Color"));

	/** Seconds the white-hot hit flash lasts. */
	constexpr float PDBotFlashSeconds = 0.26f;

	/** Largest flinch tilt (degrees) of the body after a hit. */
	constexpr float PDBotFlinchMaxDegrees = 7.f;

	/** How fast the flinch tilt returns to the rest pose (FInterpTo speed). */
	constexpr float PDBotFlinchDecay = 10.f;

	/** How much the part colors darken when health is at zero (0..1). */
	constexpr float PDBotScorchAtZeroHealth = 0.55f;

	/** Maximum number of persistent impact marks on one bot (the oldest mark is reused after that). */
	constexpr int32 PDBotMaxImpactMarks = 10;

	const TCHAR* const PDBotImpactMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const PDBotBasicShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	/** True when Component is VisualRoot or attached below it. */
	bool PDBotAppearanceIsUnder(USceneComponent* Component, const USceneComponent* VisualRoot)
	{
		for (USceneComponent* Current = Component; Current != nullptr; Current = Current->GetAttachParent())
		{
			if (Current == VisualRoot)
			{
				return true;
			}
		}
		return false;
	}
}

UPDBotAppearanceComponent::UPDBotAppearanceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UPDBotAppearanceComponent::Setup(USceneComponent* InHeadRoot, UMaterialInstanceDynamic* InEyeGlow, float InBaseEyeBrightness, float InSwayPhase)
{
	HeadRoot = InHeadRoot;
	EyeGlow = InEyeGlow;
	BaseEyeBrightness = InBaseEyeBrightness;
	SwayPhase = InSwayPhase;
	ElapsedTime = 0.f;
	if (HeadRoot != nullptr)
	{
		HeadRestLocation = HeadRoot->GetRelativeLocation();
		HeadRestRotation = HeadRoot->GetRelativeRotation();
	}
}

void UPDBotAppearanceComponent::SetupDamage(USceneComponent* InVisualRoot, const TArray<UMaterialInstanceDynamic*>& InPartMaterials, UPDHealthComponent* InHealth)
{
	VisualRoot = InVisualRoot;
	PartMaterials.Reset();
	PartBaseColors.Reset();
	for (UMaterialInstanceDynamic* MID : InPartMaterials)
	{
		if (MID != nullptr)
		{
			PartMaterials.Add(MID);
			PartBaseColors.Add(MID->K2_GetVectorParameterValue(PDBotAppearanceColorParam));
		}
	}
	LastFlashAlpha = -1.f;
	LastHealthPercent = -1.f;
	Health = InHealth;
	if (InHealth != nullptr)
	{
		InHealth->OnDamaged.AddDynamic(this, &UPDBotAppearanceComponent::HandleOwnerDamaged);
	}
}

void UPDBotAppearanceComponent::HandleOwnerDamaged(float DamageAmount, FVector SourceLocation, bool bLethal)
{
	if (DamageAmount <= 0.f)
	{
		return;
	}
	FlashTimeLeft = PDBotFlashSeconds;
	// Short flinch away from the hit; bigger hits tilt more.
	const float Flinch = FMath::Clamp(DamageAmount / 35.f, 0.45f, 1.4f) * PDBotFlinchMaxDegrees;
	FlinchAngle = FMath::Clamp(FlinchAngle + Flinch, -PDBotFlinchMaxDegrees * 1.5f, PDBotFlinchMaxDegrees * 1.5f);
	AddImpactMark(SourceLocation);
	UE_LOG(LogPD, Verbose, TEXT("PDBotAppearance: hit visual on %s (damage %.0f, marks=%d, lethal=%d)."),
		*GetNameSafe(GetOwner()), DamageAmount, ImpactMarks.Num(), bLethal ? 1 : 0);
}

void UPDBotAppearanceComponent::AddImpactMark(const FVector& SourceLocation)
{
	AActor* Owner = GetOwner();
	if (VisualRoot == nullptr || Owner == nullptr)
	{
		return;
	}

	// The mark sits on the side of the body that faces the shooter (or the blast center).
	FVector LocalDir = VisualRoot->GetComponentTransform().InverseTransformVectorNoScale(SourceLocation - Owner->GetActorLocation());
	LocalDir.Z = 0.f;
	if (!LocalDir.Normalize())
	{
		LocalDir = FVector::ForwardVector;
	}
	FRotator FaceRot = LocalDir.Rotation();
	FaceRot.Yaw += FMath::FRandRange(-42.f, 42.f);
	FaceRot.Pitch = 0.f;
	FaceRot.Roll = 0.f;
	const FVector OutDir = FaceRot.Vector();
	// The torso is 30 cm wide; the chest plates reach x = +13 and the backpack reaches x = -17.
	// Put the mark centre on that outer surface in the ray direction, 0.6 cm outside, between belt and collar.
	const float Height = FMath::FRandRange(4.f, 40.f);
	const float AbsX = FMath::Max(FMath::Abs(OutDir.X), 0.05f);
	const float AbsY = FMath::Max(FMath::Abs(OutDir.Y), 0.05f);
	const float HalfX = OutDir.X >= 0.f ? 13.6f : 17.6f;
	const float Radius = FMath::Min(HalfX / AbsX, 15.6f / AbsY);
	const FVector LocalPos(OutDir.X * Radius, OutDir.Y * Radius, Height);

	UStaticMeshComponent* Mark = nullptr;
	if (ImpactMarks.Num() < PDBotMaxImpactMarks)
	{
		Mark = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		if (Mark == nullptr)
		{
			return;
		}
		Mark->SetMobility(EComponentMobility::Movable);
		Mark->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, PDBotImpactMeshPath));
		Mark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mark->SetGenerateOverlapEvents(false);
		Mark->SetCastShadow(false);
		Mark->bReceivesDecals = false;
		Mark->SetCanEverAffectNavigation(false);
		Mark->RegisterComponent();
		Mark->AttachToComponent(VisualRoot, FAttachmentTransformRules::KeepRelativeTransform);
		if (ImpactMarkMaterial == nullptr)
		{
			// Additive ember color: reads in the dark even when the hit side is in shadow.
			ImpactMarkMaterial = FPDFX::MakeFXMID(Owner, true, FLinearColor(1.f, 0.30f, 0.06f, 1.f), 2.2f, 1.f);
		}
		if (ImpactMarkMaterial != nullptr)
		{
			Mark->SetMaterial(0, ImpactMarkMaterial);
		}
		ImpactMarks.Add(Mark);
	}
	else
	{
		Mark = ImpactMarks[NextMarkIndex];
		NextMarkIndex = (NextMarkIndex + 1) % ImpactMarks.Num();
	}
	if (Mark != nullptr)
	{
		// Flattened sphere = a small ember impact disc pressed onto the body.
		const float Size = FMath::FRandRange(0.09f, 0.12f);
		Mark->SetRelativeLocationAndRotation(LocalPos, FaceRot);
		Mark->SetRelativeScale3D(FVector(0.035f, Size, Size));
	}
}

void UPDBotAppearanceComponent::ApplyPartColors(float FlashAlpha)
{
	const float HealthPercent = Health.IsValid() ? FMath::Clamp(Health->GetHealthPercent(), 0.f, 1.f) : 1.f;
	const float Scorch = (1.f - HealthPercent) * PDBotScorchAtZeroHealth;
	const FLinearColor FlashColor(1.f, 0.78f, 0.6f, 1.f);
	const float FlashMix = FMath::Clamp(FlashAlpha, 0.f, 1.f) * 0.85f;
	for (int32 Index = 0; Index < PartMaterials.Num() && Index < PartBaseColors.Num(); ++Index)
	{
		if (PartMaterials[Index] == nullptr)
		{
			continue;
		}
		const FLinearColor Base = PartBaseColors[Index];
		const FLinearColor Scorched(Base.R * (1.f - Scorch), Base.G * (1.f - Scorch), Base.B * (1.f - Scorch), 1.f);
		const FLinearColor Color = FMath::Lerp(Scorched, FlashColor, FlashMix);
		PartMaterials[Index]->SetVectorParameterValue(PDBotAppearanceColorParam, Color);
	}
}

void UPDBotAppearanceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ElapsedTime += DeltaTime;
	const float T = ElapsedTime + SwayPhase;

	if (HeadRoot != nullptr)
	{
		// Slow look-around: the head turns a few degrees left/right, nods and tilts.
		const float Yaw = FMath::Sin(T * 0.90f) * 4.5f;
		const float Pitch = FMath::Sin(T * 0.63f + 1.3f) * 2.5f;
		const float Roll = FMath::Sin(T * 0.51f + 2.1f) * 1.5f;
		HeadRoot->SetRelativeLocationAndRotation(HeadRestLocation, HeadRestRotation + FRotator(Pitch, Yaw, Roll));
	}

	// Amber eye glow pulse (brightness only; the additive material keeps the colour).
	// The base brightness stays near 1.4 so the additive eyes read amber and do not clip to white.
	if (EyeGlow != nullptr)
	{
		EyeGlow->SetScalarParameterValue(PDBotAppearanceBrightnessParam, BaseEyeBrightness + FMath::Sin(T * 2.6f) * 0.35f);
	}

	// Hit flash and scorching: update the part colors only when the flash or health changed.
	if (FlashTimeLeft > 0.f)
	{
		FlashTimeLeft = FMath::Max(0.f, FlashTimeLeft - DeltaTime);
	}
	const float FlashAlpha = FMath::Clamp(FlashTimeLeft / PDBotFlashSeconds, 0.f, 1.f);
	const float HealthPercent = Health.IsValid() ? Health->GetHealthPercent() : 1.f;
	if (!FMath::IsNearlyEqual(FlashAlpha, LastFlashAlpha, 0.005f) || !FMath::IsNearlyEqual(HealthPercent, LastHealthPercent, 0.005f))
	{
		ApplyPartColors(FlashAlpha);
		LastFlashAlpha = FlashAlpha;
		LastHealthPercent = HealthPercent;
	}

	// Flinch: the body tilts back a little after a hit, then returns to the rest pose.
	if (FlinchAngle != 0.f && VisualRoot != nullptr)
	{
		FlinchAngle = FMath::FInterpTo(FlinchAngle, 0.f, DeltaTime, PDBotFlinchDecay);
		if (FMath::Abs(FlinchAngle) < 0.05f)
		{
			FlinchAngle = 0.f;
		}
		VisualRoot->SetRelativeRotation(FRotator(FlinchAngle, 0.f, 0.f));
	}
}

int32 PDBotAppearance::Attach(APDCharacter* Bot, int32 ArchetypeIndex)
{
	if (Bot == nullptr)
	{
		return 0;
	}
	USceneComponent* BotRoot = Bot->GetRootComponent();
	if (BotRoot == nullptr)
	{
		return 0;
	}

	// Visual root at the capsule centre: every body and skull part hangs under it.
	USceneComponent* VisualRoot = NewObject<USceneComponent>(Bot, TEXT("PDBotVisualRoot"), RF_Transient);
	if (VisualRoot == nullptr)
	{
		return 0;
	}
	VisualRoot->SetMobility(EComponentMobility::Movable);
	VisualRoot->SetupAttachment(BotRoot);
	VisualRoot->RegisterComponent();

	const int32 ClampedArchetype = FMath::Clamp(ArchetypeIndex, 0, 4);
	PDBotBody::Build(Bot, VisualRoot, ClampedArchetype);
	const FPDBotSkullParts Skull = PDBotSkull::Build(Bot, VisualRoot, ClampedArchetype);

	// Idle motion (head sway + eye glow pulse) and the hit damage state. The phase differs per bot so bots do not move in sync.
	UPDBotAppearanceComponent* Idle = NewObject<UPDBotAppearanceComponent>(Bot, TEXT("PDBotAppearanceIdle"), RF_Transient);
	if (Idle != nullptr)
	{
		const FVector BotLocation = Bot->GetActorLocation();
		const float Phase = static_cast<float>(BotLocation.X) * 0.013f + static_cast<float>(BotLocation.Y) * 0.007f + static_cast<float>(ClampedArchetype) * 0.9f;
		Idle->Setup(Skull.HeadRoot, Skull.EyeGlow, 1.4f, Phase);

		// Collect the flat-shape part materials (they have the "Color" parameter) once for the hit flash and scorching.
		if (UPDHealthComponent* Health = Bot->FindComponentByClass<UPDHealthComponent>())
		{
			UMaterialInterface* BasicShapeParent = LoadObject<UMaterialInterface>(nullptr, PDBotBasicShapeMaterialPath);
			TSet<UMaterialInstanceDynamic*> SeenMaterials;
			TArray<UMaterialInstanceDynamic*> PartMaterials;
			for (UActorComponent* Component : Bot->GetComponents())
			{
				UStaticMeshComponent* MeshPart = Cast<UStaticMeshComponent>(Component);
				if (MeshPart == nullptr || !PDBotAppearanceIsUnder(MeshPart, VisualRoot))
				{
					continue;
				}
				UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(MeshPart->GetMaterial(0));
				if (MID != nullptr && MID->Parent == BasicShapeParent && !SeenMaterials.Contains(MID))
				{
					SeenMaterials.Add(MID);
					PartMaterials.Add(MID);
				}
			}
			Idle->SetupDamage(VisualRoot, PartMaterials, Health);
		}
		Idle->RegisterComponent();
	}

	// Count only the parts built under the visual root (the weapon view model has its own parts).
	int32 PartCount = 0;
	for (UActorComponent* Component : Bot->GetComponents())
	{
		UStaticMeshComponent* MeshPart = Cast<UStaticMeshComponent>(Component);
		if (MeshPart != nullptr && PDBotAppearanceIsUnder(MeshPart, VisualRoot))
		{
			++PartCount;
		}
	}
	UE_LOG(LogPD, Log, TEXT("PDBotAppearance: attached %d parts (archetype %d)."), PartCount, ClampedArchetype);
	return PartCount;
}
