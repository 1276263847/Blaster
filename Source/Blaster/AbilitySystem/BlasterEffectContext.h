#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "BlasterEffectContext.generated.h"

class AWeapon;

/**
 * FBlasterEffectContext
 * 自定义 GameplayEffectContext,携带武器引用
 * 让 GEC_Damage 能从武器读取真实的 Damage/HeadShotDamage
 *
 * 替代方案:在 GE 蓝图里写死伤害值(不能换武器)
 * 本方案:武器调用 ApplyGameplayEffectToTarget 时传入自己,GEC_Damage 读武器属性
 */
USTRUCT(BlueprintType)
struct FBlasterEffectContext : public FGameplayEffectContext
{
	GENERATED_BODY()

public:
	FBlasterEffectContext()
		: FGameplayEffectContext()
	{
	}

	/** 获取武器引用 */
	const AWeapon* GetWeapon() const { return Weapon.Get(); }
	void SetWeapon(const AWeapon* InWeapon) { Weapon = InWeapon; }

	/** 是否爆头 */
	bool IsHeadShot() const { return bIsHeadShot; }
	void SetHeadShot(bool bInHeadShot) { bIsHeadShot = bInHeadShot; }

	// === 必须覆写的 FGameplayEffectContext 接口 ===
	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FBlasterEffectContext::StaticStruct();
	}

	virtual FGameplayEffectContext* Duplicate() const override
	{
		FBlasterEffectContext* NewContext = new FBlasterEffectContext();
		*NewContext = *this;
		if (GetHitResult())
		{
			// 复制 HitResult
			NewContext->AddHitResult(*GetHitResult(), true);
		}
		NewContext->Weapon = Weapon;
		NewContext->bIsHeadShot = bIsHeadShot;
		return NewContext;
	}

	virtual bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess) override;

protected:
	// 武器弱引用(避免循环引用,GEC_Damage 只读取数据)
	TWeakObjectPtr<const AWeapon> Weapon;

	// 是否爆头(GEC_Damage 据此选择 Damage 或 HeadShotDamage)
	bool bIsHeadShot = false;
};

// 注册让 GAS 支持网络序列化
template<>
struct TStructOpsTypeTraits<FBlasterEffectContext> : public TStructOpsTypeTraitsBase2<FBlasterEffectContext>
{
	enum
	{
		WithNetSerializer = true,
		WithCopy = true,
	};
};
