#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "GEC_Damage.generated.h"

/**
 * UGEC_Damage
 * 迁移自 BlasterCharacter::ReceiveDamage 的伤害计算逻辑
 *
 * 核心职责:
 * 1. 读取 Damage 元属性(GE_Damage 设置的值)
 * 2. 检查目标的 Shield 属性,护盾优先扣减
 * 3. 溢出部分扣到 Health
 * 4. 把最终伤害写回 HealthSet.Damage 和 CombatSet.ShieldDamage
 *
 * 在蓝图中创建 GE_Damage,Modifier 设置 Damage +20
 * ExecutionCalcClass 设置为 GEC_Damage
 */
UCLASS()
class BLASTER_API UGEC_Damage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UGEC_Damage();

	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
										FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
