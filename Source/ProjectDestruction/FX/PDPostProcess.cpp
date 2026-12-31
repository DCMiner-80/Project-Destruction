#include "FX/PDPostProcess.h"

#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProjectDestruction.h"

namespace
{
	// Tag on the runtime volume so a second call on the same world does nothing.
	const TCHAR* const PDPostProcessTag = TEXT("PDPostProcess");

	// Above the map PostProcessVolume (priority 0) so this grade wins where both set a value.
	constexpr float PDPostProcessPriority = 10.f;

	// Filmic tone mapping (ACES-like film curve) for every map.
	constexpr float PDFilmSlope = 0.88f;
	constexpr float PDFilmToe = 0.55f;
	constexpr float PDFilmShoulder = 0.26f;
	constexpr float PDFilmBlackClip = 0.f;
	constexpr float PDFilmWhiteClip = 0.04f;
	constexpr float PDToneCurveAmount = 1.f;
	constexpr float PDExpandGamut = 1.f;

	/** Grade values that differ between day and night maps. */
	struct FPDGrade
	{
		float WhiteTemp = 6700.f;
		float Contrast = 1.06f;
		float Saturation = 1.05f;
		float GainR = 1.03f;
		float GainG = 1.0f;
		float GainB = 0.96f;
		// Split tone: cool shadows, warm highlights (for the night grade the shadows lean blue and the highlights warm magenta).
		float ShadowGainR = 0.98f;
		float ShadowGainG = 1.0f;
		float ShadowGainB = 1.03f;
		float HighlightGainR = 1.03f;
		float HighlightGainG = 1.0f;
		float HighlightGainB = 0.96f;
		float ShadowContrast = 1.02f;
		float MidtoneContrast = 1.03f;
		float MidtoneSaturation = 1.04f;
		// Slight lift so deep shadows keep detail.
		float Offset = 0.005f;
	};

	FPDGrade MakeDayGrade()
	{
		return FPDGrade();
	}

	FPDGrade MakeNightGrade()
	{
		FPDGrade Grade;
		Grade.WhiteTemp = 6350.f;
		Grade.Contrast = 1.08f;
		Grade.Saturation = 1.04f;
		Grade.GainR = 0.97f;
		Grade.GainG = 1.0f;
		Grade.GainB = 1.08f;
		Grade.ShadowGainR = 0.94f;
		Grade.ShadowGainG = 1.0f;
		Grade.ShadowGainB = 1.10f;
		Grade.HighlightGainR = 1.05f;
		Grade.HighlightGainG = 0.99f;
		Grade.HighlightGainB = 1.04f;
		Grade.ShadowContrast = 1.03f;
		Grade.MidtoneContrast = 1.04f;
		Grade.MidtoneSaturation = 1.05f;
		Grade.Offset = 0.004f;
		return Grade;
	}
}

void FPDPostProcess::ApplyToWorld(UWorld* World)
{
	if (World == nullptr)
	{
		return;
	}

	const FName TagName(PDPostProcessTag);
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (IsValid(*It) && It->ActorHasTag(TagName))
		{
			return;
		}
	}

	APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	if (Volume == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDPostProcess: could not spawn the grade volume on %s."), *World->GetMapName());
		return;
	}
	Volume->bUnbound = true;
	Volume->Priority = PDPostProcessPriority;
	Volume->BlendWeight = 1.f;
	Volume->Tags.Add(TagName);

	const FString MapName = World->GetMapName();
	const bool bNight = MapName.Contains(TEXT("Night"));
	const FPDGrade Grade = bNight ? MakeNightGrade() : MakeDayGrade();

	FPostProcessSettings& S = Volume->Settings;

	// ---- Tone mapping: filmic film curve with the full sRGB scene gamut expanded into the working color space ----
	S.bOverride_FilmSlope = true;
	S.FilmSlope = PDFilmSlope;
	S.bOverride_FilmToe = true;
	S.FilmToe = PDFilmToe;
	S.bOverride_FilmShoulder = true;
	S.FilmShoulder = PDFilmShoulder;
	S.bOverride_FilmBlackClip = true;
	S.FilmBlackClip = PDFilmBlackClip;
	S.bOverride_FilmWhiteClip = true;
	S.FilmWhiteClip = PDFilmWhiteClip;
	S.bOverride_ToneCurveAmount = true;
	S.ToneCurveAmount = PDToneCurveAmount;
	S.bOverride_ExpandGamut = true;
	S.ExpandGamut = PDExpandGamut;

	// ---- Color grading: global ----
	S.bOverride_WhiteTemp = true;
	S.WhiteTemp = Grade.WhiteTemp;
	S.bOverride_WhiteTint = true;
	S.WhiteTint = 0.f;
	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(Grade.Saturation, Grade.Saturation, Grade.Saturation, 1.0);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(Grade.Contrast, Grade.Contrast, Grade.Contrast, 1.0);
	S.bOverride_ColorGamma = true;
	S.ColorGamma = FVector4(1.0, 1.0, 1.0, 1.0);
	S.bOverride_ColorGain = true;
	S.ColorGain = FVector4(Grade.GainR, Grade.GainG, Grade.GainB, 1.0);
	S.bOverride_ColorOffset = true;
	S.ColorOffset = FVector4(Grade.Offset, Grade.Offset, Grade.Offset, 0.0);

	// ---- Color grading: shadows, midtones, highlights ----
	S.bOverride_ColorSaturationShadows = true;
	S.ColorSaturationShadows = FVector4(0.98, 0.98, 0.98, 1.0);
	S.bOverride_ColorContrastShadows = true;
	S.ColorContrastShadows = FVector4(Grade.ShadowContrast, Grade.ShadowContrast, Grade.ShadowContrast, 1.0);
	S.bOverride_ColorGainShadows = true;
	S.ColorGainShadows = FVector4(Grade.ShadowGainR, Grade.ShadowGainG, Grade.ShadowGainB, 1.0);

	S.bOverride_ColorSaturationMidtones = true;
	S.ColorSaturationMidtones = FVector4(Grade.MidtoneSaturation, Grade.MidtoneSaturation, Grade.MidtoneSaturation, 1.0);
	S.bOverride_ColorContrastMidtones = true;
	S.ColorContrastMidtones = FVector4(Grade.MidtoneContrast, Grade.MidtoneContrast, Grade.MidtoneContrast, 1.0);
	S.bOverride_ColorGainMidtones = true;
	S.ColorGainMidtones = FVector4(1.0, 1.0, 1.0, 1.0);

	S.bOverride_ColorSaturationHighlights = true;
	S.ColorSaturationHighlights = FVector4(1.03, 1.03, 1.03, 1.0);
	S.bOverride_ColorContrastHighlights = true;
	S.ColorContrastHighlights = FVector4(1.01, 1.01, 1.01, 1.0);
	S.bOverride_ColorGainHighlights = true;
	S.ColorGainHighlights = FVector4(Grade.HighlightGainR, Grade.HighlightGainG, Grade.HighlightGainB, 1.0);

	UE_LOG(LogPD, Log, TEXT("PDPostProcess: tone mapping and color grade applied on %s (grade=%s priority=%.0f film=%.2f/%.2f/%.2f clips=%.2f-%.2f gamut=%.2f temp=%.0f contrast=%.2f saturation=%.2f gain=(%.2f,%.2f,%.2f) offset=%.3f)."),
		*MapName, bNight ? TEXT("night") : TEXT("day"), Volume->Priority, PDFilmSlope, PDFilmToe, PDFilmShoulder, PDFilmBlackClip, PDFilmWhiteClip, PDExpandGamut,
		Grade.WhiteTemp, Grade.Contrast, Grade.Saturation, Grade.GainR, Grade.GainG, Grade.GainB, Grade.Offset);
}
