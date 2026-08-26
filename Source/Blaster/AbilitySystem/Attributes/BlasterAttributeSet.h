#pragma once

#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "BlasterAttributeSet.generated.h"

// 属性集基类,提供便捷的 ASC 获取方法
UCLASS()
class BLASTER_API UBlasterAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UBlasterAttributeSet();

	// 获取拥有此 AttributeSet 的 BlasterAbilitySystemComponent
	class UBlasterAbilitySystemComponent* GetBlasterAbilitySystemComponent() const;
};
