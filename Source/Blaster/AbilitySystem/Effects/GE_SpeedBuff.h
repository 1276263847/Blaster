#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_SpeedBuff.generated.h"

/**
 * UGE_SpeedBuff
 * 迁移自 BuffComponent::BuffSpeed / MulticastSpeedBuff / ResetSpeeds
 *
 * Duration = 30秒
 * Modifier: 暂时无法直接修改 CharacterMovement.MaxWalkSpeed(GAS 属性需在 AttributeSet 中)
 * 实际做法:添加 State.SpeedBuff Tag,由 Character 在 OnTagChanged 时改速度
 *
 * 替代方案:用 AttributeSet 的 MoveSpeed 属性
 *   Duration GE: MoveSpeed = 1600(乘法)
 *   到期自动移除,速度恢复
 *
 * 本项目当前没有 MoveSpeed 属性,这里用 Tag 方式
 */
UCLASS()
class BLASTER_API UGE_SpeedBuff : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_SpeedBuff();
};
