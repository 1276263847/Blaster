#include "Blaster/AbilitySystem/Effects/GE_SpeedBuff.h"
#include "Blaster/AbilitySystem/BlasterGameplayTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GE_SpeedBuff)

UGE_SpeedBuff::UGE_SpeedBuff()
{
	// 持续 30 秒,到期自动移除(替代 SetTimer + ResetSpeeds)
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FScalableFloat(30.f);

	// 添加 State.SpeedBuff Tag(Character 监听此 Tag 变化,改 MaxWalkSpeed)
	InheritableOwnedTagsContainer.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.SpeedBuff")));

	// 不叠加:第二次拾取刷新时间
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	StackLimitCount = 1;
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
}
