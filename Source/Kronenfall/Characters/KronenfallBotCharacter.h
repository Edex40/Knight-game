#pragma once

#include "CoreMinimal.h"
#include "Characters/KronenfallCharacter.h"
#include "KronenfallBotCharacter.generated.h"

/**
 * AI-controlled knight. Uses the same GAS combat kit and attributes as the player.
 */
UCLASS()
class AKronenfallBotCharacter : public AKronenfallCharacter
{
	GENERATED_BODY()

public:
	AKronenfallBotCharacter();
};
