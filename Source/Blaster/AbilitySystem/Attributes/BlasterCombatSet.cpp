#include "Blaster/AbilitySystem/Attributes/BlasterCombatSet.h"
#include "Net/UnrealNetwork.h"
#include "GameplayEffectExtension.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BlasterCombatSet)

UBlasterCombatSet::UBlasterCombatSet()
	: Shield(50.f)
	, MaxShield(50.f)
{
}

void UBlasterCombatSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UBlasterCombatSet, Shield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UBlasterCombatSet, MaxShield, COND_None, REPNOTIFY_Always);
}

void UBlasterCombatSet::OnRep_Shield(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UBlasterCombatSet, Shield, OldValue);
	OnShieldChanged.Broadcast(nullptr, nullptr, nullptr, GetShield() - OldValue.GetCurrentValue());
}

void UBlasterCombatSet::OnRep_MaxShield(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UBlasterCombatSet, MaxShield, OldValue);
	OnMaxShieldChanged.Broadcast(nullptr, nullptr, nullptr, GetMaxShield() - OldValue.GetCurrentValue());
}

bool UBlasterCombatSet::PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data)
{
	if (!Super::PreGameplayEffectExecute(Data))
	{
		return false;
	}

	ShieldBeforeAttributeChange = GetShield();
	MaxShieldBeforeAttributeChange = GetMaxShield();
	return true;
}

void UBlasterCombatSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	const FGameplayEffectContextHandle& EffectContext = Data.EffectSpec.GetEffectContext();
	AActor* Instigator = EffectContext.GetOriginalInstigator();
	AActor* Causer = EffectContext.GetEffectCauser();

	if (Data.EvaluatedData.Attribute == GetShieldDamageAttribute())
	{
		// 护盾扣减(不低于0)
		SetShield(FMath::Clamp(GetShield() - GetShieldDamage(), 0.f, GetMaxShield()));
		SetShieldDamage(0.f);
	}
	else if (Data.EvaluatedData.Attribute == GetShieldAttribute())
	{
		SetShield(FMath::Clamp(GetShield(), 0.f, GetMaxShield()));
	}
	else if (Data.EvaluatedData.Attribute == GetMaxShieldAttribute())
	{
		OnMaxShieldChanged.Broadcast(Instigator, Causer, nullptr, GetMaxShield() - MaxShieldBeforeAttributeChange);
	}

	if (GetShield() != ShieldBeforeAttributeChange)
	{
		OnShieldChanged.Broadcast(Instigator, Causer, nullptr, GetShield() - ShieldBeforeAttributeChange);
	}
}

void UBlasterCombatSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

void UBlasterCombatSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

void UBlasterCombatSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);

	if (Attribute == GetMaxShieldAttribute())
	{
		if (GetShield() > NewValue)
		{
			UBlasterAbilitySystemComponent* ASC = GetBlasterAbilitySystemComponent();
			if (ASC)
			{
				ASC->ApplyModToAttribute(GetShieldAttribute(), EGameplayModOp::Override, NewValue);
			}
		}
	}
}

void UBlasterCombatSet::ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetShieldAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxShield());
	}
	else if (Attribute == GetMaxShieldAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
}
