#include "Audio/PDAudioManagerComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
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
	constexpr float PDGunfireVolumeFirstPerson = 1.15f;
	constexpr float PDGunfireVolumeThirdPerson = 0.9f;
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
	// Event-driven only: no tick.
	PrimaryComponentTick.bCanEverTick = false;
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
		AddDefaultCue(CueSettings, EPDAudioCue::Gunfire, TEXT("/Game/PD/Audio/SC_Gunfire.SC_Gunfire"), 1.0f, 0.97f, 1.03f, 0.02f);
		AddDefaultCue(CueSettings, EPDAudioCue::HeadshotChime, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 0.9f, 0.98f, 1.02f, 0.02f);
		AddDefaultCue(CueSettings, EPDAudioCue::Reload, TEXT("/Game/PD/Audio/SC_Reload.SC_Reload"), 0.9f, 0.97f, 1.03f, 0.05f);
		AddDefaultCue(CueSettings, EPDAudioCue::Slide, TEXT("/Game/PD/Audio/SC_Slide.SC_Slide"), 0.9f, 0.97f, 1.03f, 0.1f);
		AddDefaultCue(CueSettings, EPDAudioCue::Mantle, TEXT("/Game/PD/Audio/SC_Mantle.SC_Mantle"), 0.9f, 0.97f, 1.03f, 0.1f);
		// Alert cues reuse the generated waves at other pitches: low health beep, wave start / clear tones, pickup blip.
		AddDefaultCue(CueSettings, EPDAudioCue::LowHealth, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 0.6f, 0.50f, 0.55f, 1.0f);
		AddDefaultCue(CueSettings, EPDAudioCue::WaveStart, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 1.0f, 0.72f, 0.78f, 0.2f);
		AddDefaultCue(CueSettings, EPDAudioCue::WaveClear, TEXT("/Game/PD/Audio/SC_HeadshotChime.SC_HeadshotChime"), 1.0f, 1.28f, 1.34f, 0.2f);
		AddDefaultCue(CueSettings, EPDAudioCue::Pickup, TEXT("/Game/PD/Audio/SC_Reload.SC_Reload"), 0.9f, 1.2f, 1.3f, 0.1f);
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

void UPDAudioManagerComponent::PlayGunfire(FVector Location, bool bFirstPerson)
{
	PlayCue(
		EPDAudioCue::Gunfire,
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
