#include "Blaster/AbilitySystem/Execution/GEC_Damage.h"
#include "Blaster/AbilitySystem/Attributes/BlasterHealthSet.h"
#include "Blaster/AbilitySystem/Attributes/BlasterCombatSet.h"
#include "Blaster/AbilitySystem/BlasterEffectContext.h"
#include "Blaster/Weapon/Weapon.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffectTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GEC_Damage)

struct FBlasterDamageStatics
{
	FGameplayEffectAttributeCaptureDefinition DamageDef;
	FGameplayEffectAttributeCaptureDefinition ShieldDef;
	FGameplayEffectAttributeCaptureDefinition MaxShieldDef;

	FBlasterDamageStatics()
	{
		// 读取 Source 的 Damage(攻击者 GE 设置的伤害值)
		DamageDef = FGameplayEffectAttributeCaptureDefinition(
			UGameplayEffectExecutionCalculation::CaptureOptionalSourceAttribute(
				UBlasterHealthSet::GetDamageAttribute()), EGameplayEffectAttributeCaptureSource::Source, true);

		// 读取 Target 的 Shield
		ShieldDef = FGameplayEffectAttributeCaptureDefinition(
			UGameplayEffectExecutionCalculation::CaptureOptionalTargetAttribute(
				UBlasterCombatSet::GetShieldAttribute()), EGameplayEffectAttributeCaptureSource::Target, true);

		// 读取 Target 的 MaxShield
		MaxShieldDef = FGameplayEffectAttributeCaptureDefinition(
			UGameplayEffectExecutionCalculation::CaptureOptionalTargetAttribute(
				UBlasterCombatSet::GetMaxShieldAttribute()), EGameplayEffectAttributeCaptureSource::Target, true);
	}
};

static const FBlasterDamageStatics& DamageStatics()
{
	static FBlasterDamageStatics Statics;
	return Statics;
}

UGEC_Damage::UGEC_Damage()
{
	RelevantAttributesToCapture.Add(DamageStatics().DamageDef);
	RelevantAttributesToCapture.Add(DamageStatics().ShieldDef);
	RelevantAttributesToCapture.Add(DamageStatics().MaxShieldDef);
}

void UGEC_Damage::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	// 获取 ASC
	UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
	UAbilitySystemComponent* SourceASC = ExecutionParams.GetSourceAbilitySystemComponent();
	if (!TargetASC) return;

	// 获取 AttributeSet
	const UBlasterHealthSet* TargetHealthSet = TargetASC->GetSet<UBlasterHealthSet>();
	const UBlasterCombatSet* TargetCombatSet = TargetASC->GetSet<UBlasterCombatSet>();
	if (!TargetHealthSet || !TargetCombatSet) return;

	// 获取聚合参数
	const FAggregatorEvaluateParameters EvaluationParameters;

	// 读取伤害值
	// 方式1:从 GE Modifier 读取(蓝图配置的 Damage 值)
	float Damage = 0.f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DamageStatics().DamageDef, EvaluationParameters, Damage);
	Damage = FMath::Max(Damage, 0.f);

	// 方式2:从 EffectContext 中获取武器引用,读取武器的真实 Damage/HeadShotDamage
	// 如果 Context 中有武器,优先用武器的伤害值(支持不同武器不同伤害)
	bool bIsHeadShot = false;
	const FGameplayEffectContextHandle& EffectContext = ExecutionParams.GetOwningSpec().GetEffectContext();
	if (const FBlasterEffectContext* BlasterContext = static_cast<const FBlasterEffectContext*>(EffectContext.Get()))
	{
		if (const AWeapon* Weapon = BlasterContext->GetWeapon())
		{
			// 爆头用 HeadShotDamage,普通命中用 Damage
			bIsHeadShot = BlasterContext->IsHeadShot();
			Damage = bIsHeadShot ? Weapon->GetHeadShotDamage() : Weapon->GetDamage();
		}
	}

	// 读取目标当前护盾
	float CurrentShield = 0.f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DamageStatics().ShieldDef, EvaluationParameters, CurrentShield);
	CurrentShield = FMath::Max(CurrentShield, 0.f);

	// === 核心逻辑:护盾优先扣减,溢出部分扣血 ===
	float DamageToHealth = Damage;

	if (CurrentShield > 0.f)
	{
		if (CurrentShield >= Damage)
		{
			// 护盾完全吸收
			float ShieldDamage = Damage;
			OutExecutionOutput.AddOutputModifier(
				FGameplayModifierEvaluatedData(
					UBlasterCombatSet::GetShieldDamageAttribute(),
					EGameplayModOp::Additive,
					ShieldDamage));
			DamageToHealth = 0.f;
		}
		else
		{
			// 护盾不够,溢出部分打血
			float ShieldDamage = CurrentShield;
			OutExecutionOutput.AddOutputModifier(
				FGameplayModifierEvaluatedData(
					UBlasterCombatSet::GetShieldDamageAttribute(),
					EGameplayModOp::Additive,
					ShieldDamage));
			DamageToHealth = Damage - CurrentShield;
		}
	}

	// 扣血(写入 HealthSet.Damage 元属性,由 PostGameplayEffectExecute 转成 -Health)
	if (DamageToHealth > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(
			FGameplayModifierEvaluatedData(
				UBlasterHealthSet::GetDamageAttribute(),
				EGameplayModOp::Additive,
				DamageToHealth));
	}
}
