#include "UI/PDHUDWidget.h"

#include "Audio/PDAudioManagerComponent.h"
#include "Brushes/SlateColorBrush.h"
#include "Combat/PDEquipmentComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "PDPlayerController.h"
#include "ProjectDestruction.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UObject/UObjectGlobals.h"
#include "Vehicles/PDVehicle.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	/** Seconds a hit marker stays on screen. */
	constexpr float HitMarkerDuration = 0.25f;

	/** Seconds between HUD repaints for the kill counter and MOAB cooldown readout. */
	constexpr float HUDRefreshInterval = 0.25f;

	/** Seconds a directional damage arc stays on screen (fades out). */
	constexpr float DamageArcDuration = 1.2f;

	/** Repaint interval while at least one damage arc is fading. */
	constexpr float DamageArcFastInterval = 0.05f;

	/** Maximum number of damage arcs kept at once. */
	constexpr int32 MaxDamageArcs = 4;

	/** Seconds the control hint line is shown at the start of a match. */
	constexpr float ControlHintSeconds = 12.f;

	/** Seconds the onboarding checklist is shown at the start of a match. */
	constexpr float TutorialSeconds = 20.f;

	/** Seconds a kill feed line stays on screen. */
	constexpr float KillFeedLifetime = 4.5f;

	/** Maximum kill feed lines drawn at once (newest first). */
	constexpr int32 KillFeedMaxLines = 4;

	/** Key binding indices for the onboarding key labels (order matches APDPlayerController::KeyBindings). */
	constexpr int32 TutorialKeyVehicle = 0;
	constexpr int32 TutorialKeyMOAB = 1;
	constexpr int32 TutorialKeyFrag = 2;
	constexpr int32 TutorialKeySticky = 3;
	constexpr int32 TutorialKeyReload = 7;

	/** Lifetime of a floating score popup (shared with the game mode). */
	constexpr float ScorePopupSeconds = static_cast<float>(APDGameMode::ScorePopupLifetime);

	/** Health percent below which the low-health beep plays. */
	constexpr float LowHealthBeepPercent = 0.35f;

	/** Procedural screen grain: texture and drawn tile size (pixels), alpha, repaint interval. */
	constexpr int32 GrainTextureSize = 256;
	constexpr int32 GrainLatticeCells = 8;
	constexpr float GrainTileSize = 256.f;
	constexpr float GrainAlpha = 0.06f;
	constexpr float GrainUpdateInterval = 0.08f;

	const FLinearColor HUDColorCombo(1.f, 0.84f, 0.25f, 0.98f);
	const FLinearColor HUDColorPopupProp(0.92f, 0.94f, 0.98f, 0.98f);

	const FLinearColor HUDColorWhite(1.f, 1.f, 1.f, 0.95f);
	const FLinearColor HUDColorDim(0.82f, 0.82f, 0.82f, 0.95f);
	const FLinearColor HUDColorShadow(0.f, 0.f, 0.f, 0.7f);
	const FLinearColor HUDColorBacking(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor HUDColorBarBack(0.12f, 0.12f, 0.12f, 0.8f);
	const FLinearColor HUDColorHealthHigh(0.25f, 0.82f, 0.35f, 0.95f);
	const FLinearColor HUDColorHealthMid(0.95f, 0.68f, 0.18f, 0.95f);
	const FLinearColor HUDColorHealthLow(0.92f, 0.22f, 0.18f, 0.95f);
	const FLinearColor HUDColorReload(0.98f, 0.82f, 0.25f, 0.95f);
	const FLinearColor HUDColorDead(0.95f, 0.25f, 0.2f, 0.95f);
	const FLinearColor HUDColorHeadshot(1.f, 0.85f, 0.2f, 0.95f);
	const FLinearColor HUDColorDev(1.f, 0.80f, 0.25f, 0.98f);
	const FLinearColor HUDColorTutorialDone(0.42f, 0.92f, 0.45f, 0.95f);
	const FLinearColor HUDColorBoss(0.92f, 0.16f, 0.14f, 0.96f);
}

void UPDHUDWidget::BindToCharacter(APDCharacter* InCharacter)
{
	if (BoundCharacter.Get() == InCharacter)
	{
		return;
	}

	UnbindFromCharacter();

	if (!InCharacter)
	{
		return;
	}

	BoundCharacter = InCharacter;
	BoundWeapon = InCharacter->GetWeaponComponent();
	BoundHealth = InCharacter->GetHealthComponent();
	BoundEquipment = InCharacter->GetEquipmentComponent();

	BindDelegates();
	PushInitialState();

	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget bound to %s"), *InCharacter->GetName());
}

void UPDHUDWidget::UnbindFromCharacter()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitMarkerTimerHandle);
		World->GetTimerManager().ClearTimer(DamageArcTimerHandle);
	}

	DamageArcs.Reset();
	bHasRefreshSignature = false;
	UnbindDelegates();
	BoundWeapon.Reset();
	BoundHealth.Reset();
	BoundEquipment.Reset();
	BoundCharacter.Reset();

	bHUDHitMarker = false;
	InvalidateLayoutAndVolatility();
}

APDCharacter* UPDHUDWidget::GetBoundCharacter() const
{
	return BoundCharacter.Get();
}

void UPDHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildGrainTexture();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimerHandle, FTimerDelegate::CreateUObject(this, &UPDHUDWidget::RefreshTimedHUD), HUDRefreshInterval, true);
		GrainStream.Initialize(static_cast<int32>(FPlatformTime::Cycles()) | 1);
		World->GetTimerManager().SetTimer(GrainTimerHandle, FTimerDelegate::CreateUObject(this, &UPDHUDWidget::AdvanceGrain), GrainUpdateInterval, true);
	}
}

void UPDHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimerHandle);
		World->GetTimerManager().ClearTimer(GrainTimerHandle);
	}
	UnbindFromCharacter();
	Super::NativeDestruct();
}

void UPDHUDWidget::RequestRepaint()
{
	// Cheap paint-only invalidate. The next timer tick re-checks the signature.
	bHasRefreshSignature = false;
	Invalidate(EInvalidateWidgetReason::Paint);
}

void UPDHUDWidget::RefreshTimedHUD()
{
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (DamageArcs.Num() > 0)
	{
		DamageArcs.RemoveAll([Now](const FPDDamageArc& Arc) { return Now - Arc.TriggerTime > DamageArcDuration; });
	}

	const APDGameMode* GameMode = nullptr;
	const APDPlayerController* PDController = nullptr;
	if (World)
	{
		GameMode = Cast<APDGameMode>(World->GetAuthGameMode());
		PDController = Cast<APDPlayerController>(GetOwningPlayer());
	}

	// Onboarding checklist: reset on a new match (match clock goes back) and follow the player state.
	if (GameMode != nullptr && PDController != nullptr && GameMode->GetMatchPhase() == EPDMatchPhase::Playing)
	{
		const float Elapsed = GameMode->GetMatchElapsedSeconds();
		if (bTutorialStateValid && Elapsed + 0.5f < TutorialLastMatchElapsed)
		{
			ResetTutorialState();
		}
		TutorialLastMatchElapsed = Elapsed;
		if (!PDController->IsPauseMenuOpen())
		{
			UpdateTutorialState(GameMode, PDController);
		}
	}

	// Repaint only when a periodically refreshed value actually changed: about once per second for
	// the match clock while playing, and zero repaints while paused or after the match ends.
	const int32 MOABSeconds = GameMode ? FMath::CeilToInt(FMath::Max(0.f, GameMode->GetMOABCooldownRemaining())) : 0;
	const int32 ElapsedSeconds = GameMode ? FMath::FloorToInt(FMath::Max(0.f, GameMode->GetMatchElapsedSeconds())) : 0;
	const int32 PhaseIndex = GameMode ? static_cast<int32>(GameMode->GetMatchPhase()) : 0;
	const int32 Kills = GameMode ? GameMode->GetPlayerKills() : 0;
	const int32 Target = GameMode ? GameMode->GetMatchKillTarget() : 0;
	const bool bFlashActive = World != nullptr && !HUDWeaponFlashText.IsEmpty() && Now < HUDWeaponFlashUntil;
	const int32 Score = GameMode ? GameMode->GetPlayerScore() : 0;
	const int32 ComboCount = GameMode ? GameMode->GetComboCount() : 0;
	const int32 PopupCount = GameMode ? GameMode->GetScorePopups().Num() : 0;
	const int32 KillFeedSerial = GameMode ? GameMode->GetKillFeedSerial() : 0;
	const int32 CampaignMission = GameMode ? GameMode->GetCampaignMission() : 0;
	const float BossPercent = (GameMode != nullptr && GameMode->IsBossWave()) ? GameMode->GetBossHealthPercent() : -1.f;
	const int32 BossPercentStep = BossPercent >= 0.f ? FMath::RoundToInt(BossPercent * 100.f) : -1;
	const int32 TutorialMask = (bTutorialMove ? 1 : 0) | (bTutorialFire ? 2 : 0) | (bTutorialReload ? 4 : 0)
		| (bTutorialThrowable ? 8 : 0) | (bTutorialMOAB ? 16 : 0) | (bTutorialVehicle ? 32 : 0);
	const int32 TutorialVisible = (GameMode != nullptr && GameMode->GetMatchPhase() == EPDMatchPhase::Playing && !bHUDDead
		&& !(PDController && PDController->IsPauseMenuOpen()) && GameMode->GetMatchElapsedSeconds() < TutorialSeconds
		&& bTutorialStateValid && !IsTutorialComplete()) ? 1 : 0;
	const FString Signature = FString::Printf(TEXT("%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d"),
		Kills, ElapsedSeconds, MOABSeconds, PhaseIndex, Target,
		PDController && PDController->IsPauseMenuOpen() ? 1 : 0,
		PDController ? PDController->GetPauseMenuItem() : 0,
		bFlashActive ? 1 : 0,
		bHUDDead ? 1 : 0,
		DamageArcs.Num(),
		GameMode && GameMode->IsDeveloperMode() ? 1 : 0,
		Score, ComboCount, PopupCount,
		PDController && PDController->IsStatsPageOpen() ? 1 : 0,
		PDController && PDController->IsControlsPageOpen() ? 1 : 0,
		PDController ? PDController->GetControlsPageIndex() : 0,
		PDController && PDController->IsWaitingForKey() ? 1 : 0,
		PDController && PDController->IsStartMenuOpen() ? 1 : 0,
		GameMode ? static_cast<int32>(GameMode->GetGameModeType()) : 0,
		GameMode ? GameMode->GetZoneScore() : 0,
		KillFeedSerial, CampaignMission, BossPercentStep, TutorialMask, TutorialVisible,
		GameMode ? GameMode->GetCampaignObjectiveText().Len() : 0);

	// Low-health warning: a short 2D beep from the bound character's audio manager (retrigger guard keeps it to once a second).
	if (World != nullptr && BoundCharacter.IsValid() && !bHUDDead && HUDMaxHealth > 0.f && HUDHealth > 0.f
		&& HUDHealth / HUDMaxHealth < LowHealthBeepPercent
		&& (GameMode == nullptr || GameMode->GetMatchPhase() != EPDMatchPhase::Ended))
	{
		if (UPDAudioManagerComponent* Audio = BoundCharacter->GetAudioManager())
		{
			Audio->PlayCue2D(EPDAudioCue::LowHealth, 0.8f);
		}
	}

	// Score popups and the combo bar move every frame while they are visible: keep the fast repaint timer running.
	if (World != nullptr && (PopupCount > 0 || ComboCount >= 2) && !World->GetTimerManager().IsTimerActive(DamageArcTimerHandle))
	{
		World->GetTimerManager().SetTimer(DamageArcTimerHandle, FTimerDelegate::CreateUObject(this, &UPDHUDWidget::UpdateDamageArcs), DamageArcFastInterval, true);
	}

	if (!bHasRefreshSignature || Signature != LastRefreshSignature)
	{
		bHasRefreshSignature = true;
		LastRefreshSignature = Signature;
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void UPDHUDWidget::UpdateDamageArcs()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	DamageArcs.RemoveAll([Now](const FPDDamageArc& Arc) { return Now - Arc.TriggerTime > DamageArcDuration; });
	const APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode());
	const bool bPopupOrComboVisible = GameMode != nullptr && (GameMode->GetScorePopups().Num() > 0 || GameMode->GetComboCount() >= 2);
	if (DamageArcs.Num() == 0 && !bPopupOrComboVisible)
	{
		World->GetTimerManager().ClearTimer(DamageArcTimerHandle);
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

// ------------------------------------------------------------------ Procedural screen grain

void UPDHUDWidget::BuildGrainTexture()
{
	if (GrainTexture != nullptr)
	{
		return;
	}

	// Tileable lattice noise (smooth steps, wrapped edges) plus white grain, generated at runtime.
	const int32 Cells = GrainLatticeCells;
	FRandomStream NoiseStream(20261231);
	TArray<float> Lattice;
	Lattice.SetNumUninitialized(Cells * Cells);
	for (float& Value : Lattice)
	{
		Value = NoiseStream.FRandRange(-1.f, 1.f);
	}

	auto Smooth = [](float T) { return T * T * (3.f - 2.f * T); };
	auto LatticeAt = [&Lattice, Cells](int32 X, int32 Y)
	{
		return Lattice[((Y % Cells + Cells) % Cells) * Cells + ((X % Cells + Cells) % Cells)];
	};
	auto ValueNoise = [&LatticeAt, Cells, &Smooth](float U, float V)
	{
		const float FX = U * Cells;
		const float FY = V * Cells;
		const int32 X0 = FMath::FloorToInt(FX);
		const int32 Y0 = FMath::FloorToInt(FY);
		const float TX = Smooth(FX - X0);
		const float TY = Smooth(FY - Y0);
		const float A = FMath::Lerp(LatticeAt(X0, Y0), LatticeAt(X0 + 1, Y0), TX);
		const float B = FMath::Lerp(LatticeAt(X0, Y0 + 1), LatticeAt(X0 + 1, Y0 + 1), TX);
		return FMath::Lerp(A, B, TY);
	};

	UTexture2D* Texture = UTexture2D::CreateTransient(GrainTextureSize, GrainTextureSize, PF_B8G8R8A8);
	if (Texture == nullptr || Texture->GetPlatformData() == nullptr || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		return;
	}
	Texture->Filter = TF_Bilinear;
	Texture->SRGB = true;
	Texture->NeverStream = true;

	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	if (Data == nullptr)
	{
		return;
	}
	for (int32 Y = 0; Y < GrainTextureSize; ++Y)
	{
		for (int32 X = 0; X < GrainTextureSize; ++X)
		{
			const float U = static_cast<float>(X) / GrainTextureSize;
			const float V = static_cast<float>(Y) / GrainTextureSize;
			// Two lattice octaves (soft cloud) plus per-pixel white grain.
			const float Cloud = 0.5f * ValueNoise(U, V) + 0.5f * ValueNoise(U * 2.f + 0.37f, V * 2.f + 0.61f);
			const float White = NoiseStream.FRandRange(-1.f, 1.f);
			const uint8 Level = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((0.5f + 0.24f * Cloud + 0.36f * White) * 255.f), 0, 255));
			const int32 Offset = (Y * GrainTextureSize + X) * 4;
			Data[Offset + 0] = Level;
			Data[Offset + 1] = Level;
			Data[Offset + 2] = Level;
			Data[Offset + 3] = 255;
		}
	}
	Mip.BulkData.Unlock();
	Texture->UpdateResource();

	GrainTexture = Texture;
	GrainBrush.SetResourceObject(GrainTexture);
	GrainBrush.ImageSize = FVector2f(static_cast<float>(GrainTextureSize), static_cast<float>(GrainTextureSize));
	GrainBrush.DrawAs = ESlateBrushDrawType::Image;
	GrainBrush.Tiling = ESlateBrushTileType::NoTile;
	UE_LOG(LogPD, Log, TEXT("PDHUDWidget: procedural grain texture built %dx%d."), GrainTextureSize, GrainTextureSize);
}

void UPDHUDWidget::AdvanceGrain()
{
	GrainOffset.X = GrainStream.FRandRange(0.f, GrainTileSize);
	GrainOffset.Y = GrainStream.FRandRange(0.f, GrainTileSize);
	Invalidate(EInvalidateWidgetReason::Paint);
}

// ------------------------------------------------------------------ Onboarding checklist

void UPDHUDWidget::ResetTutorialState()
{
	bTutorialMove = false;
	bTutorialFire = false;
	bTutorialReload = false;
	bTutorialThrowable = false;
	bTutorialMOAB = false;
	bTutorialVehicle = false;
	bTutorialStateValid = true;
	TutorialLastMatchElapsed = 0.f;
	TutorialLastAmmo = -1;
	TutorialLastWeaponId = NAME_None;
	if (const UPDWeaponComponent* Weapon = BoundWeapon.Get())
	{
		TutorialLastAmmo = Weapon->GetCurrentAmmo();
		TutorialLastWeaponId = Weapon->GetCurrentWeaponId();
	}
}

bool UPDHUDWidget::IsTutorialComplete() const
{
	return bTutorialMove && bTutorialFire && bTutorialReload && bTutorialThrowable && bTutorialMOAB && bTutorialVehicle;
}

void UPDHUDWidget::UpdateTutorialState(const APDGameMode* GameMode, const APDPlayerController* PDController)
{
	if (!bTutorialStateValid)
	{
		ResetTutorialState();
	}
	if (GameMode != nullptr && GameMode->GetMOABCooldownRemaining() > 0.05f)
	{
		bTutorialMOAB = true;
	}
	if (PDController != nullptr && Cast<APDVehicle>(PDController->GetPawn()) != nullptr)
	{
		bTutorialVehicle = true;
	}
	if (const APDCharacter* Character = BoundCharacter.Get())
	{
		if (Character->GetVelocity().Size2D() > 150.f)
		{
			bTutorialMove = true;
		}
	}
	if (const UPDWeaponComponent* Weapon = BoundWeapon.Get())
	{
		const FName WeaponId = Weapon->GetCurrentWeaponId();
		const int32 Ammo = Weapon->GetCurrentAmmo();
		if (WeaponId != TutorialLastWeaponId)
		{
			TutorialLastWeaponId = WeaponId;
			TutorialLastAmmo = Ammo;
		}
		else
		{
			if (TutorialLastAmmo >= 0 && Ammo < TutorialLastAmmo)
			{
				bTutorialFire = true;
			}
			TutorialLastAmmo = Ammo;
		}
	}
	if (bHUDReloading)
	{
		bTutorialReload = true;
	}
	if (const UPDEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		if (Equipment->IsEquipmentActive())
		{
			bTutorialThrowable = true;
		}
	}
}

// ------------------------------------------------------------------ Native HUD drawing

int32 UPDHUDWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 ContentLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2f LocalSize(AllottedGeometry.GetLocalSize());
	if (LocalSize.X < 64.f || LocalSize.Y < 64.f)
	{
		return ContentLayer;
	}

	if (!bLoggedFirstPaint)
	{
		bLoggedFirstPaint = true;
		UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget native paint active: %.0fx%.0f, health %.0f/%.0f, ammo %d/%d"),
			LocalSize.X, LocalSize.Y, HUDHealth, HUDMaxHealth, HUDAmmo, HUDReserveAmmo);
	}

	const UWorld* HUDWorld = GetWorld();
	const APDGameMode* GameMode = Cast<APDGameMode>(HUDWorld ? HUDWorld->GetAuthGameMode() : nullptr);
	const APDPlayerController* PDController = Cast<APDPlayerController>(GetOwningPlayer());
	const double NowSeconds = HUDWorld ? HUDWorld->GetTimeSeconds() : 0.0;
	const bool bDevMode = GameMode != nullptr && GameMode->IsDeveloperMode();

	static const FSlateColorBrush WhiteBrush(FLinearColor::White);
	const float UIScale = FMath::Clamp(static_cast<float>(LocalSize.Y) / 1080.f, 0.6f, 2.5f);
	int32 PaintLayerOffset = 0;

	auto MakeRect = [&AllottedGeometry](float X, float Y, float W, float H)
	{
		return AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y)));
	};

	auto DrawBox = [&](float X, float Y, float W, float H, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, ContentLayer + 1 + PaintLayerOffset, MakeRect(X, Y, W, H), &WhiteBrush, ESlateDrawEffect::None, Color);
	};

	auto MeasureText = [](const FString& Text, const FSlateFontInfo& Font)
	{
		const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		return FVector2f(Size);
	};

	auto DrawText = [&](const FString& Text, float X, float Y, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeText(OutDrawElements, ContentLayer + 2 + PaintLayerOffset, MakeRect(X, Y, 1.f, 1.f), Text, Font, ESlateDrawEffect::None, Color);
	};

	auto DrawTextShadowed = [&](const FString& Text, float X, float Y, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		const float ShadowOffset = FMath::Max(1.5f * UIScale, 1.f);
		DrawText(Text, X + ShadowOffset, Y + ShadowOffset, Font, HUDColorShadow);
		DrawText(Text, X, Y, Font, Color);
	};

	auto DrawLine = [&](const FVector2f& A, const FVector2f& B, const FLinearColor& Color, float Thickness)
	{
		TArray<FVector2f> Points;
		Points.Add(A);
		Points.Add(B);
		FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 2 + PaintLayerOffset, AllottedGeometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	};

	// ---- Procedural film grain: tiles of the runtime noise texture cover the screen under the HUD marks ----
	if (GrainTexture != nullptr && GrainBrush.GetResourceObject() != nullptr)
	{
		const FLinearColor GrainColor(1.f, 1.f, 1.f, GrainAlpha);
		for (float TileY = -GrainOffset.Y; TileY < LocalSize.Y; TileY += GrainTileSize)
		{
			for (float TileX = -GrainOffset.X; TileX < LocalSize.X; TileX += GrainTileSize)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, ContentLayer + 1 + PaintLayerOffset, MakeRect(TileX, TileY, GrainTileSize, GrainTileSize), &GrainBrush, ESlateDrawEffect::None, GrainColor);
			}
		}
	}

	const FVector2f Center(LocalSize.X * 0.5f, LocalSize.Y * 0.5f);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(16.f * UIScale));
	const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(34.f * UIScale));
	const float MarginX = 36.f * UIScale;

	// ---- Start screen: clean title screen drawn alone, with no gameplay HUD behind it ----
	if (PDController != nullptr && PDController->IsStartMenuOpen())
	{
		// Dark backing over the map, with top and bottom gradient bands.
		DrawBox(0.f, 0.f, LocalSize.X, LocalSize.Y, FLinearColor(0.f, 0.f, 0.f, 0.80f));
		for (int32 Band = 0; Band < 6; ++Band)
		{
			const float BandAlpha = 0.10f * static_cast<float>(6 - Band);
			const float BandH = LocalSize.Y * 0.05f;
			DrawBox(0.f, Band * BandH, LocalSize.X, BandH + 1.f, FLinearColor(0.f, 0.f, 0.f, BandAlpha));
			DrawBox(0.f, LocalSize.Y - (Band + 1) * BandH, LocalSize.X, BandH + 1.f, FLinearColor(0.f, 0.f, 0.f, BandAlpha));
		}

		// Title block: large game title, gold divider lines, tagline and version line.
		const FSlateFontInfo StartTitleFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(58.f * UIScale));
		const FSlateFontInfo TaglineFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(19.f * UIScale));
		const FSlateFontInfo VersionFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(14.f * UIScale));
		const FString StartTitle(TEXT("PROJECT DESTRUCTION"));
		const FVector2f StartTitleSize = MeasureText(StartTitle, StartTitleFont);
		const float StartTitleY = LocalSize.Y * 0.17f - StartTitleSize.Y - 36.f * UIScale;
		DrawTextShadowed(StartTitle, Center.X - StartTitleSize.X * 0.5f, StartTitleY, StartTitleFont, HUDColorWhite);
		const float DividerY = StartTitleY + StartTitleSize.Y + 8.f * UIScale;
		const float DividerHalf = StartTitleSize.X * 0.32f;
		DrawBox(Center.X - DividerHalf, DividerY, DividerHalf - 18.f * UIScale, FMath::Max(2.f * UIScale, 1.f), HUDColorReload);
		DrawBox(Center.X + 18.f * UIScale, DividerY, DividerHalf - 18.f * UIScale, FMath::Max(2.f * UIScale, 1.f), HUDColorReload);
		const FString Tagline(TEXT("DESTROY EVERYTHING. SURVIVE THE STREETS."));
		const FVector2f TaglineSize = MeasureText(Tagline, TaglineFont);
		DrawTextShadowed(Tagline, Center.X - TaglineSize.X * 0.5f, DividerY + 10.f * UIScale, TaglineFont, HUDColorReload);
		const FString VersionText(TEXT("VERSION 0.2    UNREAL ENGINE 5.5"));
		const FVector2f VersionSize = MeasureText(VersionText, VersionFont);
		DrawTextShadowed(VersionText, Center.X - VersionSize.X * 0.5f, LocalSize.Y - 92.f * UIScale, VersionFont, HUDColorDim);

		// Start rows: the row rects come from the controller so mouse clicks hit the same rows.
		const FSlateFontInfo RowFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(22.f * UIScale));
		const FLinearColor RowSelected(1.f, 0.84f, 0.25f, 0.98f);
		const TArray<FString>& Rows = PDController->GetPauseMenuLines();
		const int32 SelectedRow = PDController->GetPauseMenuItem();
		for (int32 Row = 0; Row < Rows.Num(); ++Row)
		{
			FVector2D RowMin;
			FVector2D RowMax;
			PDController->GetPauseMenuRowRect(FVector2D(LocalSize), Row, RowMin, RowMax);
			const bool bSelected = Row == SelectedRow;
			const FString RowText = bSelected ? FString::Printf(TEXT(">  %s  <"), *Rows[Row]) : Rows[Row];
			const FVector2f RowSize = MeasureText(RowText, RowFont);
			if (bSelected)
			{
				DrawBox(static_cast<float>(RowMin.X), static_cast<float>(RowMin.Y), static_cast<float>(RowMax.X - RowMin.X), static_cast<float>(RowMax.Y - RowMin.Y), FLinearColor(1.f, 0.84f, 0.25f, 0.10f));
			}
			DrawTextShadowed(RowText, Center.X - RowSize.X * 0.5f, static_cast<float>(RowMin.Y), RowFont, bSelected ? RowSelected : HUDColorWhite);
		}
		const FString HintText(TEXT("Click a row (left/right half changes a value) or use Up/Down, Left/Right, Enter"));
		const FVector2f HintSize = MeasureText(HintText, SmallFont);
		DrawTextShadowed(HintText, Center.X - HintSize.X * 0.5f, LocalSize.Y - 60.f * UIScale, SmallFont, HUDColorDim);
		return ContentLayer + 9;
	}

	// ---- Crosshair (hidden while dead) ----
	if (!bHUDDead)
	{
		// 4 px per spread degree: the weapon spread range (0.5..2.5 deg) moves the gap by about 8 px.
		// ADS uses a compact reticle (tight 3 px gap, shorter ticks) so aiming down sights looks different from the hip.
		const float SpreadPixels = FMath::Clamp(HUDSpreadDegrees, 0.f, 30.f) * 4.f * UIScale;
		const float Gap = (bHUDAiming ? 3.f : 7.f) * UIScale + SpreadPixels;
		const float Length = (bHUDAiming ? 7.f : 11.f) * UIScale;
		const float LineThickness = FMath::Max(1.75f * UIScale, 1.5f);
		const FLinearColor CrossColor = bHUDReloading ? FLinearColor(1.f, 1.f, 1.f, 0.55f) : HUDColorWhite;

		const FVector2f TopA(Center.X, Center.Y - Gap - Length);
		const FVector2f TopB(Center.X, Center.Y - Gap);
		const FVector2f BottomA(Center.X, Center.Y + Gap);
		const FVector2f BottomB(Center.X, Center.Y + Gap + Length);
		const FVector2f LeftA(Center.X - Gap - Length, Center.Y);
		const FVector2f LeftB(Center.X - Gap, Center.Y);
		const FVector2f RightA(Center.X + Gap, Center.Y);
		const FVector2f RightB(Center.X + Gap + Length, Center.Y);

		// Dark outline first, then the crosshair color, so the lines stay readable on bright floors.
		auto DrawCrossLines = [&](const FLinearColor& Color, float Thickness)
		{
			DrawLine(TopA, TopB, Color, Thickness);
			DrawLine(BottomA, BottomB, Color, Thickness);
			DrawLine(LeftA, LeftB, Color, Thickness);
			DrawLine(RightA, RightB, Color, Thickness);
		};
		DrawCrossLines(HUDColorShadow, LineThickness + 2.f * UIScale);
		DrawCrossLines(CrossColor, LineThickness);

		// Center dot.
		const float DotSize = FMath::Max(2.f * UIScale, 2.f);
		DrawBox(Center.X - DotSize * 0.5f - UIScale, Center.Y - DotSize * 0.5f - UIScale, DotSize + 2.f * UIScale, DotSize + 2.f * UIScale, HUDColorShadow);
		DrawBox(Center.X - DotSize * 0.5f, Center.Y - DotSize * 0.5f, DotSize, DotSize, CrossColor);

		// Hit marker: four diagonal ticks, yellow for a headshot and red for a kill.
		if (bHUDHitMarker)
		{
			const FLinearColor MarkerColor = bHUDHitMarkerKilled ? HUDColorDead : (bHUDHitMarkerHeadshot ? HUDColorHeadshot : HUDColorWhite);
			const float Inner = 9.f * UIScale;
			const float Outer = 19.f * UIScale;
			const float MarkerThickness = FMath::Max(2.25f * UIScale, 1.5f);
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const float SignX = (Corner & 1) ? 1.f : -1.f;
				const float SignY = (Corner & 2) ? 1.f : -1.f;
				const FVector2f A(Center.X + SignX * Inner, Center.Y + SignY * Inner);
				const FVector2f B(Center.X + SignX * Outer, Center.Y + SignY * Outer);
				DrawLine(A, B, HUDColorShadow, MarkerThickness + 2.f * UIScale);
				DrawLine(A, B, MarkerColor, MarkerThickness);
			}
		}

		// Tank reticle: aim circle, a pitch tick that rises with the cannon (-12..+25 degrees) and the pitch value.
		const APDVehicle* TankPawn = PDController ? Cast<APDVehicle>(PDController->GetPawn()) : nullptr;
		if (TankPawn != nullptr && TankPawn->IsTank() && !TankPawn->IsDestroyedVehicle())
		{
			const float PitchDeg = TankPawn->GetCannonPitch();
			const float Radius = 34.f * UIScale;
			const FLinearColor ReticleColor = bHUDReloading ? FLinearColor(1.f, 1.f, 1.f, 0.55f) : HUDColorWhite;
			TArray<FVector2f> CirclePoints;
			const int32 Segments = 24;
			CirclePoints.Reserve(Segments + 1);
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const float Angle = (2.f * PI * Index) / Segments;
				CirclePoints.Add(FVector2f(Center.X + FMath::Cos(Angle) * Radius, Center.Y + FMath::Sin(Angle) * Radius));
			}
			FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 2 + PaintLayerOffset, AllottedGeometry.ToPaintGeometry(), CirclePoints, ESlateDrawEffect::None, HUDColorShadow, true, FMath::Max(3.5f * UIScale, 3.f));
			FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 2 + PaintLayerOffset, AllottedGeometry.ToPaintGeometry(), CirclePoints, ESlateDrawEffect::None, ReticleColor, true, FMath::Max(1.75f * UIScale, 1.5f));
			const float TickY = Center.Y - Radius - 8.f * UIScale - PitchDeg * 1.4f * UIScale;
			const FVector2f TickA(Center.X - 10.f * UIScale, TickY);
			const FVector2f TickB(Center.X + 10.f * UIScale, TickY);
			DrawLine(TickA, TickB, HUDColorShadow, FMath::Max(4.f * UIScale, 3.f));
			DrawLine(TickA, TickB, HUDColorReload, FMath::Max(2.5f * UIScale, 2.f));
			const FString PitchText = FString::Printf(TEXT("CANNON  %+d deg   LMB FIRE"), FMath::RoundToInt(PitchDeg));
			const FVector2f PitchSize = MeasureText(PitchText, SmallFont);
			DrawTextShadowed(PitchText, Center.X - PitchSize.X * 0.5f, Center.Y + (bHUDReloading ? 80.f : 56.f) * UIScale, SmallFont, HUDColorReload);
		}

		if (bHUDReloading)
		{
			const FString ReloadText(TEXT("RELOADING"));
			const FVector2f TextSize = MeasureText(ReloadText, SmallFont);
			DrawTextShadowed(ReloadText, Center.X - TextSize.X * 0.5f, Center.Y + 56.f * UIScale, SmallFont, HUDColorReload);
		}
	}

	// ---- Directional damage arcs: red curved marks around the crosshair pointing at each attacker ----
	for (const FPDDamageArc& Arc : DamageArcs)
	{
		const float ArcAge = static_cast<float>(NowSeconds - Arc.TriggerTime);
		if (ArcAge < 0.f || ArcAge > DamageArcDuration)
		{
			continue;
		}
		const float ArcAlpha = FMath::Clamp(1.f - ArcAge / DamageArcDuration, 0.f, 1.f);
		const float ArcRadius = 112.f * UIScale;
		const float ArcHalfDegrees = 13.f;
		const int32 ArcSegments = 6;
		TArray<FVector2f> ArcPoints;
		ArcPoints.Reserve(ArcSegments + 1);
		for (int32 ArcIndex = 0; ArcIndex <= ArcSegments; ++ArcIndex)
		{
			const float AngleDeg = Arc.RelativeYaw - ArcHalfDegrees + (2.f * ArcHalfDegrees * ArcIndex) / ArcSegments;
			const float AngleRad = FMath::DegreesToRadians(AngleDeg);
			ArcPoints.Add(FVector2f(Center.X + FMath::Sin(AngleRad) * ArcRadius, Center.Y - FMath::Cos(AngleRad) * ArcRadius));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 2, AllottedGeometry.ToPaintGeometry(), ArcPoints, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.65f * ArcAlpha), true, FMath::Max(8.f * UIScale, 4.f));
		FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 3, AllottedGeometry.ToPaintGeometry(), ArcPoints, ESlateDrawEffect::None, FLinearColor(0.96f, 0.16f, 0.12f, 0.92f * ArcAlpha), true, FMath::Max(4.5f * UIScale, 2.f));
	}

	// ---- Developer mode badge (top-left) ----
	if (bDevMode)
	{
		const FString DevText(TEXT("DEV MODE: UNLIMITED AMMO + NO DEATH"));
		const FVector2f DevSize = MeasureText(DevText, SmallFont);
		DrawBox(MarginX - 8.f * UIScale, 30.f * UIScale, DevSize.X + 16.f * UIScale, DevSize.Y + 10.f * UIScale, HUDColorBacking);
		DrawTextShadowed(DevText, MarginX, 36.f * UIScale, SmallFont, HUDColorDev);
	}

	// ---- Health bar and value (bottom-left) ----
	{
		const float BarW = 280.f * UIScale;
		const float BarH = 14.f * UIScale;
		const float BarX = MarginX;
		const float BarY = LocalSize.Y - 62.f * UIScale;
		const float Percent = HUDMaxHealth > 0.f ? FMath::Clamp(HUDHealth / HUDMaxHealth, 0.f, 1.f) : 0.f;
		const FLinearColor HealthColor = Percent > 0.5f ? HUDColorHealthHigh : (Percent > 0.25f ? HUDColorHealthMid : HUDColorHealthLow);

		DrawBox(BarX - 2.f * UIScale, BarY - 2.f * UIScale, BarW + 4.f * UIScale, BarH + 4.f * UIScale, HUDColorBacking);
		DrawBox(BarX, BarY, BarW, BarH, HUDColorBarBack);
		if (Percent > 0.f)
		{
			DrawBox(BarX, BarY, BarW * Percent, BarH, HealthColor);
		}

		const FString HealthText = FString::Printf(TEXT("HP  %d / %d"), FMath::RoundToInt(HUDHealth), FMath::RoundToInt(HUDMaxHealth));
		DrawTextShadowed(HealthText, BarX, BarY - 28.f * UIScale, SmallFont, HealthColor);
	}

	// ---- Ammo counter (bottom-right) ----
	{
		const FString AmmoText = FString::Printf(TEXT("%d"), HUDAmmo);
		const FString ReserveText = bDevMode ? FString(TEXT("/ INF")) : FString::Printf(TEXT("/ %d"), HUDReserveAmmo);
		const FVector2f AmmoSize = MeasureText(AmmoText, BigFont);
		const FVector2f ReserveSize = MeasureText(ReserveText, SmallFont);
		const float RightX = LocalSize.X - MarginX;
		const float AmmoY = LocalSize.Y - 76.f * UIScale;
		const float ReserveX = RightX - ReserveSize.X;
		const float AmmoX = ReserveX - AmmoSize.X - 8.f * UIScale;
		const FLinearColor AmmoColor = HUDAmmo > 0 ? HUDColorWhite : HUDColorDead;

		DrawTextShadowed(AmmoText, AmmoX, AmmoY, BigFont, AmmoColor);
		DrawTextShadowed(ReserveText, ReserveX, AmmoY + AmmoSize.Y - ReserveSize.Y, SmallFont, HUDColorDim);
	}

	// ---- Match values (kills, timer, MOAB cooldown) read from the game mode ----
	const int32 PlayerKills = GameMode ? GameMode->GetPlayerKills() : 0;
	const float MOABCooldownRemaining = GameMode ? GameMode->GetMOABCooldownRemaining() : 0.f;
	const int32 KillTarget = GameMode ? GameMode->GetMatchKillTarget() : 0;
	const EPDMatchPhase MatchPhase = GameMode ? GameMode->GetMatchPhase() : EPDMatchPhase::Playing;
	const float MatchElapsed = GameMode ? GameMode->GetMatchElapsedSeconds() : 0.f;
	const int32 PlayerScore = GameMode ? GameMode->GetPlayerScore() : 0;
	const bool bSurvivalMode = GameMode != nullptr && GameMode->IsSurvival();
	const bool bHoldZoneMode = GameMode != nullptr && GameMode->IsHoldZone();
	const bool bCampaignMode = GameMode != nullptr && GameMode->IsCampaign();
	const int32 SurvivalWave = GameMode ? GameMode->GetSurvivalWave() : 0;

	// ---- Weapon name and slot (above the ammo counter) ----
	{
		const FString NameText = FString::Printf(TEXT("%s  [%d/%d]"), *HUDWeaponName, HUDWeaponSlot, HUDWeaponCount);
		const FVector2f NameSize = MeasureText(NameText, SmallFont);
		const float RightX = LocalSize.X - MarginX;
		DrawTextShadowed(NameText, RightX - NameSize.X, LocalSize.Y - 104.f * UIScale, SmallFont, HUDColorDim);

		// Match status sits right above the weapon name, right-aligned: kills toward the target and elapsed time.
		const int32 MatchSeconds = FMath::Max(0, FMath::FloorToInt(MatchElapsed));
		FString KillsText;
		if (bSurvivalMode)
		{
			KillsText = FString::Printf(TEXT("KILLS  %d    WAVE  %d    SCORE  %d    TIME  %d:%02d"), PlayerKills, SurvivalWave, PlayerScore, MatchSeconds / 60, MatchSeconds % 60);
		}
		else if (bHoldZoneMode)
		{
			KillsText = FString::Printf(TEXT("ZONE  %d / %d    SCORE  %d    TIME  %d:%02d"), GameMode->GetZoneScore(), GameMode->GetZoneTargetScore(), PlayerScore, MatchSeconds / 60, MatchSeconds % 60);
		}
		else if (bCampaignMode)
		{
			KillsText = FString::Printf(TEXT("MISSION  %d / 5    SCORE  %d    TIME  %d:%02d"), FMath::Clamp(GameMode->GetCampaignMission(), 0, 5), PlayerScore, MatchSeconds / 60, MatchSeconds % 60);
		}
		else if (KillTarget > 0)
		{
			KillsText = FString::Printf(TEXT("KILLS  %d / %d    SCORE  %d    TIME  %d:%02d"), PlayerKills, KillTarget, PlayerScore, MatchSeconds / 60, MatchSeconds % 60);
		}
		else
		{
			KillsText = FString::Printf(TEXT("KILLS  %d    SCORE  %d    TIME  %d:%02d"), PlayerKills, PlayerScore, MatchSeconds / 60, MatchSeconds % 60);
		}
		const FVector2f KillsSize = MeasureText(KillsText, SmallFont);
		DrawTextShadowed(KillsText, RightX - KillsSize.X, LocalSize.Y - 132.f * UIScale, SmallFont, PlayerKills > 0 ? HUDColorWhite : HUDColorDim);

		// Destruction combo: "COMBO x4" with a bar that shows the rest of the 3 s window.
		const int32 ComboCount = GameMode ? GameMode->GetComboCount() : 0;
		if (ComboCount >= 2 && MatchPhase == EPDMatchPhase::Playing)
		{
			const FString ComboText = FString::Printf(TEXT("COMBO x%d"), ComboCount);
			const FVector2f ComboSize = MeasureText(ComboText, SmallFont);
			const float ComboY = LocalSize.Y - 160.f * UIScale;
			DrawTextShadowed(ComboText, RightX - ComboSize.X, ComboY, SmallFont, HUDColorCombo);
			const float ComboBarW = 120.f * UIScale;
			const float ComboBarH = 5.f * UIScale;
			const float ComboBarX = RightX - ComboBarW;
			const float ComboBarY = ComboY + ComboSize.Y + 3.f * UIScale;
			const float ComboRemaining = FMath::Clamp(GameMode->GetComboTimeRemaining() / 3.f, 0.f, 1.f);
			DrawBox(ComboBarX, ComboBarY, ComboBarW, ComboBarH, HUDColorBarBack);
			if (ComboRemaining > 0.f)
			{
				DrawBox(ComboBarX, ComboBarY, ComboBarW * ComboRemaining, ComboBarH, HUDColorCombo);
			}
		}

		// Short bright flash bottom-centre after a weapon switch.
		const UWorld* FlashWorld = GetWorld();
		if (FlashWorld != nullptr && !HUDWeaponFlashText.IsEmpty() && FlashWorld->GetTimeSeconds() < HUDWeaponFlashUntil)
		{
			const FSlateFontInfo FlashFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(24.f * UIScale));
			const FVector2f FlashSize = MeasureText(HUDWeaponFlashText, FlashFont);
			DrawTextShadowed(HUDWeaponFlashText, Center.X - FlashSize.X * 0.5f, LocalSize.Y - 132.f * UIScale, FlashFont, HUDColorReload);
		}
	}

	// ---- Secondary weapon and air support hints (bottom-left, above the health text) ----
	{
		const float BarX = MarginX;
		const float BarY = LocalSize.Y - 62.f * UIScale;
		const FString MOABText = MOABCooldownRemaining > 0.f
			? FString::Printf(TEXT("B MOAB %ds"), FMath::CeilToInt(MOABCooldownRemaining))
			: FString(TEXT("B MOAB READY"));
		const FLinearColor MOABColor = MOABCooldownRemaining > 0.f ? HUDColorDim : HUDColorReload;
		const FString ChargesText = bDevMode
			? FString(TEXT("G FRAG xINF   Q STICKY xINF"))
			: FString::Printf(TEXT("G FRAG x%d   Q STICKY x%d"), HUDLethalCharges, HUDTacticalCharges);
		const FString EquipText = FString::Printf(TEXT("%s   %s   WHEEL / 1-0: SWITCH GUN"), *ChargesText, *MOABText);
		DrawTextShadowed(EquipText, BarX, BarY - 52.f * UIScale, SmallFont, MOABColor);
	}

	// ---- Kill feed (top-right, newest first, fades out) ----
	if (GameMode != nullptr && MatchPhase == EPDMatchPhase::Playing && (PDController == nullptr || !PDController->IsPauseMenuOpen()))
	{
		const TArray<FPDKillFeedEntry>& KillFeed = GameMode->GetKillFeed();
		const float FeedRightX = LocalSize.X - MarginX;
		float FeedY = 30.f * UIScale;
		int32 FeedDrawn = 0;
		for (int32 Index = KillFeed.Num() - 1; Index >= 0 && FeedDrawn < KillFeedMaxLines; --Index)
		{
			const FPDKillFeedEntry& Entry = KillFeed[Index];
			const float Age = MatchElapsed - Entry.MatchTime;
			if (Age < 0.f || Age > KillFeedLifetime || Entry.Text.IsEmpty())
			{
				continue;
			}
			const float FeedAlpha = FMath::Clamp((KillFeedLifetime - Age) / 0.8f, 0.f, 1.f);
			const FVector2f FeedSize = MeasureText(Entry.Text, SmallFont);
			DrawBox(FeedRightX - FeedSize.X - 8.f * UIScale, FeedY - 3.f * UIScale, FeedSize.X + 16.f * UIScale, FeedSize.Y + 6.f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.40f * FeedAlpha));
			FLinearColor FeedColor = HUDColorWhite;
			FeedColor.A *= FeedAlpha;
			DrawTextShadowed(Entry.Text, FeedRightX - FeedSize.X, FeedY, SmallFont, FeedColor);
			FeedY += FeedSize.Y + 6.f * UIScale;
			++FeedDrawn;
		}
	}

	// ---- Hold the zone objective (Hold Zone, or Campaign mission 3): top-centre readout and a diamond marker on the zone ----
	const bool bCampaignZoneMission = bCampaignMode && GameMode != nullptr && GameMode->GetCampaignMission() == 3;
	if (GameMode != nullptr && PDController != nullptr && (bHoldZoneMode || bCampaignZoneMission) && MatchPhase == EPDMatchPhase::Playing)
	{
		const FVector ZoneCenter = GameMode->GetZoneCenter();
		const float ZoneRadius = GameMode->GetZoneRadius();
		const APawn* PlayerPawn = PDController->GetPawn();
		const float ZoneDistance = PlayerPawn ? FVector::Dist2D(PlayerPawn->GetActorLocation(), ZoneCenter) : 0.f;
		const bool bInZone = PlayerPawn != nullptr && ZoneDistance <= ZoneRadius;
		const int32 ZoneMeters = FMath::RoundToInt(FMath::Max(0.f, ZoneDistance - ZoneRadius) / 100.f);
		FString ZoneText;
		if (bCampaignZoneMission)
		{
			ZoneText = bInZone ? FString(TEXT("HOLD THE ZONE  -  IN ZONE")) : FString::Printf(TEXT("HOLD THE ZONE  -  %dm"), ZoneMeters);
		}
		else
		{
			ZoneText = bInZone
				? FString::Printf(TEXT("HOLD THE ZONE  -  IN ZONE  -  %d / %d"), GameMode->GetZoneScore(), GameMode->GetZoneTargetScore())
				: FString::Printf(TEXT("HOLD THE ZONE  -  %dm  -  %d / %d"), ZoneMeters, GameMode->GetZoneScore(), GameMode->GetZoneTargetScore());
		}
		const FVector2f ZoneTextSize = MeasureText(ZoneText, SmallFont);
		// In Campaign the mission banner sits at the top-centre, so the zone readout goes one line lower.
		const float ZoneTextY = 30.f * UIScale + (bDevMode ? 34.f * UIScale : 0.f) + (bCampaignZoneMission ? 34.f * UIScale : 0.f);
		DrawBox(Center.X - ZoneTextSize.X * 0.5f - 10.f * UIScale, ZoneTextY - 4.f * UIScale, ZoneTextSize.X + 20.f * UIScale, ZoneTextSize.Y + 8.f * UIScale, HUDColorBacking);
		DrawTextShadowed(ZoneText, Center.X - ZoneTextSize.X * 0.5f, ZoneTextY, SmallFont, bInZone ? HUDColorHeadshot : HUDColorWhite);

		FVector2D ZoneScreen;
		if (PDController->ProjectWorldLocationToScreen(ZoneCenter + FVector(0.f, 0.f, 140.f), ZoneScreen, false))
		{
			int32 ViewportX = 0;
			int32 ViewportY = 0;
			PDController->GetViewportSize(ViewportX, ViewportY);
			const float ScaleX = ViewportX > 0 ? LocalSize.X / static_cast<float>(ViewportX) : 1.f;
			const float ScaleY = ViewportY > 0 ? LocalSize.Y / static_cast<float>(ViewportY) : 1.f;
			const FVector2f ZonePoint(static_cast<float>(ZoneScreen.X) * ScaleX, static_cast<float>(ZoneScreen.Y) * ScaleY);
			const float Diamond = 10.f * UIScale;
			TArray<FVector2f> DiamondPoints;
			DiamondPoints.Add(FVector2f(ZonePoint.X, ZonePoint.Y - Diamond));
			DiamondPoints.Add(FVector2f(ZonePoint.X + Diamond, ZonePoint.Y));
			DiamondPoints.Add(FVector2f(ZonePoint.X, ZonePoint.Y + Diamond));
			DiamondPoints.Add(FVector2f(ZonePoint.X - Diamond, ZonePoint.Y));
			DiamondPoints.Add(FVector2f(ZonePoint.X, ZonePoint.Y - Diamond));
			FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 2, AllottedGeometry.ToPaintGeometry(), DiamondPoints, ESlateDrawEffect::None, HUDColorShadow, true, FMath::Max(4.f * UIScale, 2.5f));
			FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 3, AllottedGeometry.ToPaintGeometry(), DiamondPoints, ESlateDrawEffect::None, bInZone ? HUDColorHeadshot : HUDColorReload, true, FMath::Max(2.f * UIScale, 1.5f));
		}
	}

	// ---- Campaign mission banner and boss health bar (top-centre) ----
	{
		const float TopBannerY = 30.f * UIScale + (bDevMode ? 34.f * UIScale : 0.f);
		if (bCampaignMode && MatchPhase == EPDMatchPhase::Playing)
		{
			const FString MissionText = FString::Printf(TEXT("MISSION %d/5: %s"), FMath::Max(1, GameMode->GetCampaignMission()), *GameMode->GetCampaignObjectiveText());
			const FVector2f MissionSize = MeasureText(MissionText, SmallFont);
			DrawBox(Center.X - MissionSize.X * 0.5f - 10.f * UIScale, TopBannerY - 4.f * UIScale, MissionSize.X + 20.f * UIScale, MissionSize.Y + 8.f * UIScale, HUDColorBacking);
			DrawTextShadowed(MissionText, Center.X - MissionSize.X * 0.5f, TopBannerY, SmallFont, HUDColorHeadshot);
		}
		if (GameMode != nullptr && GameMode->IsBossWave() && MatchPhase == EPDMatchPhase::Playing)
		{
			const float BossPercent = GameMode->GetBossHealthPercent();
			if (BossPercent >= 0.f)
			{
				const float BossBarW = 560.f * UIScale;
				const float BossBarH = 16.f * UIScale;
				const float BossBarX = Center.X - BossBarW * 0.5f;
				// Leave room under the Campaign mission banner when both show (mission 5 boss).
				const float BossBarY = TopBannerY + (bCampaignMode ? 60.f : 40.f) * UIScale;
				const FString BossLabel(TEXT("BOSS"));
				const FVector2f BossLabelSize = MeasureText(BossLabel, SmallFont);
				DrawTextShadowed(BossLabel, Center.X - BossLabelSize.X * 0.5f, BossBarY - BossLabelSize.Y - 4.f * UIScale, SmallFont, HUDColorBoss);
				DrawBox(BossBarX - 3.f * UIScale, BossBarY - 3.f * UIScale, BossBarW + 6.f * UIScale, BossBarH + 6.f * UIScale, HUDColorBacking);
				DrawBox(BossBarX, BossBarY, BossBarW, BossBarH, HUDColorBarBack);
				const float BossFill = FMath::Clamp(BossPercent, 0.f, 1.f);
				if (BossFill > 0.f)
				{
					DrawBox(BossBarX, BossBarY, BossBarW * BossFill, BossBarH, HUDColorBoss);
				}
			}
		}
	}

	// ---- Onboarding checklist (first seconds of a live match) ----
	if (PDController != nullptr && GameMode != nullptr && MatchPhase == EPDMatchPhase::Playing && !bHUDDead
		&& !PDController->IsPauseMenuOpen() && MatchElapsed < TutorialSeconds && bTutorialStateValid && !IsTutorialComplete())
	{
		auto KeyLabel = [PDController](int32 BindingIndex, const TCHAR* Fallback)
		{
			const FKey Key = PDController->GetBoundKey(BindingIndex);
			return Key.IsValid() ? Key.GetDisplayName().ToString() : FString(Fallback);
		};
		const FString ReloadKey = KeyLabel(TutorialKeyReload, TEXT("R"));
		const FString FragKey = KeyLabel(TutorialKeyFrag, TEXT("G"));
		const FString StickyKey = KeyLabel(TutorialKeySticky, TEXT("Q"));
		const FString MOABKey = KeyLabel(TutorialKeyMOAB, TEXT("B"));
		const FString VehicleKey = KeyLabel(TutorialKeyVehicle, TEXT("F"));

		struct FTutorialLine
		{
			FString Text;
			bool bDone = false;
		};
		TArray<FTutorialLine> Lines;
		Lines.Add(FTutorialLine{ FString(TEXT("MOVE (W A S D)")), bTutorialMove });
		Lines.Add(FTutorialLine{ FString(TEXT("FIRE (LMB)")), bTutorialFire });
		Lines.Add(FTutorialLine{ FString::Printf(TEXT("RELOAD (%s)"), *ReloadKey), bTutorialReload });
		Lines.Add(FTutorialLine{ FString::Printf(TEXT("THROW FRAG (%s) OR MINE (%s)"), *FragKey, *StickyKey), bTutorialThrowable });
		Lines.Add(FTutorialLine{ FString::Printf(TEXT("CALL MOAB (%s)"), *MOABKey), bTutorialMOAB });
		Lines.Add(FTutorialLine{ FString::Printf(TEXT("ENTER A VEHICLE (%s)"), *VehicleKey), bTutorialVehicle });

		const float PanelX = MarginX;
		const float PanelY = 30.f * UIScale + (bDevMode ? 44.f * UIScale : 0.f);
		float PanelW = 0.f;
		for (const FTutorialLine& Line : Lines)
		{
			PanelW = FMath::Max(PanelW, MeasureText(Line.Text, SmallFont).X);
		}
		PanelW += 68.f * UIScale;
		const float PanelH = 36.f * UIScale + Lines.Num() * 24.f * UIScale;
		DrawBox(PanelX - 10.f * UIScale, PanelY - 6.f * UIScale, PanelW + 20.f * UIScale, PanelH, HUDColorBacking);
		DrawTextShadowed(TEXT("TRAINING"), PanelX, PanelY + 2.f * UIScale, SmallFont, HUDColorReload);
		const float TutorialFade = FMath::Clamp((TutorialSeconds - MatchElapsed) / 3.f, 0.35f, 1.f);
		float LineY = PanelY + 30.f * UIScale;
		for (const FTutorialLine& Line : Lines)
		{
			FLinearColor LineColor = Line.bDone ? HUDColorTutorialDone : FLinearColor(0.92f, 0.92f, 0.92f, 0.95f);
			LineColor.A *= TutorialFade;
			DrawTextShadowed(Line.bDone ? TEXT("[x]") : TEXT("[ ]"), PanelX, LineY, SmallFont, LineColor);
			DrawTextShadowed(Line.Text, PanelX + 38.f * UIScale, LineY, SmallFont, LineColor);
			LineY += 24.f * UIScale;
		}
	}

	// ---- Control hints for the first seconds of a match (keys follow the Controls page) ----
	if (PDController != nullptr && MatchPhase == EPDMatchPhase::Playing && !bHUDDead
		&& MatchElapsed < ControlHintSeconds && !PDController->IsPauseMenuOpen())
	{
		const FString HintText = PDController->GetControlHintLine();
		const FVector2f HintSize = MeasureText(HintText, SmallFont);
		const float FadeAlpha = FMath::Clamp((ControlHintSeconds - MatchElapsed) / 2.f, 0.35f, 1.f);
		const float HintY = LocalSize.Y - 208.f * UIScale;
		DrawBox(Center.X - HintSize.X * 0.5f - 10.f * UIScale, HintY - 4.f * UIScale, HintSize.X + 20.f * UIScale, HintSize.Y + 8.f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.42f * FadeAlpha));
		DrawTextShadowed(HintText, Center.X - HintSize.X * 0.5f, HintY, SmallFont, FLinearColor(0.95f, 0.95f, 0.95f, FadeAlpha));
	}

	// ---- Floating score popups at their world position (+100 kill, +10 prop, +250 vehicle, with combo) ----
	if (GameMode != nullptr && PDController != nullptr && MatchPhase == EPDMatchPhase::Playing)
	{
		int32 ViewportX = 0;
		int32 ViewportY = 0;
		PDController->GetViewportSize(ViewportX, ViewportY);
		const float ProjectScaleX = ViewportX > 0 ? LocalSize.X / static_cast<float>(ViewportX) : 1.f;
		const float ProjectScaleY = ViewportY > 0 ? LocalSize.Y / static_cast<float>(ViewportY) : 1.f;
		const FSlateFontInfo PopupFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(20.f * UIScale));
		for (const FPDScorePopup& Popup : GameMode->GetScorePopups())
		{
			const float Age = static_cast<float>(NowSeconds - Popup.WorldTime);
			if (Age < 0.f || Age > ScorePopupSeconds)
			{
				continue;
			}
			FVector2D ScreenPos;
			const FVector WorldPos = Popup.Location + FVector(0.f, 0.f, 90.f + Age * 70.f);
			if (!PDController->ProjectWorldLocationToScreen(WorldPos, ScreenPos, false))
			{
				continue;
			}
			const float PopupAlpha = FMath::Clamp(1.f - Age / ScorePopupSeconds, 0.f, 1.f);
			FLinearColor PopupColor = HUDColorPopupProp;
			if (Popup.Points >= 250)
			{
				PopupColor = HUDColorCombo;
			}
			else if (Popup.Points >= 100)
			{
				PopupColor = HUDColorHeadshot;
			}
			PopupColor.A *= PopupAlpha;
			const FString PopupText = FString::Printf(TEXT("+%d"), Popup.Points);
			const FVector2f PopupSize = MeasureText(PopupText, PopupFont);
			const float PopupX = static_cast<float>(ScreenPos.X) * ProjectScaleX - PopupSize.X * 0.5f;
			const float PopupY = static_cast<float>(ScreenPos.Y) * ProjectScaleY - PopupSize.Y;
			DrawTextShadowed(PopupText, PopupX, PopupY, PopupFont, PopupColor);
		}
	}

	// ---- Death message (stays until the player pawn respawns and rebinds) ----
	if (bHUDDead)
	{
		const FSlateFontInfo DeathFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(44.f * UIScale));
		const FString DeathText(TEXT("YOU DIED"));
		const FVector2f DeathSize = MeasureText(DeathText, DeathFont);
		const float DeathX = Center.X - DeathSize.X * 0.5f;
		const float DeathY = Center.Y - DeathSize.Y * 0.5f - 44.f * UIScale;
		DrawTextShadowed(DeathText, DeathX, DeathY, DeathFont, HUDColorDead);

		const FString RespawnText(TEXT("Respawning..."));
		const FVector2f RespawnSize = MeasureText(RespawnText, SmallFont);
		DrawTextShadowed(RespawnText, Center.X - RespawnSize.X * 0.5f, DeathY + DeathSize.Y + 8.f * UIScale, SmallFont, HUDColorWhite);
	}

	// ---- Match end overlay ----
	if (GameMode != nullptr && MatchPhase == EPDMatchPhase::Ended)
	{
		PaintLayerOffset = 4;
		DrawBox(0.f, 0.f, LocalSize.X, LocalSize.Y, FLinearColor(0.f, 0.f, 0.f, 0.64f));

		const FSlateFontInfo EndTitleFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(48.f * UIScale));
		const FSlateFontInfo EndRowFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(22.f * UIScale));
		const FLinearColor EndGold(1.f, 0.84f, 0.25f, 0.98f);

		auto DrawEndCentered = [&](const FString& Text, float Y, const FSlateFontInfo& Font, const FLinearColor& Color)
		{
			const FVector2f Size = MeasureText(Text, Font);
			DrawTextShadowed(Text, Center.X - Size.X * 0.5f, Y, Font, Color);
		};

		float EndY = LocalSize.Y * 0.22f;
		const TCHAR* EndTitleText = bCampaignMode ? TEXT("CAMPAIGN COMPLETE") : (bSurvivalMode ? TEXT("SURVIVAL OVER") : (bHoldZoneMode ? TEXT("ZONE HELD") : TEXT("MATCH COMPLETE")));
		DrawEndCentered(EndTitleText, EndY, EndTitleFont, EndGold);
		EndY += MeasureText(TEXT("MATCH COMPLETE"), EndTitleFont).Y + 24.f * UIScale;

		const int32 LastTime = FMath::Max(0, FMath::FloorToInt(GameMode->GetLastMatchTimeSeconds()));
		if (bCampaignMode)
		{
			DrawEndCentered(FString::Printf(TEXT("Missions  %d / 5    Kills  %d"), FMath::Clamp(GameMode->GetCampaignMission(), 0, 5), PlayerKills), EndY, EndRowFont, HUDColorWhite);
		}
		else if (bSurvivalMode)
		{
			DrawEndCentered(FString::Printf(TEXT("Wave  %d    Kills  %d"), SurvivalWave, PlayerKills), EndY, EndRowFont, HUDColorWhite);
		}
		else if (bHoldZoneMode)
		{
			DrawEndCentered(FString::Printf(TEXT("Zone score  %d / %d    Kills  %d"), GameMode->GetZoneScore(), GameMode->GetZoneTargetScore(), PlayerKills), EndY, EndRowFont, HUDColorWhite);
		}
		else
		{
			DrawEndCentered(KillTarget > 0
				? FString::Printf(TEXT("Kills  %d / %d"), PlayerKills, KillTarget)
				: FString::Printf(TEXT("Kills  %d"), PlayerKills), EndY, EndRowFont, HUDColorWhite);
		}
		EndY += 38.f * UIScale;
		DrawEndCentered(FString::Printf(TEXT("Score  %d    Time  %d:%02d"), PlayerScore, LastTime / 60, LastTime % 60), EndY, EndRowFont, HUDColorWhite);
		EndY += 38.f * UIScale;
		if (GameMode->WasNewBest())
		{
			DrawEndCentered(TEXT("NEW BEST!"), EndY, EndRowFont, EndGold);
			EndY += 38.f * UIScale;
		}
		if (bSurvivalMode)
		{
			DrawEndCentered(FString::Printf(TEXT("Best wave  %d"), GameMode->GetBestWave()), EndY, EndRowFont, HUDColorDim);
			EndY += 38.f * UIScale;
		}
		else if (!bHoldZoneMode)
		{
			DrawEndCentered(FString::Printf(TEXT("Best kills  %d"), GameMode->GetBestKills()), EndY, EndRowFont, HUDColorDim);
			EndY += 38.f * UIScale;
			const float BestTime = GameMode->GetBestTimeSeconds();
			if (BestTime > 0.f)
			{
				const int32 BestSeconds = FMath::Max(0, FMath::FloorToInt(BestTime));
				DrawEndCentered(FString::Printf(TEXT("Best time  %d:%02d"), BestSeconds / 60, BestSeconds % 60), EndY, EndRowFont, HUDColorDim);
				EndY += 38.f * UIScale;
			}
		}
		DrawEndCentered(FString::Printf(TEXT("Best score  %d    Total kills  %d"), GameMode->GetBestScore(), GameMode->GetTotalKills()), EndY, EndRowFont, HUDColorDim);
		EndY += 38.f * UIScale;
		// Match stats: accuracy, damage dealt and taken, props and vehicles destroyed.
		DrawEndCentered(FString::Printf(TEXT("Accuracy  %d%%    Damage dealt  %d    Damage taken  %d"),
			GameMode->GetAccuracyPercent(), FMath::RoundToInt(GameMode->GetMatchDamageDealt()), FMath::RoundToInt(GameMode->GetMatchDamageTaken())), EndY, EndRowFont, HUDColorWhite);
		EndY += 38.f * UIScale;
		DrawEndCentered(FString::Printf(TEXT("Props destroyed  %d    Vehicles destroyed  %d"),
			GameMode->GetMatchPropsDestroyed(), GameMode->GetMatchVehiclesDestroyed()), EndY, EndRowFont, HUDColorDim);
		EndY += 48.f * UIScale;
		DrawEndCentered(TEXT("Press R to restart"), EndY, SmallFont, HUDColorReload);
	}

	// ---- Pause / settings menu overlay (drawn above the end screen when both are open) ----
	if (PDController != nullptr && PDController->IsPauseMenuOpen())
	{
		PaintLayerOffset = 7;
		DrawBox(0.f, 0.f, LocalSize.X, LocalSize.Y, FLinearColor(0.f, 0.f, 0.f, 0.72f));

		const FSlateFontInfo MenuTitleFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(46.f * UIScale));
		const FSlateFontInfo MenuRowFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(22.f * UIScale));
		const FLinearColor MenuSelected(1.f, 0.84f, 0.25f, 0.98f);

		auto DrawMenuCentered = [&](const FString& Text, float Y, const FSlateFontInfo& Font, const FLinearColor& Color)
		{
			const FVector2f Size = MeasureText(Text, Font);
			DrawTextShadowed(Text, Center.X - Size.X * 0.5f, Y, Font, Color);
		};

		const float MenuY = LocalSize.Y * 0.17f;
		if (PDController->IsControlsPageOpen())
		{
			// Controls page (key bindings): Up/Down select a row, Enter captures the next key, Esc goes back to the menu.
			PaintLayerOffset = 8;
			DrawBox(0.f, 0.f, LocalSize.X, LocalSize.Y, FLinearColor(0.02f, 0.02f, 0.03f, 0.94f));
			const FSlateFontInfo PageTitleFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(44.f * UIScale));
			const FSlateFontInfo PageRowFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(22.f * UIScale));
			float PageY = LocalSize.Y * 0.18f;
			DrawMenuCentered(TEXT("CONTROLS"), PageY, PageTitleFont, HUDColorWhite);
			PageY += 74.f * UIScale;
			const TArray<FString>& ControlsLines = PDController->GetControlsPageLines();
			const int32 ControlsSelected = PDController->GetControlsPageIndex();
			const bool bWaiting = PDController->IsWaitingForKey();
			for (int32 Row = 0; Row < ControlsLines.Num(); ++Row)
			{
				const bool bSelected = Row == ControlsSelected;
				FString RowText = ControlsLines[Row];
				if (bSelected && bWaiting)
				{
					RowText = FString::Printf(TEXT("%s  < press a key... (Esc cancel) >"), *ControlsLines[Row]);
				}
				else if (bSelected)
				{
					RowText = FString::Printf(TEXT(">  %s  <"), *RowText);
				}
				DrawMenuCentered(RowText, PageY, PageRowFont, bSelected ? MenuSelected : HUDColorWhite);
				PageY += 40.f * UIScale;
			}
			DrawMenuCentered(TEXT("Up/Down select    Enter rebind    Esc back    (another action with the same key gets your old key)"), LocalSize.Y - 64.f * UIScale, SmallFont, HUDColorReload);
		}
		else if (PDController->IsStatsPageOpen() && GameMode != nullptr)
		{
			// Stats page (opened with the Show Stats row; any key returns to the menu): drawn instead of the menu rows.
			PaintLayerOffset = 8;
			DrawBox(0.f, 0.f, LocalSize.X, LocalSize.Y, FLinearColor(0.02f, 0.02f, 0.03f, 0.94f));
			const FSlateFontInfo StatsTitleFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(44.f * UIScale));
			const FSlateFontInfo StatsRowFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(20.f * UIScale));
			float StatsY = LocalSize.Y * 0.18f;
			DrawMenuCentered(TEXT("STATS"), StatsY, StatsTitleFont, HUDColorWhite);
			StatsY += 74.f * UIScale;
			TArray<FString> StatsLines;
			GameMode->GetStatsLines(StatsLines);
			for (const FString& StatsLine : StatsLines)
			{
				DrawMenuCentered(StatsLine, StatsY, StatsRowFont, HUDColorWhite);
				StatsY += 36.f * UIScale;
			}
			DrawMenuCentered(TEXT("Press any key to return"), LocalSize.Y - 64.f * UIScale, SmallFont, HUDColorReload);
		}
		else
		{
			DrawMenuCentered(PDController->GetPauseMenuTitle(), MenuY, MenuTitleFont, HUDColorWhite);

			// Row positions come from the controller so mouse clicks hit the same rows that are drawn here.
			const TArray<FString>& MenuLines = PDController->GetPauseMenuLines();
			const int32 SelectedRow = PDController->GetPauseMenuItem();
			for (int32 Row = 0; Row < MenuLines.Num(); ++Row)
			{
				FVector2D RowMin;
				FVector2D RowMax;
				PDController->GetPauseMenuRowRect(FVector2D(LocalSize), Row, RowMin, RowMax);
				const bool bSelected = Row == SelectedRow;
				const FString RowText = bSelected ? FString::Printf(TEXT(">  %s  <"), *MenuLines[Row]) : MenuLines[Row];
				const FLinearColor RowColor = bSelected ? MenuSelected : HUDColorWhite;
				if (bSelected)
				{
					DrawBox(static_cast<float>(RowMin.X), static_cast<float>(RowMin.Y), static_cast<float>(RowMax.X - RowMin.X), static_cast<float>(RowMax.Y - RowMin.Y), FLinearColor(1.f, 0.84f, 0.25f, 0.10f));
				}
				DrawMenuCentered(RowText, static_cast<float>(RowMin.Y), MenuRowFont, RowColor);
			}

			DrawMenuCentered(TEXT("Click a row (left/right half changes a value) or use Up/Down, Left/Right, Enter    Esc resume"), LocalSize.Y - 64.f * UIScale, SmallFont, HUDColorDim);
		}
	}

	return ContentLayer + 9;
}

// ------------------------------------------------------------------ Delegate bindings

void UPDHUDWidget::BindDelegates()
{
	if (UPDWeaponComponent* Weapon = BoundWeapon.Get())
	{
		Weapon->OnAmmoChanged.AddDynamic(this, &UPDHUDWidget::HandleAmmoChanged);
		Weapon->OnSpreadChanged.AddDynamic(this, &UPDHUDWidget::HandleSpreadChanged);
		Weapon->OnReloadStateChanged.AddDynamic(this, &UPDHUDWidget::HandleReloadStateChanged);
		Weapon->OnAdsStateChanged.AddDynamic(this, &UPDHUDWidget::HandleAdsStateChanged);
		Weapon->OnWeaponChanged.AddDynamic(this, &UPDHUDWidget::HandleWeaponChanged);
		Weapon->OnHitConfirmed.AddDynamic(this, &UPDHUDWidget::HandleHitConfirmed);
	}

	if (UPDHealthComponent* HealthComp = BoundHealth.Get())
	{
		HealthComp->OnHealthChanged.AddDynamic(this, &UPDHUDWidget::HandleHealthChanged);
		HealthComp->OnDamaged.AddDynamic(this, &UPDHUDWidget::HandleDamaged);
		HealthComp->OnDeath.AddDynamic(this, &UPDHUDWidget::HandleDeath);
	}

	if (UPDEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		Equipment->OnEquipmentChanged.AddDynamic(this, &UPDHUDWidget::HandleEquipmentChanged);
	}
}

void UPDHUDWidget::UnbindDelegates()
{
	if (UPDWeaponComponent* Weapon = BoundWeapon.Get())
	{
		Weapon->OnAmmoChanged.RemoveDynamic(this, &UPDHUDWidget::HandleAmmoChanged);
		Weapon->OnSpreadChanged.RemoveDynamic(this, &UPDHUDWidget::HandleSpreadChanged);
		Weapon->OnReloadStateChanged.RemoveDynamic(this, &UPDHUDWidget::HandleReloadStateChanged);
		Weapon->OnAdsStateChanged.RemoveDynamic(this, &UPDHUDWidget::HandleAdsStateChanged);
		Weapon->OnWeaponChanged.RemoveDynamic(this, &UPDHUDWidget::HandleWeaponChanged);
		Weapon->OnHitConfirmed.RemoveDynamic(this, &UPDHUDWidget::HandleHitConfirmed);
	}

	if (UPDHealthComponent* HealthComp = BoundHealth.Get())
	{
		HealthComp->OnHealthChanged.RemoveDynamic(this, &UPDHUDWidget::HandleHealthChanged);
		HealthComp->OnDamaged.RemoveDynamic(this, &UPDHUDWidget::HandleDamaged);
		HealthComp->OnDeath.RemoveDynamic(this, &UPDHUDWidget::HandleDeath);
	}

	if (UPDEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UPDHUDWidget::HandleEquipmentChanged);
	}
}

void UPDHUDWidget::PushInitialState()
{
	bHUDHitMarker = false;
	bHUDDead = false;
	DamageArcs.Reset();
	bHasRefreshSignature = false;
	ResetTutorialState();

	if (const UPDWeaponComponent* Weapon = BoundWeapon.Get())
	{
		HUDAmmo = Weapon->GetCurrentAmmo();
		HUDReserveAmmo = Weapon->GetReserveAmmo();
		HUDSpreadDegrees = Weapon->GetCurrentSpread();
		bHUDReloading = Weapon->IsReloading();
		bHUDAiming = Weapon->IsAiming();
		UpdateAmmo(HUDAmmo, HUDReserveAmmo);
		UpdateCrosshairSpread(HUDSpreadDegrees);
		UpdateReloadState(bHUDReloading);
		UpdateAdsState(bHUDAiming);
		HUDWeaponName = Weapon->GetCurrentWeaponName();
		HUDWeaponSlot = Weapon->GetWeaponSlotIndex() + 1;
		HUDWeaponCount = FMath::Max(1, Weapon->GetWeaponCount());
		UpdateWeaponName(HUDWeaponName, HUDWeaponSlot, HUDWeaponCount);
	}

	if (const UPDHealthComponent* HealthComp = BoundHealth.Get())
	{
		HUDHealth = HealthComp->GetHealth();
		HUDMaxHealth = FMath::Max(HealthComp->GetMaxHealth(), 1.f);
		bHUDDead = HealthComp->IsDead();
		UpdateHealth(HUDHealth, HUDMaxHealth);
	}

	if (const UPDEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		HUDTacticalCharges = Equipment->GetTacticalCharges();
		HUDLethalCharges = Equipment->GetLethalCharges();
		UpdateEquipment(EPDEquipmentType::Tactical, EPDEquipmentState::Ready, HUDTacticalCharges);
		UpdateEquipment(EPDEquipmentType::Lethal, EPDEquipmentState::Ready, HUDLethalCharges);
	}

	InvalidateLayoutAndVolatility();
}

// ------------------------------------------------------------------ Delegate handlers

void UPDHUDWidget::HandleAmmoChanged(int32 InCurrentAmmo, int32 InReserveAmmo)
{
	HUDAmmo = InCurrentAmmo;
	HUDReserveAmmo = InReserveAmmo;
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget ammo %d/%d"), HUDAmmo, HUDReserveAmmo);
	UpdateAmmo(HUDAmmo, HUDReserveAmmo);
}

void UPDHUDWidget::HandleSpreadChanged(float SpreadDegrees)
{
	HUDSpreadDegrees = SpreadDegrees;
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget spread %.2f"), HUDSpreadDegrees);
	UpdateCrosshairSpread(SpreadDegrees);
}

void UPDHUDWidget::HandleReloadStateChanged(bool bIsReloading)
{
	bHUDReloading = bIsReloading;
	if (bIsReloading)
	{
		bTutorialReload = true;
	}
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget reloading %d"), bHUDReloading ? 1 : 0);
	UpdateReloadState(bIsReloading);
}

void UPDHUDWidget::HandleAdsStateChanged(bool bIsAiming)
{
	bHUDAiming = bIsAiming;
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget aiming %d"), bHUDAiming ? 1 : 0);
	UpdateAdsState(bIsAiming);
}

void UPDHUDWidget::HandleWeaponChanged(FName /*WeaponId*/, int32 InCurrentAmmo, int32 InReserveAmmo)
{
	// The weapon broadcasts OnWeaponChanged together with the new slot's ammo values.
	HUDAmmo = InCurrentAmmo;
	HUDReserveAmmo = InReserveAmmo;
	if (const UPDWeaponComponent* Weapon = BoundWeapon.Get())
	{
		HUDWeaponName = Weapon->GetCurrentWeaponName();
		HUDWeaponSlot = Weapon->GetWeaponSlotIndex() + 1;
		HUDWeaponCount = FMath::Max(1, Weapon->GetWeaponCount());
		UpdateWeaponName(HUDWeaponName, HUDWeaponSlot, HUDWeaponCount);
	}
	// Bright 2 s switch flash so a weapon change is obvious even in a firefight.
	HUDWeaponFlashText = FString::Printf(TEXT(">> %s  [%d/%d]"), *HUDWeaponName, HUDWeaponSlot, HUDWeaponCount);
	HUDWeaponFlashUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + 2.0;
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget weapon '%s' [%d/%d] ammo %d/%d"), *HUDWeaponName, HUDWeaponSlot, HUDWeaponCount, HUDAmmo, HUDReserveAmmo);
	UpdateAmmo(HUDAmmo, HUDReserveAmmo);
}

void UPDHUDWidget::HandleHitConfirmed(bool bHeadshot, bool bKilled, FVector /*ImpactPoint*/)
{
	bHUDHitMarker = true;
	bHUDHitMarkerHeadshot = bHeadshot;
	bHUDHitMarkerKilled = bKilled;
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget hit marker headshot=%d killed=%d"), bHeadshot ? 1 : 0, bKilled ? 1 : 0);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(HitMarkerTimerHandle, this, &UPDHUDWidget::ClearHitMarker, HitMarkerDuration, false);
	}

	ShowHitMarker(bHeadshot, bKilled);
}

void UPDHUDWidget::ShowVehicleHitMarker(bool bKilled)
{
	bHUDHitMarker = true;
	bHUDHitMarkerHeadshot = false;
	bHUDHitMarkerKilled = bKilled;
	InvalidateLayoutAndVolatility();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(HitMarkerTimerHandle, this, &UPDHUDWidget::ClearHitMarker, HitMarkerDuration, false);
	}
}

void UPDHUDWidget::ClearHitMarker()
{
	bHUDHitMarker = false;
	InvalidateLayoutAndVolatility();
}

void UPDHUDWidget::HandleHealthChanged(float NewHealth, float InMaxHealth)
{
	HUDHealth = NewHealth;
	HUDMaxHealth = FMath::Max(InMaxHealth, 1.f);
	if (NewHealth > 0.f)
	{
		// A direct revive (Heal/ResetHealth) clears the death overlay without a respawn.
		bHUDDead = false;
	}
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget health %.0f/%.0f"), HUDHealth, HUDMaxHealth);
	UpdateHealth(NewHealth, InMaxHealth);
}

void UPDHUDWidget::HandleDamaged(float /*DamageAmount*/, FVector SourceLocation, bool /*bLethal*/)
{
	if (UWorld* World = GetWorld())
	{
		const double Now = World->GetTimeSeconds();
		FVector ViewLocation = SourceLocation;
		float ViewYaw = 0.f;
		if (const APDCharacter* Character = BoundCharacter.Get())
		{
			ViewLocation = Character->GetActorLocation();
			ViewYaw = Character->GetControlRotation().Yaw;
		}
		if (const APlayerController* OwningPC = GetOwningPlayer())
		{
			ViewYaw = OwningPC->GetControlRotation().Yaw;
		}
		const FVector ToSource = SourceLocation - ViewLocation;
		const float SourceYaw = FMath::RadiansToDegrees(FMath::Atan2(ToSource.Y, ToSource.X));
		FPDDamageArc Arc;
		Arc.TriggerTime = Now;
		Arc.RelativeYaw = FRotator::NormalizeAxis(SourceYaw - ViewYaw);
		DamageArcs.Add(Arc);
		if (DamageArcs.Num() > MaxDamageArcs)
		{
			DamageArcs.RemoveAt(0, DamageArcs.Num() - MaxDamageArcs);
		}
		World->GetTimerManager().SetTimer(DamageArcTimerHandle, FTimerDelegate::CreateUObject(this, &UPDHUDWidget::UpdateDamageArcs), DamageArcFastInterval, true);
		Invalidate(EInvalidateWidgetReason::Paint);
		UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget damage arc yaw=%.0f"), Arc.RelativeYaw);
	}
	ShowDamageIndicator(SourceLocation);
}

void UPDHUDWidget::HandleDeath(AActor* /*Killer*/)
{
	bHUDDead = true;
	bHUDHitMarker = false;
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget death screen shown."));
	ShowDeath();
}

void UPDHUDWidget::HandleEquipmentChanged(EPDEquipmentType Type, EPDEquipmentState State, int32 ChargesLeft)
{
	if (State == EPDEquipmentState::Active)
	{
		bTutorialThrowable = true;
	}
	if (Type == EPDEquipmentType::Tactical)
	{
		HUDTacticalCharges = ChargesLeft;
	}
	else
	{
		HUDLethalCharges = ChargesLeft;
	}
	InvalidateLayoutAndVolatility();
	UE_LOG(LogPD, Verbose, TEXT("PDHUDWidget equipment type=%d state=%d charges=%d"), static_cast<int32>(Type), static_cast<int32>(State), ChargesLeft);
	UpdateEquipment(Type, State, ChargesLeft);
}
