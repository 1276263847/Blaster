// Fill out a copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DetectionComponent.generated.h"

class ABlasterCharacter;
class ACharacter;

/**
 * 探测组件：挂在探测箭上，以箭为球心周期扫描 ECC_Pawn。
 * 进圈角色开 CustomDepth（敌=1 橙 / 我=2 绿），出圈熄灭。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class BLASTER_API UDetectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDetectionComponent();

	void StartDetection();
	void StopDetection();

	UPROPERTY(EditAnywhere, Category = "Detection")
	float DetectionRadius = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Detection")
	float DetectionDuration = 5.f;

	UPROPERTY(EditAnywhere, Category = "Detection")
	float ScanInterval = 0.1f;

	// 探测者（谁射的箭）。Stencil 值约定：敌人=1（橙），探测者自己=2（绿）
	UPROPERTY()
	ABlasterCharacter* VoyagerCharacter = nullptr;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void Scan();

	UFUNCTION()
	void DetectionFinished();

	// 优化：探测标记是纯本地渲染（CustomDepth Stencil），只有探测者本人需要看到，
	// 因此用 Client RPC 只发给探测者（箭 Owner = 射手连接），替代 NetMulticast 全量广播。
	UFUNCTION(Client, Reliable)
	void ClientSetDetected(ACharacter* HitCharacter, bool bDetected);

private:
	FTimerHandle ScanTimerHandle;
	FTimerHandle DurationTimerHandle;

	// 优化：TWeakObjectPtr 防角色中途销毁（退出/重生）后残留悬空裸指针
	TSet<TWeakObjectPtr<ACharacter>> MarkedCharacters;

	void ApplyDetection(ACharacter* HitCharacter, bool bDetected);
};
