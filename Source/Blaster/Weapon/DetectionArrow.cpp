// Fill out a copyright notice in the Description page of Project Settings.

#include "Blaster/Weapon/DetectionArrow.h"
#include "Blaster/BlasterComponent/DetectionComponent.h"
#include "Blaster/Character/BlasterCharacter.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "DecalActor.h"
#include "Kismet/KismetMathLibrary.h"
#include "Engine/World.h"
#include "TimerManager.h"

ADetectionArrow::ADetectionArrow()
{
	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Arrow Mesh"));
	ProjectileMesh->SetupAttachment(RootComponent);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovementComponent"));
	ProjectileMovementComponent->bRotationFollowsVelocity = true;
	ProjectileMovementComponent->SetIsReplicated(true); // 组件上的 Multicast RPC 要求组件是 replicated 的
	ProjectileMovementComponent->bShouldBounce = true;  // 借首次弹跳事件激活探测
	ProjectileMovementComponent->InitialSpeed = 3000.f;
	ProjectileMovementComponent->MaxSpeed = 3000.f;

	Detection = CreateDefaultSubobject<UDetectionComponent>(TEXT("DetectionComponent"));
	Detection->SetIsReplicated(true); // ClientSetDetected 在组件上声明，必须开

	InitialSpeed = 3000.f;
}

void ADetectionArrow::BeginPlay()
{
	// 故意直接调 AActor::BeginPlay：
	// 跳过 AProjectile::BeginPlay 的 OnHit 绑定（父类 OnHit 里直接 Destroy，箭命中不该销毁）
	AActor::BeginPlay();

	if (ProjectileMovementComponent)
	{
		ProjectileMovementComponent->OnProjectileBounce.AddDynamic(this, &ADetectionArrow::OnBounce);
	}

	// 飞行 5 秒还没落地的兜底自毁
	GetWorldTimerManager().SetTimer(SelfDestroyTimerHandle, this, &ADetectionArrow::SelfDestroy, 5.f, false);
}

void ADetectionArrow::SelfDestroy()
{
	Destroy();
}

void ADetectionArrow::OnBounce(const FHitResult& Hit, const FVector& ImpactVelocity)
{
	if (ProjectileMovementComponent == nullptr) return;
	if (ProjectileMovementComponent->bShouldBounce == false) return; // 只处理首次落地

	// 首次落地：停住，钉在落点
	ProjectileMovementComponent->StopMovementImmediately();
	ProjectileMovementComponent->bShouldBounce = false;
	ProjectileMovementComponent->ProjectileGravityScale = 0.f;

	GetWorldTimerManager().ClearTimer(SelfDestroyTimerHandle);

	// 探测者引用：Instigator 生成时在服务端设置并复制，各端 OnBounce 都能拿到
	if (Detection)
	{
		Detection->VoyagerCharacter = Cast<ABlasterCharacter>(GetInstigator());
		Detection->StartDetection(); // 内部有 HasAuthority 闸门，只在服务端真正启动
	}

	// 优化4：落点探测圈（各端本地生成，跟手雷 OnBounce 播声音同一模式）
	SpawnDetectionRing(Hit);
}

void ADetectionArrow::SpawnDetectionRing(const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (World == nullptr || RingDecalMaterial == nullptr || Detection == nullptr) return;

	// 贴花的 X 轴是投影方向：用命中面法线的反方向，圆环贴在表面上
	const FRotator DecalRotation = UKismetMathLibrary::MakeRotFromX(-Hit.ImpactNormal);
	// 沿法线抬 15cm，防止和表面重叠闪烁
	const FVector DecalLocation = Hit.ImpactPoint + Hit.ImpactNormal * 15.f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	RingDecal = World->SpawnActor<ADecalActor>(DecalLocation, DecalRotation, SpawnParams);
	if (RingDecal)
	{
		RingDecal->SetDecalMaterial(RingDecalMaterial);
		const float Size = Detection->DetectionRadius * 2.f; // Decal 尺寸 = 探测圈直径
		RingDecal->SetDecalSize(FVector(Size, Size, Size));
	}
}

void ADetectionArrow::DestroyDetectionRing()
{
	if (RingDecal)
	{
		RingDecal->Destroy();
		RingDecal = nullptr;
	}
}

void ADetectionArrow::Destroyed()
{
	if (Detection)
	{
		Detection->StopDetection(); // 熄灭标记 + 关透视（兜底，对标 Unity 版 OnDisable）
	}
	DestroyDetectionRing();

	// 故意不调 Super::Destroyed()：AProjectile::Destroyed 是爆炸伤害/特效，探测箭不要
}
