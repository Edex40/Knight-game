#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

namespace KronenfallTags
{
	// Abilities
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_LightAttack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_HeavyAttack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Kick);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Block);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Dodge);

	// Combat states (loose tags on the ASC; server-authoritative)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attacking);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_ComboWindow);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Blocking);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_ParryWindow);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dodging);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Staggered);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable);
}
