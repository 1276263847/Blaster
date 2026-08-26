#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_Heal.generated.h"

/**
 * UGE_Heal
 * 迁移自 BuffComponent::Heal / HealRampUp
 *
 * 方式1:瞬时治疗(Instant GE)
 *   Modifier: HealthSet.Healing +100
 *   PostGameplayEffectExecute 把 Healing 转成 +Health
 *
 * 方式2:持续治疗(Duration GE + Period)
 *   Duration = 5秒, Period = 0.1秒
 *   每个 Period 执行一次 Modifier: Healing +10
 *   实现渐变回血效果(替代 HealRampUp 每帧加血)
 *
 * 此类为 C++ 基类,在蓝图中创建子类配置具体数值
 */
UCLASS()
class BLASTER_API UGE_Heal : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_Heal();
};
