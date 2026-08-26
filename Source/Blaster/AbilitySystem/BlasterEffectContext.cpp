#include "Blaster/AbilitySystem/BlasterEffectContext.h"
#include "Blaster/Weapon/Weapon.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BlasterEffectContext)

bool FBlasterEffectContext::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	// 先序列化父类
	Super::NetSerialize(Ar, Map, bOutSuccess);

	// 序列化武器引用(通过 ObjectID,网络传输)
	UObject* WeaponObj = Weapon.Get();
	Ar << WeaponObj;
	if (Ar.IsLoading())
	{
		Weapon = Cast<AWeapon>(WeaponObj);
	}

	// 序列化爆头标记
	Ar << bIsHeadShot;

	bOutSuccess = true;
	return true;
}
