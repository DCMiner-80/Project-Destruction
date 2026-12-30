#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDBotAppearance.generated.h"

class APDCharacter;
class UMaterialInstanceDynamic;
class USceneComponent;

/**
 * Idle motion for the procedural skull-cyborg bot look: a slow head sway (yaw / pitch / roll)
 * around the neck pivot and an amber eye glow pulse. One lightweight tick per bot, float math only.
 */
UCLASS()
class PROJECTDESTRUCTION_API UPDBotAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDBotAppearanceComponent();

	/** Stores the animated parts and the rest pose of the head. */
	void Setup(USceneComponent* InHeadRoot, UMaterialInstanceDynamic* InEyeGlow, float InBaseEyeBrightness, float InSwayPhase);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> HeadRoot;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EyeGlow;

	float BaseEyeBrightness = 1.4f;
	float SwayPhase = 0.f;
	float ElapsedTime = 0.f;
	FVector HeadRestLocation = FVector::ZeroVector;
	FRotator HeadRestRotation = FRotator::ZeroRotator;
};

/**
 * Builds the full skull-cyborg look of a bot (PDBotBody torso and limbs + PDBotSkull head with
 * glowing amber eyes, forehead gear and ribbed hoses) and adds the idle sway component.
 * All parts are engine basic shapes with dynamic materials, owned by the bot: no collision,
 * no navigation influence. Safe to call with a null bot (returns 0).
 */
namespace PDBotAppearance
{
	/** Builds the look on Bot. ArchetypeIndex 0..3 adds small accents. Returns the number of visual parts created. */
	int32 Attach(APDCharacter* Bot, int32 ArchetypeIndex);
}
