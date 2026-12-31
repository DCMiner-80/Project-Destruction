#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PDFXEditorLibrary.generated.h"

class UMaterial;
class UMaterialInterface;
class UNiagaraSystem;

/**
 * Editor helper for the GPU particle assets and materials (called from Tools/pd_fx_particles.py and Tools/pd_fx_import.py).
 * In a shipping build the functions do nothing.
 */
UCLASS()
class PROJECTDESTRUCTION_API UPDFXEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Switches every emitter of a Niagara system to GPU compute simulation.
	 * Editor build only: recompiles the system and optionally saves the system and its emitters.
	 * Returns the number of emitters changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|FX")
	static int32 SetNiagaraSystemGpuSim(UNiagaraSystem* System, bool bSaveAsset);

	/**
	 * Replaces the sprite material of every sprite renderer in a Niagara system (optionally only
	 * the emitters whose name contains EmitterNameContains). Recompiles and optionally saves.
	 * Returns the number of renderers changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|FX")
	static int32 SetNiagaraSystemSpriteMaterial(UNiagaraSystem* System, UMaterialInterface* Material, const FString& EmitterNameContains, bool bSaveAsset);

	/**
	 * Enables or disables every emitter whose name contains EmitterNameContains. Recompiles and optionally saves.
	 * Returns the number of emitters changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|FX")
	static int32 SetNiagaraEmitterEnabled(UNiagaraSystem* System, const FString& EmitterNameContains, bool bEnabled, bool bSaveAsset);

	/**
	 * Adds the World Position Offset graph that enlarges Niagara sprite quads: each vertex is pushed
	 * outward from the sprite centre, in the camera plane, by GrowCentimetres. The engine burst templates
	 * use tiny sprites (20-40 cm) and their size does not follow the component scale.
	 * Editor build only. Returns 1 when the graph was connected, 0 otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|FX")
	static int32 SetParticleMaterialGrow(UMaterial* Material, float GrowCentimetres);

	/** Returns a one-line text description of a system: emitter names, sim targets, renderers and materials. */
	UFUNCTION(BlueprintCallable, Category = "PD|FX")
	static FString DescribeNiagaraSystem(UNiagaraSystem* System);
};
