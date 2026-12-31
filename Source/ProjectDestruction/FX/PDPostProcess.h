#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Global tone mapping and color grading for every map.
 * One unbound PostProcessVolume with high priority is spawned at runtime (no map asset change):
 * day maps get a warm grade, night maps get a cool grade. Bloom, AO, vignette, film grain and
 * exposure from the map PostProcessVolume stay active because this volume does not override them.
 */
namespace FPDPostProcess
{
	/** Spawns the unbound PDPostProcess volume on World (once per world) and logs one line. */
	void ApplyToWorld(UWorld* World);
}
