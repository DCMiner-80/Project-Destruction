#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDCoreTypes.h"
#include "PDEquipmentComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPDOnEquipmentChanged, EPDEquipmentType, Type, EPDEquipmentState, State, int32, ChargesLeft);

/**
 * Tactical / lethal equipment state machine.
 * Ready -> Equipping -> Active (deploy event) -> Cooldown -> Ready, driven by timers (zero tick).
 */
UCLASS(ClassGroup = (ProjectDestruction), meta = (BlueprintSpawnableComponent))
class PROJECTDESTRUCTION_API UPDEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDEquipmentComponent();

	//~ Begin UActorComponent
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End UActorComponent

	/** Starts a tactical equipment throw. Ignored while not Ready or with 0 charges. */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void UseTactical();

	/** Starts a lethal equipment throw. Ignored while not Ready or with 0 charges. */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void UseLethal();

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	int32 GetTacticalCharges() const { return TacticalCharges; }

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	int32 GetLethalCharges() const { return LethalCharges; }

	/** True while any equipment action is in progress (Equipping, Active or Cooldown). */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	bool IsEquipmentActive() const { return CurrentState != EPDEquipmentState::Ready; }

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	EPDEquipmentState GetCurrentState() const { return CurrentState; }

	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	EPDEquipmentType GetActiveEquipmentType() const { return ActiveType; }

	/** Developer mode: while true using equipment does not consume charges. Enabling refills both slots to their configured maximum. */
	UFUNCTION(BlueprintCallable, Category = "PD|Combat")
	void SetInfiniteCharges(bool bNewInfinite);

	/** True while equipment use does not consume charges (developer mode). */
	UFUNCTION(BlueprintPure, Category = "PD|Combat")
	bool IsInfiniteCharges() const;

	/** Broadcast on every FSM transition. ChargesLeft is for the Type slot. */
	UPROPERTY(BlueprintAssignable, Category = "PD|Combat")
	FPDOnEquipmentChanged OnEquipmentChanged;

	/**
	 * Cosmetic / gameplay hook when the equipment leaves the hand (start of the Active state).
	 * Blueprint subclasses implement VFX, audio and the actual projectile or flash actor here.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "PD|Combat")
	void OnEquipmentDeployed(EPDEquipmentType Type, FVector Origin, FVector ThrowDirection);

	/** Tactical slot = timed sticky mines. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Equipment", meta = (ClampMin = "0"))
	int32 TacticalCharges = 2;

	/** Lethal slot = frag grenades. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Equipment", meta = (ClampMin = "0"))
	int32 LethalCharges = 2;

	/** Seconds from throw start to deploy (pull pin / wind up). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Equipment", meta = (ClampMin = "0.0"))
	float EquipTime = 0.35f;

	/** Seconds the deployment stays in the Active state before Cooldown starts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Equipment", meta = (ClampMin = "0.0"))
	float ActiveDuration = 0.10f;

	/** Seconds before the slot becomes Ready again. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PD|Equipment", meta = (ClampMin = "0.0"))
	float Cooldown = 1.2f;

private:
	void TryUseEquipment(EPDEquipmentType Type);
	int32 GetChargesForType(EPDEquipmentType Type) const { return Type == EPDEquipmentType::Tactical ? TacticalCharges : LethalCharges; }
	void SetState(EPDEquipmentState NewState);

	/** True when the owner is missing or its health component reports dead. */
	bool IsOwnerDead() const;

	void FinishEquip();
	void FinishActive();
	void FinishCooldown();

	EPDEquipmentState CurrentState = EPDEquipmentState::Ready;
	EPDEquipmentType ActiveType = EPDEquipmentType::Tactical;
	FTimerHandle StateTimerHandle;

	/** Set in EndPlay: blocks new equipment actions and timer re-arming after the component shut down. */
	bool bShuttingDown = false;

	/** Developer mode: no charge is spent while true. */
	bool bInfiniteCharges = false;

	/** Configured charges captured in BeginPlay, used to refill the slots when infinite charges are enabled. */
	int32 MaxTacticalCharges = 2;
	int32 MaxLethalCharges = 2;
};
