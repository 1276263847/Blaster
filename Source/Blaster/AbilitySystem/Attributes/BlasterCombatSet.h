#pragma once

#include "Blaster/AbilitySystem/Attributes/BlasterAttributeSet.h"
#include "BlasterCombatSet.generated.h"

/**
 * UBlasterCombatSet
 * 管理角色的护盾相关属性
 */
UCLASS()
class BLASTER_API UBlasterCombatSet : public UBlasterAttributeSet
{
	GENERATED_BODY()

public:
	UBlasterCombatSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void OnRep_Shield(const FGameplayAttributeData& OldValue);
	virtual void OnRep_MaxShield(const FGameplayAttributeData& OldValue);

	virtual bool PreGameplayEffectExecute(struct FGameplayEffectModCallbackData& Data) override;
	virtual void PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data) override;

	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;

	// === 属性 ===
	UPROPERTY(ReplicatedUsing = OnRep_Shield, BlueprintReadOnly, Category = "Shield")
	FGameplayAttributeData Shield;
	ATTRIBUTE_ACCESSORS(UBlasterCombatSet, Shield)

	UPROPERTY(ReplicatedUsing = OnRep_MaxShield, BlueprintReadOnly, Category = "Shield")
	FGameplayAttributeData MaxShield;
	ATTRIBUTE_ACCESSORS(UBlasterCombatSet, MaxShield)

	// 元属性:护盾伤害(先扣护盾再扣血)
	UPROPERTY(BlueprintReadOnly, Category = "Shield", meta = (HideFromModifiers))
	FGameplayAttributeData ShieldDamage;
	ATTRIBUTE_ACCESSORS(UBlasterCombatSet, ShieldDamage)

	DECLARE_MULTICAST_DELEGATE_FourParams(FOnShieldChangeData, UAttributeSet*, AActor*, AActor*, float);
	FOnShieldChangeData OnShieldChanged;
	FOnShieldChangeData OnMaxShieldChanged;

protected:
	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;

	float ShieldBeforeAttributeChange = 0.f;
	float MaxShieldBeforeAttributeChange = 0.f;
};
