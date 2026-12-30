#include "FX/PDDestructionPump.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProjectDestruction.h"

APDDestructionPump::APDDestructionPump()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

APDDestructionPump* APDDestructionPump::FindOrCreate(UWorld* World)
{
	if (World == nullptr)
	{
		return nullptr;
	}
	for (TActorIterator<APDDestructionPump> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			return *It;
		}
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<APDDestructionPump>(APDDestructionPump::StaticClass(), FTransform::Identity, SpawnParams);
}

void APDDestructionPump::Enqueue(TArray<AActor*>& Actors)
{
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor))
		{
			Pending.Add(Actor);
			++TotalQueued;
		}
	}
}

void APDDestructionPump::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;

	int32 Budget = FMath::Clamp(MaxPerFrame, 1, 64);
	while (Budget > 0 && Pending.Num() > 0)
	{
		AActor* Actor = Pending[Pending.Num() - 1];
		Pending.SetNum(Pending.Num() - 1, EAllowShrinking::No);
		--Budget;
		if (IsValid(Actor))
		{
			Actor->Destroy();
			++TotalDestroyed;
		}
	}

	if (Pending.Num() == 0)
	{
		UE_LOG(LogPD, Log, TEXT("PDDestructionPump: queue empty after %.2fs, destroyed %d of %d queued actors."), Elapsed, TotalDestroyed, TotalQueued);
		Destroy();
	}
}
