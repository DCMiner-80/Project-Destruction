#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/**
 * Procedural body of the skull-cyborg bot: pelvis, torso core, chest plates with brass ring
 * ports, crossing straps, ribbed hoses, neck, olive shoulders with gunmetal plates, arms,
 * legs, boots and a backpack with brass tanks.
 *
 * Coordinates: bot capsule centre at (0,0,0), +X forward, +Y right, +Z up. Feet bottom at
 * Z=-88, neck top at Z=+50. The skull head is built separately above Z=+50 (PDBotSkull).
 */
namespace PDBotBody
{
	/** Builds the body parts under Parent (the bot visual root). ArchetypeIndex 0..3 adds one small accent. */
	void Build(AActor* Owner, USceneComponent* Parent, int32 ArchetypeIndex);
}
