#include "Blaster/AbilitySystem/Abilities/GA_Reload.h"
#include "Blaster/Character/BlasterCharacter.h"
#include "Blaster/BlasterComponent/CombatComponent.h"
#include "Blaster/AbilitySystem/BlasterAbilitySystemComponent.h"
#include "Blaster/AbilitySystem/BlasterGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_Reload)

UGA_Reload::UGA_Reload(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ActivationPolicy = EBlasterAbilityActivationPolicy::OnInputTriggered;
	ActivationGroup = EBlasterAbilityActivationGroup::Exclusive_Replaceable;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
}

bool UGA_Reload::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	ABlasterCharacter* Character = Cast<ABlasterCharacter>(ActorInfo->AvatarActor.Get());
	if (!Character || !Character->GetCombat()) return false;

	UCombatComponent* Combat = Character->GetCombat();

	// 不能换弹的情况:
	// 1. 没有武器
	// 2. 弹匣已满
	// 3. 携带弹药为 0
	// 4. 已经在换弹中(本地预测标记)
	if (!Combat->EquippedWeapon) return false;
	if (Combat->EquippedWeapon->GetAmmo() == Combat->EquippedWeapon->GetMagCapacity()) return false;
	if (Combat->CarriedAmmo <= 0 && !Combat->CarriedAmmoMap.Contains(Combat->EquippedWeapon->GetWeaponType())) return false;
	if (Combat->bLocallyReloading) return false;

	return true;
}

void UGA_Reload::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayTagContainer* TriggerTags)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerTags);

	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (!Character || !Character->GetCombat())
	{
		CancelAbility(Handle, ActorInfo, ActivationInfo, true);
		return;
	}

	// 1. 客户端预测:本地立即播放换弹蒙太奇
	HandleReload();

	// 2. 标记本地换弹中
	Character->GetCombat()->bLocallyReloading = true;

	// 3. 通知服务器
	Character->GetCombat()->ServerReload();

	// 4. 添加 State.Reloading Tag(通过 GE,保证网络同步)
	UBlasterAbilitySystemComponent* ASC = GetBlasterAbilitySystemComponentFromActorInfo();
	if (ASC && ReloadStateEffect)
	{
		ASC->ApplyGameplayEffectToSelf(ReloadStateEffect.Get(), 1.0f, ASC->MakeEffectContext());
	}

	// 5. 绑定蒙太奇结束回调
	if (ReloadMontage && Character->GetMesh())
	{
		UAnimInstance* AnimInst = Character->GetMesh()->GetAnimInstance();
		if (AnimInst)
		{
			// 监听蒙太奇结束
			FOnMontageEnded MontageEndedDelegate;
			MontageEndedDelegate.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(UGA_Reload, OnReloadMontageEnded));
			AnimInst->Montage_SetEndDelegate(MontageEndedDelegate, ReloadMontage);
		}
	}

	// SetTimer 替代:由蒙太奇结束触发 OnReloadMontageEnded
}

void UGA_Reload::HandleReload()
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (!Character) return;

	if (ReloadMontage && Character->GetMesh())
	{
		UAnimInstance* AnimInst = Character->GetMesh()->GetAnimInstance();
		if (AnimInst)
		{
			AnimInst->Montage_Play(ReloadMontage);
		}
	}
}

void UGA_Reload::OnReloadMontageEnded()
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (!Character || !Character->GetCombat())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}

	UCombatComponent* Combat = Character->GetCombat();

	// 换弹完成
	Combat->bLocallyReloading = false;

	if (Character->HasAuthority())
	{
		Combat->CombatState = ECombatState::ECS_Unoccupied;
		Combat->UpdateAmmoValues();
	}

	// 移除 State.Reloading Tag
	UBlasterAbilitySystemComponent* ASC = GetBlasterAbilitySystemComponentFromActorInfo();
	if (ASC)
	{
		ASC->RemoveDynamicTagGameplayEffect(FBlasterGameplayTags::Get().State_Reloading);
	}

	// 如果还按着开火键,自动开火
	if (Combat->bFireButtonPressed)
	{
		Combat->Fire();
	}

	// 结束 Ability
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_Reload::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 确保移除 State.Reloading Tag
	UBlasterAbilitySystemComponent* ASC = GetBlasterAbilitySystemComponentFromActorInfo();
	if (ASC)
	{
		ASC->RemoveDynamicTagGameplayEffect(FBlasterGameplayTags::Get().State_Reloading);
	}

	// 清理本地标记
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (Character && Character->GetCombat())
	{
		Character->GetCombat()->bLocallyReloading = false;
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
