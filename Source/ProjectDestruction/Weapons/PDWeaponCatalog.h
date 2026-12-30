#pragma once

#include "CoreMinimal.h"
#include "Weapons/PDWeaponTypes.h"

/**
 * Default weapon loadout data for Project Destruction (17 weapons).
 * Kept separate from UPDWeaponComponent so the weapon logic does not carry the catalog.
 */
namespace PDWeaponCatalog
{
	/** Number of entries BuildDefaultLoadout writes. */
	PROJECTDESTRUCTION_API int32 GetWeaponCount();

	/**
	 * Fills OutWeapons (Reset + Reserve) with the full default loadout in fixed slot order.
	 * Slot 0 is always AR_PD_Default (AI bots fire slot 0). Slots 0-4 keep the original tuning.
	 */
	PROJECTDESTRUCTION_API void BuildDefaultLoadout(TArray<FPDWeaponConfig>& OutWeapons);
}
