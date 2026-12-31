#include "PDGameMode.h"

#include "Air/PDAirSupport.h"
#include "Audio/PDAudioManagerComponent.h"
#include "Combat/PDBotAppearance.h"
#include "Combat/PDBotAIController.h"
#include "Combat/PDEquipmentComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Combat/PDHealthPickup.h"
#include "Combat/PDThrowable.h"
#include "Components/AudioComponent.h"
#include "PDCoreTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FX/PDPostProcess.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Math/RotationMatrix.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Movement/PDCharacter.h"
#include "PDGameSave.h"
#include "PDPlayerController.h"
#include "ProjectDestruction.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"
#include "UnrealClient.h"
#include "Vehicles/PDVehicle.h"
#include "Weapons/PDWeaponCatalog.h"
#include "Weapons/PDWeaponComponent.h"

const TCHAR* PDGetGameModeLabel(EPDGameModeType Type)
{
	switch (Type)
	{
	case EPDGameModeType::Survival: return TEXT("Survival");
	case EPDGameModeType::HoldZone: return TEXT("Hold Zone");
	case EPDGameModeType::Campaign: return TEXT("Campaign");
	default: return TEXT("Kill Target");
	}
}

namespace
{
	// PlayerStart actors with this tag are bot spawn points on a battle map.
	const TCHAR* const PDBotSpawnTagName = TEXT("Bot");

	// Extra bots beyond the number of bot starts fan out sideways by this step (cm) so they do not stack.
	constexpr float PDBotExtraSpawnSpacing = 120.f;

	// Number of combat profiles in APDBotAIController::ConfigureArchetype (Rifle, SMG, LMG, Sniper, Rusher).
	constexpr int32 PDBotArchetypeCount = 5;

	// Save slot and GameUserSettings.ini [PD.Game] keys for stats and settings.
	const TCHAR* const PDGameSaveSlotName = TEXT("PDGameSave");
	const TCHAR* const PDGameSettingsSection = TEXT("PD.Game");
	const TCHAR* const PDBotCountKey = TEXT("BotCount");
	const TCHAR* const PDDifficultyKey = TEXT("Difficulty");
	const TCHAR* const PDDeveloperModeKey = TEXT("DeveloperMode");
	const TCHAR* const PDGameModeKey = TEXT("GameMode");
	const TCHAR* const PDStartWeaponKey = TEXT("StartWeapon");

	// Hold-the-zone objective: score target and points per second inside the zone.
	constexpr int32 PDZoneTargetScore = 150;
	constexpr float PDZoneScorePerSecond = 5.f;

	// Night background loop asset (Tools/pd_audio.py -> SW_AmbientNight, looping SoundWave).
	const TCHAR* const PDAmbientNightAsset = TEXT("/Game/PD/Audio/SW_AmbientNight.SW_AmbientNight");

	// Open-air noise loop asset played on every map (Tools/pd_audio.py -> SW_AmbientAir, looping SoundWave).
	const TCHAR* const PDAmbientAirAsset = TEXT("/Game/PD/Audio/SW_AmbientAir.SW_AmbientAir");
	constexpr float PDAmbientAirVolume = 0.22f;
	constexpr float PDAmbientNightVolume = 0.35f;

	/** Mode name for logs. */
	const TCHAR* PDGameModeLogName(EPDGameModeType Type)
	{
		switch (Type)
		{
		case EPDGameModeType::Survival: return TEXT("survival");
		case EPDGameModeType::HoldZone: return TEXT("holdzone");
		case EPDGameModeType::Campaign: return TEXT("campaign");
		default: return TEXT("killtarget");
		}
	}

	/** Short bot name for the kill feed. */
	const TCHAR* PDBotFeedName(int32 Archetype)
	{
		switch (Archetype)
		{
		case 0: return TEXT("RIFLE BOT");
		case 1: return TEXT("SMG BOT");
		case 2: return TEXT("LMG BOT");
		case 3: return TEXT("SNIPER BOT");
		case 4: return TEXT("RUSHER");
		default: return TEXT("BOT");
		}
	}

	// Spawn safety, pickups, score popups and survival scaling.
	constexpr float PDSpawnProtectionSeconds = 0.5f;
	constexpr int32 PDMaxScorePopups = 10;
	constexpr int32 PDMaxHealthPickups = 6;
	constexpr int32 PDMaxSurvivalBots = 8;
	constexpr float PDMinHiddenSpawnDistance = 700.f;

	// Weapon id of the six-shot grenade launcher (catalog slot 16). Developer Mode starts the player with it.
	const TCHAR* const PDDevGrenadeLauncherId = TEXT("GL_PD_M32");
	constexpr int32 PDMinRequestedBots = 1;
	constexpr int32 PDMaxRequestedBots = 8;

	// Boss tuning: 4x health and a bigger body. Used by the Survival boss wave and the Campaign boss.
	constexpr float PDBossHealthMultiplier = 4.f;
	constexpr float PDBossBodyScale = 1.25f;
	constexpr int32 PDBossArchetype = 2;
	constexpr int32 PDSurvivalBossWaveInterval = 5;

	// Campaign: missions and their targets.
	constexpr int32 PDCampaignKillsMission1 = 3;
	constexpr int32 PDCampaignPropsMission2 = 6;
	constexpr float PDCampaignHoldSecondsMission3 = 10.f;
	constexpr int32 PDCampaignKillsMission4 = 5;
	constexpr float PDCampaignAdvanceDelay = 1.5f;
}

APDGameMode::APDGameMode()
{
	// Tick is always on: match clock, 5-second PDPerf report and the test hooks run from here.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	DefaultPawnClass = APDCharacter::StaticClass();
	PlayerControllerClass = APDPlayerController::StaticClass();
	BotAIControllerClass = APDBotAIController::StaticClass();

	// Blueprint subclasses generated under /Game/PD/Blueprints. The C++ classes work if they are missing.
	static ConstructorHelpers::FClassFinder<APDCharacter> PlayerBlueprint(TEXT("/Game/PD/Blueprints/BP_PDPlayer.BP_PDPlayer_C"));
	if (PlayerBlueprint.Succeeded())
	{
		DefaultPawnClass = PlayerBlueprint.Class;
	}

	static ConstructorHelpers::FClassFinder<APDCharacter> BotBlueprint(TEXT("/Game/PD/Blueprints/BP_PDBot.BP_PDBot_C"));
	if (BotBlueprint.Succeeded())
	{
		BotClass = BotBlueprint.Class;
	}
}

void APDGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// Fresh match state for this map load.
	MatchPhase = EPDMatchPhase::Playing;
	MatchElapsedSeconds = 0.f;
	LastMatchTimeSeconds = 0.f;
	bNewBest = false;
	PlayerKills = 0;
	PlayerScore = 0;
	DestructionCombo = 0;
	ComboLastTime = -1000.0;
	SurvivalWave = 1;
	bSurvivalWavePending = false;
	ZoneScore = 0.f;
	bWasInZone = false;
	ScorePopups.Reset();
	ActivePickups.Reset();
	BotSpawnPool.Reset();
	MatchShotsFired = 0;
	MatchShotsHit = 0;
	MatchDamageDealt = 0.f;
	MatchDamageTaken = 0.f;
	MatchPropsDestroyed = 0;
	MatchVehiclesDestroyed = 0;
	KillFeed.Reset();
	KillFeedSerial = 0;
	bWasPlayerDead = false;
	CampaignMission = 0;
	CampaignAdvanceTimer = 0.f;
	bCampaignMissionDone = false;
	CampaignKillsStart = 0;
	CampaignPropsStart = 0;
	CampaignZoneSeconds = 0.f;
	bCampaignBossDefeated = false;
	bBossWave = false;
	BossHealthPercent = -1.f;
	ActiveBoss = nullptr;

	// Saved settings (pause menu): bot count for the next match and bot difficulty.
	RequestedBotCount = FMath::Clamp(TestBotCount, PDMinRequestedBots, PDMaxRequestedBots);
	int32 LoadedBotCount = RequestedBotCount;
	if (GConfig && GConfig->GetInt(PDGameSettingsSection, PDBotCountKey, LoadedBotCount, GGameUserSettingsIni))
	{
		RequestedBotCount = FMath::Clamp(LoadedBotCount, PDMinRequestedBots, PDMaxRequestedBots);
	}
	int32 LoadedDifficulty = static_cast<int32>(Difficulty);
	if (GConfig && GConfig->GetInt(PDGameSettingsSection, PDDifficultyKey, LoadedDifficulty, GGameUserSettingsIni))
	{
		Difficulty = static_cast<EPDDifficulty>(FMath::Clamp(LoadedDifficulty, 0, 2));
	}
	bool bLoadedDeveloperMode = false;
	if (GConfig && GConfig->GetBool(PDGameSettingsSection, PDDeveloperModeKey, bLoadedDeveloperMode, GGameUserSettingsIni))
	{
		bDeveloperMode = bLoadedDeveloperMode;
	}
	int32 LoadedGameMode = static_cast<int32>(GameModeType);
	if (GConfig && GConfig->GetInt(PDGameSettingsSection, PDGameModeKey, LoadedGameMode, GGameUserSettingsIni))
	{
		GameModeType = static_cast<EPDGameModeType>(FMath::Clamp(LoadedGameMode, 0, 3));
	}

	// Optional map URL option: ?Mode=0|1|2|3 selects the match type for this run only.
	const FString ModeOption = UGameplayStatics::ParseOption(Options, TEXT("Mode"));
	if (!ModeOption.IsEmpty())
	{
		GameModeType = static_cast<EPDGameModeType>(FMath::Clamp(FCString::Atoi(*ModeOption), 0, 3));
		UE_LOG(LogPD, Log, TEXT("APDGameMode: Mode option '%s' -> %s."), *ModeOption, PDGetGameModeLabel(GameModeType));
	}

	// Saved start weapon (catalog slot; clamped to the unlocked weapons in StartPlay after the stats load).
	SelectedStartWeapon = 0;
	int32 LoadedStartWeapon = 0;
	if (GConfig && GConfig->GetInt(PDGameSettingsSection, PDStartWeaponKey, LoadedStartWeapon, GGameUserSettingsIni))
	{
		SelectedStartWeapon = FMath::Max(0, LoadedStartWeapon);
	}

	// Start screen: a map load with no URL options (or ?Start=1) opens the start menu (Play / Map / Game Mode / Settings / Quit).
	bStartMenuWanted = Options.IsEmpty() || UGameplayStatics::ParseOption(Options, TEXT("Start")) == TEXT("1");

	// Optional map URL option: ?RestartTest=1 calls RestartMatch after 2 s and checks the saved bot count (test hook).
	bRestartTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("RestartTest")) == TEXT("1");
	if (bRestartTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: RestartTest option on, restart in 2.0s."));
	}

	// Optional map URL option: ?Bots=N overrides TestBotCount for this session only (0 = no bots).
	// The saved menu value (RequestedBotCount, "Bots (next match)") stays unchanged.
	const FString BotsOption = UGameplayStatics::ParseOption(Options, TEXT("Bots"));
	if (!BotsOption.IsEmpty())
	{
		TestBotCount = FMath::Clamp(FCString::Atoi(*BotsOption), 0, 16);
		UE_LOG(LogPD, Log, TEXT("APDGameMode: Bots option '%s' -> TestBotCount=%d."), *BotsOption, TestBotCount);
	}

	// Optional map URL option: ?MOAB=<seconds> calls air support on the player after this delay (test hook).
	MOABTestDelay = 0.f;
	const FString MOABOption = UGameplayStatics::ParseOption(Options, TEXT("MOAB"));
	if (!MOABOption.IsEmpty())
	{
		MOABTestDelay = FMath::Clamp(FCString::Atof(*MOABOption), 0.f, 60.f);
		UE_LOG(LogPD, Log, TEXT("APDGameMode: MOAB option '%s' -> air support test in %.1fs."), *MOABOption, MOABTestDelay);
	}

	// Optional map URL option: ?WeaponsTest=1 fires through every weapon slot (test hook, driven by Tick).
	bWeaponsTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("WeaponsTest")) == TEXT("1");
	if (bWeaponsTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: WeaponsTest option on, will fire every weapon slot."));
	}

	// Optional map URL option: ?AutoQuit=<seconds> quits the game after this delay (test hook).
	AutoQuitDelay = 0.f;
	const FString AutoQuitOption = UGameplayStatics::ParseOption(Options, TEXT("AutoQuit"));
	if (!AutoQuitOption.IsEmpty())
	{
		AutoQuitDelay = FMath::Clamp(FCString::Atof(*AutoQuitOption), 0.f, 600.f);
		UE_LOG(LogPD, Log, TEXT("APDGameMode: AutoQuit option '%s' -> quit in %.1fs."), *AutoQuitOption, AutoQuitDelay);
	}

	// Optional map URL option: ?StickyTest=1 throws one sticky mine with lead at the first bot after 4 s.
	bStickyTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("StickyTest")) == TEXT("1");
	if (bStickyTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: StickyTest option on, sticky mine in 4.0s."));
	}

	// Optional map URL option: ?Difficulty=0|1|2 overrides the saved difficulty for this run only.
	const FString DifficultyOption = UGameplayStatics::ParseOption(Options, TEXT("Difficulty"));
	if (!DifficultyOption.IsEmpty())
	{
		Difficulty = static_cast<EPDDifficulty>(FMath::Clamp(FCString::Atoi(*DifficultyOption), 0, 2));
		UE_LOG(LogPD, Log, TEXT("APDGameMode: Difficulty option '%s' -> difficulty=%d."), *DifficultyOption, static_cast<int32>(Difficulty));
	}

	// Optional map URL option: ?Kills=N sets the kill target for this run only.
	const FString KillsOption = UGameplayStatics::ParseOption(Options, TEXT("Kills"));
	if (!KillsOption.IsEmpty())
	{
		MatchKillTarget = FMath::Clamp(FCString::Atoi(*KillsOption), 1, 999);
		UE_LOG(LogPD, Log, TEXT("APDGameMode: Kills option '%s' -> MatchKillTarget=%d."), *KillsOption, MatchKillTarget);
	}

	// Optional map URL option: ?VehicleTest=1 runs the scripted vehicle self-test after StartPlay (test hook).
	bVehicleTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("VehicleTest")) == TEXT("1");
	if (bVehicleTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: VehicleTest option on, scripted vehicle test will run."));
	}

	// Optional map URL option: ?KillTest=1 kills one bot for the player after 2 s (test hook to reach the kill target fast).
	bKillTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("KillTest")) == TEXT("1");
	if (bKillTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: KillTest option on, one bot will die after 2.0s."));
	}

	// Optional map URL option: ?DevMode=1 turns developer mode on for this run only (never saved).
	if (UGameplayStatics::ParseOption(Options, TEXT("DevMode")) == TEXT("1"))
	{
		bDeveloperMode = true;
		UE_LOG(LogPD, Log, TEXT("APDGameMode: DevMode option on (not saved), developer mode for this run."));
	}

	// Optional map URL option: ?DevTest=1 runs the developer mode self-test. It starts and ends with developer mode off (not saved).
	bDevTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("DevTest")) == TEXT("1");
	if (bDevTestEnabled)
	{
		bDeveloperMode = false;
		UE_LOG(LogPD, Log, TEXT("APDGameMode: DevTest option on, developer mode self-test will run."));
	}

	// Optional map URL option: ?BotShowcase=1 spawns showcase bots in front of the player and saves screenshots (use with ?Bots=0).
	bBotShowcaseEnabled = UGameplayStatics::ParseOption(Options, TEXT("BotShowcase")) == TEXT("1");
	if (bBotShowcaseEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: BotShowcase option on, showcase bots will spawn in front of the player."));
	}
	bUITestEnabled = UGameplayStatics::ParseOption(Options, TEXT("UITest")) == TEXT("1");
	if (bUITestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: UITest option on, UI screenshots will be saved."));
	}

	// Optional map URL option: ?ReviewTest=1 checks the review fixes (menu restart, vehicle score, key rebinding).
	bReviewTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("ReviewTest")) == TEXT("1");
	if (bReviewTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: ReviewTest option on, review self-test will run."));
	}

	// Optional map URL option: ?MapTest=1 selects the next map in the pause menu Map row and restarts (test hook).
	bMapTestEnabled = UGameplayStatics::ParseOption(Options, TEXT("MapTest")) == TEXT("1");
	if (bMapTestEnabled)
	{
		UE_LOG(LogPD, Log, TEXT("APDGameMode: MapTest option on, map switch in 2.5s."));
	}

	UE_LOG(LogPD, Log, TEXT("APDGameMode: init done, map=%s, developer mode=%d."), *MapName, bDeveloperMode ? 1 : 0);
}

void APDGameMode::StartPlay()
{
	Super::StartPlay();
	if (bUITestEnabled || bReviewTestEnabled)
	{
		// The UI test and the review test keep running while the pause menu pauses the game.
		SetTickableWhenPaused(true);
	}
	LoadStats();
	SelectedStartWeapon = FMath::Clamp(SelectedStartWeapon, 0, FMath::Max(0, GetUnlockedWeaponCount() - 1));
	UE_LOG(LogPD, Log, TEXT("PDGameMode: start weapon slot=%d (%d/%d unlocked), total kills=%d."), SelectedStartWeapon, GetUnlockedWeaponCount(), PDWeaponCatalog::GetWeaponCount(), TotalKills);
	SpawnTestBots();
	SpawnVehicles();
	if (IsHoldZone() || IsCampaign())
	{
		PickZoneCenter();
	}
	if (IsCampaign())
	{
		StartCampaignMission(1);
	}
	StartAmbientNoise();
	StartNightAmbient();
	FPDPostProcess::ApplyToWorld(GetWorld());
	if (bDeveloperMode)
	{
		ApplyDeveloperModeToPlayer();
	}

	if (MOABTestDelay > 0.f)
	{
		// Test hook: repeating 1 s timer (first fire after MOABTestDelay) so a dead player is retried until alive.
		GetWorldTimerManager().SetTimer(MOABTestHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (bMOABTestRequested)
			{
				GetWorldTimerManager().ClearTimer(MOABTestHandle);
				return;
			}
			if (++MOABTestAttempts > 20)
			{
				UE_LOG(LogPD, Warning, TEXT("PDGameMode: MOAB test hook gave up after %d attempts."), MOABTestAttempts - 1);
				GetWorldTimerManager().ClearTimer(MOABTestHandle);
				return;
			}
			APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
			APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
			if (PlayerChar == nullptr || PlayerChar->IsDead())
			{
				return;
			}
			const float Remaining = GetMOABCooldownRemaining();
			if (Remaining > 0.f)
			{
				return;
			}
			if (RequestMOAB(PlayerChar))
			{
				bMOABTestRequested = true;
				GetWorldTimerManager().ClearTimer(MOABTestHandle);
			}
		}), 1.f, true, MOABTestDelay);
	}

	if (AutoQuitDelay > 0.f)
	{
		FTimerHandle AutoQuitHandle;
		GetWorldTimerManager().SetTimer(AutoQuitHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UE_LOG(LogPD, Log, TEXT("PDGameMode: AutoQuit timer fired."));
			UWorld* World = GetWorld();
			UKismetSystemLibrary::QuitGame(World, World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr, EQuitPreference::Quit, false);
		}), AutoQuitDelay, false);
	}

	if (bStickyTestEnabled)
	{
		FTimerHandle StickyTestHandle;
		GetWorldTimerManager().SetTimer(StickyTestHandle, FTimerDelegate::CreateWeakLambda(this, [this]() { RunStickyTest(); }), 4.f, false);
	}

	if (bKillTestEnabled)
	{
		FTimerHandle KillTestHandle;
		GetWorldTimerManager().SetTimer(KillTestHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UWorld* World = GetWorld();
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
			for (FPDBotSlot& Slot : BotSlots)
			{
				APDCharacter* Bot = Slot.Pawn.Get();
				if (IsValid(Bot) && !Bot->IsDead() && Bot->GetHealthComponent() != nullptr)
				{
					Bot->GetHealthComponent()->ApplyDirectDamage(99999.f, Bot->GetActorLocation(), PlayerChar != nullptr ? static_cast<AActor*>(PlayerChar) : static_cast<AActor*>(this));
					UE_LOG(LogPD, Log, TEXT("PDGameMode: KillTest killed %s."), *Bot->GetName());
					break;
				}
			}
		}), 2.f, false);
	}

	if (bRestartTestEnabled)
	{
		FTimerHandle RestartTestHandle;
		GetWorldTimerManager().SetTimer(RestartTestHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			RestartMatch();
			const int32 Expected = FMath::Clamp(RequestedBotCount, PDMinRequestedBots, PDMaxRequestedBots);
			if (TestBotCount == Expected)
			{
				UE_LOG(LogPD, Log, TEXT("PDGameMode: RestartTest ok bots=%d."), TestBotCount);
			}
			else
			{
				UE_LOG(LogPD, Warning, TEXT("PDGameMode: RestartTest FAIL bots=%d expected=%d."), TestBotCount, Expected);
			}
		}), 2.f, false);
	}

	if (bWeaponsTestEnabled)
	{
		bWeaponsTestActive = true;
		WeaponsTestSlot = 0;
		WeaponsTestPhase = 0;
		WeaponsTestTimer = 0.f;
	}
}

void APDGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (MatchPhase == EPDMatchPhase::Playing)
	{
		MatchElapsedSeconds += DeltaSeconds;
	}
	UpdatePerfStats(DeltaSeconds);
	UpdateWeaponsTest(DeltaSeconds);
	UpdateVehicleTest(DeltaSeconds);
	UpdateDevTest(DeltaSeconds);
	UpdateBotShowcase(DeltaSeconds);
	UpdateUITest(DeltaSeconds);
	UpdateReviewTest(DeltaSeconds);
	UpdateMapTest(DeltaSeconds);

	// Floating score popups: drop the old ones (the HUD repaints when the count changes).
	if (ScorePopups.Num() > 0)
	{
		if (const UWorld* World = GetWorld())
		{
			const double Now = World->GetTimeSeconds();
			ScorePopups.RemoveAll([Now](const FPDScorePopup& Popup) { return Now - Popup.WorldTime > ScorePopupLifetime; });
		}
	}

	// Boss health for the HUD (live boss only).
	if (const APDCharacter* Boss = ActiveBoss.Get())
	{
		if (!Boss->IsDead())
		{
			if (const UPDHealthComponent* BossHealth = Boss->FindComponentByClass<UPDHealthComponent>())
			{
				BossHealthPercent = BossHealth->GetHealthPercent();
			}
		}
	}

	// Kill feed: player death line.
	{
		const APDCharacter* PlayerChar = GetPlayerCharacter();
		const bool bPlayerDeadNow = PlayerChar != nullptr && PlayerChar->IsDead();
		if (bPlayerDeadNow && !bWasPlayerDead && MatchPhase == EPDMatchPhase::Playing)
		{
			AddKillFeed(TEXT("BOT  >  YOU"));
			UE_LOG(LogPD, Log, TEXT("PDKillFeed: player died."));
		}
		bWasPlayerDead = bPlayerDeadNow;
	}

	// Survival: the run ends when the player dies.
	if (IsSurvival() && MatchPhase == EPDMatchPhase::Playing && MatchElapsedSeconds > 0.5f)
	{
		if (const APDCharacter* PlayerChar = GetPlayerCharacter())
		{
			if (PlayerChar->IsDead())
			{
				UE_LOG(LogPD, Log, TEXT("PDGameMode: survival player died on wave %d."), SurvivalWave);
				EndMatch();
			}
		}
	}

	// Hold the zone: score while the player stands in the zone; the match ends at the target score.
	if (IsHoldZone() && MatchPhase == EPDMatchPhase::Playing && MatchElapsedSeconds > 0.25f)
	{
		UpdateHoldZone(DeltaSeconds);
	}

	// Campaign: five missions in one match.
	if (IsCampaign() && MatchPhase == EPDMatchPhase::Playing && MatchElapsedSeconds > 0.25f)
	{
		UpdateCampaign(DeltaSeconds);
	}
}

void APDGameMode::UpdatePerfStats(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	++PerfFrames;
	PerfTime += DeltaSeconds;
	PerfMaxFrame = FMath::Max(PerfMaxFrame, DeltaSeconds);
	PerfMinFrame = FMath::Min(PerfMinFrame, DeltaSeconds);
	if (PerfTime >= 5.f)
	{
		const float AvgMs = (PerfTime / static_cast<float>(PerfFrames)) * 1000.f;
		UE_LOG(LogPD, Verbose, TEXT("PDPerf: window=%.1fs frames=%d avg=%.2fms max=%.2fms min=%.2fms fps=%.0f"),
			PerfTime, PerfFrames, AvgMs, PerfMaxFrame * 1000.f, PerfMinFrame * 1000.f, static_cast<float>(PerfFrames) / PerfTime);
		PerfFrames = 0;
		PerfTime = 0.f;
		PerfMaxFrame = 0.f;
		PerfMinFrame = 1.f;
	}
}

void APDGameMode::UpdateWeaponsTest(float DeltaSeconds)
{
	if (!bWeaponsTestActive || WeaponsTestPhase == 3)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
	UPDWeaponComponent* Weapon = (PlayerChar && !PlayerChar->IsDead()) ? PlayerChar->GetWeaponComponent() : nullptr;
	const int32 NumSlots = Weapon ? Weapon->GetWeaponCount() : 0;
	if (Weapon == nullptr || NumSlots <= 0)
	{
		// Player dead or respawning: wait, do not advance the state machine.
		return;
	}

	WeaponsTestTimer += DeltaSeconds;
	switch (WeaponsTestPhase)
	{
	case 0:
	{
		const int32 Slot = WeaponsTestSlot % NumSlots;
		Weapon->SelectWeaponSlot(Slot);
		Weapon->StartFire();
		UE_LOG(LogPD, Log, TEXT("PDGameMode: WeaponsTest slot %d/%d start fire."), Slot + 1, NumSlots);
		WeaponsTestTimer = 0.f;
		WeaponsTestPhase = 1;
		break;
	}
	case 1:
		if (WeaponsTestTimer >= 0.18f)
		{
			Weapon->StopFire();
			WeaponsTestPhase = 2;
		}
		break;
	case 2:
		if (WeaponsTestTimer >= 0.55f)
		{
			++WeaponsTestSlot;
			if (WeaponsTestSlot >= NumSlots)
			{
				bWeaponsTestActive = false;
				WeaponsTestPhase = 3;
				UE_LOG(LogPD, Log, TEXT("PDGameMode: WeaponsTest done, fired all %d slots."), NumSlots);
			}
			else
			{
				WeaponsTestPhase = 0;
			}
		}
		break;
	default:
		break;
	}
}

AActor* APDGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// PlayerStart actors tagged "Bot" are bot spawn points; the player must use an untagged start.
	// The base implementation picks a random free start and does not know about the bot tag.
	UWorld* World = GetWorld();
	if (World)
	{
		const FName BotTag(PDBotSpawnTagName);
		UClass* PawnClass = GetDefaultPawnClassForController(Player);
		const APawn* PawnToFit = PawnClass ? PawnClass->GetDefaultObject<APawn>() : nullptr;
		APlayerStart* FallbackStart = nullptr;
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			APlayerStart* Start = *It;
			if (!Start || Start->PlayerStartTag == BotTag)
			{
				continue;
			}
			if (!FallbackStart)
			{
				FallbackStart = Start;
			}
			// Prefer an untagged start that the default pawn fits into without encroaching geometry.
			if (!PawnToFit || !World->EncroachingBlockingGeometry(PawnToFit, Start->GetActorLocation(), Start->GetActorRotation()))
			{
				return Start;
			}
		}
		if (FallbackStart)
		{
			return FallbackStart;
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void APDGameMode::SpawnTestBots()
{
	if (!BotClass || TestBotCount <= 0)
	{
		return;
	}

	// Never spawn a second wave (StartPlay and Blueprint calls share the same arena).
	if (SpawnedBots.ContainsByPredicate([](const TObjectPtr<APawn>& Bot) { return IsValid(Bot); }))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Collect the starts: untagged ones are player starts, "Bot" tagged ones are bot spawn points.
	const FName BotTag(PDBotSpawnTagName);
	APlayerStart* FirstStart = nullptr;
	APlayerStart* UntaggedStart = nullptr;
	TArray<APlayerStart*> BotStarts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		APlayerStart* Start = *It;
		if (!Start)
		{
			continue;
		}
		if (!FirstStart)
		{
			FirstStart = Start;
		}
		if (Start->PlayerStartTag == BotTag)
		{
			BotStarts.Add(Start);
		}
		else if (!UntaggedStart)
		{
			UntaggedStart = Start;
		}
	}

	SpawnedBots.Reserve(TestBotCount);
	// Fresh wave list: cancel pending respawn timers of the old wave, then every slot keeps its transform and archetype for respawns.
	for (FPDBotSlot& OldSlot : BotSlots)
	{
		GetWorldTimerManager().ClearTimer(OldSlot.RespawnTimer);
	}
	BotSlots.Reset();

	if (BotStarts.Num() > 0)
	{
		// Battle map: one bot per "Bot" PlayerStart, facing the player start. Extra bots cycle through
		// the starts and step sideways so they do not spawn inside each other.
		UE_LOG(LogPD, Log, TEXT("APDGameMode: spawning %d bots at %d 'Bot' PlayerStarts."), TestBotCount, BotStarts.Num());
		// Remember the start transforms for random (out-of-sight) respawns and survival waves.
		BotSpawnPool.Reset();
		for (const APlayerStart* Start : BotStarts)
		{
			const FTransform PoolTransform(FRotator(0.f, Start->GetActorRotation().Yaw, 0.f), Start->GetActorLocation() + FVector(0.f, 0.f, FMath::Max(0.f, BotSpawnZOffset)));
			BotSpawnPool.Add(PoolTransform);
		}
		for (int32 Index = 0; Index < TestBotCount; ++Index)
		{
			APlayerStart* Start = BotStarts[Index % BotStarts.Num()];
			const int32 Cycle = Index / BotStarts.Num();
			const FRotator StartRotation = Start->GetActorRotation();

			FVector Location = Start->GetActorLocation() + FVector(0.f, 0.f, FMath::Max(0.f, BotSpawnZOffset));
			if (Cycle > 0)
			{
				const float Side = (Cycle % 2 == 1) ? 1.f : -1.f;
				const float Distance = PDBotExtraSpawnSpacing * static_cast<float>((Cycle + 1) / 2);
				const FVector Right = FRotationMatrix(FRotator(0.f, StartRotation.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
				Location += Right * (Side * Distance);
			}

			// Face the player start; if the map has no untagged start, keep the start's own facing.
			float FaceYaw = StartRotation.Yaw;
			if (UntaggedStart)
			{
				FaceYaw = (UntaggedStart->GetActorLocation() - Location).Rotation().Yaw;
			}

			const FTransform SpawnTransform(FRotator(0.f, FaceYaw, 0.f), Location);
			const int32 SlotIndex = BotSlots.AddDefaulted();
			BotSlots[SlotIndex].Transform = SpawnTransform;
			BotSlots[SlotIndex].Archetype = Index % PDBotArchetypeCount;
			if (APDCharacter* Bot = SpawnBotAtTransform(SpawnTransform, BotSlots[SlotIndex].Archetype, true))
			{
				BotSlots[SlotIndex].Pawn = Bot;
				SpawnedBots.Add(Bot);
				// A bot that spawned already dead can only be counted now that the slot knows its pawn.
				ProcessDeadBots();
			}
		}
	}
	else
	{
		// Firing range (no "Bot" starts): keep the old fan around the first PlayerStart, facing it.
		FVector SpawnOrigin = FVector::ZeroVector;
		if (FirstStart)
		{
			SpawnOrigin = FirstStart->GetActorLocation();
		}
		else
		{
			UE_LOG(LogPD, Warning, TEXT("APDGameMode::SpawnTestBots: no PlayerStart in %s; spawning test bots around the world origin."), *World->GetMapName());
		}

		for (int32 Index = 0; Index < TestBotCount; ++Index)
		{
			const float Alpha = (TestBotCount > 1) ? static_cast<float>(Index) / static_cast<float>(TestBotCount - 1) : 0.5f;
			const float AngleDeg = FMath::Lerp(-BotSpawnAngleSpread * 0.5f, BotSpawnAngleSpread * 0.5f, Alpha);
			const float AngleRad = FMath::DegreesToRadians(AngleDeg);
			const FVector Location = SpawnOrigin
				+ FVector(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.f) * BotSpawnRadius
				+ FVector(0.f, 0.f, BotSpawnZOffset);

			const FRotator Rotation(0.f, (SpawnOrigin - Location).Rotation().Yaw, 0.f);
			const FTransform SpawnTransform(Rotation, Location);
			const int32 SlotIndex = BotSlots.AddDefaulted();
			BotSlots[SlotIndex].Transform = SpawnTransform;
			BotSlots[SlotIndex].Archetype = Index % PDBotArchetypeCount;
			if (APDCharacter* Bot = SpawnBotAtTransform(SpawnTransform, BotSlots[SlotIndex].Archetype, true))
			{
				BotSlots[SlotIndex].Pawn = Bot;
				SpawnedBots.Add(Bot);
				// A bot that spawned already dead can only be counted now that the slot knows its pawn.
				ProcessDeadBots();
			}
		}
	}

	UE_LOG(LogPD, Log, TEXT("PDGameMode spawned %d test bots."), SpawnedBots.Num());
}

void APDGameMode::SpawnVehicles()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	// Use the player (untagged) PlayerStart so the vehicles sit next to the spawn point.
	FVector Origin = FVector::ZeroVector;
	float Yaw = 0.f;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		const APlayerStart* Start = *It;
		if (Start != nullptr && !Start->PlayerStartTag.IsEqual(FName(PDBotSpawnTagName)))
		{
			Origin = Start->GetActorLocation();
			Yaw = Start->GetActorRotation().Yaw;
			break;
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FRotator Face(0.f, Yaw, 0.f);
	const FVector Right = FRotationMatrix(Face).GetUnitAxis(EAxis::Y);

	// Ground vehicle (red car) 4.2 m to the right of the spawn, plane (blue) 4.4 m to the left and low enough to reach with F.
	const FVector CarLocation = Origin + Right * 420.f + FVector(0.f, 0.f, 90.f);
	if (APDVehicle* Car = World->SpawnActor<APDVehicle>(APDVehicle::StaticClass(), FTransform(Face, CarLocation), SpawnParams))
	{
		Car->InitializeVehicle(false, FLinearColor(0.45f, 0.03f, 0.02f, 1.f));
		UE_LOG(LogPD, Log, TEXT("PDGameMode: spawned drivable vehicle (ground=1) at (%.0f,%.0f,%.0f)."), CarLocation.X, CarLocation.Y, CarLocation.Z);
	}
	const FVector PlaneLocation = Origin - Right * 440.f + FVector(0.f, 0.f, 120.f);
	if (APDVehicle* Flyer = World->SpawnActor<APDVehicle>(APDVehicle::StaticClass(), FTransform(Face, PlaneLocation), SpawnParams))
	{
		Flyer->InitializeVehicle(true, FLinearColor(0.05f, 0.12f, 0.35f, 1.f));
		UE_LOG(LogPD, Log, TEXT("PDGameMode: spawned drivable vehicle (fly=1) at (%.0f,%.0f,%.0f)."), PlaneLocation.X, PlaneLocation.Y, PlaneLocation.Z);
	}
	const FVector TankLocation = Origin + Right * 860.f + FVector(0.f, 0.f, 110.f);
	if (APDVehicle* Tank = World->SpawnActor<APDVehicle>(APDVehicle::StaticClass(), FTransform(Face, TankLocation), SpawnParams))
	{
		Tank->InitializeTank(FLinearColor(0.16f, 0.22f, 0.08f, 1.f));
		UE_LOG(LogPD, Log, TEXT("PDGameMode: spawned drivable vehicle (tank=1) at (%.0f,%.0f,%.0f)."), TankLocation.X, TankLocation.Y, TankLocation.Z);
	}
}

void APDGameMode::RespawnPlayer(APlayerController* PlayerController)
{
	if (PlayerController == nullptr)
	{
		return;
	}

	APawn* OldPawn = PlayerController->GetPawn();
	if (APDVehicle* Vehicle = Cast<APDVehicle>(OldPawn))
	{
		// Put the hidden driver back in the world first (even from high in the plane), then destroy that old character.
		Vehicle->ForceExitVehicle(PlayerController);
		OldPawn = PlayerController->GetPawn();
	}
	if (OldPawn != nullptr)
	{
		PlayerController->UnPossess();
		OldPawn->Destroy();
	}

	RestartPlayer(PlayerController);
	UE_LOG(LogPD, Log, TEXT("PDGameMode respawned the player."));
}

bool APDGameMode::RequestMOAB(APDCharacter* Caller)
{
	UE_LOG(LogPD, Verbose, TEXT("PDGameMode: RequestMOAB called by %s."), Caller ? *Caller->GetName() : TEXT("null"));
	UWorld* World = GetWorld();
	if (!World || Caller == nullptr || Caller->IsDead() || MatchPhase != EPDMatchPhase::Playing)
	{
		UE_LOG(LogPD, Verbose, TEXT("PDGameMode: MOAB request ignored (caller null or dead, or the match is over)."));
		return false;
	}

	const float Now = World->GetTimeSeconds();
	const float Remaining = MOABCooldown - (Now - LastMOABTime);
	if (Remaining > 0.f)
	{
		UE_LOG(LogPD, Log, TEXT("PDGameMode: MOAB request refused, cooldown %.1fs remaining."), Remaining);
		return false;
	}

	// Target = ground point under the aim direction (up to 80 m), else 12 m ahead of the caller.
	const FVector ViewLocation = Caller->GetFirstPersonCameraLocation();
	const FVector ViewDirection = Caller->GetFirstPersonCameraRotation().Vector();
	const FVector FlatForward = FVector(ViewDirection.X, ViewDirection.Y, 0.f).GetSafeNormal();
	FVector Target = Caller->GetActorLocation() + (FlatForward.IsNearlyZero() ? FVector::ForwardVector : FlatForward) * 1200.f;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PDMOABAim), false, Caller);
	FHitResult AimHit;
	if (World->LineTraceSingleByChannel(AimHit, ViewLocation, ViewLocation + ViewDirection * 8000.f, PDChannels::WeaponTrace, QueryParams))
	{
		Target = AimHit.ImpactPoint;
	}

	// Project the target onto the ground (street level).
	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(GroundHit, Target + FVector(0.f, 0.f, 1500.f), Target - FVector(0.f, 0.f, 3000.f), PDChannels::WeaponTrace, QueryParams))
	{
		Target = GroundHit.ImpactPoint;
	}
	else
	{
		Target.Z = 0.f;
	}

	// Keep the blast inside the 90 m x 70 m map footprint.
	Target.X = FMath::Clamp(Target.X, -4000.f, 4000.f);
	Target.Y = FMath::Clamp(Target.Y, -3000.f, 3000.f);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform SpawnTransform(FRotator::ZeroRotator, Target + FVector(-6500.f, 0.f, 4200.f));
	APDAirSupport* Bomber = World->SpawnActor<APDAirSupport>(APDAirSupport::StaticClass(), SpawnTransform, SpawnParams);
	if (Bomber == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDGameMode: failed to spawn MOAB air support."));
		return false;
	}
	Bomber->InitializeAirSupport(Target, Caller, Caller->GetController());
	LastMOABTime = Now;
	UE_LOG(LogPD, Log, TEXT("PDGameMode: MOAB air support requested by %s, target (%.0f,%.0f,%.0f), bomber spawned."), *Caller->GetName(), Target.X, Target.Y, Target.Z);
	return true;
}

float APDGameMode::GetMOABCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return 0.f;
	}
	return FMath::Max(0.f, MOABCooldown - (World->GetTimeSeconds() - LastMOABTime));
}

APDCharacter* APDGameMode::SpawnBotAtTransform(const FTransform& SpawnTransform, int32 ArchetypeIndex, bool bGiveSpawnProtection)
{
	UWorld* World = GetWorld();
	if (World == nullptr || BotClass == nullptr)
	{
		return nullptr;
	}

	APDCharacter* Bot = World->SpawnActorDeferred<APDCharacter>(
		BotClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Bot)
	{
		return nullptr;
	}

	Bot->AIControllerClass = BotAIControllerClass ? BotAIControllerClass.Get() : APDBotAIController::StaticClass();
	Bot->AutoPossessAI = EAutoPossessAI::Spawned;
	UGameplayStatics::FinishSpawningActor(Bot, SpawnTransform);

	if (!Bot->GetController())
	{
		Bot->SpawnDefaultController();
	}

	// Combat profile (damage, burst, fire interval, range, aim spread) for this slot.
	if (APDBotAIController* BotAI = Cast<APDBotAIController>(Bot->GetController()))
	{
		BotAI->ConfigureArchetype(ArchetypeIndex);
	}

	// Skull-cyborg look built from engine basic shapes (visual only: no collision, no nav influence).
	PDBotAppearance::Attach(Bot, ArchetypeIndex);

	// Kill tracking: one handler for all bots, it processes every dead-and-uncounted slot.
	if (UPDHealthComponent* Health = Bot->FindComponentByClass<UPDHealthComponent>())
	{
		Health->OnDeath.AddDynamic(this, &APDGameMode::HandleBotDied);
		if (Health->IsDead())
		{
			HandleBotDied(nullptr);
		}
		// Spawn protection: a bot cannot be hurt for a short time after it appears.
		if (bGiveSpawnProtection && !Health->IsDead())
		{
			Health->SetInvulnerable(true);
			TWeakObjectPtr<APDCharacter> WeakBot(Bot);
			FTimerHandle ProtectHandle;
			World->GetTimerManager().SetTimer(ProtectHandle, FTimerDelegate::CreateWeakLambda(this, [WeakBot]()
			{
				if (APDCharacter* BotPtr = WeakBot.Get())
				{
					if (UPDHealthComponent* BotHealth = BotPtr->FindComponentByClass<UPDHealthComponent>())
					{
						BotHealth->SetInvulnerable(false);
					}
				}
			}), PDSpawnProtectionSeconds, false);
		}
	}

	return Bot;
}

void APDGameMode::HandleBotDied(AActor* Killer)
{
	// Only deaths that the player caused count. A bot bullet names the bot pawn as the killer (not player
	// controlled), so it gives no player kill. Projectiles, vehicles, throwables and the MOAB are not bot pawns.
	const APDCharacter* KillerChar = Cast<APDCharacter>(Killer);
	const bool bCountForPlayer = KillerChar == nullptr || KillerChar->IsPlayerControlled();
	ProcessDeadBots(bCountForPlayer);
}

APDCharacter* APDGameMode::GetPlayerCharacter() const
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
	// While driving or flying the pawn is the vehicle: the player character is the hidden driver.
	if (PlayerChar == nullptr && PC != nullptr)
	{
		if (const APDVehicle* Vehicle = Cast<APDVehicle>(PC->GetPawn()))
		{
			PlayerChar = Vehicle->GetDriverCharacter();
		}
	}
	return PlayerChar;
}

void APDGameMode::ProcessDeadBots(bool bCountForPlayer)
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	for (int32 SlotIndex = 0; SlotIndex < BotSlots.Num(); ++SlotIndex)
	{
		FPDBotSlot& Slot = BotSlots[SlotIndex];
		APDCharacter* Bot = Slot.Pawn.Get();
		if (!IsValid(Bot) || Slot.bCountedDead)
		{
			continue;
		}
		const UPDHealthComponent* Health = Bot->FindComponentByClass<UPDHealthComponent>();
		if (Health == nullptr || !Health->IsDead())
		{
			continue;
		}

		Slot.bCountedDead = true;
		if (MatchPhase == EPDMatchPhase::Ended)
		{
			// Kills that land after the end screen (a second dead bot, a late MOAB or sticky mine) do not change the result.
			continue;
		}

		if (bCountForPlayer)
		{
			++PlayerKills;
			PlayerScore += 100;
			UE_LOG(LogPD, Log, TEXT("PDGameMode: player kill #%d (%s)."), PlayerKills, *Bot->GetName());
			AddKillFeed(FString::Printf(TEXT("YOU  >  %s"), Slot.bBoss ? TEXT("BOSS") : PDBotFeedName(Slot.Archetype)));
			// Score popup at the dead bot and a health pickup where it fell.
			AddScorePopup(100, Bot->GetActorLocation());
			SpawnHealthPickup(Bot->GetActorLocation());

			// Kill reward: full reserve ammo back (also to the hidden driver while the player is in a vehicle).
			if (APDCharacter* PlayerChar = GetPlayerCharacter())
			{
				if (UPDWeaponComponent* Weapon = PlayerChar->GetWeaponComponent())
				{
					Weapon->RefillAllAmmo();
				}
			}

			// Match loop: the killing blow that reaches the target ends the match (no more respawns).
			if (GameModeType == EPDGameModeType::KillTarget && PlayerKills >= MatchKillTarget)
			{
				EndMatch();
			}
		}

		if (Slot.bBoss)
		{
			// Boss: no normal respawn. Clear the boss HUD state and flag the Campaign boss kill.
			UE_LOG(LogPD, Log, TEXT("PDBoss: boss defeated"));
			BossHealthPercent = -1.f;
			bBossWave = false;
			ActiveBoss = nullptr;
			if (IsCampaign())
			{
				bCampaignBossDefeated = true;
			}
			continue;
		}

		if (IsSurvival())
		{
			// Survival: one timer respawns the whole wave after the last bot dies (see below).
			continue;
		}

		// Respawn wave: same transform, same archetype, after BotRespawnDelay seconds (only while Playing).
		if (MatchPhase == EPDMatchPhase::Playing)
		{
			const float Delay = FMath::Max(BotRespawnDelay, 0.05f);
			World->GetTimerManager().SetTimer(Slot.RespawnTimer, FTimerDelegate::CreateWeakLambda(this, [this, SlotIndex]() { RespawnBotSlot(SlotIndex); }), Delay, false);
			UE_LOG(LogPD, Verbose, TEXT("PDGameMode: bot slot %d respawns in %.1fs."), SlotIndex, Delay);
		}
	}

	if (IsSurvival() && MatchPhase == EPDMatchPhase::Playing && !bSurvivalWavePending && BotSlots.Num() > 0)
	{
		bool bAnyAlive = false;
		bool bAllCounted = true;
		for (const FPDBotSlot& Slot : BotSlots)
		{
			if (!Slot.bCountedDead)
			{
				bAllCounted = false;
			}
			if (const APDCharacter* Bot = Slot.Pawn.Get())
			{
				if (IsValid(Bot) && !Bot->IsDead())
				{
					bAnyAlive = true;
					break;
				}
			}
		}
		if (!bAnyAlive && bAllCounted)
		{
			bSurvivalWavePending = true;
			World->GetTimerManager().SetTimer(SurvivalWaveTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { StartNextSurvivalWave(); }), 3.f, false);
			UE_LOG(LogPD, Log, TEXT("PDGameMode: survival wave %d cleared, next wave in 3.0s."), SurvivalWave);
			PlayPlayerCue2D(EPDAudioCue::WaveClear);
		}
	}
}

void APDGameMode::StartNextSurvivalWave()
{
	if (MatchPhase != EPDMatchPhase::Playing || !IsSurvival())
	{
		bSurvivalWavePending = false;
		return;
	}
	++SurvivalWave;
	bSurvivalWavePending = true;
	bBossWave = false;
	BossHealthPercent = -1.f;
	ActiveBoss = nullptr;
	UWorld* World = GetWorld();

	// Remove the dead wave (bots and their AI controllers).
	for (TObjectPtr<APawn>& Entry : SpawnedBots)
	{
		if (IsValid(Entry))
		{
			if (AController* BotController = Entry->GetController())
			{
				BotController->Destroy();
			}
			Entry->Destroy();
		}
	}
	SpawnedBots.Reset();
	for (FPDBotSlot& OldSlot : BotSlots)
	{
		if (World != nullptr)
		{
			World->GetTimerManager().ClearTimer(OldSlot.RespawnTimer);
		}
	}
	BotSlots.Reset();

	// Scale the wave: one more bot each wave (max 8), archetypes rotate (more Rushers and Snipers mix in)
	// and every bot spawns at a random bot start the player cannot see.
	FVector PlayerLocation = FVector::ZeroVector;
	if (const APDCharacter* PlayerChar = GetPlayerCharacter())
	{
		PlayerLocation = PlayerChar->GetActorLocation();
	}
	const int32 WaveBots = FMath::Clamp(TestBotCount + SurvivalWave - 1, PDMinRequestedBots, PDMaxSurvivalBots);
	for (int32 Index = 0; Index < WaveBots; ++Index)
	{
		const int32 Archetype = (Index + SurvivalWave - 1) % PDBotArchetypeCount;
		const float AngleRad = (2.f * PI * Index) / FMath::Max(WaveBots, 1) + SurvivalWave;
		const FVector Fallback = PlayerLocation + FVector(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.f) * BotSpawnRadius + FVector(0.f, 0.f, FMath::Max(0.f, BotSpawnZOffset));
		const FTransform SpawnTransform = PickBotSpawnTransform(Fallback);
		const int32 SlotIndex = BotSlots.AddDefaulted();
		BotSlots[SlotIndex].Transform = SpawnTransform;
		BotSlots[SlotIndex].Archetype = Archetype;
		if (APDCharacter* Bot = SpawnBotAtTransform(SpawnTransform, Archetype, true))
		{
			BotSlots[SlotIndex].Pawn = Bot;
			SpawnedBots.Add(Bot);
		}
	}
	// Every fifth wave adds one boss bot (4x health, bigger body).
	if (SurvivalWave % PDSurvivalBossWaveInterval == 0)
	{
		const float BossAngle = 2.f * PI * (SurvivalWave % 7);
		const FVector BossFallback = PlayerLocation + FVector(FMath::Cos(BossAngle), FMath::Sin(BossAngle), 0.f) * (BotSpawnRadius * 1.3f) + FVector(0.f, 0.f, FMath::Max(0.f, BotSpawnZOffset));
		const FTransform BossTransform = PickBotSpawnTransform(BossFallback);
		if (APDCharacter* Boss = SpawnBossAtTransform(BossTransform))
		{
			const UPDHealthComponent* BossHealth = Boss->FindComponentByClass<UPDHealthComponent>();
			bBossWave = true;
			BossHealthPercent = 1.f;
			ActiveBoss = Boss;
			UE_LOG(LogPD, Log, TEXT("PDBoss: boss spawned wave=%d hp=%.0f"), SurvivalWave, BossHealth ? BossHealth->GetMaxHealth() : 0.f);
		}
		else
		{
			UE_LOG(LogPD, Warning, TEXT("PDBoss: failed to spawn boss on wave=%d"), SurvivalWave);
		}
	}
	bSurvivalWavePending = false;
	PlayPlayerCue2D(EPDAudioCue::WaveStart);
	UE_LOG(LogPD, Log, TEXT("PDGameMode: survival wave %d started (%d bots)."), SurvivalWave, BotSlots.Num());
}

FTransform APDGameMode::PickBotSpawnTransform(const FVector& Fallback)
{
	const APDCharacter* PlayerChar = GetPlayerCharacter();
	FVector Location = Fallback;
	float FaceYaw = 0.f;
	if (BotSpawnPool.Num() > 0)
	{
		// Prefer a start the player cannot see and that is not right next to the player.
		TArray<int32> HiddenIndexes;
		const FVector PlayerLocation = PlayerChar ? PlayerChar->GetActorLocation() : FVector::ZeroVector;
		for (int32 Index = 0; Index < BotSpawnPool.Num(); ++Index)
		{
			const FVector Loc = BotSpawnPool[Index].GetLocation();
			if (PlayerChar != nullptr && FVector::Dist2D(Loc, PlayerLocation) >= PDMinHiddenSpawnDistance && IsLocationHiddenFromPlayer(Loc))
			{
				HiddenIndexes.Add(Index);
			}
		}
		const int32 Pick = HiddenIndexes.Num() > 0 ? HiddenIndexes[FMath::RandHelper(HiddenIndexes.Num())] : FMath::RandHelper(BotSpawnPool.Num());
		Location = BotSpawnPool[Pick].GetLocation();
		FaceYaw = BotSpawnPool[Pick].Rotator().Yaw;
		// Small random offset so bots that share a start do not stand inside each other.
		const float OffsetAngle = FMath::FRandRange(0.f, 2.f * PI);
		Location += FVector(FMath::Cos(OffsetAngle), FMath::Sin(OffsetAngle), 0.f) * FMath::FRandRange(0.f, 140.f);
	}
	if (PlayerChar != nullptr)
	{
		FaceYaw = (PlayerChar->GetActorLocation() - Location).Rotation().Yaw;
	}
	return FTransform(FRotator(0.f, FaceYaw, 0.f), Location);
}

bool APDGameMode::IsLocationHiddenFromPlayer(const FVector& Location) const
{
	const UWorld* World = GetWorld();
	const APDCharacter* PlayerChar = GetPlayerCharacter();
	if (World == nullptr || PlayerChar == nullptr)
	{
		return true;
	}
	const FVector Eye = PlayerChar->GetFirstPersonCameraLocation();
	const FVector Target = Location + FVector(0.f, 0.f, 60.f);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PDBotSpawnSight), false, PlayerChar);
	FHitResult Hit;
	// A blocked line means the player cannot see the spawn point.
	return World->LineTraceSingleByChannel(Hit, Eye, Target, PDChannels::WeaponTrace, QueryParams);
}

void APDGameMode::PlayPlayerCue2D(EPDAudioCue Cue) const
{
	if (const APDCharacter* PlayerChar = GetPlayerCharacter())
	{
		if (UPDAudioManagerComponent* Audio = PlayerChar->GetAudioManager())
		{
			Audio->PlayCue2D(Cue);
		}
	}
}

int32 APDGameMode::GetComboCount() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || DestructionCombo <= 0)
	{
		return 0;
	}
	return (World->GetTimeSeconds() - ComboLastTime) <= 3.0 ? DestructionCombo : 0;
}

float APDGameMode::GetComboTimeRemaining() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || DestructionCombo <= 0)
	{
		return 0.f;
	}
	return FMath::Clamp(3.f - static_cast<float>(World->GetTimeSeconds() - ComboLastTime), 0.f, 3.f);
}

void APDGameMode::AddKillFeed(const FString& Text)
{
	FPDKillFeedEntry Entry;
	Entry.Text = Text;
	Entry.MatchTime = MatchElapsedSeconds;
	KillFeed.Add(Entry);
	if (KillFeed.Num() > 6)
	{
		KillFeed.RemoveAt(0, KillFeed.Num() - 6);
	}
	++KillFeedSerial;
}

FString APDGameMode::GetCampaignObjectiveText() const
{
	switch (CampaignMission)
	{
	case 1:
	{
		const int32 Progress = FMath::Clamp(PlayerKills - CampaignKillsStart, 0, PDCampaignKillsMission1);
		return FString::Printf(TEXT("ELIMINATE %d BOTS (%d/%d)"), PDCampaignKillsMission1, Progress, PDCampaignKillsMission1);
	}
	case 2:
	{
		const int32 Progress = FMath::Clamp(MatchPropsDestroyed - CampaignPropsStart, 0, PDCampaignPropsMission2);
		return FString::Printf(TEXT("DESTROY %d PROPS (%d/%d)"), PDCampaignPropsMission2, Progress, PDCampaignPropsMission2);
	}
	case 3:
	{
		const int32 Seconds = FMath::Clamp(FMath::FloorToInt(CampaignZoneSeconds), 0, FMath::FloorToInt(PDCampaignHoldSecondsMission3));
		return FString::Printf(TEXT("HOLD THE ZONE %dS (%d/%d)"), FMath::FloorToInt(PDCampaignHoldSecondsMission3), Seconds, FMath::FloorToInt(PDCampaignHoldSecondsMission3));
	}
	case 4:
	{
		const int32 Progress = FMath::Clamp(PlayerKills - CampaignKillsStart, 0, PDCampaignKillsMission4);
		return FString::Printf(TEXT("ELIMINATE %d BOTS (%d/%d)"), PDCampaignKillsMission4, Progress, PDCampaignKillsMission4);
	}
	case 5:
		return TEXT("DEFEAT THE BOSS");
	default:
		return FString();
	}
}

APDCharacter* APDGameMode::SpawnBossAtTransform(const FTransform& SpawnTransform)
{
	APDCharacter* Boss = SpawnBotAtTransform(SpawnTransform, PDBossArchetype, true);
	if (Boss == nullptr)
	{
		return nullptr;
	}
	if (UPDHealthComponent* Health = Boss->FindComponentByClass<UPDHealthComponent>())
	{
		Health->MaxHealth *= PDBossHealthMultiplier;
		Health->ResetHealth();
	}
	Boss->SetActorScale3D(FVector(PDBossBodyScale, PDBossBodyScale, PDBossBodyScale));
	const int32 SlotIndex = BotSlots.AddDefaulted();
	BotSlots[SlotIndex].Transform = SpawnTransform;
	BotSlots[SlotIndex].Archetype = PDBossArchetype;
	BotSlots[SlotIndex].bBoss = true;
	BotSlots[SlotIndex].Pawn = Boss;
	SpawnedBots.Add(Boss);
	return Boss;
}

void APDGameMode::StartCampaignMission(int32 NewMission)
{
	CampaignMission = FMath::Clamp(NewMission, 1, CampaignMissionCount);
	CampaignKillsStart = PlayerKills;
	CampaignPropsStart = MatchPropsDestroyed;
	CampaignZoneSeconds = 0.f;
	CampaignAdvanceTimer = 0.f;
	bCampaignMissionDone = false;
	if (CampaignMission == 5)
	{
		bCampaignBossDefeated = false;
		FVector PlayerLocation = FVector::ZeroVector;
		if (const APDCharacter* PlayerChar = GetPlayerCharacter())
		{
			PlayerLocation = PlayerChar->GetActorLocation();
		}
		const FVector Fallback = PlayerLocation + FVector(BotSpawnRadius * 1.3f, 0.f, FMath::Max(0.f, BotSpawnZOffset));
		const FTransform BossTransform = PickBotSpawnTransform(Fallback);
		if (APDCharacter* Boss = SpawnBossAtTransform(BossTransform))
		{
			const UPDHealthComponent* BossHealth = Boss->FindComponentByClass<UPDHealthComponent>();
			BossHealthPercent = 1.f;
			ActiveBoss = Boss;
			UE_LOG(LogPD, Log, TEXT("PDBoss: boss spawned campaign=1 mission=%d hp=%.0f"), CampaignMission, BossHealth ? BossHealth->GetMaxHealth() : 0.f);
		}
		else
		{
			UE_LOG(LogPD, Warning, TEXT("PDBoss: failed to spawn campaign boss on mission=%d"), CampaignMission);
		}
	}
	UE_LOG(LogPD, Log, TEXT("PDCampaign: mission %d started (%s)."), CampaignMission, *GetCampaignObjectiveText());
}

void APDGameMode::UpdateCampaign(float DeltaSeconds)
{
	if (!IsCampaign() || MatchPhase != EPDMatchPhase::Playing || CampaignMission <= 0)
	{
		return;
	}
	if (bCampaignMissionDone)
	{
		CampaignAdvanceTimer += DeltaSeconds;
		if (CampaignAdvanceTimer < PDCampaignAdvanceDelay)
		{
			return;
		}
		if (CampaignMission >= CampaignMissionCount)
		{
			UE_LOG(LogPD, Log, TEXT("PDCampaign: campaign complete"));
			EndMatch();
			return;
		}
		StartCampaignMission(CampaignMission + 1);
		return;
	}

	bool bComplete = false;
	switch (CampaignMission)
	{
	case 1:
		bComplete = (PlayerKills - CampaignKillsStart) >= PDCampaignKillsMission1;
		break;
	case 2:
		bComplete = (MatchPropsDestroyed - CampaignPropsStart) >= PDCampaignPropsMission2;
		break;
	case 3:
	{
		const UWorld* World = GetWorld();
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		const APDCharacter* PlayerChar = GetPlayerCharacter();
		if (Pawn != nullptr && PlayerChar != nullptr && !PlayerChar->IsDead()
			&& FVector::Dist2D(Pawn->GetActorLocation(), ZoneCenter) <= HoldZoneRadius)
		{
			CampaignZoneSeconds += DeltaSeconds;
		}
		bComplete = CampaignZoneSeconds >= PDCampaignHoldSecondsMission3;
		break;
	}
	case 4:
		bComplete = (PlayerKills - CampaignKillsStart) >= PDCampaignKillsMission4;
		break;
	case 5:
		bComplete = bCampaignBossDefeated;
		break;
	default:
		break;
	}
	if (bComplete)
	{
		bCampaignMissionDone = true;
		CampaignAdvanceTimer = 0.f;
		UE_LOG(LogPD, Log, TEXT("PDCampaign: mission %d complete."), CampaignMission);
		PlayPlayerCue2D(EPDAudioCue::WaveClear);
	}
}

void APDGameMode::AddScorePopup(int32 Points, const FVector& Location)
{
	if (Points <= 0 || MatchPhase != EPDMatchPhase::Playing)
	{
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		FPDScorePopup Popup;
		Popup.Points = Points;
		Popup.Location = Location;
		Popup.WorldTime = World->GetTimeSeconds();
		ScorePopups.Add(Popup);
		if (ScorePopups.Num() > PDMaxScorePopups)
		{
			ScorePopups.RemoveAt(0, ScorePopups.Num() - PDMaxScorePopups);
		}
	}
}

void APDGameMode::SpawnHealthPickup(const FVector& Location)
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	ActivePickups.RemoveAll([](const TWeakObjectPtr<APDHealthPickup>& Pickup) { return !Pickup.IsValid(); });
	while (ActivePickups.Num() >= PDMaxHealthPickups)
	{
		if (APDHealthPickup* Oldest = ActivePickups[0].Get())
		{
			Oldest->Destroy();
		}
		ActivePickups.RemoveAt(0);
	}
	// Drop the pickup onto the ground under the dead bot (fall back to the bot position when nothing is below).
	FVector DropLocation = Location;
	FHitResult GroundHit;
	FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(PDHealthPickupDrop), false);
	if (World->LineTraceSingleByChannel(GroundHit, Location + FVector(0.f, 0.f, 40.f), Location - FVector(0.f, 0.f, 400.f), ECC_Visibility, GroundParams))
	{
		DropLocation = GroundHit.ImpactPoint + FVector(0.f, 0.f, 45.f);
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDHealthPickup* Pickup = World->SpawnActor<APDHealthPickup>(APDHealthPickup::StaticClass(), DropLocation, FRotator::ZeroRotator, SpawnParams);
	if (Pickup != nullptr)
	{
		ActivePickups.Add(Pickup);
		UE_LOG(LogPD, Log, TEXT("PDGameMode: health pickup spawned at (%.0f,%.0f,%.0f) active=%d."), DropLocation.X, DropLocation.Y, DropLocation.Z, ActivePickups.Num());
	}
}

void APDGameMode::NotifyDestruction(int32 Props, int32 Vehicles, const FVector& Location)
{
	UWorld* World = GetWorld();
	if (World == nullptr || MatchPhase != EPDMatchPhase::Playing || (Props <= 0 && Vehicles <= 0))
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	DestructionCombo = (Now - ComboLastTime) <= 3.0 ? FMath::Min(DestructionCombo + 1, 10) : 1;
	ComboLastTime = Now;
	PropsDestroyedTotal += Props;
	VehiclesDestroyedTotal += Vehicles;
	MatchPropsDestroyed += Props;
	MatchVehiclesDestroyed += Vehicles;
	const int32 Points = (Props * 10 + Vehicles * 250) * DestructionCombo;
	PlayerScore += Points;
	AddScorePopup(Points, Location);
	UE_LOG(LogPD, Verbose, TEXT("PDGameMode: destruction +%d props, +%d vehicles, combo x%d, score %d."), Props, Vehicles, DestructionCombo, PlayerScore);
}

void APDGameMode::NotifyPlayerShot()
{
	if (MatchPhase == EPDMatchPhase::Playing)
	{
		++MatchShotsFired;
	}
}

void APDGameMode::NotifyPlayerShotHit()
{
	if (MatchPhase == EPDMatchPhase::Playing)
	{
		++MatchShotsHit;
	}
}

void APDGameMode::NotifyPlayerDamageDealt(float Amount)
{
	if (MatchPhase == EPDMatchPhase::Playing && Amount > 0.f)
	{
		MatchDamageDealt += Amount;
	}
}

void APDGameMode::NotifyPlayerDamageTaken(float Amount)
{
	if (MatchPhase == EPDMatchPhase::Playing && Amount > 0.f)
	{
		MatchDamageTaken += Amount;
	}
}

int32 APDGameMode::GetAccuracyPercent() const
{
	if (MatchShotsFired <= 0)
	{
		return 0;
	}
	return FMath::Clamp(FMath::RoundToInt(100.f * static_cast<float>(MatchShotsHit) / static_cast<float>(MatchShotsFired)), 0, 100);
}

int32 APDGameMode::DamageVehiclesInRadius(const FVector& Origin, float Radius, float Damage, AActor* Causer)
{
	UWorld* World = GetWorld();
	if (World == nullptr || Radius <= 0.f || Damage <= 0.f)
	{
		return 0;
	}
	int32 HitCount = 0;
	for (TActorIterator<APDVehicle> It(World); It; ++It)
	{
		APDVehicle* Vehicle = *It;
		if (!IsValid(Vehicle) || Vehicle->IsDestroyedVehicle() || Vehicle == Causer)
		{
			continue;
		}
		const float Dist = FVector::Dist(Vehicle->GetActorLocation(), Origin);
		if (Dist > Radius)
		{
			continue;
		}
		const float Falloff = FMath::Lerp(1.f, 0.25f, FMath::Clamp(Dist / Radius, 0.f, 1.f));
		UGameplayStatics::ApplyDamage(Vehicle, Damage * Falloff, nullptr, Causer, UDamageType::StaticClass());
		++HitCount;
	}
	return HitCount;
}

int32 APDGameMode::GetBestKills() const
{
	return BestKillsByDifficulty[GetDifficultySlot()];
}

float APDGameMode::GetBestTimeSeconds() const
{
	return BestTimeByDifficulty[GetDifficultySlot()];
}

int32 APDGameMode::GetBestWave() const
{
	return BestWaveByDifficulty[GetDifficultySlot()];
}

int32 APDGameMode::GetBestScore() const
{
	return BestScoreByDifficulty[GetDifficultySlot()];
}

void APDGameMode::GetStatsLines(TArray<FString>& OutLines) const
{
	OutLines.Reset();
	OutLines.Add(FString::Printf(TEXT("Matches  %d      Total kills  %d"), MatchesPlayed, TotalKills));
	OutLines.Add(FString::Printf(TEXT("Props destroyed  %d      Vehicles destroyed  %d"), PropsDestroyedTotal, VehiclesDestroyedTotal));
	OutLines.Add(FString::Printf(TEXT("Total score  %d      Damage taken  %d"), TotalScore, TotalDamageTaken));
	{
		TArray<FPDWeaponConfig> Catalog;
		PDWeaponCatalog::BuildDefaultLoadout(Catalog);
		const FString StartName = Catalog.IsValidIndex(SelectedStartWeapon) ? Catalog[SelectedStartWeapon].DisplayName : FString(TEXT("?"));
		const int32 Unlocked = GetUnlockedWeaponCount();
		OutLines.Add(FString::Printf(TEXT("Weapons unlocked  %d / %d      Start weapon  %s"), Unlocked, Catalog.Num(), *StartName));
		if (Unlocked < Catalog.Num())
		{
			OutLines.Add(FString::Printf(TEXT("Next unlock (%s): total kills %d / %d"), *Catalog[Unlocked].DisplayName, TotalKills, GetWeaponUnlockKills(Unlocked)));
		}
	}
	OutLines.Add(TEXT(""));
	static const TCHAR* const DifficultyNames[3] = { TEXT("Easy"), TEXT("Normal"), TEXT("Hard") };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const int32 Seconds = FMath::Max(0, FMath::FloorToInt(BestTimeByDifficulty[Index]));
		OutLines.Add(FString::Printf(TEXT("%s:  best kills %d  (%d:%02d)   best wave %d   best score %d"),
			DifficultyNames[Index], BestKillsByDifficulty[Index], Seconds / 60, Seconds % 60, BestWaveByDifficulty[Index], BestScoreByDifficulty[Index]));
	}
}

void APDGameMode::SetGameModeType(EPDGameModeType NewType)
{
	GameModeType = static_cast<EPDGameModeType>(FMath::Clamp(static_cast<int32>(NewType), 0, 3));
	if (GConfig)
	{
		GConfig->SetInt(PDGameSettingsSection, PDGameModeKey, static_cast<int32>(GameModeType), GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDGameMode: game mode=%s (next match)"), PDGetGameModeLabel(GameModeType));
}

void APDGameMode::RespawnBotSlot(int32 SlotIndex)
{
	if (MatchPhase != EPDMatchPhase::Playing || !BotSlots.IsValidIndex(SlotIndex))
	{
		return;
	}
	FPDBotSlot& Slot = BotSlots[SlotIndex];
	Slot.bCountedDead = false;

	// Remove the corpse before the replacement spawns at the same spot.
	if (APDCharacter* OldBot = Slot.Pawn.Get())
	{
		if (IsValid(OldBot))
		{
			OldBot->Destroy();
		}
	}
	Slot.Pawn = nullptr;

	// Spawn safety: a bot respawn (not in Survival) comes back at a bot start the player cannot see.
	if (!IsSurvival())
	{
		Slot.Transform = PickBotSpawnTransform(Slot.Transform.GetLocation());
	}

	APDCharacter* NewBot = SpawnBotAtTransform(Slot.Transform, Slot.Archetype, true);
	if (NewBot == nullptr)
	{
		// Spawn failed (class missing): try again after the delay.
		if (UWorld* World = GetWorld())
		{
			const float Delay = FMath::Max(BotRespawnDelay, 0.05f);
			World->GetTimerManager().SetTimer(Slot.RespawnTimer, FTimerDelegate::CreateWeakLambda(this, [this, SlotIndex]() { RespawnBotSlot(SlotIndex); }), Delay, false);
		}
		return;
	}
	Slot.Pawn = NewBot;
	ProcessDeadBots();

	bool bReplaced = false;
	for (TObjectPtr<APawn>& Entry : SpawnedBots)
	{
		if (!IsValid(Entry))
		{
			Entry = NewBot;
			bReplaced = true;
			break;
		}
	}
	if (!bReplaced)
	{
		SpawnedBots.Add(NewBot);
	}
	UE_LOG(LogPD, Log, TEXT("PDGameMode: bot respawned at slot %d (archetype %d)."), SlotIndex, Slot.Archetype);
}

void APDGameMode::RunStickyTest()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;

	// First alive bot is the target; lead the throw by 0.15 s of its current velocity.
	APDCharacter* TargetBot = nullptr;
	for (const FPDBotSlot& Slot : BotSlots)
	{
		APDCharacter* Bot = Slot.Pawn.Get();
		if (IsValid(Bot) && !Bot->IsDead())
		{
			TargetBot = Bot;
			break;
		}
	}
	if (PlayerChar == nullptr || TargetBot == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDGameMode: StickyTest skipped (player=%s bot=%s)."), *GetNameSafe(PlayerChar), *GetNameSafe(TargetBot));
		return;
	}

	const FVector Target = TargetBot->GetActorLocation() + TargetBot->GetVelocity() * 0.15f;
	const FVector SpawnLoc = Target + FVector(260.f, 0.f, 0.f);
	const FVector Direction = (Target - SpawnLoc).GetSafeNormal();
	APDThrowable* Sticky = APDThrowable::SpawnThrowable(World, EPDThrowableKind::StickyMine, SpawnLoc, Direction * 1700.f, PlayerChar, PlayerChar->GetController());
	UE_LOG(LogPD, Log, TEXT("PDGameMode: StickyTest spawned sticky=%s at (%.0f,%.0f,%.0f) toward (%.0f,%.0f,%.0f) bot=%s."),
		*GetNameSafe(Sticky), SpawnLoc.X, SpawnLoc.Y, SpawnLoc.Z, Target.X, Target.Y, Target.Z, *TargetBot->GetName());
}

void APDGameMode::SetDifficulty(EPDDifficulty NewDifficulty)
{
	Difficulty = static_cast<EPDDifficulty>(FMath::Clamp(static_cast<int32>(NewDifficulty), 0, 2));
	if (GConfig)
	{
		GConfig->SetInt(PDGameSettingsSection, PDDifficultyKey, static_cast<int32>(Difficulty), GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDGameMode: difficulty=%d"), static_cast<int32>(Difficulty));
}

void APDGameMode::SetRequestedBotCount(int32 NewCount)
{
	RequestedBotCount = FMath::Clamp(NewCount, PDMinRequestedBots, PDMaxRequestedBots);
	if (GConfig)
	{
		GConfig->SetInt(PDGameSettingsSection, PDBotCountKey, RequestedBotCount, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	UE_LOG(LogPD, Log, TEXT("PDGameMode: requested bot count=%d"), RequestedBotCount);
}

// ------------------------------------------------------------------ Developer mode

void APDGameMode::SetDeveloperMode(bool bNewEnabled)
{
	ApplyDeveloperModeSetting(bNewEnabled, true);
}

void APDGameMode::ApplyDeveloperModeSetting(bool bNewEnabled, bool bSave)
{
	bDeveloperMode = bNewEnabled;
	if (bSave && GConfig)
	{
		GConfig->SetBool(PDGameSettingsSection, PDDeveloperModeKey, bDeveloperMode, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	ApplyDeveloperModeToPlayer();
	UE_LOG(LogPD, Log, TEXT("PDGameMode: developer mode=%d"), bDeveloperMode ? 1 : 0);
}

void APDGameMode::ApplyDeveloperModeToPlayer()
{
	// The possessed pawn, or the hidden driver character while the player drives or flies a vehicle.
	APDCharacter* PlayerChar = GetPlayerCharacter();
	UPDHealthComponent* Health = PlayerChar ? PlayerChar->GetHealthComponent() : nullptr;
	UPDWeaponComponent* Weapon = PlayerChar ? PlayerChar->GetWeaponComponent() : nullptr;
	UPDEquipmentComponent* Equipment = PlayerChar ? PlayerChar->GetEquipmentComponent() : nullptr;

	bool bChanged = false;
	if (Health != nullptr && Health->IsInvulnerable() != bDeveloperMode)
	{
		Health->SetInvulnerable(bDeveloperMode);
		bChanged = true;
	}
	if (Weapon != nullptr && Weapon->IsInfiniteAmmo() != bDeveloperMode)
	{
		Weapon->SetInfiniteAmmo(bDeveloperMode);
		bChanged = true;
	}
	if (Equipment != nullptr && Equipment->IsInfiniteCharges() != bDeveloperMode)
	{
		Equipment->SetInfiniteCharges(bDeveloperMode);
		bChanged = true;
	}

	if (bDeveloperMode)
	{
		// Turning developer mode on (or binding a fresh pawn while it is on): full health and the M32 in hand.
		// SetInfiniteAmmo(true) above already filled every magazine and reserve, and nothing uses ammo while it is on.
		if (Health != nullptr && !Health->IsDead() && Health->GetHealth() < Health->GetMaxHealth())
		{
			Health->ResetHealth();
		}
		if (Weapon != nullptr && Weapon->GetCurrentWeaponId() != FName(PDDevGrenadeLauncherId) && Weapon->SelectWeaponById(PDDevGrenadeLauncherId))
		{
			UE_LOG(LogPD, Log, TEXT("PDDev: equipped %s."), *Weapon->GetCurrentWeaponName());
		}
	}

	if (bChanged)
	{
		UE_LOG(LogPD, Log, TEXT("PDDev: applied dev=%d to %s (invulnerable=%d infiniteAmmo=%d)"),
			bDeveloperMode ? 1 : 0, *GetNameSafe(PlayerChar),
			(Health && Health->IsInvulnerable()) ? 1 : 0, (Weapon && Weapon->IsInfiniteAmmo()) ? 1 : 0);
	}
}

// ?DevTest=1: enable developer mode (must equip the M32 Grenade Launcher), take 500 damage (must be ignored),
// fire slot 0 for 1.6 s (ammo must stay full), disable it, then take 10 damage (must hurt again).
// Logs PDDev: SELFTEST PASS or FAIL.
void APDGameMode::UpdateDevTest(float DeltaSeconds)
{
	if (!bDevTestEnabled || DevTestPhase >= 5)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
	UPDHealthComponent* Health = PlayerChar ? PlayerChar->GetHealthComponent() : nullptr;
	UPDWeaponComponent* Weapon = PlayerChar ? PlayerChar->GetWeaponComponent() : nullptr;
	if (PlayerChar == nullptr || Health == nullptr || Weapon == nullptr)
	{
		return; // Wait for the player pawn.
	}

	DevTestTime += DeltaSeconds;
	switch (DevTestPhase)
	{
	case 0:
		if (DevTestTime < 2.f)
		{
			break;
		}
		ApplyDeveloperModeSetting(true, false);
		bDevTestGrenadeLauncher = Weapon->GetCurrentWeaponId() == FName(PDDevGrenadeLauncherId);
		UE_LOG(LogPD, Log, TEXT("PDDev: test enabled developer mode (health=%.0f weapon=%s)"), Health->GetHealth(), *Weapon->GetCurrentWeaponName());
		DevTestPhase = 1;
		DevTestTime = 0.f;
		break;
	case 1:
		if (DevTestTime < 0.2f)
		{
			break;
		}
		Health->ApplyDirectDamage(500.f, PlayerChar->GetActorLocation(), this);
		bDevTestDamageBlocked = !Health->IsDead() && Health->GetHealth() >= Health->GetMaxHealth() - 0.01f;
		UE_LOG(LogPD, Log, TEXT("PDDev: 500 damage -> health=%.0f dead=%d blocked=%d"), Health->GetHealth(), Health->IsDead() ? 1 : 0, bDevTestDamageBlocked ? 1 : 0);
		// Fire slot 0 (M4A1, full-auto) so the ammo check covers continuous fire.
		Weapon->SelectWeaponSlot(0);
		DevTestMagazine = FMath::Max(1, Weapon->GetMagazineSize());
		Weapon->StartFire();
		DevTestPhase = 2;
		DevTestTime = 0.f;
		break;
	case 2:
		if (DevTestTime < 1.6f)
		{
			break;
		}
		Weapon->StopFire();
		bDevTestAmmoHeld = Weapon->IsInfiniteAmmo() && Weapon->GetCurrentAmmo() == DevTestMagazine && Weapon->GetCurrentAmmo() == Weapon->GetMagazineSize();
		UE_LOG(LogPD, Log, TEXT("PDDev: after firing ammo=%d/%d magazine=%d held=%d"), Weapon->GetCurrentAmmo(), Weapon->GetReserveAmmo(), DevTestMagazine, bDevTestAmmoHeld ? 1 : 0);
		DevTestPhase = 3;
		DevTestTime = 0.f;
		break;
	case 3:
		if (DevTestTime < 0.2f)
		{
			break;
		}
		ApplyDeveloperModeSetting(false, false);
		DevTestPhase = 4;
		DevTestTime = 0.f;
		break;
	case 4:
		if (DevTestTime < 0.2f)
		{
			break;
		}
		{
			const float Before = Health->GetHealth();
			Health->ApplyDirectDamage(10.f, PlayerChar->GetActorLocation(), this);
			const float After = Health->GetHealth();
			const bool bOffRestores = !Health->IsInvulnerable() && !Weapon->IsInfiniteAmmo() && After < Before - 0.01f;
			if (bDevTestDamageBlocked && bDevTestAmmoHeld && bOffRestores && bDevTestGrenadeLauncher)
			{
				UE_LOG(LogPD, Log, TEXT("PDDev: SELFTEST PASS health=%.0f ammo=%d/%d magazine=%d offcheck=%.0f-%.0f grenade=1"), After, Weapon->GetCurrentAmmo(), Weapon->GetReserveAmmo(), DevTestMagazine, Before, After);
			}
			else
			{
				UE_LOG(LogPD, Warning, TEXT("PDDev: SELFTEST FAIL: damageBlocked=%d ammoHeld=%d offRestores=%d grenade=%d"), bDevTestDamageBlocked ? 1 : 0, bDevTestAmmoHeld ? 1 : 0, bOffRestores ? 1 : 0, bDevTestGrenadeLauncher ? 1 : 0);
			}
			UE_LOG(LogPD, Log, TEXT("PDDev: test done"));
		}
		DevTestPhase = 5;
		break;
	default:
		break;
	}
}

// ?BotShowcase=1: spawns the 4 archetypes in front of the player, saves a lineup screenshot and a close-up
// of archetype 0. Screenshots are written without UI to Saved/Screenshots/PDBotShowcase*.png.
int32 APDGameMode::SpawnBotShowcase()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
	if (World == nullptr || PC == nullptr || PlayerChar == nullptr)
	{
		return 0;
	}

	const FVector PlayerLoc = PlayerChar->GetActorLocation();
	const FRotator FlatYaw(0.f, PC->GetControlRotation().Yaw, 0.f);
	const FRotationMatrix FlatMatrix(FlatYaw);
	const FVector Fwd = FlatMatrix.GetUnitAxis(EAxis::X);
	const FVector Right = FlatMatrix.GetUnitAxis(EAxis::Y);

	struct FPDShowcaseSlot
	{
		float Forward = 0.f;
		float Right = 0.f;
		int32 Archetype = 0;
	};
	static const FPDShowcaseSlot Slots[] = {
		{ 150.f, 0.f, 0 },
		{ 300.f, -90.f, 1 },
		{ 300.f, 90.f, 2 },
		{ 420.f, 0.f, 3 },
	};

	DestroyShowcaseBots();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const FPDShowcaseSlot& Slot : Slots)
	{
		const FVector Location = PlayerLoc + Fwd * Slot.Forward + Right * Slot.Right;
		const float FaceYaw = (PlayerLoc - Location).Rotation().Yaw;
		const FTransform SpawnTransform(FRotator(0.f, FaceYaw, 0.f), Location);
		APDCharacter* ShowBot = World->SpawnActor<APDCharacter>(APDCharacter::StaticClass(), SpawnTransform, SpawnParams);
		if (ShowBot == nullptr)
		{
			continue;
		}
		ShowBot->AIControllerClass = nullptr;
		ShowBot->AutoPossessAI = EAutoPossessAI::Disabled;
		ShowcaseBots.Add(ShowBot);
		PDBotAppearance::Attach(ShowBot, Slot.Archetype);
	}
	UE_LOG(LogPD, Log, TEXT("PDBotShowcase: spawned %d showcase bots."), ShowcaseBots.Num());
	return ShowcaseBots.Num();
}

void APDGameMode::DestroyShowcaseBots()
{
	for (TWeakObjectPtr<APDCharacter>& Old : ShowcaseBots)
	{
		if (APDCharacter* OldBot = Old.Get())
		{
			if (IsValid(OldBot))
			{
				OldBot->Destroy();
			}
		}
	}
	ShowcaseBots.Reset();
}

void APDGameMode::UpdateUITest(float DeltaSeconds)
{
	if (!bUITestEnabled || UITestPhase >= 8)
	{
		return;
	}
	UWorld* World = GetWorld();
	APDPlayerController* PC = World ? Cast<APDPlayerController>(World->GetFirstPlayerController()) : nullptr;
	if (PC == nullptr)
	{
		return;
	}
	auto RequestShot = [](const TCHAR* FileName)
	{
		const FString ShotPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / FileName);
		FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
		UE_LOG(LogPD, Log, TEXT("PDUITest: screenshot requested %s"), FileName);
	};
	UITestTime += DeltaSeconds;
	switch (UITestPhase)
	{
	case 0:
		if (UITestTime < 1.5f)
		{
			break;
		}
		RequestShot(TEXT("PDUIHud.png"));
		UITestTime = 0.f;
		UITestPhase = 1;
		break;
	case 1:
		if (UITestTime < 0.6f)
		{
			break;
		}
		PC->OpenPauseMenuForTest();
		UITestTime = 0.f;
		UITestPhase = 2;
		break;
	case 2:
		if (UITestTime < 0.9f)
		{
			break;
		}
		RequestShot(TEXT("PDUIMenu.png"));
		UITestTime = 0.f;
		UITestPhase = 3;
		break;
	case 3:
		if (UITestTime < 0.6f)
		{
			break;
		}
		PC->OpenStatsPageForTest();
		UITestTime = 0.f;
		UITestPhase = 4;
		break;
	case 4:
		if (UITestTime < 0.9f)
		{
			break;
		}
		RequestShot(TEXT("PDUIStats.png"));
		UITestTime = 0.f;
		UITestPhase = 5;
		break;
	case 5:
		// With ?KillTest=1 the cleared survival wave starts its next wave in this window before the match ends.
		if (UITestTime < 1.6f)
		{
			break;
		}
		PC->ClosePauseMenuForTest();
		EndMatch();
		UITestTime = 0.f;
		UITestPhase = 6;
		break;
	case 6:
		if (UITestTime < 1.2f)
		{
			break;
		}
		RequestShot(TEXT("PDUIEnd.png"));
		UITestTime = 0.f;
		UITestPhase = 7;
		break;
	default:
		if (UITestTime < 0.8f)
		{
			break;
		}
		UE_LOG(LogPD, Log, TEXT("PDUITest: done."));
		UITestTime = 0.f;
		UITestPhase = 8;
		break;
	}
}

void APDGameMode::UpdateBotShowcase(float DeltaSeconds)
{
	if (!bBotShowcaseEnabled || BotShowcasePhase >= 8)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
	if (World == nullptr || PC == nullptr || PlayerChar == nullptr)
	{
		return;
	}

	BotShowcaseTime += DeltaSeconds;
	switch (BotShowcasePhase)
	{
	case 0:
		if (BotShowcaseTime < 1.5f)
		{
			break;
		}
		if (SpawnBotShowcase() > 0)
		{
			BotShowcaseTime = 0.f;
			BotShowcasePhase = 1;
		}
		break;
	case 1:
		if (BotShowcaseTime < 1.5f)
		{
			break;
		}
		if (ShowcaseBots.Num() > 0 && ShowcaseBots[0].IsValid())
		{
			// Eye height is capsule half height (88) minus the camera eye offset (24) = 64 above the capsule centre.
			const FVector Eye = PlayerChar->GetActorLocation() + FVector(0.f, 0.f, 64.f);
			const FVector HeadTarget = ShowcaseBots[0]->GetActorLocation() + FVector(0.f, 0.f, 70.f);
			PC->SetControlRotation((HeadTarget - Eye).Rotation());
		}
		BotShowcaseTime = 0.f;
		BotShowcasePhase = 2;
		break;
	case 2:
		if (BotShowcaseTime < 1.2f)
		{
			break;
		}
		{
			const FString ShotPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/PDBotShowcase.png"));
			FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
			UE_LOG(LogPD, Log, TEXT("PDBotShowcase: screenshot requested %s"), *ShotPath);
		}
		BotShowcaseTime = 0.f;
		BotShowcasePhase = 3;
		break;
	case 3:
		if (BotShowcaseTime < 1.2f)
		{
			break;
		}
		if (ShowcaseBots.Num() > 0 && ShowcaseBots[0].IsValid())
		{
			// Close-up: step 85 cm in front of the first bot and look at its skull.
			APDCharacter* FrontBot = ShowcaseBots[0].Get();
			const FVector BotLoc = FrontBot->GetActorLocation();
			FVector ToPlayer = PlayerChar->GetActorLocation() - BotLoc;
			ToPlayer.Z = 0.f;
			ToPlayer = ToPlayer.GetSafeNormal();
			if (ToPlayer.IsNearlyZero())
			{
				ToPlayer = PlayerChar->GetActorForwardVector();
			}
			const FVector CloseLoc = BotLoc + ToPlayer * 85.f;
			PlayerChar->SetActorLocation(CloseLoc, false, nullptr, ETeleportType::TeleportPhysics);
			const FVector Eye = CloseLoc + FVector(0.f, 0.f, 64.f);
			const FVector HeadTarget = BotLoc + FVector(0.f, 0.f, 70.f);
			PC->SetControlRotation((HeadTarget - Eye).Rotation());
			BotShowcaseTime = 0.f;
			BotShowcasePhase = 4;
		}
		break;
	case 4:
		if (BotShowcaseTime < 0.5f)
		{
			break;
		}
		{
			const FString ShotPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/PDBotShowcaseClose.png"));
			FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
			UE_LOG(LogPD, Log, TEXT("PDBotShowcase: screenshot requested %s"), *ShotPath);
		}
		BotShowcaseTime = 0.f;
		BotShowcasePhase = 5;
		break;
	case 5:
		// Damage test: three hits on the first showcase bot (health 100 -> 25) show the hit flash, scorching and impact marks.
		if (BotShowcaseTime < 0.5f)
		{
			break;
		}
		if (ShowcaseBots.Num() > 0 && ShowcaseBots[0].IsValid())
		{
			APDCharacter* FrontBot = ShowcaseBots[0].Get();
			// Aim lower than the close-up: the impact marks are on the chest, so the damage screenshot must show it.
			const FVector ChestEye = PlayerChar->GetActorLocation() + FVector(0.f, 0.f, 64.f);
			PC->SetControlRotation(((FrontBot->GetActorLocation() + FVector(0.f, 0.f, 35.f)) - ChestEye).Rotation());
			if (UPDHealthComponent* BotHealth = FrontBot->FindComponentByClass<UPDHealthComponent>())
			{
				const FVector HitFrom = PlayerChar->GetActorLocation();
				for (int32 Hit = 0; Hit < 3; ++Hit)
				{
					BotHealth->ApplyDirectDamage(25.f, HitFrom, nullptr);
				}
				UE_LOG(LogPD, Log, TEXT("PDBotShowcase: damaged bot 0 (health %.0f / %.0f)."), BotHealth->GetHealth(), BotHealth->GetMaxHealth());
			}
		}
		BotShowcaseTime = 0.f;
		BotShowcasePhase = 6;
		break;
	case 6:
		// Short wait: the hit flash lasts 0.26 s, so the screenshot catches the flash, the scorch color and the marks.
		if (BotShowcaseTime < 0.03f)
		{
			break;
		}
		{
			const FString ShotPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/PDBotDamage.png"));
			FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
			UE_LOG(LogPD, Log, TEXT("PDBotShowcase: damage screenshot requested %s"), *ShotPath);
		}
		BotShowcaseTime = 0.f;
		BotShowcasePhase = 7;
		break;
	case 7:
		// Wait until the damage screenshot is written, then remove the showcase bots so they do not stay in the arena.
		if (BotShowcaseTime < 0.8f)
		{
			break;
		}
		DestroyShowcaseBots();
		BotShowcasePhase = 8;
		UE_LOG(LogPD, Log, TEXT("PDBotShowcase: showcase bots removed."));
		break;
	default:
		break;
	}
}


// ?ReviewTest=1: checks the review fixes. (1) Restart from the pause menu closes the menu, the stats page,
// the mouse cursor and the pause. (2) One blast destroys a vehicle and scores 250 once; a second blast
// on the wreck scores nothing. (3) Key rebinding: Reload R -> T -> R. (4) The controls page opens and closes.
// Logs PDReview: SELFTEST PASS/FAIL.
void APDGameMode::UpdateReviewTest(float DeltaSeconds)
{
	if (!bReviewTestEnabled || ReviewTestPhase >= 5)
	{
		return;
	}
	UWorld* World = GetWorld();
	APDPlayerController* PC = World ? Cast<APDPlayerController>(World->GetFirstPlayerController()) : nullptr;
	if (World == nullptr || PC == nullptr)
	{
		return;
	}
	ReviewTestTime += DeltaSeconds;
	switch (ReviewTestPhase)
	{
	case 0:
		if (ReviewTestTime < 2.0f)
		{
			break;
		}
		// Menu + stats page open, then Restart from the menu: everything must be closed again.
		PC->RestartFromMenuForTest();
		bReviewMenuOk = !PC->IsPauseMenuOpen() && !PC->IsStatsPageOpen() && !PC->bShowMouseCursor && !World->IsPaused();
		UE_LOG(LogPD, Log, TEXT("PDReview: menu restart ok=%d (menu=%d stats=%d cursor=%d paused=%d)"),
			bReviewMenuOk ? 1 : 0, PC->IsPauseMenuOpen() ? 1 : 0, PC->IsStatsPageOpen() ? 1 : 0, PC->bShowMouseCursor ? 1 : 0, World->IsPaused() ? 1 : 0);
		ReviewTestTime = 0.f;
		ReviewTestPhase = 1;
		break;
	case 1:
	{
		if (ReviewTestTime < 0.8f)
		{
			break;
		}
		// Destroy one vehicle with a blast: score +250 once and vehicles destroyed +1; a second blast scores nothing.
		APDVehicle* Target = nullptr;
		for (TActorIterator<APDVehicle> It(World); It; ++It)
		{
			if (IsValid(*It) && !It->IsDestroyedVehicle())
			{
				Target = *It;
				break;
			}
		}
		if (Target == nullptr)
		{
			bReviewScoreOk = false;
			UE_LOG(LogPD, Warning, TEXT("PDReview: no intact vehicle for the score test."));
			ReviewTestPhase = 4;
			break;
		}
		ReviewScoreBefore = PlayerScore;
		ReviewVehiclesBefore = VehiclesDestroyedTotal;
		const FVector TargetLocation = Target->GetActorLocation();
		const int32 HitsFirst = DamageVehiclesInRadius(TargetLocation, 60.f, 5000.f, nullptr);
		const int32 ScoreAfterFirst = PlayerScore;
		const int32 HitsSecond = DamageVehiclesInRadius(TargetLocation, 60.f, 5000.f, nullptr);
		const int32 ScoreAfterSecond = PlayerScore;
		const bool bDestroyed = IsValid(Target) && Target->IsDestroyedVehicle();
		bReviewScoreOk = bDestroyed && HitsFirst == 1 && HitsSecond == 0
			&& (ScoreAfterFirst - ReviewScoreBefore) == 250 && ScoreAfterSecond == ScoreAfterFirst
			&& (VehiclesDestroyedTotal - ReviewVehiclesBefore) == 1;
		UE_LOG(LogPD, Log, TEXT("PDReview: vehicle blast ok=%d destroyed=%d hits=%d+%d score=%d->%d->%d vehiclesTotal=%d->%d"),
			bReviewScoreOk ? 1 : 0, bDestroyed ? 1 : 0, HitsFirst, HitsSecond, ReviewScoreBefore, ScoreAfterFirst, ScoreAfterSecond, ReviewVehiclesBefore, VehiclesDestroyedTotal);
		ReviewTestTime = 0.f;
		ReviewTestPhase = 2;
		break;
	}
	case 2:
	{
		if (ReviewTestTime < 0.4f)
		{
			break;
		}
		// Key rebinding: Reload R -> T -> R.
		bReviewRebindOk = PC->RebindKeyForTest(7, EKeys::T) && PC->GetBoundKey(7) == EKeys::T;
		const bool bRestored = PC->RebindKeyForTest(7, EKeys::R) && PC->GetBoundKey(7) == EKeys::R;
		bReviewRebindOk = bReviewRebindOk && bRestored;
		UE_LOG(LogPD, Log, TEXT("PDReview: rebind ok=%d"), bReviewRebindOk ? 1 : 0);
		// Controls page: open, save a screenshot with the HUD, then the menu closes it again.
		PC->OpenControlsPageForTest();
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/PDUIControls.png")), true, false);
		UE_LOG(LogPD, Log, TEXT("PDReview: controls page screenshot requested."));
		ReviewTestTime = 0.f;
		ReviewTestPhase = 3;
		break;
	}
	case 3:
		if (ReviewTestTime < 0.9f)
		{
			break;
		}
	{
		const bool bPageOpen = PC->IsControlsPageOpen();
		PC->ClosePauseMenuForTest();
		bReviewControlsOk = bPageOpen && !PC->IsControlsPageOpen() && !PC->IsPauseMenuOpen() && !PC->bShowMouseCursor;
		UE_LOG(LogPD, Log, TEXT("PDReview: controls page ok=%d"), bReviewControlsOk ? 1 : 0);
		ReviewTestTime = 0.f;
		ReviewTestPhase = 4;
		break;
	}
	case 4:
		if (ReviewTestTime < 0.3f)
		{
			break;
		}
		if (bReviewMenuOk && bReviewScoreOk && bReviewRebindOk && bReviewControlsOk)
		{
			UE_LOG(LogPD, Log, TEXT("PDReview: SELFTEST PASS menu=1 score=1 rebind=1 controls=1"));
		}
		else
		{
			UE_LOG(LogPD, Warning, TEXT("PDReview: SELFTEST FAIL menu=%d score=%d rebind=%d controls=%d"),
				bReviewMenuOk ? 1 : 0, bReviewScoreOk ? 1 : 0, bReviewRebindOk ? 1 : 0, bReviewControlsOk ? 1 : 0);
		}
		UE_LOG(LogPD, Log, TEXT("PDReview: test done"));
		ReviewTestPhase = 5;
		break;
	}
}

// ?MapTest=1: selects Manhattan Night in the pause menu Map row and restarts through the menu restart path;
// the controller must load that map (PDMatch: loading map PD_ManhattanNight). The new map gets ?AutoQuit=6.
void APDGameMode::UpdateMapTest(float DeltaSeconds)
{
	if (!bMapTestEnabled || bMapTestDone)
	{
		return;
	}
	UWorld* World = GetWorld();
	APDPlayerController* PC = World ? Cast<APDPlayerController>(World->GetFirstPlayerController()) : nullptr;
	if (PC == nullptr)
	{
		return;
	}
	MapTestTime += DeltaSeconds;
	if (MapTestTime < 2.5f)
	{
		return;
	}
	bMapTestDone = true;
	PC->RestartWithMapForTest(1, TEXT("AutoQuit=6"));
}

int32 APDGameMode::GetZoneTargetScore() const
{
	return PDZoneTargetScore;
}

// Hold the zone: +5 points per second while the player stands inside the zone; the match ends at 150.
void APDGameMode::UpdateHoldZone(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const APDCharacter* PlayerChar = GetPlayerCharacter();
	if (Pawn == nullptr || PlayerChar == nullptr || PlayerChar->IsDead())
	{
		bWasInZone = false;
		return;
	}
	const bool bInZone = FVector::Dist2D(Pawn->GetActorLocation(), ZoneCenter) <= HoldZoneRadius;
	if (bInZone != bWasInZone)
	{
		bWasInZone = bInZone;
		UE_LOG(LogPD, Log, TEXT("PDGameMode: player %s the zone (score %d / %d)."), bInZone ? TEXT("entered") : TEXT("left"), GetZoneScore(), PDZoneTargetScore);
		if (bInZone)
		{
			PlayPlayerCue2D(EPDAudioCue::WaveStart);
		}
	}
	if (!bInZone)
	{
		return;
	}
	ZoneScore += PDZoneScorePerSecond * DeltaSeconds;
	if (ZoneScore >= static_cast<float>(PDZoneTargetScore))
	{
		ZoneScore = static_cast<float>(PDZoneTargetScore);
		UE_LOG(LogPD, Log, TEXT("PDGameMode: zone held, score %d / %d."), GetZoneScore(), PDZoneTargetScore);
		EndMatch();
	}
}

void APDGameMode::PickZoneCenter()
{
	UWorld* World = GetWorld();
	ZoneCenter = FVector::ZeroVector;
	if (World == nullptr)
	{
		return;
	}
	FVector Candidate = FVector::ZeroVector;
	if (BotSpawnPool.Num() > 0)
	{
		Candidate = BotSpawnPool[0].GetLocation();
	}
	else
	{
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				Candidate = It->GetActorLocation();
				break;
			}
		}
	}
	FHitResult FloorHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PDZoneFloor), false);
	if (World->LineTraceSingleByChannel(FloorHit, Candidate + FVector(0.f, 0.f, 100.f), Candidate - FVector(0.f, 0.f, 2000.f), ECC_WorldStatic, QueryParams))
	{
		ZoneCenter = FloorHit.ImpactPoint;
	}
	else
	{
		ZoneCenter = Candidate;
	}
	UE_LOG(LogPD, Log, TEXT("PDGameMode: hold zone at (%.0f,%.0f,%.0f) radius %.0f."), ZoneCenter.X, ZoneCenter.Y, ZoneCenter.Z, HoldZoneRadius);
}

void APDGameMode::StartAmbientNoise()
{
	UWorld* World = GetWorld();
	if (World == nullptr || AmbientAirAudio != nullptr)
	{
		return;
	}
	USoundBase* Wave = LoadObject<USoundBase>(nullptr, PDAmbientAirAsset);
	if (Wave == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDGameMode: ambient noise wave missing: %s"), PDAmbientAirAsset);
		return;
	}
	AmbientAirAudio = UGameplayStatics::SpawnSound2D(World, Wave, PDAmbientAirVolume, 1.f, 0.f, nullptr, false, false);
	UE_LOG(LogPD, Log, TEXT("PDGameMode: ambient noise started on %s."), *World->GetMapName());
}

void APDGameMode::StartNightAmbient()
{
	UWorld* World = GetWorld();
	if (World == nullptr || AmbientAudio != nullptr)
	{
		return;
	}
	const FString MapName = World->GetMapName();
	if (!MapName.Contains(TEXT("Night")))
	{
		return;
	}
	USoundBase* Wave = LoadObject<USoundBase>(nullptr, PDAmbientNightAsset);
	if (Wave == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDGameMode: ambient night wave missing: %s"), PDAmbientNightAsset);
		return;
	}
	AmbientAudio = UGameplayStatics::SpawnSound2D(World, Wave, PDAmbientNightVolume, 1.f, 0.f, nullptr, false, false);
	UE_LOG(LogPD, Log, TEXT("PDGameMode: night ambient started on %s."), *MapName);
}

// ------------------------------------------------------------------ Start weapon and unlocks

int32 APDGameMode::GetWeaponUnlockKills(int32 WeaponIndex) const
{
	return WeaponIndex <= 2 ? 0 : (WeaponIndex - 2) * 20;
}

int32 APDGameMode::GetUnlockedWeaponCount() const
{
	const int32 Count = PDWeaponCatalog::GetWeaponCount();
	int32 Unlocked = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (TotalKills >= GetWeaponUnlockKills(Index))
		{
			++Unlocked;
		}
		else
		{
			break;
		}
	}
	return FMath::Max(Unlocked, 1);
}

void APDGameMode::SetStartWeaponIndex(int32 NewIndex)
{
	const int32 Unlocked = GetUnlockedWeaponCount();
	SelectedStartWeapon = ((NewIndex % Unlocked) + Unlocked) % Unlocked;
	if (GConfig)
	{
		GConfig->SetInt(PDGameSettingsSection, PDStartWeaponKey, SelectedStartWeapon, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	ApplyStartWeaponToPlayer();
	UE_LOG(LogPD, Log, TEXT("PDGameMode: start weapon slot=%d (%d unlocked)."), SelectedStartWeapon, Unlocked);
}

void APDGameMode::ApplyStartWeaponToPlayer()
{
	if (bDeveloperMode)
	{
		return;
	}
	APDCharacter* PlayerChar = GetPlayerCharacter();
	UPDWeaponComponent* Weapon = PlayerChar ? PlayerChar->GetWeaponComponent() : nullptr;
	if (Weapon == nullptr)
	{
		return;
	}
	const int32 Index = FMath::Clamp(SelectedStartWeapon, 0, FMath::Max(0, GetUnlockedWeaponCount() - 1));
	if (Index < Weapon->GetWeaponCount() && Weapon->GetWeaponSlotIndex() != Index)
	{
		Weapon->SelectWeaponSlot(Index);
	}
}

void APDGameMode::ResetGameSettings()
{
	GameModeType = EPDGameModeType::KillTarget;
	Difficulty = EPDDifficulty::Normal;
	RequestedBotCount = 4;
	SelectedStartWeapon = 0;
	if (GConfig)
	{
		GConfig->SetInt(PDGameSettingsSection, PDGameModeKey, static_cast<int32>(GameModeType), GGameUserSettingsIni);
		GConfig->SetInt(PDGameSettingsSection, PDDifficultyKey, static_cast<int32>(Difficulty), GGameUserSettingsIni);
		GConfig->SetInt(PDGameSettingsSection, PDBotCountKey, RequestedBotCount, GGameUserSettingsIni);
		GConfig->SetInt(PDGameSettingsSection, PDStartWeaponKey, SelectedStartWeapon, GGameUserSettingsIni);
		GConfig->Flush(false, *GGameUserSettingsIni);
	}
	ApplyDeveloperModeSetting(false, true);
	UE_LOG(LogPD, Log, TEXT("PDGameMode: game settings reset to defaults."));
}

void APDGameMode::LoadStats()
{
	for (int32 Index = 0; Index < 3; ++Index)
	{
		BestKillsByDifficulty[Index] = 0;
		BestTimeByDifficulty[Index] = 0.f;
		BestWaveByDifficulty[Index] = 0;
		BestScoreByDifficulty[Index] = 0;
	}
	TotalKills = 0;
	MatchesPlayed = 0;
	PropsDestroyedTotal = 0;
	VehiclesDestroyedTotal = 0;
	TotalScore = 0;
	TotalDamageTaken = 0;
	if (!UGameplayStatics::DoesSaveGameExist(PDGameSaveSlotName, 0))
	{
		UE_LOG(LogPD, Log, TEXT("PDGameMode: no saved stats yet."));
		return;
	}
	UPDGameSave* Loaded = Cast<UPDGameSave>(UGameplayStatics::LoadGameFromSlot(PDGameSaveSlotName, 0));
	if (Loaded == nullptr)
	{
		UE_LOG(LogPD, Warning, TEXT("PDGameMode: failed to load save slot %s."), PDGameSaveSlotName);
		return;
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		BestKillsByDifficulty[Index] = FMath::Max(0, Loaded->BestKillsByDifficulty[Index]);
		BestTimeByDifficulty[Index] = FMath::Max(0.f, Loaded->BestTimeByDifficulty[Index]);
		BestWaveByDifficulty[Index] = FMath::Max(0, Loaded->BestWaveByDifficulty[Index]);
		BestScoreByDifficulty[Index] = FMath::Max(0, Loaded->BestScoreByDifficulty[Index]);
	}
	// Old saves stored one global best: keep it as the Normal difficulty best.
	if (BestKillsByDifficulty[0] == 0 && BestKillsByDifficulty[1] == 0 && BestKillsByDifficulty[2] == 0 && Loaded->BestKills > 0)
	{
		BestKillsByDifficulty[1] = Loaded->BestKills;
		BestTimeByDifficulty[1] = FMath::Max(0.f, Loaded->BestTimeSeconds);
	}
	TotalKills = FMath::Max(0, Loaded->TotalKills);
	MatchesPlayed = FMath::Max(0, Loaded->MatchesPlayed);
	PropsDestroyedTotal = FMath::Max(0, Loaded->PropsDestroyed);
	VehiclesDestroyedTotal = FMath::Max(0, Loaded->VehiclesDestroyed);
	TotalScore = FMath::Max(0, Loaded->TotalScore);
	TotalDamageTaken = FMath::Max(0, Loaded->TotalDamageTaken);
	UE_LOG(LogPD, Log, TEXT("PDGameMode: stats loaded best(Normal)=%d besttime(Normal)=%.1f total=%d matches=%d props=%d vehicles=%d"),
		BestKillsByDifficulty[1], BestTimeByDifficulty[1], TotalKills, MatchesPlayed, PropsDestroyedTotal, VehiclesDestroyedTotal);
}

void APDGameMode::SaveStats() const
{
	UPDGameSave* SaveObject = NewObject<UPDGameSave>(GetTransientPackage());
	for (int32 Index = 0; Index < 3; ++Index)
	{
		SaveObject->BestKillsByDifficulty[Index] = BestKillsByDifficulty[Index];
		SaveObject->BestTimeByDifficulty[Index] = BestTimeByDifficulty[Index];
		SaveObject->BestWaveByDifficulty[Index] = BestWaveByDifficulty[Index];
		SaveObject->BestScoreByDifficulty[Index] = BestScoreByDifficulty[Index];
	}
	SaveObject->BestKills = BestKillsByDifficulty[1];
	SaveObject->BestTimeSeconds = BestTimeByDifficulty[1];
	SaveObject->TotalKills = TotalKills;
	SaveObject->MatchesPlayed = MatchesPlayed;
	SaveObject->PropsDestroyed = PropsDestroyedTotal;
	SaveObject->VehiclesDestroyed = VehiclesDestroyedTotal;
	SaveObject->TotalScore = TotalScore;
	SaveObject->TotalDamageTaken = TotalDamageTaken;
	if (!UGameplayStatics::SaveGameToSlot(SaveObject, PDGameSaveSlotName, 0))
	{
		UE_LOG(LogPD, Warning, TEXT("PDGameMode: failed to save stats to slot %s."), PDGameSaveSlotName);
	}
}

void APDGameMode::EndMatch()
{
	if (MatchPhase == EPDMatchPhase::Ended)
	{
		return;
	}
	MatchPhase = EPDMatchPhase::Ended;
	bSurvivalWavePending = false;
	bBossWave = false;
	BossHealthPercent = -1.f;
	ActiveBoss = nullptr;
	if (UWorld* World = GetWorld())
	{
		for (FPDBotSlot& Slot : BotSlots)
		{
			World->GetTimerManager().ClearTimer(Slot.RespawnTimer);
		}
		World->GetTimerManager().ClearTimer(SurvivalWaveTimer);
	}
	LastMatchTimeSeconds = MatchElapsedSeconds;

	const int32 DifficultySlot = GetDifficultySlot();
	bNewBest = false;
	if (IsSurvival())
	{
		// Survival best = highest wave reached on this difficulty.
		if (SurvivalWave > BestWaveByDifficulty[DifficultySlot])
		{
			BestWaveByDifficulty[DifficultySlot] = SurvivalWave;
			bNewBest = true;
		}
	}
	else if (IsHoldZone())
	{
		// Hold Zone: the score best below is the only best for this mode.
		bNewBest = PlayerScore > BestScoreByDifficulty[DifficultySlot];
	}
	else
	{
		// Best run = most kills, then fastest time to that kill count (per difficulty).
		const int32 BestKills = BestKillsByDifficulty[DifficultySlot];
		const float BestTime = BestTimeByDifficulty[DifficultySlot];
		const bool bFirstBest = BestKills <= 0;
		const bool bMoreKills = PlayerKills > BestKills;
		const bool bSameKillsFaster = PlayerKills == BestKills && (BestTime <= 0.f || LastMatchTimeSeconds < BestTime);
		bNewBest = bFirstBest || bMoreKills || bSameKillsFaster;
		if (bFirstBest || bMoreKills)
		{
			BestKillsByDifficulty[DifficultySlot] = PlayerKills;
			BestTimeByDifficulty[DifficultySlot] = LastMatchTimeSeconds;
		}
		else if (bSameKillsFaster)
		{
			BestTimeByDifficulty[DifficultySlot] = LastMatchTimeSeconds;
		}
	}
	if (PlayerScore > BestScoreByDifficulty[DifficultySlot])
	{
		BestScoreByDifficulty[DifficultySlot] = PlayerScore;
	}
	TotalKills += PlayerKills;
	TotalScore += PlayerScore;
	TotalDamageTaken += FMath::RoundToInt(MatchDamageTaken);
	++MatchesPlayed;
	SaveStats();
	UE_LOG(LogPD, Log, TEXT("PDGameMode: match ended mode=%s kills=%d wave=%d score=%d time=%.1f newbest=%d accuracy=%d dealt=%.0f taken=%.0f props=%d vehicles=%d"),
		PDGameModeLogName(GameModeType), PlayerKills, SurvivalWave, PlayerScore, LastMatchTimeSeconds, bNewBest ? 1 : 0,
		GetAccuracyPercent(), MatchDamageDealt, MatchDamageTaken, MatchPropsDestroyed, MatchVehiclesDestroyed);
}

void APDGameMode::RestartMatch()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	// Stop pending respawn timers and remove the old bots.
	for (FPDBotSlot& Slot : BotSlots)
	{
		World->GetTimerManager().ClearTimer(Slot.RespawnTimer);
	}
	for (TObjectPtr<APawn>& Entry : SpawnedBots)
	{
		if (IsValid(Entry))
		{
			// Destroy the bot's AI controller too, or every restart leaves one more controller in the world.
			if (AController* BotController = Entry->GetController())
			{
				BotController->Destroy();
			}
			Entry->Destroy();
		}
	}
	SpawnedBots.Reset();
	BotSlots.Reset();

	// Give the player back to foot first so a driver character is not left hidden in an old vehicle.
	APlayerController* PC = World->GetFirstPlayerController();
	if (PC)
	{
		if (APDVehicle* Vehicle = Cast<APDVehicle>(PC->GetPawn()))
		{
			Vehicle->ForceExitVehicle(PC);
		}
		APDCharacter* PlayerChar = Cast<APDCharacter>(PC->GetPawn());
		if (PlayerChar == nullptr || PlayerChar->IsDead())
		{
			RespawnPlayer(PC);
		}
	}

	// Fresh vehicles and a fresh match.
	for (TActorIterator<APDVehicle> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			It->Destroy();
		}
	}
	PlayerKills = 0;
	PlayerScore = 0;
	DestructionCombo = 0;
	ComboLastTime = -1000.0;
	ScorePopups.Reset();
	MatchShotsFired = 0;
	MatchShotsHit = 0;
	MatchDamageDealt = 0.f;
	MatchDamageTaken = 0.f;
	MatchPropsDestroyed = 0;
	MatchVehiclesDestroyed = 0;
	KillFeed.Reset();
	KillFeedSerial = 0;
	bWasPlayerDead = false;
	CampaignMission = 0;
	CampaignAdvanceTimer = 0.f;
	bCampaignMissionDone = false;
	CampaignKillsStart = 0;
	CampaignPropsStart = 0;
	CampaignZoneSeconds = 0.f;
	bCampaignBossDefeated = false;
	bBossWave = false;
	BossHealthPercent = -1.f;
	ActiveBoss = nullptr;
	for (const TWeakObjectPtr<APDHealthPickup>& Pickup : ActivePickups)
	{
		if (APDHealthPickup* OldPickup = Pickup.Get())
		{
			OldPickup->Destroy();
		}
	}
	ActivePickups.Reset();
	SurvivalWave = 1;
	bSurvivalWavePending = false;
	ZoneScore = 0.f;
	bWasInZone = false;
	World->GetTimerManager().ClearTimer(SurvivalWaveTimer);
	MatchElapsedSeconds = 0.f;
	LastMatchTimeSeconds = 0.f;
	bNewBest = false;
	MatchPhase = EPDMatchPhase::Playing;
	LastMOABTime = -1000.f;
	TestBotCount = FMath::Clamp(RequestedBotCount, PDMinRequestedBots, PDMaxRequestedBots);

	SpawnVehicles();
	SpawnTestBots();
	if (IsHoldZone() || IsCampaign())
	{
		PickZoneCenter();
	}
	if (IsCampaign())
	{
		StartCampaignMission(1);
	}
	UE_LOG(LogPD, Log, TEXT("PDGameMode: match restarted bots=%d requested=%d mode=%s"), TestBotCount, RequestedBotCount, PDGameModeLogName(GameModeType));
}

void APDGameMode::UpdateVehicleTest(float DeltaSeconds)
{
	if (!bVehicleTestEnabled || bVehicleTestDone)
	{
		return;
	}
	VehicleTestTime += DeltaSeconds;
	if (VehicleTestTime < 1.f)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC == nullptr)
	{
		return;
	}
	// The test enters vehicles (the pawn stops being a character), so keep the first character pointer for the whole test.
	if (!VehicleTestCharacter.IsValid())
	{
		APDCharacter* Character = Cast<APDCharacter>(PC->GetPawn());
		if (Character == nullptr || Character->IsDead())
		{
			return;
		}
		VehicleTestCharacter = Character;
	}
	if (!APDVehicle::TickSelfTest(VehicleTestCharacter.Get(), PC, DeltaSeconds))
	{
		bVehicleTestDone = true;
		UE_LOG(LogPD, Log, TEXT("PDGameMode: vehicle self-test done."));
	}
}
