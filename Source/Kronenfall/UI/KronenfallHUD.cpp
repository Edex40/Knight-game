#include "UI/KronenfallHUD.h"
#include "Characters/KronenfallCharacter.h"
#include "Characters/KronenfallVillager.h"
#include "Characters/KronenfallWingedFoe.h"
#include "KronenfallPlayerController.h"
#include "World/KronenfallTrainingDummy.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor KFGold(0.95f, 0.78f, 0.36f, 1.f);
	const FLinearColor KFHealthRed(0.80f, 0.16f, 0.14f, 1.f);
	const FLinearColor KFStaminaGold(0.92f, 0.72f, 0.24f, 1.f);
	const FLinearColor KFPanel(0.018f, 0.022f, 0.032f, 0.78f);
	const FLinearColor KFBarBack(0.09f, 0.09f, 0.11f, 0.95f);
	const FLinearColor KFText(0.92f, 0.92f, 0.94f, 1.f);
}

void AKronenfallHUD::DrawTextShadow(const FString& Text, float X, float Y, UFont* Font, float Scale, const FLinearColor& Color)
{
	const float Offset = FMath::Max(1.f, 2.f * CurrentScale);
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, 0.75f * Color.A), X + Offset, Y + Offset, Font, Scale, false);
	DrawText(Text, Color, X, Y, Font, Scale, false);
}

void AKronenfallHUD::DrawBar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& FillColor, const FLinearColor& BackColor)
{
	const float Border = FMath::Max(1.f, 2.f * CurrentScale);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.85f), X - Border, Y - Border, Width + Border * 2.f, Height + Border * 2.f);
	DrawRect(BackColor, X, Y, Width, Height);
	const float Clamped = FMath::Clamp(Fraction, 0.f, 1.f);
	if (Clamped > 0.f)
	{
		DrawRect(FillColor, X, Y, Width * Clamped, Height);
	}
}

float AKronenfallHUD::MeasureTextWidth(const FString& Text, UFont* Font, float Scale) const
{
	float W = 0.f;
	float H = 0.f;
	GetTextSize(Text, W, H, Font, Scale);
	return W;
}

void AKronenfallHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GEngine)
	{
		return;
	}

	AKronenfallPlayerController* PC = Cast<AKronenfallPlayerController>(GetOwningPlayerController());
	if (!PC)
	{
		return;
	}

	AKronenfallCharacter* Local = Cast<AKronenfallCharacter>(PC->GetPawn());

	const float W = static_cast<float>(Canvas->SizeX);
	const float H = static_cast<float>(Canvas->SizeY);
	const float S = FMath::Clamp(H / 1080.f, 0.6f, 1.6f);
	CurrentScale = S;

	UFont* MediumFont = GEngine->GetMediumFont();
	UFont* SmallFont = GEngine->GetSmallFont();

	// ---- Title ----
	DrawTextShadow(TEXT("KRONENFALL"), 38.f * S, 26.f * S, MediumFont, 1.95f * S, KFGold);
	const FString MapName = GetWorld() ? GetWorld()->GetMapName() : FString();
	const bool bOpenWorld = MapName.Contains(TEXT("KronenfallTal"));
	const FString Subtitle = bOpenWorld
		? FString(TEXT("DAS TAL DER KRONE  |  MITTELALTER-WELT  |  DORF, FLUSS, KLOSTER"))
		: FString(TEXT("DER HOF  |  GREYBOX 0.2  |  GAS-KAMPFTEST"));
	DrawTextShadow(Subtitle, 42.f * S, 76.f * S, SmallFont, 0.85f * S, FLinearColor(0.82f, 0.84f, 0.88f, 0.95f));

	// ---- Vitals ----
	const float VX = 36.f * S;
	const float VW = 450.f * S;
	const float VH = 132.f * S;
	const float VY = H - VH - 32.f * S;
	DrawRect(KFPanel, VX, VY, VW, VH);
	DrawRect(KFGold, VX, VY, 4.f * S, VH);

	const float Health = Local ? Local->GetReplicatedHealth() : 0.f;
	const float MaxHealth = Local ? Local->GetReplicatedMaxHealth() : 100.f;
	const float Stamina = Local ? Local->GetReplicatedStamina() : 0.f;
	const float HealthFrac = Local ? Local->GetHealthFraction() : 0.f;
	const float StaminaFrac = Local ? Local->GetStaminaFraction() : 0.f;

	const FString HealthLabel = TEXT("LEBEN");
	const FString HealthValue = Local ? FString::Printf(TEXT("%d / %d"), FMath::RoundToInt(Health), FMath::RoundToInt(MaxHealth)) : FString(TEXT("--"));
	DrawTextShadow(HealthLabel, VX + 20.f * S, VY + 10.f * S, SmallFont, 0.88f * S, KFText);
	DrawTextShadow(HealthValue, VX + VW - 20.f * S - MeasureTextWidth(HealthValue, SmallFont, 0.88f * S), VY + 10.f * S, SmallFont, 0.88f * S, KFText);
	DrawBar(VX + 20.f * S, VY + 34.f * S, VW - 40.f * S, 18.f * S, HealthFrac, KFHealthRed, KFBarBack);

	const FString StaminaLabel = TEXT("AUSDAUER");
	const FString StaminaValue = Local ? FString::Printf(TEXT("%d / 100"), FMath::RoundToInt(Stamina)) : FString(TEXT("--"));
	DrawTextShadow(StaminaLabel, VX + 20.f * S, VY + 64.f * S, SmallFont, 0.88f * S, KFText);
	DrawTextShadow(StaminaValue, VX + VW - 20.f * S - MeasureTextWidth(StaminaValue, SmallFont, 0.88f * S), VY + 64.f * S, SmallFont, 0.88f * S, KFText);
	DrawBar(VX + 20.f * S, VY + 88.f * S, VW - 40.f * S, 13.f * S, StaminaFrac, KFStaminaGold, KFBarBack);

	if (Local)
	{
		FString Status;
		FLinearColor StatusColor = FLinearColor(0.75f, 0.78f, 0.82f, 0.95f);
		if (Local->IsDead()) { Status = TEXT("BESIEGT"); StatusColor = FLinearColor(0.95f, 0.3f, 0.25f, 1.f); }
		else if (Local->IsStaggered()) { Status = TEXT("BENOMMEN"); StatusColor = FLinearColor(1.f, 0.55f, 0.2f, 1.f); }
		else if (Local->IsDodging()) { Status = TEXT("AUSWEICHEN"); StatusColor = FLinearColor(0.4f, 0.9f, 0.95f, 1.f); }
		else if (Local->IsBlocking() && Local->IsInParryWindow()) { Status = TEXT("PARRY-FENSTER!"); StatusColor = FLinearColor(0.4f, 0.92f, 1.f, 1.f); }
		else if (Local->IsBlocking()) { Status = TEXT("BLOCKT"); StatusColor = FLinearColor(0.65f, 0.82f, 0.98f, 1.f); }
		else if (Local->IsInComboWindow()) { Status = TEXT("KOMBO BEREIT: LMB"); StatusColor = KFGold; }
		else if (Local->IsAttackingState()) { Status = TEXT("ANGRIFF"); StatusColor = FLinearColor(0.95f, 0.8f, 0.55f, 1.f); }
		else { Status = TEXT("BEREIT"); }

		DrawTextShadow(Status, VX + 20.f * S, VY + 108.f * S, SmallFont, 0.82f * S, StatusColor);
	}

	// ---- Controls ----
	const float CW = 372.f * S;
	const float CH = 232.f * S;
	const float CX = W - CW - 32.f * S;
	const float CY = H - CH - 32.f * S;
	DrawRect(KFPanel, CX, CY, CW, CH);
	DrawRect(KFGold, CX + CW - 4.f * S, CY, 4.f * S, CH);
	DrawTextShadow(TEXT("STEUERUNG"), CX + 16.f * S, CY + 10.f * S, SmallFont, 0.9f * S, KFGold);

	const FString ControlLines[] = {
		TEXT("LMB     Leichter Angriff (3er-Kombo)"),
		TEXT("Q       Schwerer Angriff"),
		TEXT("F       Tritt (bricht Deckung)"),
		TEXT("RMB     Blocken / Parieren (halten)"),
		TEXT("Shift   Ausweichen"),
		TEXT("Space   Springen / Klettern"),
		TEXT("Ctrl    Sprint (halten)"),
		TEXT("C       Kriechen")
	};
	for (int32 i = 0; i < UE_ARRAY_COUNT(ControlLines); ++i)
	{
		DrawTextShadow(ControlLines[i], CX + 16.f * S, CY + 38.f * S + i * 23.f * S, SmallFont, 0.8f * S, KFText);
	}

	// ---- Combat message (top center) ----
	FString Message;
	FLinearColor MessageColor = FLinearColor::White;
	float MessageAlpha = 0.f;
	PC->GetCombatMessage(Message, MessageColor, MessageAlpha);
	if (!Message.IsEmpty() && MessageAlpha > 0.f)
	{
		const float MessageScale = 1.55f * S;
		const float TW = MeasureTextWidth(Message, MediumFont, MessageScale);
		const float TX = (W - TW) * 0.5f;
		const float TY = H * 0.20f;
		MessageColor.A = MessageAlpha;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * MessageAlpha), TX - 24.f * S, TY - 10.f * S, TW + 48.f * S, 52.f * S);
		DrawTextShadow(Message, TX, TY, MediumFont, MessageScale, MessageColor);
	}

	// ---- Overhead bars ----
	DrawWorldBars(PC, Local);
	DrawVillagerNames(PC, Local);

	// ---- Death overlay ----
	if (Local && Local->IsDead())
	{
		const float BW = 560.f * S;
		const float BH = 112.f * S;
		const float BX = (W - BW) * 0.5f;
		const float BY = H * 0.56f;
		DrawRect(FLinearColor(0.04f, 0.005f, 0.005f, 0.68f), BX, BY, BW, BH);
		const FString DeadTitle = TEXT("BESIEGT");
		const float DeadScale = 1.7f * S;
		const float DTW = MeasureTextWidth(DeadTitle, MediumFont, DeadScale);
		DrawTextShadow(DeadTitle, (W - DTW) * 0.5f, BY + 14.f * S, MediumFont, DeadScale, FLinearColor(0.95f, 0.28f, 0.22f, 1.f));
		const FString DeadSub = TEXT("Du erwachst in wenigen Sekunden wieder.");
		const float SubScale = 0.9f * S;
		const float DSW = MeasureTextWidth(DeadSub, SmallFont, SubScale);
		DrawTextShadow(DeadSub, (W - DSW) * 0.5f, BY + 72.f * S, SmallFont, SubScale, KFText);
	}
}

void AKronenfallHUD::DrawVillagerNames(AKronenfallPlayerController* PC, AKronenfallCharacter* LocalCharacter)
{
	if (!Canvas || !GetWorld() || !GEngine || !PC)
	{
		return;
	}

	UFont* SmallFont = GEngine->GetSmallFont();
	const float W = static_cast<float>(Canvas->SizeX);
	const float H = static_cast<float>(Canvas->SizeY);
	const float S = CurrentScale;
	const FVector ViewLocation = LocalCharacter ? LocalCharacter->GetActorLocation() : FVector::ZeroVector;

	for (TActorIterator<AKronenfallVillager> It(GetWorld()); It; ++It)
	{
		AKronenfallVillager* Villager = *It;
		if (!Villager)
		{
			continue;
		}
		const float Distance = FVector::Dist(Villager->GetActorLocation(), ViewLocation);
		if (Distance > 2600.f)
		{
			continue;
		}

		const float ScaleZ = Villager->GetActorScale3D().Z;
		FVector2D ScreenPos;
		if (!PC->ProjectWorldLocationToScreen(Villager->GetActorLocation() + FVector(0.f, 0.f, 118.f * ScaleZ), ScreenPos, true))
		{
			continue;
		}
		if (ScreenPos.X < -150.f || ScreenPos.X > W + 150.f || ScreenPos.Y < 0.f || ScreenPos.Y > H)
		{
			continue;
		}

		const float NameScale = FMath::Clamp(1.1f - Distance / 5200.f, 0.68f, 1.f) * S;
		const FString Name = Villager->GetDisplayName();
		const float NameW = MeasureTextWidth(Name, SmallFont, NameScale);
		const float Alpha = FMath::Clamp(1.35f - Distance / 2600.f, 0.25f, 1.f);
		DrawTextShadow(Name, static_cast<float>(ScreenPos.X) - NameW * 0.5f, static_cast<float>(ScreenPos.Y) - 12.f * NameScale, SmallFont, NameScale, FLinearColor(0.96f, 0.9f, 0.72f, Alpha));
	}
}

void AKronenfallHUD::DrawWorldBars(AKronenfallPlayerController* PC, AKronenfallCharacter* LocalCharacter)
{
	if (!Canvas || !GetWorld() || !GEngine || !PC)
	{
		return;
	}

	UFont* SmallFont = GEngine->GetSmallFont();
	const float W = static_cast<float>(Canvas->SizeX);
	const float H = static_cast<float>(Canvas->SizeY);
	const float S = CurrentScale;
	const FVector ViewLocation = LocalCharacter ? LocalCharacter->GetActorLocation() : FVector::ZeroVector;

	// Other knights (players and bots).
	for (TActorIterator<AKronenfallCharacter> It(GetWorld()); It; ++It)
	{
		AKronenfallCharacter* Other = *It;
		if (!Other || Other == LocalCharacter || Other->IsDead())
		{
			continue;
		}
		const float Distance = FVector::Dist(Other->GetActorLocation(), ViewLocation);
		if (Distance > 3200.f)
		{
			continue;
		}

		FVector2D ScreenPos;
		if (!PC->ProjectWorldLocationToScreen(Other->GetActorLocation() + FVector(0.f, 0.f, 122.f), ScreenPos, true))
		{
			continue;
		}
		if (ScreenPos.X < -150.f || ScreenPos.X > W + 150.f || ScreenPos.Y < 0.f || ScreenPos.Y > H)
		{
			continue;
		}

		const float BarScale = FMath::Clamp(1.15f - Distance / 4200.f, 0.72f, 1.f) * S;
		const float BW = 156.f * BarScale;
		const float BH = 11.f * BarScale;
		const float BX = static_cast<float>(ScreenPos.X) - BW * 0.5f;
		const float BY = static_cast<float>(ScreenPos.Y) - 20.f * BarScale;

		FString Name = Other->IsPlayerControlled() ? FString(TEXT("RITTER")) : Other->GetDisplayName();
		if (Other->IsBlocking())
		{
			Name += TEXT(" [BLOCKT]");
		}
		else if (Other->IsStaggered())
		{
			Name += TEXT(" [BENOMMEN]");
		}

		const float NameScale = 1.15f * BarScale;
		const float NameW = MeasureTextWidth(Name, SmallFont, NameScale);
		DrawTextShadow(Name, static_cast<float>(ScreenPos.X) - NameW * 0.5f, BY - 19.f * BarScale, SmallFont, NameScale, Other->IsPlayerControlled() ? KFText : FLinearColor(1.f, 0.62f, 0.4f, 1.f));
		DrawBar(BX, BY, BW, BH, Other->GetHealthFraction(), KFHealthRed, KFBarBack);
		DrawBar(BX, BY + BH + 4.f * BarScale, BW, 5.f * BarScale, Other->GetStaminaFraction(), KFStaminaGold, KFBarBack);
	}

	// Training dummies.
	for (TActorIterator<AKronenfallTrainingDummy> It(GetWorld()); It; ++It)
	{
		AKronenfallTrainingDummy* Dummy = *It;
		if (!Dummy)
		{
			continue;
		}
		const float Distance = FVector::Dist(Dummy->GetActorLocation(), ViewLocation);
		if (Distance > 3200.f)
		{
			continue;
		}

		FVector2D ScreenPos;
		if (!PC->ProjectWorldLocationToScreen(Dummy->GetActorLocation() + FVector(0.f, 0.f, 128.f), ScreenPos, true))
		{
			continue;
		}
		if (ScreenPos.X < -150.f || ScreenPos.X > W + 150.f || ScreenPos.Y < 0.f || ScreenPos.Y > H)
		{
			continue;
		}

		const float BarScale = FMath::Clamp(1.1f - Distance / 4200.f, 0.72f, 1.f) * S;
		const float BW = 150.f * BarScale;
		const float BH = 10.f * BarScale;
		const float BX = static_cast<float>(ScreenPos.X) - BW * 0.5f;
		const float BY = static_cast<float>(ScreenPos.Y) - 18.f * BarScale;

		const float NameScale = 1.15f * BarScale;
		const FString Name = Dummy->GetDisplayName();
		const float NameW = MeasureTextWidth(Name, SmallFont, NameScale);
		DrawTextShadow(Name, static_cast<float>(ScreenPos.X) - NameW * 0.5f, BY - 19.f * BarScale, SmallFont, NameScale, FLinearColor(0.85f, 0.85f, 0.9f, 1.f));
		DrawBar(BX, BY, BW, BH, Dummy->GetHealthFraction(), FLinearColor(0.85f, 0.55f, 0.18f, 1.f), KFBarBack);
	}

	// Rare winged foes (wyverns).
	for (TActorIterator<AKronenfallWingedFoe> It(GetWorld()); It; ++It)
	{
		AKronenfallWingedFoe* Foe = *It;
		if (!Foe || Foe->IsDead())
		{
			continue;
		}
		const float Distance = FVector::Dist(Foe->GetActorLocation(), ViewLocation);
		if (Distance > 5200.f)
		{
			continue;
		}

		FVector2D ScreenPos;
		if (!PC->ProjectWorldLocationToScreen(Foe->GetActorLocation() + FVector(0.f, 0.f, Foe->GetBarHeight()), ScreenPos, true))
		{
			continue;
		}
		if (ScreenPos.X < -150.f || ScreenPos.X > W + 150.f || ScreenPos.Y < 0.f || ScreenPos.Y > H)
		{
			continue;
		}

		const float BarScale = FMath::Clamp(1.3f - Distance / 6000.f, 0.74f, 1.05f) * S;
		const float BW = 180.f * BarScale;
		const float BH = 11.f * BarScale;
		const float BX = static_cast<float>(ScreenPos.X) - BW * 0.5f;
		const float BY = static_cast<float>(ScreenPos.Y) - 20.f * BarScale;

		const float NameScale = 1.2f * BarScale;
		const FString Name = Foe->IsAggro() ? Foe->GetDisplayName() + TEXT(" [ANGRIFF]") : Foe->GetDisplayName();
		const float NameW = MeasureTextWidth(Name, SmallFont, NameScale);
		DrawTextShadow(Name, static_cast<float>(ScreenPos.X) - NameW * 0.5f, BY - 19.f * BarScale, SmallFont, NameScale, FLinearColor(1.f, 0.45f, 0.25f, 1.f));
		DrawBar(BX, BY, BW, BH, Foe->GetHealthFraction(), FLinearColor(0.72f, 0.22f, 0.1f, 1.f), KFBarBack);
	}
}
