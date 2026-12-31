#include "Audio/PDAudioManagerComponent.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProjectDestruction.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "PDPlayerController.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr float PDInitialCueTime = -1000.f;
	constexpr float PDMinPitchClamp = 0.01f;
	constexpr float PDFootstepVolumeWalk = 0.9f;
	constexpr float PDFootstepVolumeSprint = 1.3f;
	constexpr float PDFootstepPitchSprint = 1.08f;
	constexpr float PDShellCasingVolume = 0.8f;
	constexpr float PDGunfireVolumeFirstPerson = 1.05f;
	constexpr float PDGunfireVolumeThirdPerson = 0.85f;

	// Dynamic music: calm / combat targets, title screen level, fade speed, sting and combat detection.
	constexpr float PDMusicCalmVolume = 0.30f;
	constexpr float PDMusicCombatVolume = 0.42f;
	constexpr float PDMusicTitleVolume = 0.26f;
	constexpr float PDMusicFadeSpeed = 2.2f;
	constexpr float PDMusicStingVolume = 0.9f;
	constexpr float PDMusicStopThreshold = 0.002f;
	constexpr float PDCombatBotRadius = 1500.f;
	constexpr float PDCombatHoldSeconds = 4.0f;
	constexpr float PDMusicTickInterval = 0.05f;

	/** Maps a weapon sound class to its gunfire cue. */
	EPDAudioCue GunfireCueForClass(EPDWeaponSoundClass SoundClass)
	{
		switch (SoundClass)
		{
		case EPDWeaponSoundClass::Pistol: return EPDAudioCue::GunfirePistol;
		case EPDWeaponSoundClass::Magnum: return EPDAudioCue::GunfireMagnum;
		case EPDWeaponSoundClass::SMG: return EPDAudioCue::GunfireSMG;
		case EPDWeaponSoundClass::Shotgun: return EPDAudioCue::GunfireShotgun;
		case EPDWeaponSoundClass::LMG: return EPDAudioCue::GunfireLMG;
		case EPDWeaponSoundClass::Sniper: return EPDAudioCue::GunfireSniper;
		case EPDWeaponSoundClass::Launcher: return EPDAudioCue::GunfireLauncher;
		case EPDWeaponSoundClass::Rifle:
		default: return EPDAudioCue::GunfireRifle;
		}
	}
	constexpr float PDMaxLandingSpeed = 900.f;

	// Shared 3D falloff: full volume inside the sphere radius, then linear fade to silence over the falloff distance.
	constexpr float PDAttenuationSphereRadius = 300.f;
	constexpr float PDAttenuationFalloffDistance = 2700.f;
	constexpr float PDAttenuationAtMaxdB = -60.f;

	/** Adds a default cue entry when the sound asset exists under /Game/PD/Audio. */
	void AddDefaultCue(TMap<EPDAudioCue, FPDAudioCueSettings>& InOutCues, EPDAudioCue Cue, const TCHAR* AssetPath, float Volume, float MinPitch, float MaxPitch, float MinRetriggerInterval)
	{
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, AssetPath))
		{
			FPDAudioCueSettings Settings;
			Settings.Sound = Sound;
			Settings.VolumeMultiplier = Volume;
			Settings.MinPitch = MinPitch;
			Settings.MaxPitch = MaxPitch;
			Settings.MinRetriggerInterval = MinRetriggerInterval;
			InOutCues.Add(Cue, Settings);
		}
	}
}

UPDAudioManagerComponent::UPDAudioManagerComponent()
{
	// Light music tick (20 Hz). Gameplay cues stay event-driven. Ticks while paused so the title music starts on the start screen.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.TickInterval = PDMusicTickInterval;
	PitchStream.Initialize(0);

	// One shared attenuation subobject on the class defaults: no per-instance allocation and no extra asset.
	DefaultAttenuation = CreateDefaultSubobject<USoundAttenuation>(TEXT("DefaultAttenuation"));
	if (DefaultAttenuation)
	{
		FSoundAttenuationSettings& Settings = DefaultAttenuation->Attenuation;
		Settings.bAttenuate = true;
		Settings.bSpatialize = true;
		Settings.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector(PDAttenuationSphereRadius, 0.f, 0.f);
		Settings.FalloffDistance = PDAttenuationFalloffDistance;
		Settings.dBAttenuationAtMax = PDAttenuationAtMaxdB;
	}
	for (int32 Index = 0; Index < PDAudioCues::Count; ++Index)
	{
		LastPlayTime[Index] = PDInitialCueTime;
	}
}

void UPDAudioManagerComponent::BeginPlay()
{
	Super::BeginPlay();

	for (int32 Index = 0; Index < PDAudioCues::Count; ++Index)
	{
		LastPlayTime[Index] = PDInitialCueTime;
	}

	const FName SeedName = GetOwner() ? GetOwner()->GetFName() : FName(NAME_None);
	PitchStream.Initialize(static_cast<int32>(GetTypeHash(SeedName)) + 20261229);

	// Default cue table built from the sound cues generated under /Game/PD/Audio.
	if (CueSettings.Num() == 0)
	{
		AddDefaultCue(CueSettings, EPDAudioCue::Footstep, TEXT("/Game/PD/Audio/SC_Footstep.SC_Footstep"), 0.8f, 0.95f, 1.05f, 0.05f);
		AddDefaultCue(CueSettings, EPDAudioCue::Land, TEXT("/Game/PD/Audio/SC_Land.SC_Land"), 1.0f, 0.95f, 1.05f, 0.05f);
		AddDefaultCue(CueSettings, EPDAudioCue::ShellCasing, TEXT("/Game/PD/Audio/SC_ShellCasing.SC_ShellCasing"), 0.7f, 0.95f, 1.1f, 0.02f);
		// Per-weapon-class gunshots: waves imported under /Game/PD/Audio (see Tools/pd_audio.py).
		AddDefaultCue(CueSettings, EPDAudioCue::GunfirePistol, TEXT("/Game/PD/Audio/SW_GunfirePistol.SW_GunfirePistol"), 0.95f, 0.97f, 1.04f, 0.03f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireMagnum, TEXT("/Game/PD/Audio/SW_GunfireMagnum.SW_GunfireMagnum"), 1.15f, 0.97f, 1.03f, 0.03f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireSMG, TEXT("/Game/PD/Audio/SW_GunfireSMG.SW_GunfireSMG"), 0.85f, 0.97f, 1.04f, 0.025f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireShotgun, TEXT("/Game/PD/Audio/SW_GunfireShotgun.SW_GunfireShotgun"), 1.20f, 0.97f, 1.03f, 0.04f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireRifle, TEXT("/Game/PD/Audio/SW_GunfireRifle.SW_GunfireRifle"), 1.0f, 0.97f, 1.03f, 0.03f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireLMG, TEXT("/Game/PD/Audio/SW_GunfireLMG.SW_GunfireLMG"), 1.10f, 0.97f, 1.03f, 0.03f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireSniper, TEXT("/Game/PD/Audio/SW_GunfireSniper.SW_GunfireSniper"), 1.25f, 0.98f, 1.02f, 0.05f);
		AddDefaultCue(CueSettings, EPDAudioCue::GunfireLauncher, TEXT("/Game/PD/Audio/SW_GunfireLauncher.SW_GunfireLauncher"), 1.30f, 0.97f, 1.03f, 0.05f);
		AddDefaultCue(CueSettings, EPDAudioCue::HeadshotChime, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 0.9f, 0.98f, 1.02f, 0.02f);
		AddDefaultCue(CueSettings, EPDAudioCue::Reload, TEXT("/Game/PD/Audio/SC_Reload.SC_Reload"), 0.9f, 0.97f, 1.03f, 0.05f);
		AddDefaultCue(CueSettings, EPDAudioCue::Slide, TEXT("/Game/PD/Audio/SC_Slide.SC_Slide"), 0.9f, 0.97f, 1.03f, 0.1f);
		AddDefaultCue(CueSettings, EPDAudioCue::Mantle, TEXT("/Game/PD/Audio/SC_Mantle.SC_Mantle"), 0.9f, 0.97f, 1.03f, 0.1f);
		// Alert cues reuse the generated waves at other pitches: low health beep, wave start / clear tones, pickup blip.
		AddDefaultCue(CueSettings, EPDAudioCue::LowHealth, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 0.6f, 0.50f, 0.55f, 1.0f);
		AddDefaultCue(CueSettings, EPDAudioCue::WaveStart, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 1.0f, 0.72f, 0.78f, 0.2f);
		AddDefaultCue(CueSettings, EPDAudioCue::WaveClear, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 1.0f, 1.28f, 1.34f, 0.2f);
		AddDefaultCue(CueSettings, EPDAudioCue::Pickup, TEXT("/Game/PD/Audio/SC_Reload.SC_Reload"), 0.9f, 1.2f, 1.3f, 0.1f);
		// Bullet impacts: wall / prop hit and body hit (waves made by Tools/pd_audio.py).
		AddDefaultCue(CueSettings, EPDAudioCue::ImpactWall, TEXT("/Game/PD/Audio/SW_ImpactWall.SW_ImpactWall"), 0.7f, 0.92f, 1.08f, 0.02f);
		AddDefaultCue(CueSettings, EPDAudioCue::ImpactFlesh, TEXT("/Game/PD/Audio/SW_ImpactFlesh.SW_ImpactFlesh"), 0.75f, 0.92f, 1.06f, 0.02f);
		UE_LOG(LogPD, Verbose, TEXT("PDAudio: default cue table entries=%d"), CueSettings.Num());
	}
}

void UPDAudioManagerComponent::PlayCue(EPDAudioCue Cue, FVector Location, float VolumeMultiplier, float PitchMultiplier)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FPDAudioCueSettings* Settings = FindCueSettings(Cue);
	if (!Settings || !Settings->Sound)
	{
		return;
	}

	if (!PassRetriggerGuard(Cue, *Settings))
	{
		return;
	}

	const float FinalVolume = FMath::Max(0.f, VolumeMultiplier * Settings->VolumeMultiplier);
	const float FinalPitch = FMath::Max(PDMinPitchClamp, PitchMultiplier * NextPitch(*Settings));

	UGameplayStatics::SpawnSoundAtLocation(
		this,
		Settings->Sound,
		Location,
		FRotator::ZeroRotator,
		FinalVolume,
		FinalPitch,
		0.f,
		DefaultAttenuation);
}

void UPDAudioManagerComponent::PlayFootstep(FVector Location, bool bSprinting)
{
	PlayCue(
		EPDAudioCue::Footstep,
		Location,
		bSprinting ? PDFootstepVolumeSprint : PDFootstepVolumeWalk,
		bSprinting ? PDFootstepPitchSprint : 1.f);
}

void UPDAudioManagerComponent::PlayLand(FVector Location, float ImpactSpeed)
{
	const float LandVolume = FMath::Clamp(ImpactSpeed / PDMaxLandingSpeed, 0.35f, 1.5f);
	PlayCue(EPDAudioCue::Land, Location, LandVolume, 1.f);
}

void UPDAudioManagerComponent::PlayShellCasing(FVector Location)
{
	PlayCue(EPDAudioCue::ShellCasing, Location, PDShellCasingVolume, 1.f);
}

void UPDAudioManagerComponent::PlayGunfire(FVector Location, bool bFirstPerson, EPDWeaponSoundClass SoundClass)
{
	UE_LOG(LogPD, Verbose, TEXT("PDAudio: gunfire class=%d firstPerson=%d"), static_cast<int32>(SoundClass), bFirstPerson ? 1 : 0);
	if (bFirstPerson && GetWorld())
	{
		// Local gunfire is a fight signal for the combat music mood.
		LastCombatActivityTime = GetWorld()->GetTimeSeconds();
	}
	PlayCue(
		GunfireCueForClass(SoundClass),
		Location,
		bFirstPerson ? PDGunfireVolumeFirstPerson : PDGunfireVolumeThirdPerson,
		1.f);
}

void UPDAudioManagerComponent::PlayHeadshotChime(FVector /*Location*/)
{
	if (!GetWorld())
	{
		return;
	}

	const FPDAudioCueSettings* Settings = FindCueSettings(EPDAudioCue::HeadshotChime);
	if (!Settings || !Settings->Sound)
	{
		return;
	}

	if (!PassRetriggerGuard(EPDAudioCue::HeadshotChime, *Settings))
	{
		return;
	}

	const float FinalVolume = FMath::Max(0.f, Settings->VolumeMultiplier);
	const float FinalPitch = FMath::Max(PDMinPitchClamp, NextPitch(*Settings));

	// 2D hit-confirm chime: the shooter always hears the confirm.
	UGameplayStatics::SpawnSound2D(
		this,
		Settings->Sound,
		FinalVolume,
		FinalPitch);
}

void UPDAudioManagerComponent::PlayCue2D(EPDAudioCue Cue, float VolumeMultiplier)
{
	if (!GetWorld())
	{
		return;
	}

	const FPDAudioCueSettings* Settings = FindCueSettings(Cue);
	if (!Settings || !Settings->Sound)
	{
		return;
	}

	if (!PassRetriggerGuard(Cue, *Settings))
	{
		return;
	}

	const float FinalVolume = FMath::Max(0.f, VolumeMultiplier * Settings->VolumeMultiplier);
	const float FinalPitch = FMath::Max(PDMinPitchClamp, NextPitch(*Settings));
	UGameplayStatics::SpawnSound2D(this, Settings->Sound, FinalVolume, FinalPitch);
}

const FPDAudioCueSettings* UPDAudioManagerComponent::FindCueSettings(EPDAudioCue Cue) const
{
	return CueSettings.Find(Cue);
}

bool UPDAudioManagerComponent::PassRetriggerGuard(EPDAudioCue Cue, const FPDAudioCueSettings& Settings)
{
	const int32 Index = static_cast<int32>(Cue);
	if (Index < 0 || Index >= PDAudioCues::Count)
	{
		return false;
	}

	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (Now - LastPlayTime[Index] < Settings.MinRetriggerInterval)
	{
		return false;
	}

	LastPlayTime[Index] = Now;
	return true;
}

float UPDAudioManagerComponent::NextPitch(const FPDAudioCueSettings& Settings)
{
	if (Settings.MaxPitch > Settings.MinPitch)
	{
		return PitchStream.FRandRange(Settings.MinPitch, Settings.MaxPitch);
	}
	return Settings.MinPitch;
}

void UPDAudioManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (CalmMusicComp)
	{
		CalmMusicComp->Stop();
	}
	if (CombatMusicComp)
	{
		CombatMusicComp->Stop();
	}
	CalmMusicComp = nullptr;
	CombatMusicComp = nullptr;

	Super::EndPlay(EndPlayReason);
}

void UPDAudioManagerComponent::PlayMusicSting()
{
	if (!GetWorld())
	{
		return;
	}
	if (!MusicStingSound)
	{
		MusicStingSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/PD/Audio/SW_MusicSting.SW_MusicSting"));
	}
	if (MusicStingSound)
	{
		UGameplayStatics::SpawnSound2D(this, MusicStingSound, PDMusicStingVolume);
	}
}

void UPDAudioManagerComponent::EnsureMusicReady()
{
	if (bMusicInitialized)
	{
		return;
	}
	bMusicInitialized = true;

	if (!MusicCalmSound)
	{
		MusicCalmSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/PD/Audio/SW_MusicCalm.SW_MusicCalm"));
	}
	if (!MusicCombatSound)
	{
		MusicCombatSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/PD/Audio/SW_MusicCombat.SW_MusicCombat"));
	}
	if (!MusicStingSound)
	{
		MusicStingSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/PD/Audio/SW_MusicSting.SW_MusicSting"));
	}

	// 2D loops, not auto-destroyed so the same components can fade between calm and combat.
	if (MusicCalmSound)
	{
		CalmMusicComp = UGameplayStatics::CreateSound2D(this, MusicCalmSound, 0.f, 1.f, 0.f, nullptr, false, false);
	}
	if (MusicCombatSound)
	{
		CombatMusicComp = UGameplayStatics::CreateSound2D(this, MusicCombatSound, 0.f, 1.f, 0.f, nullptr, false, false);
	}
	if (CalmMusicComp)
	{
		CalmMusicComp->bIsUISound = true;
	}
	if (CombatMusicComp)
	{
		CombatMusicComp->bIsUISound = true;
	}
	UE_LOG(LogPD, Verbose, TEXT("PDAudio: music ready calm=%d combat=%d sting=%d"),
		MusicCalmSound ? 1 : 0, MusicCombatSound ? 1 : 0, MusicStingSound ? 1 : 0);
}

void UPDAudioManagerComponent::ApplyMusicVolumes(float DeltaSeconds, float TargetCalm, float TargetCombat)
{
	auto UpdateComp = [DeltaSeconds](UAudioComponent* Comp, float& Current, float Target)
	{
		Current = FMath::FInterpTo(Current, Target, DeltaSeconds, PDMusicFadeSpeed);
		if (!Comp)
		{
			return;
		}
		if (Current <= PDMusicStopThreshold)
		{
			Current = 0.f;
			if (Comp->IsPlaying())
			{
				Comp->Stop();
			}
			return;
		}
		if (!Comp->IsPlaying())
		{
			Comp->Play();
		}
		Comp->SetVolumeMultiplier(Current);
	};

	UpdateComp(CalmMusicComp, MusicCalmVolume, TargetCalm);
	UpdateComp(CombatMusicComp, MusicCombatVolume, TargetCombat);
}

void UPDAudioManagerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	if (!World || !OwnerPawn || !OwnerPawn->IsPlayerControlled() || !OwnerPawn->IsLocallyControlled())
	{
		// Music runs only on the local player pawn; bot pawns skip it.
		return;
	}
	EnsureMusicReady();

	APDPlayerController* PC = Cast<APDPlayerController>(OwnerPawn->GetController());

	// Start screen (also paused): quiet title music only.
	if (PC && PC->IsStartMenuOpen())
	{
		ApplyMusicVolumes(DeltaTime, PDMusicTitleVolume, 0.f);
		return;
	}
	// Pause menu or any other pause: freeze the mood. The current music keeps playing as a UI sound.
	if (World->IsPaused() || (PC && PC->IsPauseMenuOpen()))
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>();
	float TargetCalm = PDMusicCalmVolume;
	float TargetCombat = 0.f;
	bool bWantCombat = false;

	if (GameMode)
	{
		const bool bEnded = GameMode->GetMatchPhase() == EPDMatchPhase::Ended;
		if (!bMusicStateInitialized)
		{
			bMusicStateInitialized = true;
			bLastMatchEnded = bEnded;
		}
		if (bEnded)
		{
			// Match over: music fades out and the sting plays once on the Playing -> Ended change.
			TargetCalm = 0.f;
			if (!bLastMatchEnded && !bStingPlayed)
			{
				PlayMusicSting();
				bStingPlayed = true;
				UE_LOG(LogPD, Verbose, TEXT("PDAudio: music sting (match ended)"));
			}
		}
		else
		{
			bStingPlayed = false;

			// Damage dealt / taken starts the combat mood; a fall in the totals means a match restart.
			const float Dealt = GameMode->GetMatchDamageDealt();
			const float Taken = GameMode->GetMatchDamageTaken();
			if (bHasCombatStats)
			{
				if (Dealt < LastCombatDamageDealt || Taken < LastCombatDamageTaken)
				{
					LastCombatActivityTime = -1000.f;
				}
				else if (Dealt > LastCombatDamageDealt + 0.001f || Taken > LastCombatDamageTaken + 0.001f)
				{
					LastCombatActivityTime = Now;
				}
			}
			LastCombatDamageDealt = Dealt;
			LastCombatDamageTaken = Taken;
			bHasCombatStats = true;

			// A live bot inside the engagement radius keeps the combat mood on (vehicles and dead bots are ignored).
			const float RadiusSq = FMath::Square(PDCombatBotRadius);
			const FVector OwnerLocation = OwnerPawn->GetActorLocation();
			for (TActorIterator<APDCharacter> It(World); It; ++It)
			{
				const APDCharacter* Bot = *It;
				if (Bot == nullptr || Bot == OwnerPawn || Bot->IsPlayerControlled() || Bot->IsDead())
				{
					continue;
				}
				if (FVector::DistSquared(Bot->GetActorLocation(), OwnerLocation) <= RadiusSq)
				{
					LastCombatActivityTime = Now;
					break;
				}
			}

			bWantCombat = (Now - LastCombatActivityTime) < PDCombatHoldSeconds;
			if (bWantCombat)
			{
				TargetCalm = 0.f;
				TargetCombat = PDMusicCombatVolume;
			}
		}
		bLastMatchEnded = bEnded;
	}

	if (bWantCombat != bCombatMusic)
	{
		bCombatMusic = bWantCombat;
		UE_LOG(LogPD, Verbose, TEXT("PDAudio: music mood %s"), bCombatMusic ? TEXT("combat") : TEXT("calm"));
	}

	ApplyMusicVolumes(DeltaTime, TargetCalm, TargetCombat);
}
