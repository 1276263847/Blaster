#include "Blaster/AbilitySystem/BlasterGameplayTags.h"

FBlasterGameplayTags FBlasterGameplayTags::Tags;

void FBlasterGameplayTags::InitializeNativeTags()
{
	UGameplayTagsManager& Manager = UGameplayTagsManager::Get();

	// === Input Tags ===
	// 注意:移动/Look/跳跃/蹲下/拾取不用 GA,保持 EnhancedInput 直接调函数
	// 只有需要 Cost/Cooldown/互斥的技能才用 GA + InputTag
	Tags.InputTag_Aim = Manager.AddNativeGameplayTag(TEXT("InputTag.Aim"));
	Tags.InputTag_Fire = Manager.AddNativeGameplayTag(TEXT("InputTag.Fire"));
	Tags.InputTag_Reload = Manager.AddNativeGameplayTag(TEXT("InputTag.Reload"));
	Tags.InputTag_ThrowGrenade = Manager.AddNativeGameplayTag(TEXT("InputTag.ThrowGrenade"));

	// === State Tags ===
	Tags.State_Dead = Manager.AddNativeGameplayTag(TEXT("State.Dead"));
	Tags.State_Aiming = Manager.AddNativeGameplayTag(TEXT("State.Aiming"));
	Tags.State_Reloading = Manager.AddNativeGameplayTag(TEXT("State.Reloading"));
	Tags.State_ThrowingGrenade = Manager.AddNativeGameplayTag(TEXT("State.ThrowingGrenade"));
	Tags.State_SwappingWeapons = Manager.AddNativeGameplayTag(TEXT("State.SwappingWeapons"));

	// === Gameplay Event Tags ===
	Tags.GameplayEvent_Damage = Manager.AddNativeGameplayTag(TEXT("GameplayEvent.Damage"));
	Tags.GameplayEvent_Heal = Manager.AddNativeGameplayTag(TEXT("GameplayEvent.Heal"));
	Tags.GameplayEvent_Death = Manager.AddNativeGameplayTag(TEXT("GameplayEvent.Death"));

	// === Ability Activation Fail Tags ===
	Tags.Ability_ActivateFail_IsDead = Manager.AddNativeGameplayTag(TEXT("Ability.ActivateFail.IsDead"));
	Tags.Ability_ActivateFail_ActivationGroup = Manager.AddNativeGameplayTag(TEXT("Ability.ActivateFail.ActivationGroup"));
}
