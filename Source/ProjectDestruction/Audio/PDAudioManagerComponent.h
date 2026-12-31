#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Math/RandomStream.h"
#include "PDCoreTypes.h"
#include "PDAudioManagerComponent.generated.h"

class USoundBase;
class USoundAttenuation;

/** All gameplay cues played through UPDAudioManagerComponent. Keep in sync with FPDAudioCueSettings defaults. */
UENUM(BlueprintType)
enum class EPDAudioCue : uint8
{
	Footstep,
	Land,
	ShellCasing,
	GunfirePistol,
	GunfireMagnum,
	GunfireSMG,
	GunfireShotgun,
	GunfireRifle,
	GunfireLMG,
	GunfireSniper,
	GunfireLauncher,
	HeadshotChime,
	Reload,
	Slide,
	Mantle,
	LowHealth,
	WaveStart,
	WaveClear,
	Pickup,
	ImpactWall,
	ImpactFlesh
};

/** Per-cue sound and variation settings. */
USTRUCT(BlueprintType)
struct FPDAudioCueSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	float VolumeMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	float MinPitch = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	float MaxPitch = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	float MinRetriggerInterval = 0.02f;
};

namespace PDAudioCues
{
	/** Number of entries in EPDAudioCue. Used to size the fixed retrigger-guard array. Keep the enum above and this in sync. */
	inline constexpr int32 Count = static_cast<int32>(EPDAudioCue::ImpactFlesh) + 1;
}

/**
 * Spatial audio manager for gameplay events (footsteps, landings, shell casings, gunfire, headshot chime).
 * Tick-free: sounds are spawned on events only. Holds no per-frame state.
 */
UCLASS(ClassGroup = (ProjectDestruction), meta = (BlueprintSpawnableComponent))
class PROJECTDESTRUCTION_API UPDAudioManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDAudioManagerComponent();

	/** Core entry point. Plays a cue spatially at Location, guarded by the per-cue retrigger interval. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayCue(EPDAudioCue Cue, FVector Location, float VolumeMultiplier = 1.f, float PitchMultiplier = 1.f);

	/** Footstep cue. Louder and slightly higher pitched when sprinting. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayFootstep(FVector Location, bool bSprinting);

	/** Landing thud. Volume scales with impact speed. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayLand(FVector Location, float ImpactSpeed);

	/** Shell casing cue. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayShellCasing(FVector Location);

	/** Gunfire cue for the weapon's sound class. Slightly louder and fuller when fired by the local player. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayGunfire(FVector Location, bool bFirstPerson, EPDWeaponSoundClass SoundClass = EPDWeaponSoundClass::Rifle);

	/** Headshot confirm chime. Played in 2D so the shooter hears it clearly. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayHeadshotChime(FVector Location);

	/** Plays a cue in 2D (no attenuation) with the cue's own volume and pitch settings. Used for alerts such as low health and wave start. */
	UFUNCTION(BlueprintCallable, Category = "PD|Audio")
	void PlayCue2D(EPDAudioCue Cue, float VolumeMultiplier = 1.f);

	/** Sound asset and variation settings per cue. Assign assets on the component defaults or in the Blueprint. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	TMap<EPDAudioCue, FPDAudioCueSettings> CueSettings;

	/**
	 * Shared 3D attenuation for all spatial cues (sphere shape, linear falloff). Created once as a
	 * default subobject in the constructor, so every audio manager on every pawn shares one object.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PD|Audio")
	TObjectPtr<USoundAttenuation> DefaultAttenuation;

protected:
	virtual void BeginPlay() override;

private:
	const FPDAudioCueSettings* FindCueSettings(EPDAudioCue Cue) const;

	/** Returns true when the cue may play now. Marks the cue as played. */
	bool PassRetriggerGuard(EPDAudioCue Cue, const FPDAudioCueSettings& Settings);

	/** Deterministic per-component pitch variation from the member random stream. */
	float NextPitch(const FPDAudioCueSettings& Settings);

	/** Last world time each cue was played (seconds). Fixed size: no allocation. */
	float LastPlayTime[PDAudioCues::Count];

	/** Seeded in BeginPlay. Deterministic per owner so pitch variation is reproducible. */
	FRandomStream PitchStream;
};
