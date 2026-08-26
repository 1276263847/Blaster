#include "Blaster/AbilitySystem/Effects/GE_ShieldReplenish.h"
#include "Blaster/AbilitySystem/Attributes/BlasterCombatSet.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GE_ShieldReplenish)

UGE_ShieldReplenish::UGE_ShieldReplenish()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	// Modifier: Shield +50
	FGameplayModifierInfo ModifierInfo;
	ModifierInfo.Attribute = UBlasterCombatSet::GetShieldAttribute();
	ModifierInfo.ModifierOp = EGameplayModOp::Additive;
	ModifierInfo.ModifierMagnitude = FScalableFloat(50.f);
	Modifiers.Add(ModifierInfo);
}
