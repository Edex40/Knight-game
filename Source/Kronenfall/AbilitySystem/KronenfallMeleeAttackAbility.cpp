#include "AbilitySystem/KronenfallMeleeAttackAbility.h"
#include "AbilitySystem/KronenfallGameplayAbility.h"
#include "Characters/KronenfallCharacter.h"
#include "Characters/KronenfallWingedFoe.h"
#include "World/KronenfallTrainingDummy.h"
#include "KronenfallGameplayTags.h"
#include "Kronenfall.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

UKronenfallMeleeAttackAbility::UKronenfallMeleeAttackAbility()
{
	ActivationBlockedTags.AddTag(KronenfallTags::State_Dead);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Staggered);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Dodging);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Attacking);
	ActivationBlockedTags.AddTag(KronenfallTags::State_Blocking);
}

UKronenfallLightAttackAbility::UKronenfallLightAttackAbility()
{
	ActionType = EKronenfallCombatAction::Light;
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(KronenfallTags::Ability_LightAttack);
	SetAssetTags(AssetTags);

	StaminaCost = 12.f;
	HitDelay = 0.32f;
	ComboWindowDelay = 0.36f;
	Duration = 0.58f;
	Range = 165.f;
	TraceRadius = 72.f;
	Damage = 12.f;
	BlockStaminaCost = 12.f;
	Knockback = 280.f;
	HeavyKnockup = 60.f;
	bHeavy = false;
	bCanCombo = true;
}

UKronenfallHeavyAttackAbility::UKronenfallHeavyAttackAbility()
{
	ActionType = EKronenfallCombatAction::Heavy;
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(KronenfallTags::Ability_HeavyAttack);
	SetAssetTags(AssetTags);
	ActivationBlockedTags.AddTag(KronenfallTags::State_ComboWindow);

	StaminaCost = 28.f;
	HitDelay = 0.62f;
	Duration = 0.96f;
	Range = 185.f;
	TraceRadius = 85.f;
	Damage = 30.f;
	BlockStaminaCost = 32.f;
	Knockback = 600.f;
	HeavyKnockup = 220.f;
	bHeavy = true;
	bCanCombo = false;
}

UKronenfallKickAbility::UKronenfallKickAbility()
{
	ActionType = EKronenfallCombatAction::Kick;
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(KronenfallTags::Ability_Kick);
	SetAssetTags(AssetTags);
	ActivationBlockedTags.AddTag(KronenfallTags::State_ComboWindow);

	StaminaCost = 22.f;
	HitDelay = 0.32f;
	Duration = 0.60f;
	Range = 150.f;
	TraceRadius = 62.f;
	Damage = 8.f;
	BlockStaminaCost = 35.f;
	Knockback = 450.f;
	HeavyKnockup = 80.f;
	bHeavy = false;
	bCanCombo = false;
}

void UKronenfallMeleeAttackAbility::ActivateAbility(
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

	uint8 Step = 0;
	if (ActionType == EKronenfallCombatAction::Light)
	{
		Step = Character->GetNextLightComboStep();
	}

	Character->AddStateTag(KronenfallTags::State_Attacking);
	bAddedAttackingTag = true;
	bAddedComboTag = false;

	Character->PlayCombatAction(ActionType, Step);

	UWorld* World = GetWorld();
	FTimerManager& Timers = World->GetTimerManager();
	Timers.SetTimer(HitTimerHandle, this, &UKronenfallMeleeAttackAbility::OnHitTimer, HitDelay, false);
	if (bCanCombo)
	{
		Timers.SetTimer(ComboTimerHandle, this, &UKronenfallMeleeAttackAbility::OnComboWindowOpen, ComboWindowDelay, false);
	}
	Timers.SetTimer(FinishTimerHandle, this, &UKronenfallMeleeAttackAbility::OnFinishTimer, Duration, false);

	UE_LOG(LogKronenfall, Verbose, TEXT("%s activated %s (Step %d, stamina %.0f)"),
		*Character->GetName(), *GetName(), Step, Character->GetStamina());
}

void UKronenfallMeleeAttackAbility::OnComboWindowOpen()
{
	AKronenfallCharacter* Character = GetKronenfallCharacter();
	if (!Character || Character->IsDead())
	{
		return;
	}

	// Attacks still chain, but the next light attack is now accepted (and cancels this one).
	if (bAddedAttackingTag)
	{
		Character->RemoveStateTag(KronenfallTags::State_Attacking);
		bAddedAttackingTag = false;
	}
	Character->AddStateTag(KronenfallTags::State_ComboWindow);
	bAddedComboTag = true;
}

void UKronenfallMeleeAttackAbility::OnHitTimer()
{
	AKronenfallCharacter* Character = GetKronenfallCharacter();
	if (!Character || !Character->HasAuthority() || Character->IsDead())
	{
		return;
	}

	const FVector Forward = Character->GetActorForwardVector();
	const FVector Start = Character->GetActorLocation() + Forward * 30.f;
	const FVector End = Character->GetActorLocation() + Forward * Range;

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(KronenfallMeleeTrace), false, Character);
	FCollisionShape Shape = FCollisionShape::MakeSphere(TraceRadius);

	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, ObjectParams, Shape, QueryParams);

	// Static geometry blocks melee hits: a target behind cover, a pillar or a wall is protected.
	// The trace runs at chest height (~Z +10 to +20 relative to the actor origin), below cover tops.
	auto IsBlockedByStatic = [this, Character, &Forward](AActor* TargetActor) -> bool
	{
		if (!TargetActor)
		{
			return false;
		}
		FCollisionObjectQueryParams BlockObjectParams;
		BlockObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
		FCollisionQueryParams BlockQueryParams(SCENE_QUERY_STAT(KronenfallMeleeBlocked), false, Character);
		BlockQueryParams.AddIgnoredActor(TargetActor);
		const FVector BlockStart = Character->GetActorLocation() + Forward * 30.f + FVector(0.f, 0.f, 10.f);
		const FVector BlockEnd = TargetActor->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		FHitResult BlockHit;
		return GetWorld()->LineTraceSingleByObjectType(BlockHit, BlockStart, BlockEnd, BlockObjectParams, BlockQueryParams);
	};

	TSet<AActor*> SeenActors;
	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || HitActor == Character || SeenActors.Contains(HitActor))
		{
			continue;
		}

		if (AKronenfallCharacter* Target = Cast<AKronenfallCharacter>(HitActor))
		{
			if (Target == Character || Target->IsDead())
			{
				continue;
			}
			SeenActors.Add(HitActor);
			if (IsBlockedByStatic(Target))
			{
				continue;
			}

			FVector Direction = (Target->GetActorLocation() - Character->GetActorLocation()).GetSafeNormal2D();
			if (Direction.IsNearlyZero())
			{
				Direction = Forward;
			}
			const FVector Impulse = Direction * Knockback + FVector(0.f, 0.f, HeavyKnockup);

			Target->ReceiveCharacterHit(Character, Damage, BlockStaminaCost, Hit.ImpactPoint, Impulse, bHeavy);

			// A parry staggers and cancels this attack immediately.
			if (Character->IsDead() || Character->HasStateTag(KronenfallTags::State_Staggered))
			{
				return;
			}
		}
		else if (AKronenfallTrainingDummy* Dummy = Cast<AKronenfallTrainingDummy>(HitActor))
		{
			SeenActors.Add(HitActor);
			if (IsBlockedByStatic(Dummy))
			{
				continue;
			}
			Dummy->ReceiveHit(Character, Damage, Hit.ImpactPoint, Forward);
		}
		else if (AKronenfallWingedFoe* Foe = Cast<AKronenfallWingedFoe>(HitActor))
		{
			if (Foe->IsDead())
			{
				continue;
			}
			SeenActors.Add(HitActor);
			Foe->ReceiveHit(Character, Damage, Hit.ImpactPoint, Forward);
		}
	}
}

void UKronenfallMeleeAttackAbility::OnFinishTimer()
{
	EndCombatAbility(false);
}

void UKronenfallMeleeAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	// Clear all pending timers first so a cancelled attack cannot land later.
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(HitTimerHandle);
		Timers.ClearTimer(ComboTimerHandle);
		Timers.ClearTimer(FinishTimerHandle);
	}

	if (AKronenfallCharacter* Character = GetKronenfallCharacter())
	{
		if (bAddedComboTag)
		{
			Character->RemoveStateTag(KronenfallTags::State_ComboWindow);
			bAddedComboTag = false;
		}
		if (bAddedAttackingTag)
		{
			Character->RemoveStateTag(KronenfallTags::State_Attacking);
			bAddedAttackingTag = false;
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
