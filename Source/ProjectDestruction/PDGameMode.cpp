#include "PDGameMode.h"

#include "Air/PDAirSupport.h"
#include "Combat/PDBotAIController.h"
#include "Combat/PDHealthComponent.h"
#include "Combat/PDThrowable.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Math/RotationMatrix.h"
#include "Movement/PDCharacter.h"
#include "PDPlayerController.h"
#include "ProjectDestruction.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Vehicles/PDVehicle.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	// PlayerStart actors with this tag are bot spawn points on a battle map.
	const TCHAR* const PDBotSpawnTagName = TEXT("Bot");

	// Extra bots beyond the number of bot starts fan out sideways by this step (cm) so they do not stack.
	constexpr float PDBotExtraSpawnSpacing = 120.f;

	// Number of combat profiles in APDBotAIController::ConfigureArchetype (Rifle, SMG, LMG, Sniper).
	constexpr int32 PDBotArchetypeCount = 4;
}

APDGameMode::APDGameMode()
{
	// Tick is always on: 5-second PDPerf report and the ?WeaponsTest=1 hook run from here.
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

	// Optional map URL option: ?Bots=N overrides TestBotCount for this session (0 = no bots).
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
}

void APDGameMode::StartPlay()
{
	Super::StartPlay();
	SpawnTestBots();
	SpawnVehicles();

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
	UpdatePerfStats(DeltaSeconds);
	UpdateWeaponsTest(DeltaSeconds);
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
			if (APDCharacter* Bot = SpawnBotAtTransform(SpawnTransform, BotSlots[SlotIndex].Archetype))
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
			if (APDCharacter* Bot = SpawnBotAtTransform(SpawnTransform, BotSlots[SlotIndex].Archetype))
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
	if (APDVehicle* Plane = World->SpawnActor<APDVehicle>(APDVehicle::StaticClass(), FTransform(Face, PlaneLocation), SpawnParams))
	{
		Plane->InitializeVehicle(true, FLinearColor(0.05f, 0.12f, 0.35f, 1.f));
		UE_LOG(LogPD, Log, TEXT("PDGameMode: spawned drivable vehicle (fly=1) at (%.0f,%.0f,%.0f)."), PlaneLocation.X, PlaneLocation.Y, PlaneLocation.Z);
	}
}

void APDGameMode::RespawnPlayer(APlayerController* PlayerController)
{
	if (PlayerController == nullptr)
	{
		return;
	}

	APawn* OldPawn = PlayerController->GetPawn();
	if (OldPawn != nullptr)
	{
		PlayerController->UnPossess();
		// A vehicle is never destroyed with the player: it stays parked for the next life.
		if (!OldPawn->IsA(APDVehicle::StaticClass()))
		{
			OldPawn->Destroy();
		}
	}

	RestartPlayer(PlayerController);
	UE_LOG(LogPD, Log, TEXT("PDGameMode respawned the player."));
}

bool APDGameMode::RequestMOAB(APDCharacter* Caller)
{
	UE_LOG(LogPD, Verbose, TEXT("PDGameMode: RequestMOAB called by %s."), Caller ? *Caller->GetName() : TEXT("null"));
	UWorld* World = GetWorld();
	if (!World || Caller == nullptr || Caller->IsDead())
	{
		UE_LOG(LogPD, Verbose, TEXT("PDGameMode: MOAB request ignored (caller null or dead)."));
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

APDCharacter* APDGameMode::SpawnBotAtTransform(const FTransform& SpawnTransform, int32 ArchetypeIndex)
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

	// Greybox body so bots are visible without a skeletal mesh.
	if (UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		UStaticMeshComponent* BodyMesh = NewObject<UStaticMeshComponent>(Bot, TEXT("PDBotBodyMesh"));
		BodyMesh->SetStaticMesh(CubeMesh);
		BodyMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.75f));
		// Visual only: no collision (shots and movement use the capsule) and no navigation influence.
		// A moving nav-relevant mesh makes the runtime navmesh rebuild tiles every frame, which
		// made bot MoveToLocation requests fail.
		BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BodyMesh->SetGenerateOverlapEvents(false);
		BodyMesh->SetCanEverAffectNavigation(false);
		BodyMesh->SetupAttachment(Bot->GetRootComponent());
		BodyMesh->RegisterComponent();
	}

	// Kill tracking: one handler for all bots, it processes every dead-and-uncounted slot.
	if (UPDHealthComponent* Health = Bot->FindComponentByClass<UPDHealthComponent>())
	{
		Health->OnDeath.AddDynamic(this, &APDGameMode::HandleBotDied);
		if (Health->IsDead())
		{
			HandleBotDied(nullptr);
		}
	}

	return Bot;
}

void APDGameMode::HandleBotDied(AActor* Killer)
{
	ProcessDeadBots();
}

void APDGameMode::ProcessDeadBots()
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
		++PlayerKills;
		UE_LOG(LogPD, Log, TEXT("PDGameMode: player kill #%d (%s)."), PlayerKills, *Bot->GetName());

		// Kill reward: full reserve ammo back.
		APlayerController* PC = World->GetFirstPlayerController();
		APDCharacter* PlayerChar = PC ? Cast<APDCharacter>(PC->GetPawn()) : nullptr;
		if (PlayerChar != nullptr)
		{
			if (UPDWeaponComponent* Weapon = PlayerChar->GetWeaponComponent())
			{
				Weapon->RefillAllAmmo();
			}
		}

		// Respawn wave: same transform, same archetype, after BotRespawnDelay seconds.
		const float Delay = FMath::Max(BotRespawnDelay, 0.05f);
		World->GetTimerManager().SetTimer(Slot.RespawnTimer, FTimerDelegate::CreateWeakLambda(this, [this, SlotIndex]() { RespawnBotSlot(SlotIndex); }), Delay, false);
		UE_LOG(LogPD, Verbose, TEXT("PDGameMode: bot slot %d respawns in %.1fs."), SlotIndex, Delay);
	}
}

void APDGameMode::RespawnBotSlot(int32 SlotIndex)
{
	if (!BotSlots.IsValidIndex(SlotIndex))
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

	APDCharacter* NewBot = SpawnBotAtTransform(Slot.Transform, Slot.Archetype);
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
