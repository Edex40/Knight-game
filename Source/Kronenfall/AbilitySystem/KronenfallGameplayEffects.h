#pragma once

#include "CoreMinimal.h"

class UAbilitySystemComponent;

/**
 * Applies an instant GAS damage GameplayEffect (Health -= Amount) to the target ASC.
 * Server-only by convention: callers must have authority.
 */
void KronenfallApplyDamage(
	UAbilitySystemComponent* SourceASC,
	UAbilitySystemComponent* TargetASC,
	float Amount,
	AActor* SourceActor);
