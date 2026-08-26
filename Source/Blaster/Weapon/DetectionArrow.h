// Fill out a copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blaster/Weapon/Projectile.h"
#include "DetectionArrow.generated.h"

class UDetectionComponent;
class ADecalActor;

/**
 * 探测箭：飞行（ProjectileMovement，replicated）-> 首次落地(OnBounce)钉住
 * -> 激活 DetectionComponent 扫描 + 落点 Decal 圆环
 * DetectionDuration 秒后自毁并熄灭所有标记。
 */
UCLASS()
class BLASTER_API ADetectionArrow : public AProjectile
{
	GENERATED_BODY()

public:
	ADetectionArrow();
	virtual void Destroyed() override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnBounce(const FHitResult& Hit, const FVector& ImpactVelocity);

	UPROPERTY(VisibleAnywhere, Category = "Detection")
	UDetectionComponent* Detection;

	// 优化4：落点探测圈贴花材质（M_DetectionRing）
	UPROPERTY(EditAnywhere, Category = "Detection")
	UMaterialInterface* RingDecalMaterial;

private:
	UPROPERTY()
	ADecalActor* RingDecal = nullptr;

	FTimerHandle SelfDestroyTimerHandle; // 一直没落地时的飞行兜底

	void SelfDestroy();

	void SpawnDetectionRing(const FHitResult& Hit);
	void DestroyDetectionRing();
};
