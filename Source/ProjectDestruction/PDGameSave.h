#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PDGameSave.generated.h"

/**
 * Saved player stats for Project Destruction.
 * Slot "PDGameSave", user index 0. Loaded on StartPlay and updated when a match ends.
 */
UCLASS()
class PROJECTDESTRUCTION_API UPDGameSave : public USaveGame
{
	GENERATED_BODY()

public:
	/** Most kills the player reached in one match. */
	UPROPERTY()
	int32 BestKills = 0;

	/** Fastest time (seconds) to reach BestKills; 0 when no match has ended yet. */
	UPROPERTY()
	float BestTimeSeconds = 0.f;

	/** Kills in all finished matches together. */
	UPROPERTY()
	int32 TotalKills = 0;

	/** Number of finished matches. */
	UPROPERTY()
	int32 MatchesPlayed = 0;
};
