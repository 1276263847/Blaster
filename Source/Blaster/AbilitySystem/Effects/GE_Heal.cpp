#include "Blaster/AbilitySystem/Effects/GE_Heal.h"
#include "Blaster/AbilitySystem/Attributes/BlasterHealthSet.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GE_Heal)

UGE_Heal::UGE_Heal()
{
	// 默认配置:瞬时治疗
	DurationPolicy = EGameplayEffectDurationType::Instant;

	// Modifier: Healing +100(在子类蓝图中可修改)
	FGameplayModifierInfo ModifierInfo;
	ModifierInfo.Attribute = UBlasterHealthSet::GetHealingAttribute();
	ModifierInfo.ModifierOp = EGameplayModOp::Additive;
	ModifierInfo.ModifierMagnitude = FScalableFloat(100.f);
	Modifiers.Add(ModifierInfo);
}
