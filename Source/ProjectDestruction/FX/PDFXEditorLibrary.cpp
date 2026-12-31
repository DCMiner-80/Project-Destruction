#include "FX/PDFXEditorLibrary.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCrossProduct.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNormalize.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "Misc/PackageName.h"
#include "ProjectDestruction.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	/** Saves the system package and the packages that hold its emitters. Logs the result per package. */
	void SaveParticleSystem(UNiagaraSystem* System, const TArray<FNiagaraEmitterHandle>& Handles)
	{
		TArray<UPackage*> PackagesToSave;
		PackagesToSave.Add(System->GetOutermost());
		for (const FNiagaraEmitterHandle& Handle : Handles)
		{
			const FVersionedNiagaraEmitter Emitter = Handle.GetInstance();
			UNiagaraEmitter* EmitterObject = Emitter.Emitter;
			UPackage* EmitterPackage = EmitterObject ? EmitterObject->GetOutermost() : nullptr;
			if (EmitterPackage != nullptr && !PackagesToSave.Contains(EmitterPackage))
			{
				PackagesToSave.Add(EmitterPackage);
			}
		}
		for (UPackage* Package : PackagesToSave)
		{
			Package->MarkPackageDirty();
			const FString FileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			SaveArgs.SaveFlags = SAVE_NoError;
			const bool bSaved = UPackage::SavePackage(Package, nullptr, *FileName, SaveArgs);
			UE_LOG(LogPD, Log, TEXT("PDFXEditor: save %s -> %s"), *Package->GetName(), bSaved ? TEXT("ok") : TEXT("FAILED"));
		}
	}

	/** Marks the system dirty, recompiles its scripts and waits for the compile. */
	void RecompileParticleSystem(UNiagaraSystem* System)
	{
		System->MarkPackageDirty();
		System->RequestCompile(false);
		System->WaitForCompilationComplete(false, false);
	}
}
#endif

int32 UPDFXEditorLibrary::SetNiagaraSystemGpuSim(UNiagaraSystem* System, bool bSaveAsset)
{
#if WITH_EDITOR
	if (System == nullptr)
	{
		return 0;
	}

	TArray<FNiagaraEmitterHandle>& Handles = System->GetEmitterHandles();
	int32 Changed = 0;
	for (int32 Index = 0; Index < Handles.Num(); ++Index)
	{
		FVersionedNiagaraEmitterData* EmitterData = Handles[Index].GetEmitterData();
		if (EmitterData != nullptr && EmitterData->SimTarget != ENiagaraSimTarget::GPUComputeSim)
		{
			EmitterData->SimTarget = ENiagaraSimTarget::GPUComputeSim;
			++Changed;
		}
		const bool bGpuSim = EmitterData != nullptr && EmitterData->SimTarget == ENiagaraSimTarget::GPUComputeSim;
		UE_LOG(LogPD, Log, TEXT("PDFXEditor: %s emitter %d sim=%s enabled=%d"), *System->GetName(), Index, bGpuSim ? TEXT("GPU") : TEXT("CPU"), Handles[Index].GetIsEnabled() ? 1 : 0);
	}

	if (Changed > 0)
	{
		RecompileParticleSystem(System);
	}
	if (bSaveAsset)
	{
		SaveParticleSystem(System, Handles);
	}
	return Changed;
#else
	return 0;
#endif
}

int32 UPDFXEditorLibrary::SetNiagaraSystemSpriteMaterial(UNiagaraSystem* System, UMaterialInterface* Material, const FString& EmitterNameContains, bool bSaveAsset)
{
#if WITH_EDITOR
	if (System == nullptr || Material == nullptr)
	{
		return 0;
	}

	TArray<FNiagaraEmitterHandle>& Handles = System->GetEmitterHandles();
	int32 Changed = 0;
	for (int32 Index = 0; Index < Handles.Num(); ++Index)
	{
		const FString EmitterName = Handles[Index].GetName().ToString();
		if (!EmitterNameContains.IsEmpty() && !EmitterName.Contains(EmitterNameContains))
		{
			continue;
		}
		FVersionedNiagaraEmitterData* EmitterData = Handles[Index].GetEmitterData();
		if (EmitterData == nullptr)
		{
			continue;
		}
		for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
		{
			UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(Renderer);
			if (SpriteRenderer == nullptr)
			{
				continue;
			}
			SpriteRenderer->Material = Material;
			SpriteRenderer->MICMaterial = nullptr;
			++Changed;
			UE_LOG(LogPD, Log, TEXT("PDFXEditor: %s emitter %d (%s) sprite material = %s"), *System->GetName(), Index, *EmitterName, *Material->GetPathName());
		}
	}

	if (Changed > 0)
	{
		RecompileParticleSystem(System);
	}
	if (bSaveAsset)
	{
		SaveParticleSystem(System, Handles);
	}
	return Changed;
#else
	return 0;
#endif
}

int32 UPDFXEditorLibrary::SetNiagaraEmitterEnabled(UNiagaraSystem* System, const FString& EmitterNameContains, bool bEnabled, bool bSaveAsset)
{
#if WITH_EDITOR
	if (System == nullptr)
	{
		return 0;
	}
	TArray<FNiagaraEmitterHandle>& Handles = System->GetEmitterHandles();
	int32 Changed = 0;
	for (int32 Index = 0; Index < Handles.Num(); ++Index)
	{
		const FString EmitterName = Handles[Index].GetName().ToString();
		if (!EmitterNameContains.IsEmpty() && !EmitterName.Contains(EmitterNameContains))
		{
			continue;
		}
		if (Handles[Index].GetIsEnabled() != bEnabled)
		{
			if (Handles[Index].SetIsEnabled(bEnabled, *System, false))
			{
				++Changed;
			}
			UE_LOG(LogPD, Log, TEXT("PDFXEditor: %s emitter %d (%s) enabled=%d"), *System->GetName(), Index, *EmitterName, bEnabled ? 1 : 0);
		}
	}
	if (Changed > 0)
	{
		RecompileParticleSystem(System);
	}
	if (bSaveAsset)
	{
		SaveParticleSystem(System, Handles);
	}
	return Changed;
#else
	return 0;
#endif
}

int32 UPDFXEditorLibrary::SetParticleMaterialGrow(UMaterial* Material, float GrowCentimetres)
{
#if WITH_EDITOR
	if (Material == nullptr || GrowCentimetres <= 0.f)
	{
		return 0;
	}
	FMaterialExpressionCollection& Collection = Material->GetExpressionCollection();
	int32 X = -1400;
	auto Add = [&Collection, &X](UMaterialExpression* Expr, int32 Row) -> UMaterialExpression*
	{
		Expr->MaterialExpressionEditorX = X;
		Expr->MaterialExpressionEditorY = -600 + Row * 120;
		Collection.AddExpression(Expr);
		return Expr;
	};

	// UV corner offsets in [-0.5, 0.5].
	UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(Add(NewObject<UMaterialExpressionTextureCoordinate>(Material), 0));
	UMaterialExpressionConstant2Vector* Half = Cast<UMaterialExpressionConstant2Vector>(Add(NewObject<UMaterialExpressionConstant2Vector>(Material), 1));
	Half->R = 0.5f;
	Half->G = 0.5f;
	UMaterialExpressionSubtract* UVOff = Cast<UMaterialExpressionSubtract>(Add(NewObject<UMaterialExpressionSubtract>(Material), 2));
	UVOff->A.Connect(0, TC);
	UVOff->B.Connect(0, Half);
	UMaterialExpressionComponentMask* MaskU = Cast<UMaterialExpressionComponentMask>(Add(NewObject<UMaterialExpressionComponentMask>(Material), 3));
	MaskU->R = true; MaskU->G = false; MaskU->B = false; MaskU->A = false;
	MaskU->Input.Connect(0, UVOff);
	UMaterialExpressionComponentMask* MaskV = Cast<UMaterialExpressionComponentMask>(Add(NewObject<UMaterialExpressionComponentMask>(Material), 4));
	MaskV->R = false; MaskV->G = true; MaskV->B = false; MaskV->A = false;
	MaskV->Input.Connect(0, UVOff);

	// Camera plane axes: ToCamera = normalize(CamPos - Pos), Right = normalize(cross(Up, ToCamera)),
	// CamUp = cross(ToCamera, Right) (both inputs are unit vectors, so no extra normalize is needed).
	UMaterialExpressionCameraPositionWS* CamPos = Cast<UMaterialExpressionCameraPositionWS>(Add(NewObject<UMaterialExpressionCameraPositionWS>(Material), 5));
	UMaterialExpressionWorldPosition* WorldPos = Cast<UMaterialExpressionWorldPosition>(Add(NewObject<UMaterialExpressionWorldPosition>(Material), 6));
	UMaterialExpressionSubtract* Diff = Cast<UMaterialExpressionSubtract>(Add(NewObject<UMaterialExpressionSubtract>(Material), 7));
	Diff->A.Connect(0, CamPos); Diff->B.Connect(0, WorldPos);
	UMaterialExpressionNormalize* ToCam = Cast<UMaterialExpressionNormalize>(Add(NewObject<UMaterialExpressionNormalize>(Material), 8));
	ToCam->VectorInput.Connect(0, Diff);
	UMaterialExpressionConstant3Vector* Up = Cast<UMaterialExpressionConstant3Vector>(Add(NewObject<UMaterialExpressionConstant3Vector>(Material), 9));
	Up->Constant = FLinearColor(0.f, 0.f, 1.f, 0.f);
	UMaterialExpressionCrossProduct* RightCross = Cast<UMaterialExpressionCrossProduct>(Add(NewObject<UMaterialExpressionCrossProduct>(Material), 10));
	RightCross->A.Connect(0, Up); RightCross->B.Connect(0, ToCam);
	UMaterialExpressionNormalize* RightN = Cast<UMaterialExpressionNormalize>(Add(NewObject<UMaterialExpressionNormalize>(Material), 11));
	RightN->VectorInput.Connect(0, RightCross);
	UMaterialExpressionCrossProduct* CamUp = Cast<UMaterialExpressionCrossProduct>(Add(NewObject<UMaterialExpressionCrossProduct>(Material), 12));
	CamUp->A.Connect(0, ToCam); CamUp->B.Connect(0, RightN);

	// Offset = (Right * u + CamUp * v) * Grow.
	UMaterialExpressionMultiply* OffR = Cast<UMaterialExpressionMultiply>(Add(NewObject<UMaterialExpressionMultiply>(Material), 13));
	OffR->A.Connect(0, RightN); OffR->B.Connect(0, MaskU);
	UMaterialExpressionMultiply* OffU = Cast<UMaterialExpressionMultiply>(Add(NewObject<UMaterialExpressionMultiply>(Material), 14));
	OffU->A.Connect(0, CamUp); OffU->B.Connect(0, MaskV);
	UMaterialExpressionAdd* Off = Cast<UMaterialExpressionAdd>(Add(NewObject<UMaterialExpressionAdd>(Material), 15));
	Off->A.Connect(0, OffR); Off->B.Connect(0, OffU);
	UMaterialExpressionScalarParameter* Grow = Cast<UMaterialExpressionScalarParameter>(Add(NewObject<UMaterialExpressionScalarParameter>(Material), 16));
	Grow->ParameterName = TEXT("Grow");
	Grow->DefaultValue = GrowCentimetres;
	UMaterialExpressionMultiply* Wpo = Cast<UMaterialExpressionMultiply>(Add(NewObject<UMaterialExpressionMultiply>(Material), 17));
	Wpo->A.Connect(0, Off); Wpo->B.Connect(0, Grow);

	Material->GetEditorOnlyData()->WorldPositionOffset.Connect(0, Wpo);
	Material->PostEditChange();
	UE_LOG(LogPD, Log, TEXT("PDFXEditor: %s grow WPO = %.0f cm"), *Material->GetName(), GrowCentimetres);
	return 1;
#else
	return 0;
#endif
}

FString UPDFXEditorLibrary::DescribeNiagaraSystem(UNiagaraSystem* System)
{
#if WITH_EDITOR
	if (System == nullptr)
	{
		return TEXT("system=null");
	}
	const TArray<FNiagaraEmitterHandle>& Handles = System->GetEmitterHandles();
	FString Out = FString::Printf(TEXT("system=%s emitters=%d"), *System->GetName(), Handles.Num());
	for (int32 Index = 0; Index < Handles.Num(); ++Index)
	{
		const FVersionedNiagaraEmitterData* EmitterData = Handles[Index].GetEmitterData();
		const bool bGpuSim = EmitterData != nullptr && EmitterData->SimTarget == ENiagaraSimTarget::GPUComputeSim;
		Out += FString::Printf(TEXT(" | [%d] name=%s sim=%s enabled=%d renderers=%d"), Index, *Handles[Index].GetName().ToString(), bGpuSim ? TEXT("GPU") : TEXT("CPU"), Handles[Index].GetIsEnabled() ? 1 : 0, EmitterData ? EmitterData->GetRenderers().Num() : 0);
		if (EmitterData != nullptr)
		{
			for (const UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
			{
				if (const UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(Renderer))
				{
					Out += FString::Printf(TEXT(" sprite(mat=%s)"), SpriteRenderer->Material ? *SpriteRenderer->Material->GetPathName() : TEXT("none"));
				}
				else
				{
					Out += FString::Printf(TEXT(" %s"), *GetNameSafe(Renderer));
				}
			}
		}
	}
	return Out;
#else
	return TEXT("editor only");
#endif
}
