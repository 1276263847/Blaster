#include "Blaster/AbilitySystem/Attributes/BlasterAttributeSet.h"
#include "Blaster/AbilitySystem/BlasterAbilitySystemComponent.h"

UBlasterAttributeSet::UBlasterAttributeSet()
{
}

UBlasterAbilitySystemComponent* UBlasterAttributeSet::GetBlasterAbilitySystemComponent() const
{
	return Cast<UBlasterAbilitySystemComponent>(GetOwningAbilitySystemComponent());
}
