#pragma once

#include "Blaster/AbilitySystem/Abilities/BlasterGameplayAbility.h"
#include "GA_Reload.generated.h"

/**
 * UGA_Reload
 * 迁移自 CombatComponent::Reload / HandleReload / FinishReloading
 *
 * 激活策略:OnInputTriggered(按下换弹键时激活一次)
 * 激活组:Exclusive_Replaceable(中断开火,但可被换枪替换)
 *
 * Cost:不需要(弹药检查在 CanActivateAbility 中做)
 * Cooldown:不需要(换弹间隔由蒙太奇时长决定)
 *
 * 实现:
 * 1. 客户端预测:本地立即播放换弹蒙太奇
 * 2. 服务器确认:ApplyGameplayEffect(State.Reloading Tag) → 复制到所有客户端
 * 3. 蒙太奇结束 → UpdateAmmoValues → 移除 Tag → 结束 Ability
 */
UCLASS()
class BLASTER_API UGA_Reload : public UBlasterGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_Reload(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayTagContainer* TriggerTags) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	// 本地播放换弹蒙太奇
	UFUNCTION(BlueprintCallable, Category = "Blaster|Reload")
	void HandleReload();

	// 蒙太奇结束回调
	UFUNCTION()
	void OnReloadMontageEnded();

protected:
	// 换弹蒙太奇(在蓝图中配置)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Blaster|Reload")
	class UAnimMontage* ReloadMontage;

	// State.Reloading Tag 的 GE(用于网络同步)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Blaster|Reload")
	TSubclassOf<class UGameplayEffect> ReloadStateEffect;
};
