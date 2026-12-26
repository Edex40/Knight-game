#pragma once

#include "CoreMinimal.h"
#include "KronenfallCombatTypes.generated.h"

UENUM(BlueprintType)
enum class EKronenfallCombatAction : uint8
{
	None,
	Light,
	Heavy,
	Kick,
	Dodge,
	Block,
	Parry,
	Hit
};

USTRUCT(BlueprintType)
struct FKronenfallCombatActionState
{
	GENERATED_BODY()

	UPROPERTY()
	EKronenfallCombatAction Action = EKronenfallCombatAction::None;

	UPROPERTY()
	uint8 Step = 0;

	UPROPERTY()
	int32 Sequence = 0;
};

UENUM(BlueprintType)
enum class EKronenfallAbilityInput : uint8
{
	LightAttack,
	HeavyAttack,
	Kick,
	Dodge
};

UENUM(BlueprintType)
enum class EKronenfallHitResult : uint8
{
	Invalid,
	Damage,
	Blocked,
	Parried,
	Dodged,
	GuardBroken
};

enum class EKronenfallCombatFlags : uint8
{
	None         = 0,
	Blocking     = 1 << 0,
	ParryWindow  = 1 << 1,
	Dodging      = 1 << 2,
	Attacking    = 1 << 3,
	ComboWindow  = 1 << 4,
	Staggered    = 1 << 5,
	Dead         = 1 << 6
};
ENUM_CLASS_FLAGS(EKronenfallCombatFlags);
