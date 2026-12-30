#include "UI/PDHUDWidget.h"

#include "Brushes/SlateColorBrush.h"
#include "Combat/PDEquipmentComponent.h"
#include "Combat/PDHealthComponent.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Movement/PDCharacter.h"
#include "PDGameMode.h"
#include "ProjectDestruction.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Weapons/PDWeaponComponent.h"

namespace
{
	/** Seconds a hit marker stays on screen. */
	constexpr float HitMarkerDuration = 0.25f;

	/** Seconds between HUD repaints for the kill counter and MOAB cooldown readout. */
	constexpr float HUDRefreshInterval = 0.25f;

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
	}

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
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimerHandle, FTimerDelegate::CreateUObject(this, &UPDHUDWidget::RefreshTimedHUD), HUDRefreshInterval, true);
	}
}

void UPDHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimerHandle);
	}
	UnbindFromCharacter();
	Super::NativeDestruct();
}

void UPDHUDWidget::RefreshTimedHUD()
{
	// Cheap layout-independent invalidate: repaint only, so the 4 Hz timer does not relayout the tree.
	Invalidate(EInvalidateWidgetReason::Paint);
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

	static const FSlateColorBrush WhiteBrush(FLinearColor::White);
	const float UIScale = FMath::Clamp(static_cast<float>(LocalSize.Y) / 1080.f, 0.6f, 2.5f);

	auto MakeRect = [&AllottedGeometry](float X, float Y, float W, float H)
	{
		return AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y)));
	};

	auto DrawBox = [&](float X, float Y, float W, float H, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, ContentLayer + 1, MakeRect(X, Y, W, H), &WhiteBrush, ESlateDrawEffect::None, Color);
	};

	auto MeasureText = [](const FString& Text, const FSlateFontInfo& Font)
	{
		const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		return FVector2f(Size);
	};

	auto DrawText = [&](const FString& Text, float X, float Y, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeText(OutDrawElements, ContentLayer + 2, MakeRect(X, Y, 1.f, 1.f), Text, Font, ESlateDrawEffect::None, Color);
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
		FSlateDrawElement::MakeLines(OutDrawElements, ContentLayer + 2, AllottedGeometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	};

	const FVector2f Center(LocalSize.X * 0.5f, LocalSize.Y * 0.5f);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(16.f * UIScale));
	const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(34.f * UIScale));
	const float MarginX = 36.f * UIScale;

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

		if (bHUDReloading)
		{
			const FString ReloadText(TEXT("RELOADING"));
			const FVector2f TextSize = MeasureText(ReloadText, SmallFont);
			DrawTextShadowed(ReloadText, Center.X - TextSize.X * 0.5f, Center.Y + 56.f * UIScale, SmallFont, HUDColorReload);
		}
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
		const FString ReserveText = FString::Printf(TEXT("/ %d"), HUDReserveAmmo);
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

	// ---- Kill counter and MOAB cooldown state (read from the game mode, refreshed by the 0.25 s timer) ----
	int32 PlayerKills = 0;
	float MOABCooldownRemaining = 0.f;
	if (const UWorld* World = GetWorld())
	{
		if (const APDGameMode* GameMode = Cast<APDGameMode>(World->GetAuthGameMode()))
		{
			PlayerKills = GameMode->GetPlayerKills();
			MOABCooldownRemaining = GameMode->GetMOABCooldownRemaining();
		}
	}

	// ---- Weapon name and slot (above the ammo counter) ----
	{
		const FString NameText = FString::Printf(TEXT("%s  [%d/%d]"), *HUDWeaponName, HUDWeaponSlot, HUDWeaponCount);
		const FVector2f NameSize = MeasureText(NameText, SmallFont);
		const float RightX = LocalSize.X - MarginX;
		DrawTextShadowed(NameText, RightX - NameSize.X, LocalSize.Y - 104.f * UIScale, SmallFont, HUDColorDim);

		// Kill counter sits right above the weapon name, right-aligned.
		const FString KillsText = FString::Printf(TEXT("KILLS  %d"), PlayerKills);
		const FVector2f KillsSize = MeasureText(KillsText, SmallFont);
		DrawTextShadowed(KillsText, RightX - KillsSize.X, LocalSize.Y - 132.f * UIScale, SmallFont, PlayerKills > 0 ? HUDColorWhite : HUDColorDim);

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
		const FString EquipText = FString::Printf(TEXT("G FRAG x%d   Q STICKY x%d   %s   WHEEL / 1-0: SWITCH GUN"), HUDLethalCharges, HUDTacticalCharges, *MOABText);
		DrawTextShadowed(EquipText, BarX, BarY - 52.f * UIScale, SmallFont, MOABColor);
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

	return ContentLayer + 2;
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
	InvalidateLayoutAndVolatility();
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
