#include "KronenfallGameplayTags.h"

namespace KronenfallTags
{
	UE_DEFINE_GAMEPLAY_TAG(Ability_LightAttack, "Ability.LightAttack");
	UE_DEFINE_GAMEPLAY_TAG(Ability_HeavyAttack, "Ability.HeavyAttack");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Kick, "Ability.Kick");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Block, "Ability.Block");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Dodge, "Ability.Dodge");

	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Attacking, "State.Attacking");
	UE_DEFINE_GAMEPLAY_TAG(State_ComboWindow, "State.ComboWindow");
	UE_DEFINE_GAMEPLAY_TAG(State_Blocking, "State.Blocking");
	UE_DEFINE_GAMEPLAY_TAG(State_ParryWindow, "State.ParryWindow");
	UE_DEFINE_GAMEPLAY_TAG(State_Dodging, "State.Dodging");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Invulnerable, "State.Invulnerable");
}
