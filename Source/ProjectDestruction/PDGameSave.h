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

	/** Best kill-target match per difficulty (0 Easy, 1 Normal, 2 Hard). */
	UPROPERTY()
	int32 BestKillsByDifficulty[3] = { 0, 0, 0 };

	/** Best time per difficulty for the best kill-target match. */
	UPROPERTY()
	float BestTimeByDifficulty[3] = { 0.f, 0.f, 0.f };

	/** Best survival wave per difficulty. */
	UPROPERTY()
	int32 BestWaveByDifficulty[3] = { 0, 0, 0 };

	/** Best score (kills, destroyed props and vehicles) per difficulty. */
	UPROPERTY()
	int32 BestScoreByDifficulty[3] = { 0, 0, 0 };

	/** Props destroyed by the player in all matches. */
	UPROPERTY()
	int32 PropsDestroyed = 0;

	/** Vehicles destroyed by the player in all matches. */
	UPROPERTY()
	int32 VehiclesDestroyed = 0;

	/** Score of all finished matches together. */
	UPROPERTY()
	int32 TotalScore = 0;

	/** Damage the player took in all finished matches together (rounded to whole points). */
	UPROPERTY()
	int32 TotalDamageTaken = 0;
};
