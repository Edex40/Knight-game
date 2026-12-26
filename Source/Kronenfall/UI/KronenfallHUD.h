#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "KronenfallHUD.generated.h"

class AKronenfallPlayerController;
class AKronenfallCharacter;
class UFont;

/**
 * Canvas HUD for the greybox prototype:
 * title, controls, health/stamina bars, combat messages, death overlay and
 * overhead health bars for other knights and training dummies.
 */
UCLASS()
class AKronenfallHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawTextShadow(const FString& Text, float X, float Y, UFont* Font, float Scale, const FLinearColor& Color);
	void DrawBar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& FillColor, const FLinearColor& BackColor);
	float MeasureTextWidth(const FString& Text, UFont* Font, float Scale) const;
	void DrawWorldBars(AKronenfallPlayerController* PC, AKronenfallCharacter* LocalCharacter);
	void DrawVillagerNames(AKronenfallPlayerController* PC, AKronenfallCharacter* LocalCharacter);

	float CurrentScale = 1.f;
};
