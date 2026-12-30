#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "PDGameMode.generated.h"

class APawn;
class AController;
class APlayerController;
class APDCharacter;

/** One bot owned by the game mode: spawn transform, archetype and live pawn (for respawn waves). Plain C++ data. */
struct FPDBotSlot
{
	FTransform Transform = FTransform::Identity;
	int32 Archetype = 0;
	TWeakObjectPtr<APDCharacter> Pawn;
	FTimerHandle RespawnTimer;
	bool bCountedDead = false;
};

/**
 * Greybox arena game mode.
 * Default pawn is APDCharacter, player controller is APDPlayerController.
 * On StartPlay it spawns strafing TTK bots (BotClass). On a battle map the bots spawn at the
 * PlayerStart actors tagged "Bot" and the player uses the untagged PlayerStart. Maps without
 * "Bot" starts (firing range) keep the old fan around the first PlayerStart.
 *
 * Bot waves: every bot spawned here is tracked in a slot (transform + archetype). When a bot dies
 * the player gets a kill, full reserve ammo, and the slot respawns at the same transform after
 * BotRespawnDelay seconds with the same archetype (index % 4: Rifle, SMG, LMG, Sniper).
 *
 * Tick is always on: it runs the 5-second perf report and the optional ?WeaponsTest=1 hook.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APDGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	virtual void StartPlay() override;

	virtual void Tick(float DeltaSeconds) override;

	/** Player spawns at the first PlayerStart NOT tagged "Bot"; tagged starts are reserved for bots. */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** Spawns one drivable ground vehicle and one flyable plane near the player start. */
	void SpawnVehicles();

	/** Spawns TestBotCount bots of BotClass with APDBotAIController. Does nothing if BotClass is null. */
	UFUNCTION(BlueprintCallable, Category = "PD|Game")
	void SpawnTestBots();

	/** Destroys the controller's current pawn and spawns a new one at a PlayerStart. */
	void RespawnPlayer(APlayerController* PlayerController);

	/** Calls a bomber that drops one MOAB on the ground point the caller looks at. Returns false while on cooldown or when the caller is dead. */
	UFUNCTION(BlueprintCallable, Category = "PD|Game")
	bool RequestMOAB(APDCharacter* Caller);

	/** Seconds until RequestMOAB is ready again (0 = ready). */
	UFUNCTION(BlueprintPure, Category = "PD|Game")
	float GetMOABCooldownRemaining() const;

	/** Number of bots killed by the player this session. */
	UFUNCTION(BlueprintPure, Category = "PD|Game")
	int32 GetPlayerKills() const { return PlayerKills; }

	/** Cooldown between two MOAB air-support calls in seconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0"))
	float MOABCooldown = 30.f;

	/** Seconds after a bot dies until its slot respawns at the same transform with the same archetype. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0"))
	float BotRespawnDelay = 8.f;

	/** Map URL option ?MOAB=<seconds>: calls a MOAB on the player that many seconds after StartPlay (0 = off). Test hook. */
	float MOABTestDelay = 0.f;

	/** Map URL option ?WeaponsTest=1: fires through every weapon slot from GameMode Tick. Test hook. */
	bool bWeaponsTestEnabled = false;

	/** Map URL option ?AutoQuit=<seconds>: quits the game that many seconds after StartPlay (0 = off). Test hook. */
	float AutoQuitDelay = 0.f;

	/** Map URL option ?StickyTest=1: throws a sticky mine at the first bot 4 s after StartPlay. Test hook. */
	bool bStickyTestEnabled = false;

	/** Bot pawn class (Blueprint subclass of APDCharacter with a mesh and bot tuning). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game")
	TSubclassOf<APDCharacter> BotClass;

	/** Controller class for spawned test bots. Use a Blueprint subclass of APDBotAIController with a Behavior Tree asset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game")
	TSubclassOf<AController> BotAIControllerClass;

	/** Number of bots spawned on StartPlay. Tagged "Bot" starts are used first, then cycled. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0", ClampMax = "16"))
	int32 TestBotCount = 4;

	/** Horizontal distance from the PlayerStart to each bot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0"))
	float BotSpawnRadius = 900.f;

	/** Total fan angle in degrees, centered on the PlayerStart +X axis. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float BotSpawnAngleSpread = 120.f;

	/** Extra height above the PlayerStart so bots drop onto the floor. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0"))
	float BotSpawnZOffset = 100.f;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> SpawnedBots;

	/** Parallel to SpawnedBots; never shrinks while the map runs, so captured slot indices stay valid. */
	TArray<FPDBotSlot> BotSlots;


	/** Bot death callback. OnDeath passes only the killer, so all dead-and-uncounted slots are processed. */
	UFUNCTION()
	void HandleBotDied(AActor* Killer);

	/** Counts dead bots (kill, ammo refill) and schedules one respawn timer per dead slot. */
	void ProcessDeadBots();

	/** Spawns one bot (deferred spawn, AI controller, greybox body, archetype, death binding). */
	APDCharacter* SpawnBotAtTransform(const FTransform& SpawnTransform, int32 ArchetypeIndex);

	/** Respawns the bot of one slot after its death timer expired. */
	void RespawnBotSlot(int32 SlotIndex);

	/** ?StickyTest=1: throws one sticky mine with lead at the first alive bot. */
	void RunStickyTest();

	/** 5-second frame time report (Verbose, tag PDPerf). */
	void UpdatePerfStats(float DeltaSeconds);

	/** ?WeaponsTest=1 state machine: selects every slot, fires a 0.18 s burst, moves on. */
	void UpdateWeaponsTest(float DeltaSeconds);

	/** World time of the last accepted MOAB request (-1000 = never). */
	float LastMOABTime = -1000.f;

	/** Bots killed by the player this session. */
	int32 PlayerKills = 0;

	// Perf window accumulators (reported every 5 s).
	int32 PerfFrames = 0;
	float PerfTime = 0.f;
	float PerfMaxFrame = 0.f;
	float PerfMinFrame = 1.f;

	// MOAB test hook: repeating 1 s timer that retries while the player is dead.
	FTimerHandle MOABTestHandle;
	bool bMOABTestRequested = false;
	int32 MOABTestAttempts = 0;

	// WeaponsTest state machine: phase 0 = select + start fire, 1 = firing, 2 = wait, 3 = done.
	bool bWeaponsTestActive = false;
	int32 WeaponsTestSlot = 0;
	int32 WeaponsTestPhase = 0;
	float WeaponsTestTimer = 0.f;
};
