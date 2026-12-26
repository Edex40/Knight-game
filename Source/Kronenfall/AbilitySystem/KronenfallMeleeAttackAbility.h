#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/KronenfallGameplayAbility.h"
#include "Combat/KronenfallCombatTypes.h"
#include "KronenfallMeleeAttackAbility.generated.h"

class AKronenfallCharacter;

/**
 * Shared server-authoritative melee attack ability. Subclasses only configure the numbers
 * in their constructors. Hit detection is a sphere sweep along the attacker's forward axis
 * at HitDelay; targets receive damage through GAS GameplayEffects.
 */
UCLASS(Abstract)
class UKronenfallMeleeAttackAbility : public UKronenfallGameplayAbility
{
	GENERATED_BODY()

public:
	UKronenfallMeleeAttackAbility();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	void OnHitTimer();
	void OnComboWindowOpen();
	void OnFinishTimer();

	EKronenfallCombatAction ActionType = EKronenfallCombatAction::Light;
	float StaminaCost = 12.f;
	float HitDelay = 0.32f;
	float Duration = 0.58f;
	float Range = 165.f;
	float TraceRadius = 72.f;
	float Damage = 12.f;
	float BlockStaminaCost = 12.f;
	float Knockback = 280.f;
	float HeavyKnockup = 0.f;
	bool bHeavy = false;
	bool bCanCombo = true;
	float ComboWindowDelay = 0.36f;

	FTimerHandle HitTimerHandle;
	FTimerHandle ComboTimerHandle;
	FTimerHandle FinishTimerHandle;

	bool bAddedAttackingTag = false;
	bool bAddedComboTag = false;
};

UCLASS()
class UKronenfallLightAttackAbility : public UKronenfallMeleeAttackAbility
{
	GENERATED_BODY()

public:
	UKronenfallLightAttackAbility();
};

UCLASS()
class UKronenfallHeavyAttackAbility : public UKronenfallMeleeAttackAbility
{
	GENERATED_BODY()

public:
	UKronenfallHeavyAttackAbility();
};

UCLASS()
class UKronenfallKickAbility : public UKronenfallMeleeAttackAbility
{
	GENERATED_BODY()

public:
	UKronenfallKickAbility();
};
