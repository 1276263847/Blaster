#pragma once

#include "Blaster/AbilitySystem/Attributes/BlasterAttributeSet.h"
#include "BlasterHealthSet.generated.h"

// 声明属性变化委托
DECLARE_MULTICAST_DELEGATE_FourParams(FOnAttributeChangeData, class UAttributeSet*, AActor*, AActor*, float /*NewValue*/);

/**
 * UBlasterHealthSet
 * 管理角色的生命值相关属性
 * Health/MaxHealth 是持久状态;Damage/Healing 是元属性(用完即清)
 */
UCLASS()
class BLASTER_API UBlasterHealthSet : public UBlasterAttributeSet
{
	GENERATED_BODY()

public:
	UBlasterHealthSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 复制回调
	virtual void OnRep_Health(const FGameplayAttributeData& OldValue);
	virtual void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);

	// GE 应用前后的钩子(核心:把元属性 Damage/Healing 转成 Health 修改)
	virtual bool PreGameplayEffectExecute(struct FGameplayEffectModCallbackData& Data) override;
	virtual void PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data) override;

	// 属性变化前后的钩子(Clamp)
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;

	// === 属性定义 ===
	// 持久状态属性
	UPROPERTY(ReplicatedUsing = OnRep_Health, BlueprintReadOnly, Category = "Health")
	FGameplayAttributeData Health;
	ATTRIBUTE_ACCESSORS(UBlasterHealthSet, Health)

	UPROPERTY(ReplicatedUsing = OnRep_MaxHealth, BlueprintReadOnly, Category = "Health")
	FGameplayAttributeData MaxHealth;
	ATTRIBUTE_ACCESSORS(UBlasterHealthSet, MaxHealth)

	// 元属性(不持久化,用完即清)
	UPROPERTY(BlueprintReadOnly, Category = "Health", meta = (HideFromModifiers))
	FGameplayAttributeData Damage;
	ATTRIBUTE_ACCESSORS(UBlasterHealthSet, Damage)

	UPROPERTY(BlueprintReadOnly, Category = "Health", meta = (HideFromModifiers))
	FGameplayAttributeData Healing;
	ATTRIBUTE_ACCESSORS(UBlasterHealthSet, Healing)

	// === 委托 ===
	FOnAttributeChangeData OnHealthChanged;
	FOnAttributeChangeData OnMaxHealthChanged;
	FOnAttributeChangeData OnOutOfHealth;

protected:
	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;

	bool bOutOfHealth = false;
	float HealthBeforeAttributeChange = 0.f;
	float MaxHealthBeforeAttributeChange = 0.f;
};
