#pragma once

#include "CoreMinimal.h"
#include "GameplayAbility.h"
#include "BlasterGameplayAbility.generated.h"

class UBlasterAbilitySystemComponent;
class ABlasterCharacter;
class ABlasterPlayerController;

// 激活策略:什么时候触发 Ability
UENUM(BlueprintType)
enum class EBlasterAbilityActivationPolicy : uint8
{
	OnInputTriggered,    // 按下时激活(跳跃、换弹)
	WhileInputActive,    // 按住时持续激活(射击、瞄准)
	OnSpawn,             // 角色生成时自动激活(被动技能)
};

// 激活组:互斥管理
UENUM(BlueprintType)
enum class EBlasterAbilityActivationGroup : uint8
{
	Independent,           // 独立运行,不互斥(被动技能)
	Exclusive_Replaceable, // 互斥但可被替换(普通攻击)
	Exclusive_Blocking,    // 互斥且阻止其他(大招、处决)
	MAX = 255              // 用于数组计数
};

/**
 * UBlasterGameplayAbility
 * 基于 Lyra 的 Ability 基类,提供:
 * 1. ActivationPolicy:控制激活时机
 * 2. ActivationGroup:控制互斥
 * 3. 辅助函数:快速访问 Blaster 特定类型
 */
UCLASS()
class BLASTER_API UBlasterGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UBlasterGameplayAbility(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// === 访问器 ===
	UFUNCTION(BlueprintPure, Category = "Blaster|Ability")
	UBlasterAbilitySystemComponent* GetBlasterAbilitySystemComponentFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "Blaster|Ability")
	ABlasterCharacter* GetBlasterCharacterFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "Blaster|Ability")
	ABlasterPlayerController* GetBlasterPlayerControllerFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "Blaster|Ability")
	EBlasterAbilityActivationPolicy GetActivationPolicy() const { return ActivationPolicy; }

	UFUNCTION(BlueprintPure, Category = "Blaster|Ability")
	EBlasterAbilityActivationGroup GetActivationGroup() const { return ActivationGroup; }

	// 当 AvatarActor 变化时调用(重生时新 Character 绑定)
	virtual void OnPawnAvatarSet();

	// === 覆写 ===
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

protected:
	// 配置项(在蓝图中设置)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Blaster|Ability")
	EBlasterAbilityActivationPolicy ActivationPolicy = EBlasterAbilityActivationPolicy::OnInputTriggered;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Blaster|Ability")
	EBlasterAbilityActivationGroup ActivationGroup = EBlasterAbilityActivationGroup::Independent;

protected:
	// OnSpawn 类型的 Ability 在授予时尝试激活
	void TryActivateAbilityOnSpawn(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) const;
};
