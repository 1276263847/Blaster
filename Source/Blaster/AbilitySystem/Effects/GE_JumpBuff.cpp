#include "Blaster/AbilitySystem/Effects/GE_JumpBuff.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GE_JumpBuff)

UGE_JumpBuff::UGE_JumpBuff()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FScalableFloat(30.f);

	InheritableOwnedTagsContainer.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.JumpBuff")));

	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	StackLimitCount = 1;
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
}
