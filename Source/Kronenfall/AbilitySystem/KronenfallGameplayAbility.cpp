#include "AbilitySystem/KronenfallGameplayAbility.h"
#include "Characters/KronenfallCharacter.h"
#include "Kronenfall.h"

UKronenfallGameplayAbility::UKronenfallGameplayAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	ReplicationPolicy = EGameplayAbilityReplicationPolicy::ReplicateNo;
	bServerRespectsRemoteAbilityCancellation = false;
}

AKronenfallCharacter* UKronenfallGameplayAbility::GetKronenfallCharacter() const
{
	return Cast<AKronenfallCharacter>(GetAvatarActorFromActorInfo());
}

void UKronenfallGameplayAbility::ShowMessage(const FString& Message, const FLinearColor& Color, float Duration) const
{
	if (AKronenfallCharacter* Character = GetKronenfallCharacter())
	{
		Character->ShowOwnerMessage(Message, Color, Duration);
	}
}

bool UKronenfallGameplayAbility::ConsumeStamina(float Cost, const TCHAR* FailMessage)
{
	AKronenfallCharacter* Character = GetKronenfallCharacter();
	if (!Character || !Character->HasAuthority())
	{
		return false;
	}

	if (!Character->SpendStamina(Cost))
	{
		ShowMessage(FailMessage, FLinearColor(1.f, 0.55f, 0.15f), 1.1f);
		UE_LOG(LogKronenfall, Verbose, TEXT("Ability %s failed, stamina %.1f < %.1f"), *GetName(), Character->GetStamina(), Cost);
		return false;
	}

	return true;
}

void UKronenfallGameplayAbility::EndCombatAbility(bool bWasCancelled)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bWasCancelled);
}
