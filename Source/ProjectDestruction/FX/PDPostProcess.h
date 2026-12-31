#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Global tone mapping, color grading and lens effects for every map.
 * One unbound PostProcessVolume with high priority is spawned at runtime (no map asset change):
 * day maps get a warm grade, night maps get a cool grade. It is the only post-process source in
 * game maps (the map generators create no PostProcessVolume), and it logs one line per section.
 */
namespace FPDPostProcess
{
	/** Spawns the unbound PDPostProcess volume on World (once per world) and logs the applied values. */
	void ApplyToWorld(UWorld* World);
}
