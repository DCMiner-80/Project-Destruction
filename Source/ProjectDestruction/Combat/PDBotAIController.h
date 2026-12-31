#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "PDBotAIController.generated.h"

class UBehaviorTree;
class UAISenseConfig_Sight;
class UBTTask_PDFireAtTarget;
class UBTTask_Wait;
class UPDHealthComponent;

/**
 * Strafing TTK test bot controller.
 * Runs BehaviorTreeAsset on possession and feeds three Blackboard keys:
 *   TargetActor (Object), StrafePoint (Vector), LastKnownLocation (Vector).
 * The names below must match the Blackboard asset created in the Editor.
 *
 * Combat profiles (ConfigureArchetype, index % 5): 0 Rifle, 1 SMG, 2 LMG, 3 Sniper, 4 Rusher (fast melee bot).
 * Threat reaction: flees short-fuse throwables and incoming MOAB bombers, dodges sideways after damage.
 */
UCLASS()
class PROJECTDESTRUCTION_API APDBotAIController : public AAIController
{
	GENERATED_BODY()

public:
	APDBotAIController();

	/** Blackboard key: sensed target actor (Object). */
	static const FName TargetActorKey;

	/** Blackboard key: next strafe destination (Vector). */
	static const FName StrafePointKey;

	/** Blackboard key: last known location of the target (Vector). */
	static const FName LastKnownLocationKey;

	/**
	 * Straight-line strafe move used only when no nav path is available (steers the pawn every tick).
	 * The destination capsule and the straight line from the pawn must be clear, otherwise the
	 * move is rejected and false is returned.
	 */
	bool StartDirectMove(const FVector& Destination, float InAcceptanceRadius);

	/** Stops the straight-line strafe move. */
	void StopDirectMove();

	/**
	 * Applies a realistic combat profile to the runtime fire tasks (both the main and the fallback task)
	 * and to the bot's walk speed: 0 Rifle (8 dmg, 3 shots, 0.22 s, 3200, 250 cm/s),
	 * 1 SMG (5, 4, 0.12, 1900, 310), 2 LMG (6, 5, 0.16, 3600, 230), 3 Sniper (16, 1, 1.0, 6000, 210).
	 * Values are clamped to 0..3 by modulo.
	 */
	UFUNCTION(BlueprintCallable, Category = "PD|AI")
	void ConfigureArchetype(int32 InArchetypeIndex);

	/**
	 * Re-applies the current difficulty multipliers (APDGameMode::GetDifficulty) to the runtime fire and pause
	 * tasks from the stored Normal values. Called at archetype apply and at the start of every burst, so a
	 * difficulty change in the pause menu takes effect without a respawn. Easy: reaction x1.4, spread x1.35,
	 * damage x0.70, pause x1.2. Hard: reaction x0.70, spread x0.75, damage x1.25, pause x0.85.
	 */
	void RefreshDifficulty();

	/** True when the GameMode reports the match has ended; bots must hold fire. */
	bool IsMatchEnded() const;

	/** True while a low-health bot holds fire and moves to cover. */
	bool IsRetreating() const { return bRetreating; }

	/** True when the target is hurt or reloading, so bots close in together. */
	bool IsSquadPushing() const { return bSquadPushing; }

	/** Reserves a strafe point for this bot so other bots do not pick the same spot. */
	void ClaimStrafePoint(const FVector& Point);

	/** True when another live bot holds a strafe point within MinDistance of Point. */
	bool IsStrafePointTaken(const FVector& Point, float MinDistance) const;

	/** True for the melee Rusher archetype (index 4): runs at the target and hits it at close range instead of firing. */
	UFUNCTION(BlueprintPure, Category = "PD|AI")
	bool IsMelee() const { return ArchetypeIndex == 4; }

	/** Preferred flank side around the target (+1 or -1), fixed per bot so bots spread out on both sides. */
	UFUNCTION(BlueprintPure, Category = "PD|AI")
	float GetFlankSide() const { return FlankSide; }

	/** Random cone half-angle in degrees added to every bot shot (Sniper 0.6, Rifle 2.8, SMG 3.6, LMG 3.2). */
	UFUNCTION(BlueprintPure, Category = "PD|AI")
	float GetBotAimSpreadDegrees() const;

	//~ Begin AAIController
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void Tick(float DeltaSeconds) override;
	//~ End AAIController

	/**
	 * Fire discipline gate: returns true when this bot may fire now (fewer than 2 other bots fired in the last
	 * 1.2 s in the same world) and records the shot. Game thread only.
	 */
	bool CanOpenFireNow(double Now);

	/** Writes TargetActor and LastKnownLocation to the Blackboard. Pass null to clear the target. */
	UFUNCTION(BlueprintCallable, Category = "PD|AI")
	void SetTargetActor(AActor* NewTarget);

	/** Reads TargetActor from the Blackboard. */
	UFUNCTION(BlueprintPure, Category = "PD|AI")
	AActor* GetTargetActor();

	/** Behavior tree started on possession. Must reference a Blackboard asset with the three keys above. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;

	/** Sight sense configuration created in the constructor. Tune radius and angle per bot class. */
	UPROPERTY(EditDefaultsOnly, Category = "PD|AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	/** When true, only player-controlled pawns are accepted as targets (bots do not shoot each other). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|AI")
	bool bOnlyTargetPlayerPawns = true;

protected:
	/** Perception callback: acquires / drops the target and keeps LastKnownLocation fresh. */
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	/** Health callback on the controlled pawn: starts a sideways dodge after non-lethal damage. */
	UFUNCTION()
	void HandleOwnerDamaged(float DamageAmount, FVector SourceLocation, bool bLethal);

private:
	/** True when the controlled pawn is missing or dead. Dead bots must not request moves. */
	bool IsPawnDead() const;

	/** Flee/dodge scan (throwables, bombers), rate-limited by ThreatScanCooldown. */
	void UpdateThreatReaction(APawn* ControlledPawn, float DeltaSeconds);

	/** Issues a move to Destination: MoveToLocation first, straight-line fallback when the path fails. */
	bool IssueFleeMove(const FVector& Destination);

	/** Sideways dodge after damage (at most one per 0.6 s, not right after a flee order). */
	void StartDodge(const FVector* SourceLocation = nullptr);

	/** Low health: move to cover hidden from the target and hold fire while health regenerates. */
	void UpdateLowHealthRetreat(APawn* ControlledPawn, float DeltaSeconds);

	/** Squad push: true while the target is hurt or reloading. */
	void UpdateSquadPush(APawn* ControlledPawn, float DeltaSeconds);

	/** Finds a reachable point near the bot with no line of sight from the threat. */
	bool FindCoverPoint(APawn* ControlledPawn, const FVector& ThreatLocation, FVector& OutPoint);

	/** Melee Rusher logic: steer at the target and hit it at close range every MeleeInterval seconds. */
	void UpdateMelee(APawn* ControlledPawn, float DeltaSeconds);

	/** Flank side (+1 or -1) from the bot's unique id. */
	float FlankSide = 1.f;

	/** Low health retreat state. */
	bool bRetreating = false;
	float RetreatPathRetry = 0.f;

	/** Squad push state (target hurt or reloading). */
	bool bSquadPushing = false;
	float SquadScanCooldown = 0.f;
	float LastSquadLogTime = -1000.f;

	/** Melee profile values (scaled by difficulty in RefreshDifficulty). */
	float MeleeDamage = 12.f;
	float MeleeRange = 200.f;
	float MeleeInterval = 0.8f;
	double LastMeleeTime = -1000.0;
	float MeleePathRetry = 0.f;

	/** Cooldown (seconds) between two seek move requests while the bot has no target. */
	float SeekRetryTime = 0.f;

	/** True while the controller steers the pawn straight to DirectMoveDestination. */
	bool bDirectMoving = false;

	/** Destination of the straight-line strafe move. */
	FVector DirectMoveDestination = FVector::ZeroVector;

	/** Distance (cm) at which the straight-line move stops. */
	float DirectMoveAcceptanceRadius = 60.f;

	/** Safety timeout (seconds) for the straight-line move. */
	float DirectMoveTimeLeft = 0.f;

	// ------------------------------------------------------------------ Archetype

	/** Combat profile index (0 Rifle, 1 SMG, 2 LMG, 3 Sniper). */
	int32 ArchetypeIndex = 0;

	// Archetype profile numbers, stored here so they can be applied whenever the fire tasks exist.
	float ArchetypeDamage = 8.f;
	int32 ArchetypeShots = 3;
	float ArchetypeInterval = 0.22f;
	float ArchetypeRange = 3200.f;
	float ArchetypeWalkSpeed = 250.f;

	/** Writes ArchetypeWalkSpeed to the possessed character's movement component (when present). */
	void ApplyArchetypeMovement();

	/** Refreshes difficulty and copies the stored archetype profile into FireTask and FallbackFireTask (when present). Returns the number of tasks updated. */
	int32 ApplyArchetypeToTasks();

	/** Difficulty value from the GameMode (0 Easy, 1 Normal, 2 Hard; 1 when no GameMode). */
	int32 GetDifficultyValue() const;

	/** Writes the difficulty multipliers for reaction, spread, damage and pause (1.0 = Normal). */
	void ReadDifficultyScale(float& OutReaction, float& OutSpread, float& OutDamage, float& OutPause) const;

	/** Current spread multiplier, refreshed by RefreshDifficulty (read by GetBotAimSpreadDegrees). */
	float DifficultySpreadMultiplier = 1.f;

	/** Runtime pause wait tasks of the transient tree (null when a real BT asset has nodes). */
	UPROPERTY(Transient)
	TObjectPtr<UBTTask_Wait> PauseTask;

	UPROPERTY(Transient)
	TObjectPtr<UBTTask_Wait> FallbackPauseTask;

	/** Runtime fire tasks created by BuildRuntimeBehaviorTree (null when a real BT asset has nodes). */
	UPROPERTY(Transient)
	TObjectPtr<UBTTask_PDFireAtTarget> FireTask;

	UPROPERTY(Transient)
	TObjectPtr<UBTTask_PDFireAtTarget> FallbackFireTask;

	// ------------------------------------------------------------------ Threat reaction

	/** Seconds until the next throwable / bomber scan. */
	float ThreatScanCooldown = 0.f;

	/** World time of the last flee order (one flee order per 0.9 s). */
	float LastFleeTime = -1000.f;

	/** World time of the last damage dodge (one dodge per 0.6 s). */
	float LastDodgeTime = -1000.f;

	/** Alternates the dodge side left / right. */
	bool bDodgeToRight = true;

	/** Health component the damage delegate is currently bound to. */
	TWeakObjectPtr<UPDHealthComponent> BoundHealth;

	/**
	 * Transient per-controller copy of the tree. The loaded BT_PDBot asset stays untouched.
	 * The generated BT content asset has no graph nodes, so the controller fills this copy at runtime.
	 */
	UPROPERTY(Transient)
	TObjectPtr<UBehaviorTree> RuntimeBehaviorTree;

	/**
	 * Fills the empty transient tree copy with a runtime tree: a root selector of
	 * SelectStrafePoint -> StrafeToTarget -> FireAtTarget -> Wait, and a fire-in-place fallback.
	 */
	void BuildRuntimeBehaviorTree(UBehaviorTree* Tree);
};
