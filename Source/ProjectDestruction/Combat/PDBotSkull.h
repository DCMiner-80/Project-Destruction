#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInstanceDynamic;
class USceneComponent;

/**
 * Pointers to the animated parts of the procedural cybernetic skull head of a bot.
 * Plain C++ data, not reflected.
 */
struct FPDBotSkullParts
{
	/** Head pivot at the neck top (relative location (0, 0, 50) in bot capsule space). Rotate it for a head sway. */
	USceneComponent* HeadRoot = nullptr;

	/** Lower jaw pivot near the ears (local (0, 0, 10) under HeadRoot). Rotate it for a jaw motion. May be null. */
	USceneComponent* Jaw = nullptr;

	/** Additive amber eye material shared by both eyeballs. The appearance component pulses its Brightness. */
	UMaterialInstanceDynamic* EyeGlow = nullptr;
};

/**
 * Builds the skull-cyborg head of a bot from engine basic shapes (cube, sphere, cylinder):
 * aged ivory skull, glowing amber eyes in dark sockets with brass rings, black pupils, upper and
 * lower teeth rows, a forehead brass gear, a dark metal cap with pipes and ribbed bronze/brass
 * hoses that run from the head to the shoulders, plus round brass hose ports on the cheeks.
 *
 * All parts are attached under a new scene component HeadRoot (child of Parent). HeadRoot-local
 * origin is the jaw bottom: the head spans Z 0..47 (pipes to ~53), the eyes sit at Z ~25 and +X is the face side.
 * Hoses end near local Z -10 at |Y| 22..29 (world Z ~ +40) where the torso shoulders are.
 *
 * ArchetypeIndex 0..3 keeps the same core look: 2 uses a slightly heavier lower jaw plate and 3
 * slightly larger eye rings. A different eye glow tint per archetype is set on the eye material.
 * Every component is owned by Owner and is visual only (no collision, no navigation influence).
 */
namespace PDBotSkull
{
	FPDBotSkullParts Build(AActor* Owner, USceneComponent* Parent, int32 ArchetypeIndex);
}
