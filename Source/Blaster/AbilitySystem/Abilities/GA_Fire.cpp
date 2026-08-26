#include "Blaster/AbilitySystem/Abilities/GA_Fire.h"
#include "Blaster/Character/BlasterCharacter.h"
#include "Blaster/BlasterComponent/CombatComponent.h"
#include "Blaster/Weapon/Weapon.h"
#include "Blaster/Weapon/Shotgun.h"
#include "Blaster/PlayerController/BlasterPlayerController.h"
#include "AbilitySystemComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_Fire)

UGA_Fire::UGA_Fire(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ActivationPolicy = EBlasterAbilityActivationPolicy::WhileInputActive;
	ActivationGroup = EBlasterAbilityActivationGroup::Exclusive_Replaceable;

	// 本地预测:客户端先执行,服务器确认
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// Cost 和 Cooldown 用 GE 在蓝图中配置
}

void UGA_Fire::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayTagContainer* TriggerTags)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerTags);

	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (!Character || !Character->GetCombat())
	{
		CancelAbility(Handle, ActorInfo, ActivationInfo, true);
		return;
	}

	// 立即射第一发
	FireOnce();

	// 设置自动开火定时器(用 GAS Cooldown 的话可省略此定时器)
	// 这里保留兼容:Cooldow 通过 GAS 的 CostGE/CooldownGE 管理
}

void UGA_Fire::InputPressed(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputPressed(Handle, ActorInfo, ActivationInfo);
	// 按住期间每帧调用(WhileInputActive 模式)
	// GAS 会处理自动重复激活
}

void UGA_Fire::InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputReleased(Handle, ActorInfo, ActivationInfo);

	// 松开开火键 → 结束 Ability
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_Fire::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 清理定时器
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FireTimer);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UGA_Fire::CanFire() const
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (!Character || !Character->GetCombat()) return false;

	UCombatComponent* Combat = Character->GetCombat();
	if (!Combat->EquippedWeapon) return false;

	// GAS 的 Cost 检查已由框架处理(弹药 GE)
	// 这里只检查战斗状态
	bool bCanFire = !Combat->EquippedWeapon->IsEmpty() && Combat->bCanFire;
	bool bShotgunReloadException = (Combat->CombatState == ECS_Reloading
		&& Combat->EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Shotgun
		&& !Combat->EquippedWeapon->IsEmpty()
		&& Combat->bCanFire);

	bool bNormalFire = (Combat->CombatState == ECS_Unoccupied);
	return bCanFire && (bNormalFire || bShotgunReloadException);
}

FVector UGA_Fire::GetCrosshairHitTarget() const
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	if (!Character || !Character->GetCombat()) return FVector::ZeroVector;

	// CombatComponent::TraceUnderCrosshairs 已经每帧更新 CrosshairHitTarget
	return Character->GetCombat()->CrosshairHitTarget;
}

void UGA_Fire::FireOnce()
{
	if (!CanFire())
	{
		return;
	}

	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	UCombatComponent* Combat = Character->GetCombat();
	if (!Combat || !Combat->EquippedWeapon) return;

	// 更新准星扩散
	Combat->CrosshairShootingFactor += 0.5f;
	Combat->CrosshairShootingFactor = FMath::Min(Combat->CrosshairShootingFactor, 3.f);

	CrosshairHitTarget = GetCrosshairHitTarget();

	// 散布计算
	if (Combat->EquippedWeapon->bUseScatter)
	{
		CrosshairHitTarget = Combat->EquippedWeapon->TraceEndWithScatter(CrosshairHitTarget);
	}

	// 根据武器类型分发
	switch (Combat->EquippedWeapon->FireType)
	{
	case EFireType::EFT_Projectile:
		FireProjectile(CrosshairHitTarget);
		break;
	case EFireType::EFT_HitScan:
		FireHitScan(CrosshairHitTarget);
		break;
	case EFireType::EFT_Shotgun:
		FireShotgun();
		break;
	}

	// 开火冷却(用 GAS Cooldown 的话这步可省)
	Combat->StartFireTimer();
}

void UGA_Fire::FireHitScan(const FVector& HitTarget)
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	UCombatComponent* Combat = Character->GetCombat();

	// 客户端预测:本地先播放
	if (!Character->HasAuthority())
	{
		Combat->LocalFire(HitTarget);
	}

	// 通知服务器
	Combat->ServerFire(HitTarget, Combat->EquippedWeapon->FireDelay);
}

void UGA_Fire::FireProjectile(const FVector& HitTarget)
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	UCombatComponent* Combat = Character->GetCombat();

	if (!Character->HasAuthority())
	{
		Combat->LocalFire(HitTarget);
	}

	Combat->ServerFire(HitTarget, Combat->EquippedWeapon->FireDelay);
}

void UGA_Fire::FireShotgun()
{
	ABlasterCharacter* Character = GetBlasterCharacterFromActorInfo();
	UCombatComponent* Combat = Character->GetCombat();
	AShotgun* Shotgun = Cast<AShotgun>(Combat->EquippedWeapon);
	if (!Shotgun) return;

	TArray<FVector_NetQuantize> HitTargets;
	Shotgun->ShotunTraceEndWithScatter(Combat->CrosshairHitTarget, HitTargets);

	if (!Character->HasAuthority())
	{
		Combat->LocalShotgunFire(HitTargets);
	}

	Combat->ServerShotgunFire(HitTargets, Combat->EquippedWeapon->FireDelay);
}
