#include "Combat/PDBotAppearance.h"

#include "Combat/PDBotBody.h"
#include "Combat/PDBotSkull.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Movement/PDCharacter.h"
#include "ProjectDestruction.h"

namespace
{
	/** Material parameter name of the additive eye glow brightness (M_PD_FX_Add). */
	const FName PDBotAppearanceBrightnessParam(TEXT("Brightness"));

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

void UPDBotAppearanceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (HeadRoot == nullptr)
	{
		return;
	}

	ElapsedTime += DeltaTime;
	const float T = ElapsedTime + SwayPhase;

	// Slow look-around: the head turns a few degrees left/right, nods and tilts.
	const float Yaw = FMath::Sin(T * 0.90f) * 4.5f;
	const float Pitch = FMath::Sin(T * 0.63f + 1.3f) * 2.5f;
	const float Roll = FMath::Sin(T * 0.51f + 2.1f) * 1.5f;
	HeadRoot->SetRelativeLocationAndRotation(HeadRestLocation, HeadRestRotation + FRotator(Pitch, Yaw, Roll));

	// Amber eye glow pulse (brightness only; the additive material keeps the colour).
	// The base brightness stays near 1.4 so the additive eyes read amber and do not clip to white.
	if (EyeGlow != nullptr)
	{
		EyeGlow->SetScalarParameterValue(PDBotAppearanceBrightnessParam, BaseEyeBrightness + FMath::Sin(T * 2.6f) * 0.35f);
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

	const int32 ClampedArchetype = FMath::Clamp(ArchetypeIndex, 0, 3);
	PDBotBody::Build(Bot, VisualRoot, ClampedArchetype);
	const FPDBotSkullParts Skull = PDBotSkull::Build(Bot, VisualRoot, ClampedArchetype);

	// Idle motion: head sway and eye glow pulse. The phase differs per bot so bots do not move in sync.
	if (Skull.HeadRoot != nullptr)
	{
		UPDBotAppearanceComponent* Idle = NewObject<UPDBotAppearanceComponent>(Bot, TEXT("PDBotAppearanceIdle"), RF_Transient);
		if (Idle != nullptr)
		{
			const FVector BotLocation = Bot->GetActorLocation();
			const float Phase = static_cast<float>(BotLocation.X) * 0.013f + static_cast<float>(BotLocation.Y) * 0.007f + static_cast<float>(ClampedArchetype) * 0.9f;
			Idle->Setup(Skull.HeadRoot, Skull.EyeGlow, 1.4f, Phase);
			Idle->RegisterComponent();
		}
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
