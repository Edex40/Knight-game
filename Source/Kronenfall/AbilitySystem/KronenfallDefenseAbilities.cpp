#include "AbilitySystem/KronenfallDefenseAbilities.h"
#include "Characters/KronenfallCharacter.h"
#include "KronenfallGameplayTags.h"
#include "Kronenfall.h"
#include "Engine/World.h"
#include "TimerManager.h"

UKronenfallBlockAbility::UKronenfallBlockAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(KronenfallTags::Ability_Block);
	SetAssetTags(AssetTags);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Dead);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Staggered);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Attacking);
	ActivationBlockedTags.AddTag(KronenfallTags::State_ComboWindow);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Dodging);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Blocking);
}

void UKronenfallBlockAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AKronenfallCharacter* Character = GetKronenfallCharacter();
	if (!Character || !Character->HasAuthority() || Character->IsDead())
	{
		EndCombatAbility(false);
		return;
	}

	Character->AddStateTag(KronenfallTags::State_Blocking);
	Character->AddStateTag(KronenfallTags::State_ParryWindow);
	bTagsApplied = true;

	GetWorld()->GetTimerManager().SetTimer(ParryTimerHandle, this, &UKronenfallBlockAbility::CloseParryWindow, ParryWindowDuration, false);
}

void UKronenfallBlockAbility::CloseParryWindow()
{
	if (AKronenfallCharacter* Character = GetKronenfallCharacter())
	{
		Character->RemoveStateTag(KronenfallTags::State_ParryWindow);
	}
}

void UKronenfallBlockAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryTimerHandle);
	}

	if (bTagsApplied)
	{
		if (AKronenfallCharacter* Character = GetKronenfallCharacter())
		{
			Character->RemoveStateTag(KronenfallTags::State_ParryWindow);
			Character->RemoveStateTag(KronenfallTags::State_Blocking);
		}
		bTagsApplied = false;
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

UKronenfallDodgeAbility::UKronenfallDodgeAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(KronenfallTags::Ability_Dodge);
	SetAssetTags(AssetTags);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Dead);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Staggered);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Attacking);
	ActivationBlockedTags.AddTag(KronenfallTags::State_ComboWindow);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Blocking);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Dodging);
}

void UKronenfallDodgeAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AKronenfallCharacter* Character = GetKronenfallCharacter();
	if (!Character || !Character->HasAuthority())
	{
		EndCombatAbility(false);
		return;
	}

	if (!ConsumeStamina(StaminaCost))
	{
		EndCombatAbility(false);
		return;
	}

	Character->AddStateTag(KronenfallTags::State_Dodging);
	Character->AddStateTag(KronenfallTags::State_Invulnerable);
	bTagsApplied = true;
	Character->PlayCombatAction(EKronenfallCombatAction::Dodge, 0);

	FVector DodgeDirection = Character->GetLastMovementInputVector();
	DodgeDirection.Z = 0.f;
	if (DodgeDirection.SizeSquared() < 0.05f)
	{
		DodgeDirection = -Character->GetActorForwardVector();
	}
	DodgeDirection = DodgeDirection.GetSafeNormal2D();
	if (DodgeDirection.IsNearlyZero())
	{
		DodgeDirection = -Character->GetActorForwardVector();
	}

	Character->LaunchCharacter(DodgeDirection * DodgeSpeed, true, false);

	GetWorld()->GetTimerManager().SetTimer(DodgeTimerHandle, this, &UKronenfallDodgeAbility::FinishDodge, DodgeDuration, false);

	UE_LOG(LogKronenfall, Verbose, TEXT("%s dodged (stamina %.0f)"), *Character->GetName(), Character->GetStamina());
}

void UKronenfallDodgeAbility::FinishDodge()
{
	EndCombatAbility(false);
}

void UKronenfallDodgeAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DodgeTimerHandle);
	}

	if (bTagsApplied)
	{
		if (AKronenfallCharacter* Character = GetKronenfallCharacter())
		{
			Character->RemoveStateTag(KronenfallTags::State_Invulnerable);
			Character->RemoveStateTag(KronenfallTags::State_Dodging);
		}
		bTagsApplied = false;
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
