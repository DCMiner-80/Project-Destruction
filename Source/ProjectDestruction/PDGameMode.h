#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "PDGameMode.generated.h"

class APawn;
class AController;
class APlayerController;
class APDCharacter;
class APDHealthPickup;
class UAudioComponent;
enum class EPDAudioCue : uint8;

/** Bot difficulty preset. APDBotAIController scales reaction time, aim spread and damage from it. */
UENUM(BlueprintType)
enum class EPDDifficulty : uint8
{
	Easy = 0,
	Normal = 1,
	Hard = 2
};

/** Match state. Playing runs the clock and bot respawns; Ended freezes the clock and shows the end screen. */
UENUM(BlueprintType)
enum class EPDMatchPhase : uint8
{
	Playing,
	Ended
};

/** Match type: KillTarget (first to the kill target), Survival (endless bot waves until the player dies), HoldZone (stand in the marked zone to score) or Campaign (five missions in one match). */
UENUM(BlueprintType)
enum class EPDGameModeType : uint8
{
	KillTarget = 0,
	Survival = 1,
	HoldZone = 2,
	Campaign = 3
};

/** Menu label of a game mode: "Kill Target", "Survival", "Hold Zone" or "Campaign". */
PROJECTDESTRUCTION_API const TCHAR* PDGetGameModeLabel(EPDGameModeType Type);

/** One bot owned by the game mode: spawn transform, archetype and live pawn (for respawn waves). Plain C++ data. */
struct FPDBotSlot
{
	FTransform Transform = FTransform::Identity;
	int32 Archetype = 0;
	TWeakObjectPtr<APDCharacter> Pawn;
	FTimerHandle RespawnTimer;
	bool bCountedDead = false;
	bool bBoss = false;
};

/** One kill feed line shown by the HUD (newest last, max 6). Plain C++ data. */
struct FPDKillFeedEntry
{
	FString Text;
	float MatchTime = 0.f;
};

/** One floating score popup (for example +250 at a destroyed vehicle). Plain C++ data. */
struct FPDScorePopup
{
	int32 Points = 0;
	FVector Location = FVector::ZeroVector;
	double WorldTime = 0.0;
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
 * Match loop: the match runs until PlayerKills reaches MatchKillTarget (default 20, ?Kills=N).
 * Then the phase becomes Ended, bot respawn timers are cleared and the run is saved to UPDGameSave
 * (best kills, best time, total kills, matches played). RestartMatch starts a fresh match with
 * RequestedBotCount bots and new vehicles.
 *
 * Settings: difficulty, requested bot count and developer mode are loaded from
 * GameUserSettings.ini [PD.Game] in InitGame; URL options ?Difficulty=0|1|2, ?Bots=N and
 * ?DevMode=1 override them for one run only.
 *
 * Developer mode (pause menu row): unlimited ammo and equipment charges for the player, the
 * player cannot die (health component invulnerable) and starts with the M32 Grenade Launcher
 * (weapon id GL_PD_M32). Bots are not affected. The setting is saved and applied to every player
 * pawn by APDPlayerController::CreateAndBindHUD.
 *
 * Bot look: every spawned bot gets the procedural skull-cyborg body (PDBotAppearance::Attach).
 *
 * Tick is always on: it runs the match clock, the 5-second perf report and the test hooks
 * (?WeaponsTest=1, ?VehicleTest=1, ?DevTest=1, ?BotShowcase=1).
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

	/** Number of bots killed by the player this match. */
	UFUNCTION(BlueprintPure, Category = "PD|Game")
	int32 GetPlayerKills() const { return PlayerKills; }

	/** Score this match: kills, destroyed props and vehicles, with a combo multiplier up to x10. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetPlayerScore() const { return PlayerScore; }

	/** Current destruction combo (1..10) while its 3 s window is open, else 0. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetComboCount() const;

	/** Seconds left in the current combo window (0 = no combo, 3 = just started). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	float GetComboTimeRemaining() const;

	/** Lifetime of a score popup in seconds (used by the game mode cleanup and the HUD). */
	static constexpr double ScorePopupLifetime = 1.2;

	/** Recent score popups (max 10, ScorePopupLifetime seconds). The HUD draws them at their world location. */
	const TArray<FPDScorePopup>& GetScorePopups() const { return ScorePopups; }

	/** Match type: KillTarget or Survival. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	EPDGameModeType GetGameModeType() const { return GameModeType; }

	UFUNCTION(BlueprintPure, Category = "PD|Match")
	bool IsSurvival() const { return GameModeType == EPDGameModeType::Survival; }

	UFUNCTION(BlueprintPure, Category = "PD|Match")
	bool IsHoldZone() const { return GameModeType == EPDGameModeType::HoldZone; }

	/** True in Campaign mode: five missions in one match. */
	bool IsCampaign() const { return GameModeType == EPDGameModeType::Campaign; }

	// ---- Kill feed and boss HUD data ----

	/** Recent kill feed lines (newest last, max 6). */
	const TArray<FPDKillFeedEntry>& GetKillFeed() const { return KillFeed; }

	/** Increments on every new kill feed entry, so the HUD knows when to repaint. */
	int32 GetKillFeedSerial() const { return KillFeedSerial; }

	/** Current Campaign mission (1..5), 0 when not in Campaign. */
	int32 GetCampaignMission() const { return CampaignMission; }

	/** Current Campaign objective with progress, for example "ELIMINATE 3 BOTS (1/3)". Empty outside Campaign. */
	FString GetCampaignObjectiveText() const;

	/** True while a Survival boss wave is live. */
	bool IsBossWave() const { return bBossWave; }

	/** Live boss health 0..1, or -1 when no boss is alive. */
	float GetBossHealthPercent() const { return BossHealthPercent; }

	/** Hold-the-zone objective: radius of the zone (cm). */
	static constexpr float HoldZoneRadius = 420.f;

	/** Hold-the-zone objective: world center and radius of the zone, current score and the score that ends the match. */
	FVector GetZoneCenter() const { return ZoneCenter; }
	float GetZoneRadius() const { return HoldZoneRadius; }
	int32 GetZoneScore() const { return FMath::FloorToInt(ZoneScore); }
	int32 GetZoneTargetScore() const;

	/** True when this map load has no URL options: the player controller opens the start screen. */
	bool WantsStartMenu() const { return bStartMenuWanted; }

	/** Current survival wave (0 in kill-target mode). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetSurvivalWave() const { return GameModeType == EPDGameModeType::Survival ? SurvivalWave : 0; }

	/** Best survival wave for the current difficulty. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetBestWave() const;

	/** Best score for the current difficulty. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetBestScore() const;

	/** Adds score for destroyed props / destroyed vehicles with a 3 s combo multiplier (max x10). Destroyed vehicles are reported by DestroyVehicle only, so a blast that kills a vehicle does not score it twice. Location is where the score popup shows. */
	void NotifyDestruction(int32 Props, int32 Vehicles, const FVector& Location);

	/** Damages every intact vehicle within Radius of Origin with linear falloff 1.0 -> 0.25. Returns the number hit. */
	int32 DamageVehiclesInRadius(const FVector& Origin, float Radius, float Damage, AActor* Causer);

	// ---- End-of-match stats (reset by RestartMatch) ----

	/** Player weapon trigger pulls this match (accuracy = hits / shots). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetMatchShotsFired() const { return MatchShotsFired; }

	/** Player bullets that hit a pawn this match. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetMatchShotsHit() const { return MatchShotsHit; }

	/** Shot accuracy in percent (0..100, 0 when no shot was fired). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetAccuracyPercent() const;

	/** Damage the player dealt to bots this match. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	float GetMatchDamageDealt() const { return MatchDamageDealt; }

	/** Damage the player character took this match. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	float GetMatchDamageTaken() const { return MatchDamageTaken; }

	/** Props destroyed by the player this match. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetMatchPropsDestroyed() const { return MatchPropsDestroyed; }

	/** Vehicles destroyed by the player this match. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetMatchVehiclesDestroyed() const { return MatchVehiclesDestroyed; }

	/** Called by the player weapon for every trigger pull. */
	void NotifyPlayerShot();

	/** Called by a player bullet that hit a pawn. */
	void NotifyPlayerShotHit();

	/** Called by the health component when the player damaged a bot. */
	void NotifyPlayerDamageDealt(float Amount);

	/** Called by the health component when the player character was damaged. */
	void NotifyPlayerDamageTaken(float Amount);

	// ---- Match loop ----

	/** Current match phase (Playing or Ended). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	EPDMatchPhase GetMatchPhase() const { return MatchPhase; }

	/** Number of player kills needed to finish the match. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetMatchKillTarget() const { return MatchKillTarget; }

	/** Seconds since the match started; frozen when the match ends. */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	float GetMatchElapsedSeconds() const { return MatchElapsedSeconds; }

	/** Seconds the last finished match took (0 before the first match ends). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	float GetLastMatchTimeSeconds() const { return LastMatchTimeSeconds; }

	/** Ends the current match, then starts a fresh one: new bots, new vehicles, reset clock and kills. Spawns a new player pawn if the player is dead or missing. */
	UFUNCTION(BlueprintCallable, Category = "PD|Match")
	void RestartMatch();

	// ---- Saved stats (UPDGameSave) ----

	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetBestKills() const;

	UFUNCTION(BlueprintPure, Category = "PD|Match")
	float GetBestTimeSeconds() const;

	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetTotalKills() const { return TotalKills; }

	UFUNCTION(BlueprintPure, Category = "PD|Match")
	int32 GetMatchesPlayed() const { return MatchesPlayed; }

	/** True when the last finished match set a new best (kills or time). */
	UFUNCTION(BlueprintPure, Category = "PD|Match")
	bool WasNewBest() const { return bNewBest; }

	// ---- Settings ----

	UFUNCTION(BlueprintPure, Category = "PD|Settings")
	EPDDifficulty GetDifficulty() const { return Difficulty; }

	/** Sets bot difficulty, saves it to GameUserSettings.ini [PD.Game] Difficulty and logs it. Bots read it at their next burst. */
	UFUNCTION(BlueprintCallable, Category = "PD|Settings")
	void SetDifficulty(EPDDifficulty NewDifficulty);

	UFUNCTION(BlueprintPure, Category = "PD|Settings")
	int32 GetRequestedBotCount() const { return RequestedBotCount; }

	/** Sets the match type for the next match or restart, saves it to GameUserSettings.ini [PD.Game] GameMode and logs it. */
	UFUNCTION(BlueprintCallable, Category = "PD|Settings")
	void SetGameModeType(EPDGameModeType NewType);

	/** Fills the stats page lines: totals, bests per difficulty, best score, destroyed props and vehicles. */
	void GetStatsLines(TArray<FString>& OutLines) const;

	/** Sets the bot count used by the next match or restart (1..8), saves it to GameUserSettings.ini [PD.Game] BotCount and logs it. */
	UFUNCTION(BlueprintCallable, Category = "PD|Settings")
	void SetRequestedBotCount(int32 NewCount);

	// ---- Developer mode ----

	/** True when Developer Mode is on: unlimited ammo and equipment, no death and the M32 Grenade Launcher as start weapon. */
	UFUNCTION(BlueprintPure, Category = "PD|Settings")
	bool IsDeveloperMode() const { return bDeveloperMode; }

	/** Turns Developer Mode on or off, saves it to GameUserSettings.ini [PD.Game] DeveloperMode, applies it to the current player and logs it. */
	UFUNCTION(BlueprintCallable, Category = "PD|Settings")
	void SetDeveloperMode(bool bNewEnabled);

	// ---- Start weapon and unlocks ----

	/** Number of unlocked weapons: catalog slots 0-2 are free, each later slot unlocks every 20 total kills. */
	UFUNCTION(BlueprintPure, Category = "PD|Unlock")
	int32 GetUnlockedWeaponCount() const;

	/** Total kills needed to unlock the weapon in catalog slot WeaponIndex (0 for slots 0-2). */
	UFUNCTION(BlueprintPure, Category = "PD|Unlock")
	int32 GetWeaponUnlockKills(int32 WeaponIndex) const;

	/** Chosen start weapon slot (0-based, clamped to the unlocked weapons). */
	UFUNCTION(BlueprintPure, Category = "PD|Unlock")
	int32 GetStartWeaponIndex() const { return SelectedStartWeapon; }

	/** Picks the start weapon (clamped and wrapped inside the unlocked weapons), saves it to [PD.Game] StartWeapon and equips it now. */
	UFUNCTION(BlueprintCallable, Category = "PD|Unlock")
	void SetStartWeaponIndex(int32 NewIndex);

	/** Equips the chosen start weapon on the player (does nothing in Developer Mode, which keeps the M32). */
	void ApplyStartWeaponToPlayer();

	/** Resets the saved game settings (mode, difficulty, bots, developer mode, start weapon) to their defaults and saves them. */
	void ResetGameSettings();

	/** Applies the current Developer Mode to the player character (invulnerable, infinite ammo, infinite equipment charges). When on: heals and equips the M32 Grenade Launcher (infinite ammo fills every magazine and reserve). While driving it applies to the hidden driver character. Safe with no player. */
	UFUNCTION(BlueprintCallable, Category = "PD|Settings")
	void ApplyDeveloperModeToPlayer();

	/** Cooldown between two MOAB air-support calls in seconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0"))
	float MOABCooldown = 30.f;

	/** Seconds after a bot dies until its slot respawns at the same transform with the same archetype. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Game", meta = (ClampMin = "0.0"))
	float BotRespawnDelay = 8.f;

	/** Player kills needed to finish the match. Map URL option ?Kills=N overrides it for one run. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Match", meta = (ClampMin = "1", ClampMax = "999"))
	int32 MatchKillTarget = 20;

	/** Map URL option ?MOAB=<seconds>: calls a MOAB on the player that many seconds after StartPlay (0 = off). Test hook. */
	float MOABTestDelay = 0.f;

	/** Map URL option ?WeaponsTest=1: fires through every weapon slot from GameMode Tick. Test hook. */
	bool bWeaponsTestEnabled = false;

	/** Map URL option ?AutoQuit=<seconds>: quits the game that many seconds after StartPlay (0 = off). Test hook. */
	float AutoQuitDelay = 0.f;

	/** Map URL option ?StickyTest=1: throws a sticky mine at the first bot 4 s after StartPlay. Test hook. */
	bool bStickyTestEnabled = false;

	/** Map URL option ?KillTest=1: kills one bot for the player 2 s after StartPlay, to end a short match. Test hook. */
	bool bKillTestEnabled = false;

	/** Map URL option ?VehicleTest=1: runs APDVehicle::TickSelfTest once after StartPlay. Test hook. */
	bool bVehicleTestEnabled = false;

	/** Map URL option ?DevTest=1: runs the developer mode self-test (M32 equipped, damage ignored, ammo held, off restores normal). Test hook. */
	bool bDevTestEnabled = false;

	/** Map URL option ?BotShowcase=1: spawns a lineup of showcase bots in front of the player, saves two screenshots, then removes the bots again. Test hook. */
	bool bBotShowcaseEnabled = false;

	/** Map URL option ?RestartTest=1: calls RestartMatch 2 s after StartPlay and logs whether the saved bot count was used. Test hook. */
	bool bRestartTestEnabled = false;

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

	/** Spawns one bot (deferred spawn, AI controller, greybox body, archetype, death binding). Also used by the vehicle self-test. bGiveSpawnProtection makes the bot invulnerable for 0.5 s after spawn (slot bots). */
	APDCharacter* SpawnBotAtTransform(const FTransform& SpawnTransform, int32 ArchetypeIndex, bool bGiveSpawnProtection = false);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> SpawnedBots;

	/** Parallel to SpawnedBots; never shrinks while the map runs, so captured slot indices stay valid. */
	TArray<FPDBotSlot> BotSlots;

	/** Bot death callback. OnDeath passes only the killer: a bot killed by another bot does not count as a player kill. */
	UFUNCTION()
	void HandleBotDied(AActor* Killer);

	/** Counts dead bots (kill, ammo refill) when bCountForPlayer is true and schedules one respawn timer per dead slot while the match is Playing. */
	void ProcessDeadBots(bool bCountForPlayer = true);

	/** The player character: the possessed pawn, or the hidden driver while the player drives or flies a vehicle. Null when the player has no character. */
	APDCharacter* GetPlayerCharacter() const;

	/** Respawns the bot of one slot after its death timer expired. Does nothing after the match ended. */
	void RespawnBotSlot(int32 SlotIndex);

	/** ?StickyTest=1: throws one sticky mine with lead at the first alive bot. */
	void RunStickyTest();

	/** 5-second frame time report (Verbose, tag PDPerf). */
	void UpdatePerfStats(float DeltaSeconds);

	/** ?WeaponsTest=1 state machine: selects every slot, fires a 0.18 s burst, moves on. */
	void UpdateWeaponsTest(float DeltaSeconds);

	/** ?VehicleTest=1: drives the scripted vehicle self-test after a 1 s delay. */
	void UpdateVehicleTest(float DeltaSeconds);

	/** Shared developer mode setter; bSave writes GameUserSettings.ini (URL options and the self-test pass false). */
	void ApplyDeveloperModeSetting(bool bNewEnabled, bool bSave);

	/** Hold-the-zone: adds 5 points per second while the player stands in the zone and ends the match at the target score. */
	void UpdateHoldZone(float DeltaSeconds);

	/** Picks the zone center for the current map (a bot start on the floor, else the player start) and logs it. */
	void PickZoneCenter();

	/** Starts the looping procedural open-air noise wave on every map. */
	void StartAmbientNoise();

	/** Starts the looping night background wave on night maps (map name contains "Night"). */
	void StartNightAmbient();

	/** ?DevTest=1 state machine: enable (checks the M32 Grenade Launcher), take 500 damage, fire slot 0 for 1.6 s, disable, take 10 damage. Logs SELFTEST PASS or FAIL. */
	void UpdateDevTest(float DeltaSeconds);

	/** ?BotShowcase=1: spawns the showcase lineup, saves a lineup screenshot and a close-up screenshot, then removes the bots. */
	void UpdateBotShowcase(float DeltaSeconds);

	/** ?UITest=1: opens the pause menu, the stats page and the end screen one after the other and saves a UI screenshot for each (Saved/Screenshots/PDUI*.png). */
	void UpdateUITest(float DeltaSeconds);

	/** Spawns one showcase bot per archetype in front of the player, facing it. No AI controller. Returns the count. */
	int32 SpawnBotShowcase();

	/** Destroys all showcase bots and clears the list. */
	void DestroyShowcaseBots();

	/** Starts the next survival wave: one more bot than the last wave (max 8), shifted archetypes and spawn points out of the player's sight. */
	void StartNextSurvivalWave();

	/** Adds a floating score popup at Location (keeps at most 10). */
	void AddScorePopup(int32 Points, const FVector& Location);

	/** Adds one kill feed line (newest last, keeps at most 6) and bumps the serial. */
	void AddKillFeed(const FString& Text);

	/** Campaign: starts mission NewMission (1..5), resets the mission progress and spawns the boss on mission 5. */
	void StartCampaignMission(int32 NewMission);

	/** Campaign: checks the current mission progress, logs the completion and advances after a short delay. */
	void UpdateCampaign(float DeltaSeconds);

	/** Spawns one boss bot (4x health, bigger body, boss slot), binds it as the active boss and returns it. */
	APDCharacter* SpawnBossAtTransform(const FTransform& SpawnTransform);

	/** Spawns a health pickup at Location and keeps at most 6 alive (the oldest one is removed). */
	void SpawnHealthPickup(const FVector& Location);

	/** Picks a random "Bot" start the player cannot see, facing the player; returns Fallback (without the random start offset) when the map has no bot starts. */
	FTransform PickBotSpawnTransform(const FVector& Fallback);

	/** True when something blocks the line from the player camera to the point (also true when there is no player). */
	bool IsLocationHiddenFromPlayer(const FVector& Location) const;

	/** Plays a 2D alert cue on the player character (safe with no player). */
	void PlayPlayerCue2D(EPDAudioCue Cue) const;

	/** ?ReviewTest=1: checks that Restart from the pause menu closes everything, a destroyed vehicle scores 250 once, and key rebinding works. Logs PDReview: SELFTEST PASS/FAIL. */
	void UpdateReviewTest(float DeltaSeconds);

	/** ?MapTest=1: selects Manhattan Night in the pause menu Map row at 2.5 s and restarts, to check the map load path. */
	void UpdateMapTest(float DeltaSeconds);

	/** Difficulty index 0..2 of the current Difficulty setting. */
	int32 GetDifficultySlot() const { return FMath::Clamp(static_cast<int32>(Difficulty), 0, 2); }

	/** Finishes the match (Ended), clears bot respawn timers, updates and saves stats, logs the result. */
	void EndMatch();

	/** Loads the saved stats from the save slot. */
	void LoadStats();

	/** Writes the cached stats to the save slot "PDGameSave". */
	void SaveStats() const;

	/** World time of the last accepted MOAB request (-1000 = never). */
	float LastMOABTime = -1000.f;

	/** Bots killed by the player this match. */
	int32 PlayerKills = 0;

	// Match state.
	EPDMatchPhase MatchPhase = EPDMatchPhase::Playing;
	float MatchElapsedSeconds = 0.f;
	float LastMatchTimeSeconds = 0.f;
	bool bNewBest = false;

	// Settings (persisted in GameUserSettings.ini [PD.Game]).
	EPDDifficulty Difficulty = EPDDifficulty::Normal;
	int32 RequestedBotCount = 4;
	bool bDeveloperMode = false;
	EPDGameModeType GameModeType = EPDGameModeType::KillTarget;
	int32 SelectedStartWeapon = 0;

	// Start menu (no URL options on this map load) and night background sound.
	bool bStartMenuWanted = false;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbientAudio;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbientAirAudio;

	// Hold-the-zone objective state.
	FVector ZoneCenter = FVector::ZeroVector;
	float ZoneScore = 0.f;
	bool bWasInZone = false;

	// Match type state.
	int32 SurvivalWave = 1;
	bool bSurvivalWavePending = false;
	FTimerHandle SurvivalWaveTimer;

	// Kill feed (newest last, max 6 entries; the serial bumps on every new entry).
	TArray<FPDKillFeedEntry> KillFeed;
	int32 KillFeedSerial = 0;
	bool bWasPlayerDead = false;

	// Campaign state (five missions in one match).
	static constexpr int32 CampaignMissionCount = 5;
	int32 CampaignMission = 0;
	float CampaignAdvanceTimer = 0.f;
	bool bCampaignMissionDone = false;
	int32 CampaignKillsStart = 0;
	int32 CampaignPropsStart = 0;
	float CampaignZoneSeconds = 0.f;
	bool bCampaignBossDefeated = false;

	// Survival boss state.
	bool bBossWave = false;
	float BossHealthPercent = -1.f;
	TWeakObjectPtr<APDCharacter> ActiveBoss;

	// Score and destruction combo (3 s window, multiplier 1..10).
	int32 PlayerScore = 0;
	int32 DestructionCombo = 0;
	double ComboLastTime = -1000.0;

	// Floating score popups and per-match stats (shown on the end screen).
	TArray<FPDScorePopup> ScorePopups;
	int32 MatchShotsFired = 0;
	int32 MatchShotsHit = 0;
	float MatchDamageDealt = 0.f;
	float MatchDamageTaken = 0.f;
	int32 MatchPropsDestroyed = 0;
	int32 MatchVehiclesDestroyed = 0;

	// Health pickups dropped by dead bots.
	TArray<TWeakObjectPtr<APDHealthPickup>> ActivePickups;

	// "Bot" PlayerStart transforms used for random spawns (out-of-sight respawns and survival waves).
	TArray<FTransform> BotSpawnPool;

	// ?ReviewTest=1 state.
	bool bReviewTestEnabled = false;
	float ReviewTestTime = 0.f;
	int32 ReviewTestPhase = 0;
	int32 ReviewScoreBefore = 0;
	int32 ReviewVehiclesBefore = 0;
	bool bReviewMenuOk = false;
	bool bReviewScoreOk = false;
	bool bReviewRebindOk = false;
	bool bReviewControlsOk = false;

	// ?MapTest=1 state.
	bool bMapTestEnabled = false;
	bool bMapTestDone = false;
	float MapTestTime = 0.f;

	// Cached save data (UPDGameSave).
	int32 BestKillsByDifficulty[3] = { 0, 0, 0 };
	float BestTimeByDifficulty[3] = { 0.f, 0.f, 0.f };
	int32 BestWaveByDifficulty[3] = { 0, 0, 0 };
	int32 BestScoreByDifficulty[3] = { 0, 0, 0 };
	int32 TotalKills = 0;
	int32 MatchesPlayed = 0;
	int32 PropsDestroyedTotal = 0;
	int32 VehiclesDestroyedTotal = 0;
	int32 TotalScore = 0;
	int32 TotalDamageTaken = 0;

	// ?VehicleTest=1 state.
	float VehicleTestTime = 0.f;
	bool bVehicleTestDone = false;
	TWeakObjectPtr<APDCharacter> VehicleTestCharacter;

	// ?DevTest=1 state.
	float DevTestTime = 0.f;
	int32 DevTestPhase = 0;
	int32 DevTestMagazine = 0;
	bool bDevTestDamageBlocked = false;
	bool bDevTestAmmoHeld = false;
	bool bDevTestGrenadeLauncher = false;

	// ?BotShowcase=1 state.
	float BotShowcaseTime = 0.f;
	int32 BotShowcasePhase = 0;

	// ?UITest=1 hook state: HUD, pause menu, stats page and end screen screenshots.
	bool bUITestEnabled = false;
	float UITestTime = 0.f;
	int32 UITestPhase = 0;
	TArray<TWeakObjectPtr<APDCharacter>> ShowcaseBots;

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
