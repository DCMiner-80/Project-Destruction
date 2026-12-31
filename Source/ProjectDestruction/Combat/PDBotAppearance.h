#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDBotAppearance.generated.h"

class APDCharacter;
class UMaterialInstanceDynamic;
class UPDHealthComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Idle motion and hit damage look of the procedural skull-cyborg bot: a slow head sway (yaw /
 * pitch / roll) around the neck pivot and an amber eye glow pulse, plus the visual damage state:
 * a short white-hot hit flash, a body flinch, dark scorching as health drops and small glowing
 * ember impact marks that stay on the body where hits landed. One lightweight tick per bot.
 */
UCLASS()
class PROJECTDESTRUCTION_API UPDBotAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDBotAppearanceComponent();

	/** Stores the animated parts and the rest pose of the head. */
	void Setup(USceneComponent* InHeadRoot, UMaterialInstanceDynamic* InEyeGlow, float InBaseEyeBrightness, float InSwayPhase);

	/** Stores the body root, the flat-shape part materials (their base colors are read now) and the health component for the hit flash, flinch and impact marks. */
	void SetupDamage(USceneComponent* InVisualRoot, const TArray<UMaterialInstanceDynamic*>& InPartMaterials, UPDHealthComponent* InHealth);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Health OnDamaged handler: starts the flash, kicks the flinch and adds one impact mark. */
	UFUNCTION()
	void HandleOwnerDamaged(float DamageAmount, FVector SourceLocation, bool bLethal);

	/** Places (or reuses) one glowing ember impact mark on the side of the bot that faces SourceLocation. */
	void AddImpactMark(const FVector& SourceLocation);

	/** Writes the scorched and flashed colors to the body and skull materials. */
	void ApplyPartColors(float FlashAlpha);

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> HeadRoot;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EyeGlow;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PartMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ImpactMarks;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ImpactMarkMaterial;

	TWeakObjectPtr<UPDHealthComponent> Health;

	/** Base color of each PartMaterials entry (same index). */
	TArray<FLinearColor> PartBaseColors;

	float BaseEyeBrightness = 1.4f;
	float SwayPhase = 0.f;
	float ElapsedTime = 0.f;
	float FlashTimeLeft = 0.f;
	float FlinchAngle = 0.f;
	float LastFlashAlpha = -1.f;
	float LastHealthPercent = -1.f;
	int32 NextMarkIndex = 0;
	FVector HeadRestLocation = FVector::ZeroVector;
	FRotator HeadRestRotation = FRotator::ZeroRotator;
};

/**
 * Builds the full skull-cyborg look of a bot (PDBotBody torso and limbs + PDBotSkull head with
 * glowing amber eyes, forehead gear and ribbed hoses) and adds the idle sway and damage state
 * component. All parts are engine basic shapes with dynamic materials, owned by the bot: no
 * collision, no navigation influence. Safe to call with a null bot (returns 0).
 */
namespace PDBotAppearance
{
	/** Builds the look on Bot. ArchetypeIndex 0..3 adds small accents. Returns the number of visual parts created. */
	int32 Attach(APDCharacter* Bot, int32 ArchetypeIndex);
}
