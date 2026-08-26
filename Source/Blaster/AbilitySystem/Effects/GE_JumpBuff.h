#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_JumpBuff.generated.h"

/**
 * UGE_JumpBuff
 * 迁移自 BuffComponent::BuffJump / MulticastJumpBuff / ResetJump
 *
 * Duration = 30秒,添加 State.JumpBuff Tag
 * Character 监听 Tag 变化,改 JumpZVelocity
 */
UCLASS()
class BLASTER_API UGE_JumpBuff : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_JumpBuff();
};
