// Fill out a copyright notice in the Description page of Project Settings.

#include "Blaster/BlasterComponent/DetectionComponent.h"
#include "Blaster/Character/BlasterCharacter.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PrimitiveComponent.h"

UDetectionComponent::UDetectionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UDetectionComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UDetectionComponent::StartDetection()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (Owner == nullptr || World == nullptr) return;
	if (Owner->HasAuthority() == false) return; // 扫描只在服务端驱动，结果用 Multicast 下发到所有客户端

	// 给探测者开透视（replicated bool，各端 OnRep 后只有本人挂 PP 材质）
	if (VoyagerCharacter)
	{
		VoyagerCharacter->SetDetectionVision(true);
	}

	World->GetTimerManager().SetTimer(ScanTimerHandle, this, &UDetectionComponent::Scan, ScanInterval, true);
	World->GetTimerManager().SetTimer(DurationTimerHandle, this, &UDetectionComponent::DetectionFinished, DetectionDuration, false);
}

void UDetectionComponent::DetectionFinished()
{
	AActor* Owner = GetOwner();
	if (Owner)
	{
		Owner->Destroy(); // 销毁箭 -> Destroyed() -> StopDetection() 兜底熄灭所有标记
	}
}

void UDetectionComponent::Scan()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (Owner == nullptr || World == nullptr) return;

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByChannel(
		Overlaps,
		Owner->GetActorLocation(),
		FQuat::Identity,
		ECollisionChannel::ECC_Pawn,
		FCollisionShape::MakeSphere(DetectionRadius)
	);

	// 本帧圈内的所有角色
	TSet<ACharacter*> CurrentCharacters;
	for (const FOverlapResult& Result : Overlaps)
	{
		ACharacter* HitCharacter = Cast<ACharacter>(Result.GetActor());
		if (HitCharacter)
		{
			CurrentCharacters.Add(HitCharacter);
		}
	}

	// 新进圈的 -> 点亮（edge-triggered：只在状态翻转时发一次）
	for (ACharacter* Character : CurrentCharacters)
	{
		if (MarkedCharacters.Contains(Character) == false)
		{
			ClientSetDetected(Character, true);
		}
	}

	// 出圈 / 已销毁的 -> 熄灭
	TArray<TWeakObjectPtr<ACharacter>> StaleCharacters;
	for (const TWeakObjectPtr<ACharacter>& WeakCharacter : MarkedCharacters)
	{
		ACharacter* Character = WeakCharacter.Get();
		if (Character == nullptr)
		{
			StaleCharacters.Add(WeakCharacter); // 角色已销毁，仅清理引用，无需再发 RPC
			continue;
		}
		if (CurrentCharacters.Contains(Character) == false)
		{
			ClientSetDetected(Character, false);
		}
	}
	for (const TWeakObjectPtr<ACharacter>& Stale : StaleCharacters)
	{
		MarkedCharacters.Remove(Stale);
	}

	MarkedCharacters.Reset();
	for (ACharacter* Character : CurrentCharacters)
	{
		MarkedCharacters.Add(TWeakObjectPtr<ACharacter>(Character));
	}
}

void UDetectionComponent::ClientSetDetected_Implementation(ACharacter* HitCharacter, bool bDetected)
{
	ApplyDetection(HitCharacter, bDetected);
}

void UDetectionComponent::ApplyDetection(ACharacter* HitCharacter, bool bDetected)
{
	if (HitCharacter == nullptr || HitCharacter->GetMesh() == nullptr) return;

	// 优化3：敌 1 我 2 —— FFA 模式下只有探测者自己是"我"（绿色），其他都是敌人（橙色）
	const int32 StencilValue = (HitCharacter == VoyagerCharacter) ? 2 : 1;

	HitCharacter->GetMesh()->SetRenderCustomDepth(bDetected);
	HitCharacter->GetMesh()->SetCustomDepthStencilValue(bDetected ? StencilValue : 0);

	// 武器等挂附 Actor 一起标记（武器是 Attach 到角色骨骼上的独立 Actor）
	TArray<AActor*> AttachedActors;
	HitCharacter->GetAttachedActors(AttachedActors);
	for (AActor* Attached : AttachedActors)
	{
		TArray<UPrimitiveComponent*> PrimitiveComps;
		Attached->GetComponents<UPrimitiveComponent>(PrimitiveComps);
		for (UPrimitiveComponent* Comp : PrimitiveComps)
		{
			Comp->SetRenderCustomDepth(bDetected);
			Comp->SetCustomDepthStencilValue(bDetected ? StencilValue : 0);
		}
	}
}

void UDetectionComponent::StopDetection()
{
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(ScanTimerHandle);
		World->GetTimerManager().ClearTimer(DurationTimerHandle);
	}

	// 熄灭所有还亮着的标记（对标 Unity 版 OnDisable）
	for (const TWeakObjectPtr<ACharacter>& WeakCharacter : MarkedCharacters)
	{
		if (ACharacter* Character = WeakCharacter.Get())
		{
			ApplyDetection(Character, false);
		}
	}
	MarkedCharacters.Empty();

	// 关闭探测者的透视
	if (VoyagerCharacter)
	{
		VoyagerCharacter->SetDetectionVision(false);
	}
}
