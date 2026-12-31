#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PDWeaponViewModel.generated.h"

class APDCharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPDWeaponComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * First-person weapon view model.
 *
 * Attached to the first-person camera of APDCharacter. For a locally player-controlled pawn it builds
 * the equipped gun silhouette (17 layouts: rifles, SMGs, shotguns, pistols, revolver, LMG, sniper,
 * rocket launcher, grenade launcher) from engine basic shapes with dynamic materials, adds gloved
 * hands and forearms, and keeps it posed in camera space:
 * - slides to the centre (aim down sights) with the weapon component's ADS alpha,
 * - follows the weapon sway spring, a light walk bob, a reload dip and a short raise after a swap.
 * Only the parts of the equipped weapon exist at a time; they are rebuilt on each weapon swap so the
 * pawn never holds parts for all 17 guns at once. AI bots and dead pawns show nothing. No collision,
 * no shadows, no asset files.
 */
UCLASS(ClassGroup = (ProjectDestruction), meta = (BlueprintSpawnableComponent))
class PROJECTDESTRUCTION_API UPDWeaponViewModel : public USceneComponent
{
	GENERATED_BODY()

public:
	UPDWeaponViewModel();

	/** Builds the parts (first call for a player pawn) and refreshes visibility for the current owner state. */
	void RefreshForOwner();

	/** Maps a weapon id from FPDWeaponConfig::WeaponId to its view model layout index (0..16, one per slot). */
	static int32 GetWeaponIndexForId(const FName& WeaponId);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void BuildParts();
	void DestroyParts();
	void EnsureBaseAssets();
	UStaticMeshComponent* CreatePart(int32 InWeaponIndex, UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, float Roughness);
	UStaticMeshComponent* AddBox(int32 InWeaponIndex, const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, float Roughness, const FRotator& Rotation = FRotator::ZeroRotator);
	UStaticMeshComponent* AddTubeX(int32 InWeaponIndex, const FVector& Center, float DiameterCm, float LengthCm, const FLinearColor& Color, float Roughness);
	UStaticMeshComponent* AddTubeZ(int32 InWeaponIndex, const FVector& Center, float DiameterCm, float HeightCm, const FLinearColor& Color, float Roughness);
	UStaticMeshComponent* AddTubeY(int32 InWeaponIndex, const FVector& Center, float DiameterCm, float WidthCm, const FLinearColor& Color, float Roughness);
	UStaticMeshComponent* AddBall(int32 InWeaponIndex, const FVector& Center, float DiameterCm, const FLinearColor& Color, float Roughness);
	/** Gloved right hand wrapped around a pistol grip at GripCenter, with the forearm sleeve running back off screen. */
	void AddRightHand(int32 InWeaponIndex, const FVector& GripCenter, float GripPitch);
	/** Gloved left support hand wrapped around a horizontal handguard / forend at SupportCenter. */
	void AddSupportHand(int32 InWeaponIndex, const FVector& SupportCenter, float HalfWidth, float HalfHeight);
	void SetShownWeapon(int32 InWeaponIndex, bool bShow);
	float GetAdsHeight(int32 InWeaponIndex) const;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PartMIDs;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	/** Weapon layout index for each entry in Parts (parallel array). */
	TArray<int32> PartWeaponIndex;

	bool bPartsBuilt = false;
	bool bPartsVisible = false;
	int32 ActiveWeaponIndex = 0;
	int32 VisibleWeaponIndex = -1;

	/** 1 right after a weapon swap, decays to 0 (lowers the gun briefly). */
	float SwapAlpha = 0.f;

	/** 0..1 smoothed reload state (lowers and tilts the gun while reloading). */
	float ReloadAlpha = 0.f;

	float BobTime = 0.f;

	/** Hip pose in camera space (cm, degrees). */
	FVector HipOffset = FVector(21.f, 13.f, -14.5f);
	FRotator HipRotation = FRotator(0.f, -2.f, -3.f);
};
