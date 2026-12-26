#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "KronenfallGameplayAbility.generated.h"

class AKronenfallCharacter;

/**
 * Base class for all Kronenfall combat abilities.
 * Every ability runs server-authoritative. Clients request activations through
 * AKronenfallCharacter RPCs; visuals are driven by replicated combat state.
 */
UCLASS(Abstract)
class UKronenfallGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UKronenfallGameplayAbility();

	AKronenfallCharacter* GetKronenfallCharacter() const;

protected:
	void ShowMessage(const FString& Message, const FLinearColor& Color, float Duration = 1.2f) const;
	bool ConsumeStamina(float Cost, const TCHAR* FailMessage = TEXT("ZU WENIG AUSDAUER"));
	void EndCombatAbility(bool bWasCancelled = false);
};
