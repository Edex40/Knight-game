#include "AbilitySystem/KronenfallGameplayEffects.h"
#include "AbilitySystem/KronenfallAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

void KronenfallApplyDamage(
	UAbilitySystemComponent* SourceASC,
	UAbilitySystemComponent* TargetASC,
	float Amount,
	AActor* SourceActor)
{
	if (!SourceASC || !TargetASC || Amount <= 0.f)
	{
		return;
	}

	// Transient instant GameplayEffect: Health += -Amount.
	// Using a spec built directly from this transient instance keeps the magnitude data-driven
	// through GAS without needing asset-based GameplayEffects for every attack.
	UGameplayEffect* DamageEffect = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None, RF_Transient);
	DamageEffect->DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo Modifier;
	Modifier.Attribute = UKronenfallAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(-Amount));
	DamageEffect->Modifiers.Add(Modifier);

	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddSourceObject(SourceActor);

	FGameplayEffectSpec Spec(DamageEffect, Context, 1.f);
	TargetASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
}
