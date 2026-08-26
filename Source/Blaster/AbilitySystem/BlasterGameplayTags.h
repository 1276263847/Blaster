#pragma once

#include "NativeGameplayTags.h"
#include "BlasterGameplayTags.generated.h"

// 项目级 GameplayTag 集合,集中定义所有 Tag
struct FBlasterGameplayTags
{
public:
	static const FBlasterGameplayTags& Get() { return Tags; }

	static void InitializeNativeTags();

	// === Input Tags ===
	// 注意:移动/Look/跳跃/蹲下/拾取 不用 GA,保持 EnhancedInput 直接调函数
	// 只有需要 Cost/Cooldown/互斥的技能才用 GA + InputTag
	FGameplayTag InputTag_Aim;
	FGameplayTag InputTag_Fire;
	FGameplayTag InputTag_Reload;
	FGameplayTag InputTag_ThrowGrenade;

	// === State Tags ===
	FGameplayTag State_Dead;
	FGameplayTag State_Aiming;
	FGameplayTag State_Reloading;
	FGameplayTag State_ThrowingGrenade;
	FGameplayTag State_SwappingWeapons;

	// === Gameplay Event Tags ===
	FGameplayTag GameplayEvent_Damage;
	FGameplayTag GameplayEvent_Heal;
	FGameplayTag GameplayEvent_Death;

	// === Ability Activation Fail Tags ===
	FGameplayTag Ability_ActivateFail_IsDead;
	FGameplayTag Ability_ActivateFail_ActivationGroup;

private:
	static FBlasterGameplayTags Tags;
};
