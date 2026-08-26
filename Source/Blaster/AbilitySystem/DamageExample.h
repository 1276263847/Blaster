// 示例代码:武器如何通过 GAS 应用伤害
// 放在 HitScanWeapon::Fire 中替代旧的 UGameplayStatics::ApplyDamage

#pragma once

#include "CoreMinimal.h"
#include "Blaster/AbilitySystem/BlasterEffectContext.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"

/**
 * 使用方法示例:
 *
 * 在武器命中目标后,用以下代码替代 ApplyDamage:
 *
 * void AHitScanWeapon::ApplyDamageWithGAS(ABlasterCharacter* HitCharacter, bool bHeadShot)
 * {
 *     ABlasterPlayerState* SourcePS = BlasterOwnerController->GetPlayerState<ABlasterPlayerState>();
 *     if (!SourcePS || !SourcePS->GetAbilitySystemComponent()) return;
 *     
 *     UAbilitySystemComponent* SourceASC = SourcePS->GetAbilitySystemComponent();
 *     UAbilitySystemComponent* TargetASC = HitCharacter->GetPlayerState<ABlasterPlayerState>()->GetAbilitySystemComponent();
 *     if (!TargetASC) return;
 *     
 *     // 创建自定义 EffectContext,携带武器引用和爆头标记
 *     FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
 *     FBlasterEffectContext* BlasterContext = static_cast<FBlasterEffectContext*>(ContextHandle.Get());
 *     if (BlasterContext)
 *     {
 *         BlasterContext->SetWeapon(this);          // 武器引用 → GEC_Damage 读 Damage/HeadShotDamage
 *         BlasterContext->SetHeadShot(bHeadShot);  // 爆头标记 → GEC_Damage 选 HeadShotDamage
 *         BlasterContext->AddOriginInstigator(BlasterOwnerController, this);
 *     }
 *     
 *     // 应用 GE_Damage
 *     const TSubclassOf<UGameplayEffect> DamageGEClass = GE_DamageClass;  // 蓝图配置的 GE_Damage
 *     const FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(
 *         DamageGEClass, 1.0f, ContextHandle);
 *     
 *     if (SpecHandle.IsValid())
 *     {
 *         SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
 *     }
 * }
 *
 * 对比旧代码:
 *   旧: UGameplayStatics::ApplyDamage(HitCharacter, DamageToCause, Controller, this, UDamageType::StaticClass())
 *   新: ASC->ApplyGameplayEffectSpecToTarget(GE_Damage, TargetASC)
 *
 * 伤害值来源:
 *   旧: HitScanWeapon::Fire 里读 FireHit.BoneName == "head" ? HeadShotDamage : Damage
 *   新: GEC_Damage::Execute 里从 EffectContext 读武器,自动选 HeadShotDamage 或 Damage
 */
class FDamageExample
{
};
