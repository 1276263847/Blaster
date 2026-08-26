#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_ShieldReplenish.generated.h"

/**
 * UGE_ShieldReplenish
 * 迁移自 BuffComponent::ReplenishShield / ShieldRampUp
 *
 * 瞬时护盾恢复:Shield +50
 * 持续版:Duration=5s, Period=0.1s, 每 tick +5
 */
UCLASS()
class BLASTER_API UGE_ShieldReplenish : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_ShieldReplenish();
};
