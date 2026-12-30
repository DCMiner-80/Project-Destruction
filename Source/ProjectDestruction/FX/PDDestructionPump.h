#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDDestructionPump.generated.h"

/**
 * Budgeted destruction queue. FPDFX::QueueDestructiblesInRadius collects the actors at blast time
 * and hands them to this actor. It destroys at most MaxPerFrame actors per tick, so a MOAB that
 * removes hundreds of map actors never drops a single frame. Destroys itself when the queue is empty.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDDestructionPump : public AActor
{
	GENERATED_BODY()

public:
	APDDestructionPump();

	/** Finds the active pump in World or spawns one. Returns nullptr only when World is null. */
	static APDDestructionPump* FindOrCreate(UWorld* World);

	/** Adds actors to the queue (invalid entries are skipped). */
	void Enqueue(TArray<AActor*>& Actors);

	virtual void Tick(float DeltaSeconds) override;

	/** Maximum number of actors destroyed per frame. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|FX", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxPerFrame = 16;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> Pending;

	int32 TotalQueued = 0;
	int32 TotalDestroyed = 0;
	float Elapsed = 0.f;
};
