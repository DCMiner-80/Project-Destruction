#include "Combat/PDHealthPickup.h"

#include "Audio/PDAudioManagerComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FX/PDFX.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "Vehicles/PDVehicle.h"

APDHealthPickup::APDHealthPickup()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->SetCanEverAffectNavigation(false);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
	Light->SetLightColor(FLinearColor(0.25f, 1.f, 0.4f));
	Light->SetIntensity(900.f);
	Light->SetAttenuationRadius(220.f);
	Light->SetCastShadows(false);
}

void APDHealthPickup::BeginPlay()
{
	Super::BeginPlay();
	BaseZ = static_cast<float>(GetActorLocation().Z);
	if (Mesh)
	{
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			Mesh->SetStaticMesh(Sphere);
		}
		Mesh->SetRelativeScale3D(FVector(0.35f));
		if (UMaterialInstanceDynamic* MID = FPDFX::MakeBasicMID(this, FLinearColor(0.15f, 0.9f, 0.3f, 1.f), 0.4f))
		{
			Mesh->SetMaterial(0, MID);
		}
	}
}

void APDHealthPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age >= PickupLifeTime)
	{
		Destroy();
		return;
	}
	if (Mesh)
	{
		Mesh->SetRelativeRotation(FRotator(0.f, Age * 140.f, 0.f));
	}
	FVector Location = GetActorLocation();
	Location.Z = BaseZ + 12.f + FMath::Sin(Age * 3.f) * 8.f;
	SetActorLocation(Location);

	// A short settle time lets the drop fall clear of the dead bot before it can be collected.
	if (Age < 0.25f)
	{
		return;
	}
	// Pickups do not heal on the end screen.
	if (const UWorld* World = GetWorld())
	{
		if (const APDGameMode* GameMode = World->GetAuthGameMode<APDGameMode>())
		{
			if (GameMode->GetMatchPhase() != EPDMatchPhase::Playing)
			{
				return;
			}
		}
	}
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	APDCharacter* PlayerChar = Cast<APDCharacter>(PlayerPawn);
	if (PlayerChar == nullptr)
	{
		if (const APDVehicle* Vehicle = Cast<APDVehicle>(PlayerPawn))
		{
			PlayerChar = Vehicle->GetDriverCharacter();
		}
	}
	UPDHealthComponent* Health = PlayerChar ? PlayerChar->GetHealthComponent() : nullptr;
	if (Health == nullptr || Health->IsDead() || Health->GetHealth() >= Health->GetMaxHealth() - 0.5f)
	{
		return;
	}
	if (FVector::Dist(PlayerChar->GetActorLocation(), GetActorLocation()) > PickupRadius)
	{
		return;
	}
	const float Before = Health->GetHealth();
	Health->Heal(HealAmount);
	if (Health->GetHealth() > Before + 0.01f)
	{
		if (UPDAudioManagerComponent* Audio = PlayerChar->GetAudioManager())
		{
			Audio->PlayCue(EPDAudioCue::Pickup, GetActorLocation());
		}
		UE_LOG(LogPD, Log, TEXT("PDHealthPickup: healed player %.0f -> %.0f."), Before, Health->GetHealth());
		Destroy();
	}
}
