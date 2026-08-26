#pragma once

#include "Blaster/AbilitySystem/Abilities/BlasterGameplayAbility.h"
#include "GA_Fire.generated.h"

class AWeapon;

/**
 * UGA_Fire
 * 迁移自 CombatComponent::Fire / FireHitScanWeapon / FireProjectileWeapon / FireShotgun
 *
 * 激活策略:WhileInputActive(按住开火键期间持续激活)
 * 激活组:Exclusive_Replaceable(可被换弹/换枪替换)
 *
 * 网络执行:LocalPredicted(客户端预测,服务器确认)
 * Cost:每次开火扣 1 弹药(通过 GE_FireCost)
 * Cooldown:FireDelay 间隔(通过 GE_FireCooldown)
 */
UCLASS()
class BLASTER_API UGA_Fire : public UBlasterGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_Fire(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayTagContainer* TriggerTags) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual void InputPressed(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;

protected:
	// 执行一次射击
	UFUNCTION(BlueprintCallable, Category = "Blaster|Fire")
	void FireOnce();

	// 检查是否还能射击
	bool CanFire() const;

	// 获取准星射线命中点
	FVector GetCrosshairHitTarget() const;

	// 根据武器类型分发
	void FireHitScan(const FVector& HitTarget);
	void FireProjectile(const FVector& HitTarget);
	void FireShotgun();

protected:
	// 开火定时器(用 GAS 的 Cooldown 替代,这里保留兼容)
	FTimerHandle FireTimer;

	// 是否正在射击间隔中
	bool bInFireCooldown = false;

	// 准星命中目标(每帧更新)
	FVector CrosshairHitTarget = FVector::ZeroVector;
};
