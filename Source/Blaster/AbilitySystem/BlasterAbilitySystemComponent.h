#pragma once

#include "AbilitySystemComponent.h"
#include "Abilities/BlasterGameplayAbility.h"
#include "BlasterAbilitySystemComponent.generated.h"

class UObject;
struct FGameplayTag;

/**
 * UBlasterAbilitySystemComponent
 * 基于 Lyra 的 ASC 设计,提供:
 * 1. Tag 驱动的输入系统(输入缓冲 + 集中处理)
 * 2. ActivationGroup 互斥管理
 * 3. 动态 Tag 添加/移除(通过 GE)
 */
UCLASS()
class BLASTER_API UBlasterAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UBlasterAbilitySystemComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor) override;

	// === 输入处理(替代直接调函数的 EnhancedInput) ===
	void AbilityInputTagPressed(const FGameplayTag& InputTag);
	void AbilityInputTagReleased(const FGameplayTag& InputTag);
	void ProcessAbilityInput(float DeltaTime, bool bGamePaused);
	void ClearAbilityInput();

	// === ActivationGroup 互斥管理 ===
	bool IsActivationGroupBlocked(EBlasterAbilityActivationGroup Group) const;
	void AddAbilityToActivationGroup(EBlasterAbilityActivationGroup Group, UBlasterGameplayAbility* BlasterAbility);
	void RemoveAbilityFromActivationGroup(EBlasterAbilityActivationGroup Group, UBlasterGameplayAbility* BlasterAbility);
	void CancelActivationGroupAbilities(EBlasterAbilityActivationGroup Group, UBlasterGameplayAbility* IgnoreAbility, bool bReplicateCancelAbility);

	// === 动态 Tag 管理(通过 GE 添加/移除,保证网络同步) ===
	void AddDynamicTagGameplayEffect(const FGameplayTag& Tag);
	void RemoveDynamicTagGameplayEffect(const FGameplayTag& Tag);

protected:
	void TryActivateAbilitiesOnSpawn();

	virtual void AbilitySpecInputPressed(FGameplayAbilitySpec& Spec) override;
	virtual void AbilitySpecInputReleased(FGameplayAbilitySpec& Spec) override;

	virtual void NotifyAbilityActivated(const FGameplayAbilitySpecHandle& Handle, UGameplayAbility* Ability) override;
	virtual void NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled) override;

protected:
	// 输入缓冲:本帧按下的、释放的、持续按住的 Ability
	TArray<FGameplayAbilitySpecHandle> InputPressedSpecHandles;
	TArray<FGameplayAbilitySpecHandle> InputReleasedSpecHandles;
	TArray<FGameplayAbilitySpecHandle> InputHeldSpecHandles;

	// 各 ActivationGroup 中正在运行的 Ability 数量
	int32 ActivationGroupCounts[(uint8)EBlasterAbilityActivationGroup::MAX];
};
