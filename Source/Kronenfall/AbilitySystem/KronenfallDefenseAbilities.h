#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/KronenfallGameplayAbility.h"
#include "KronenfallDefenseAbilities.generated.h"

/**
 * Hold-to-block ability. Starts with a short parry window (State.ParryWindow).
 * While active, State.Blocking slows movement and blocks frontal hits.
 * The hit resolution itself happens in AKronenfallCharacter::ReceiveCharacterHit.
 */
UCLASS()
class UKronenfallBlockAbility : public UKronenfallGameplayAbility
{
	GENERATED_BODY()

public:
	UKronenfallBlockAbility();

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

	void CloseParryWindow();

	FTimerHandle ParryTimerHandle;
	float ParryWindowDuration = 0.22f;
	bool bTagsApplied = false;
};

/**
 * Short dodge with invulnerability frames. Launches the character in the current
 * input direction (or backwards when standing still).
 */
UCLASS()
class UKronenfallDodgeAbility : public UKronenfallGameplayAbility
{
	GENERATED_BODY()

public:
	UKronenfallDodgeAbility();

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

	void FinishDodge();

	FTimerHandle DodgeTimerHandle;
	float StaminaCost = 20.f;
	float DodgeDuration = 0.32f;
	float DodgeSpeed = 880.f;
	bool bTagsApplied = false;
};
