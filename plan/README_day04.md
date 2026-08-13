# Blaster 源码分析 — Day 04

> 射击系统上线：开火 RPC、射线追踪、弹丸投射、准星 HUD、弹壳抛射、FOV 缩放、受击反馈。从"能看"进化到"能打"。

---

## 📁 1. 当前目录结构

```
Source/
├── Blaster.Target.cs
├── BlasterEditor.Target.cs
└── Blaster/
    ├── Blaster.Build.cs
    ├── Blaster.h / .cpp                         # ★ 新增碰撞通道宏
    ├── MyClass.h / .cpp                          # 空占位类（未变）
    ├── Character/
    │   ├── BlasterCharacter.h / .cpp             # ★ 大幅扩展
    │   └── BlasterAnimInstance.h / .cpp          # ★ 扩展
    ├── BlasterComponent/
    │   └── CombatComponent.h / .cpp              # ★ 大幅扩展（Day04 核心）
    ├── BlasterType/
    │   └── TurningInPlace.h                      # 未变
    ├── Weapon/
    │   ├── Weapon.h / .cpp                       # ★ 扩展
    │   ├── ProjectileWeapon.h / .cpp             # ★ 全新
    │   ├── Projectile.h / .cpp                   # ★ 全新
    │   └── Casing.h / .cpp                       # ★ 全新
    ├── PlayerController/                         # ★ 新增目录
    │   └── BlasterPlayerController.h / .cpp      # ★ 全新
    ├── Interfaces/                               # ★ 新增目录
    │   └── InteractWithCrosshairsInterface.h/.cpp# ★ 全新
    ├── GameMode/
    │   └── LobbyGameMode.h / .cpp                # 未变
    └── HUD/
        ├── OverHeadWidget.h / .cpp               # 未变
        └── BlasterHUD.h / .cpp                   # ★ 全新
```

> ★ = Day 04 新增或大幅改动的文件

---

## 🔍 2. 相比 Day 03 的新增/改动

---

### 🆕 全新：Blaster.h — 自定义碰撞通道

```cpp
#define ECC_SkeletalMesh ECollisionChannel::ECC_GameTraceChannel1
#define ECC_HitBox       ECollisionChannel::ECC_GameTraceChannel2
```

**作用**：UE 默认碰撞通道不够用。定义两个自定义通道：
- `ECC_SkeletalMesh` — 角色的骨骼网格体专用通道，用于区分"打到人"还是"打到墙"
- `ECC_HitBox` — 受击判定盒通道，用于更精确的命中检测

> ⚠️ 这些宏必须在引擎设置中对应配置 `GameTraceChannel1` / `GameTraceChannel2`，否则不生效。

---

### 🆕 全新目录：PlayerController/

**BlasterPlayerController.h/.cpp** — 继承 `APlayerController`，当前是空壳。

```cpp
UCLASS()
class BLASTER_API ABlasterPlayerController : public APlayerController
{
    GENERATED_BODY()
};
```

**为什么现在就建**：后续需要在这里处理输入模式切换、UI 栈管理、死亡后的观战控制器等。Day 04 中 CombatComponent 已经通过 `Cast<ABlasterPlayerController>` 引用了它。

---

### 🆕 全新目录：Interfaces/

**InteractWithCrosshairsInterface.h/.cpp** — UE 风格的接口（`UInterface` + `IInterface`）。

```cpp
UINTERFACE(MinimalAPI)
class UInteractWithCrosshairsInterface : public UInterface { ... };

class BLASTER_API IInteractWithCrosshairsInterface
{
    GENERATED_BODY()
public:
    // 当前为空，后续添加虚函数
};
```

**作用**：标记哪些 Actor 可以被准星检测到（如敌人、可拾取物品）。在 `TraceUnderCrosshairs` 中通过 `Implements<UInteractWithCrosshairsInterface>()` 判断，如果打到则准星变红。

`ABlasterCharacter` 现在实现了此接口：`class ABlasterCharacter : public ACharacter, public IInteractWithCrosshairsInterface`

---

### 🆕 全新：武器子类 — ProjectileWeapon

**ProjectileWeapon.h/.cpp** — 继承 `AWeapon`，覆写 `Fire()` 发射弹丸。

```
继承链：AActor → AWeapon → AProjectileWeapon
```

```cpp
UCLASS()
class AProjectileWeapon : public AWeapon
{
    virtual void Fire(const FVector& HitTarget) override;

private:
    UPROPERTY(EditAnywhere)
    TSubclassOf<class AProjectile> ProjectileClass;  // 蓝图中指定弹丸类型
};
```

**`Fire()` 逻辑**：
```
AProjectileWeapon::Fire(HitTarget)
├─ Super::Fire(HitTarget)                     // 播放动画 + 弹壳
├─ if (!HasAuthority()) return;               // 只在服务器生成弹丸
├─ 从 MuzzleFlash Socket 获取枪口位置
├─ 计算 ToTarget = HitTarget - 枪口位置
├─ 旋转弹丸朝向目标方向
└─ World->SpawnActor<AProjectile>(
       ProjectileClass, 枪口位置, 目标方向, SpawnParams)
```

> 💡 设计模式：基类 `AWeapon::Fire` 处理视觉效果（动画、弹壳），子类 `AProjectileWeapon::Fire` 处理射击逻辑（生成弹丸）。未来可以加 `AHitscanWeapon` 做即时命中。

---

### 🆕 全新：弹丸 — Projectile

**Projectile.h/.cpp** — 被 `AProjectileWeapon` 生成出来的飞行弹丸。

| 组件 | 类型 | 作用 |
|------|------|------|
| `CollisionBox` | `UBoxComponent` (Root) | 碰撞检测，碰到东西触发 `OnHit` |
| `ProjectileMovementComponent` | `UProjectileMovementComponent` | UE 内置弹丸运动（重力、速度、弹道） |
| `TraceComponent` | `UParticleSystemComponent` | 拖尾粒子（弹道轨迹） |
| `Tracer` | `UParticleSystem*` | 拖尾粒子模板 |
| `ImpactParticles` | `UParticleSystem*` | 击中时生成的粒子 |
| `ImpactSound` | `USoundCue*` | 击中时播放的音效 |

**碰撞设置**：
```cpp
CollisionBox->SetCollisionObjectType(ECC_WorldDynamic);        // 自己是 WorldDynamic
CollisionBox->SetCollisionResponseToAllChannels(ECR_Ignore);   // 默认忽略所有
CollisionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);   // 阻挡 Visibility
CollisionBox->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);   // 阻挡世界静态
CollisionBox->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECR_Block);  // 阻挡角色骨骼网格
```

**`OnHit` 逻辑**：
```
OnHit(HitComp, OtherActor, ...)
├─ Cast<ABlasterCharacter>(OtherActor)
│      └─ BlasterCharacter->MulticastHit()  // 通知所有客户端播放受击动画
└─ Destroy()                                 // 命中后自毁
```

> 💡 `MulticastHit` 是 NetMulticast RPC：服务器调用，所有客户端都播放受击蒙太奇。

---

### 🆕 全新：弹壳 — Casing

**Casing.h/.cpp** — 开火时从 `AmmoEject` Socket 弹射出来的弹壳。

| 成员 | 作用 |
|------|------|
| `CasingMesh` | `UStaticMeshComponent`，开启物理模拟 + 重力 |
| `ShellEjectionImpulse` | 弹射冲量（默认 10.f），`BeginPlay` 时沿向前方向施加 |
| `ShellSound` | 弹壳落地音效 |

**生命周期**：
```
BeginPlay()
├─ 绑定 OnComponentHit
└─ AddImpulse(GetActorForwardVector() * ShellEjectionImpulse)  // 弹壳飞出

OnHit()
├─ PlaySoundAtLocation(ShellSound)
└─ Destroy()  // 落地后播放音效自毁
```

---

### 🆕 全新：HUD — BlasterHUD

**BlasterHUD.h/.cpp** — 继承 `AHUD`，负责绘制动态准星。

#### USTRUCT — FHUDPackage

```cpp
USTRUCT(BlueprintType)
struct FHUDPackage
{
    UTexture2D* CrosshairsCenter;    // 中心准星纹理
    UTexture2D* CrosshairsLeft;      // 左翼
    UTexture2D* CrosshairsRight;     // 右翼
    UTexture2D* CrosshairsTop;       // 上翼
    UTexture2D* CrosshairsBottom;    // 下翼
    float CrosshairSpread;           // 扩散系数（0~N），越大越散
    FLinearColor CrosshairsColor;    // 准星颜色（白 = 无目标，红 = 瞄准敌人）
};
```

#### DrawHUD 逻辑

```
DrawHUD()
├─ 获取视口大小 → ViewportCenter
├─ SpreadScaled = CrosshairSpreadMax * HUDPackage.CrosshairSpread
│
├─ 绘制 Center：  ViewportCenter + (0, 0)
├─ 绘制 Left：    ViewportCenter + (-SpreadScaled, 0)
├─ 绘制 Right：   ViewportCenter + (+SpreadScaled, 0)
├─ 绘制 Top：     ViewportCenter + (0, -SpreadScaled)
├─ 绘制 Bottom：  ViewportCenter + (0, +SpreadScaled)
│
└─ 每块纹理通过 DrawTexture() 绘制，颜色 = HUDPackage.CrosshairsColor
```

> 💡 五块准星纹理分别向四个方向偏移 `SpreadScaled`，Spread 越大 → 越散 → 表示射击精度越低。

---

### 🔄 改动：战斗组件 — CombatComponent（Day04 核心）

#### Tick 从关闭 → 开启

```cpp
// 构造函数
PrimaryComponentTick.bCanEverTick = true;  // Day03 是 false
```

**Tick 每帧做的事情**（仅在 `IsLocallyControlled()` 时执行）：
```
TickComponent(DeltaTime)
├─ TraceUnderCrosshairs(HitResult)   // 屏幕中心射线 → 存在 HitTarget
├─ SetHUDCrosshairs(DeltaTime)       // 更新准星扩散 + 颜色
└─ InterpFOV(DeltaTime)              // ADS 时平滑缩放 FOV
```

#### 新增成员变量

| 变量 | 类型 | 作用 |
|------|------|------|
| `Controller` | `ABlasterPlayerController*` | 缓存玩家控制器，避免每帧 Cast |
| `HUD` | `ABlasterHUD*` | 缓存 HUD，避免每帧 Cast |
| `bFireButtonPressed` | `bool` | 扳机是否按住 |
| `HitTarget` | `FVector` | 准星瞄准的世界坐标点（每帧更新） |
| `CrosshairVelocityFactor` | `float` | 移动速度对扩散的贡献 |
| `CrosshairInAirFactor` | `float` | 跳跃/下落对扩散的贡献 |
| `CrosshairAimFactor` | `float` | 瞄准时缩小扩散 |
| `CrosshairShootFactor` | `float` | 射击后瞬间扩大扩散 |
| `DefaultFOV` | `float` | 默认视场角（从相机读） |
| `ZoomedFOV` | `float` | ADS 时的视场角（默认 30°） |
| `CurrentFOV` | `float` | 当前插值中的 FOV |
| `ZoomInterpSpeed` | `float` | FOV 缩放插值速度（默认 20） |
| `HUDPackgae` | `FHUDPackage` | 传给 HUD 的准星数据包 |
| `TRACE_LENGTH` | `#define 80000.f` | 射线追踪最远距离 |

#### 新增方法详解

**`FireButtonPressed(bool bPressed)`**：
```
FireButtonPressed(bPressed)
├─ bFireButtonPressed = bPressed
├─ if (按下):
│   ├─ TraceUnderCrosshairs(HitResult)
│   ├─ ServerFire(HitResult.ImpactPoint)    // RPC → 服务器
│   └─ CrosshairShootFactor = 0.75f         // 射击后坐力 → 准星扩散
```

**`TraceUnderCrosshairs(FHitResult&)`**：
```
TraceUnderCrosshairs(TraceHitResult)
├─ 获取视口大小 → 中心点 CrosshairLocation
├─ DeprojectScreenToWorld(中心点) → 屏幕中心 → 世界空间射线
├─ Start = 相机位置 + 射线方向 * (到角色距离 + 100)  // 避免射线从角色内部开始
├─ End = Start + 射线方向 * TRACE_LENGTH(80000)
├─ LineTraceSingleByChannel(Start, End, ECC_Visibility)
│
└─ 如果命中 Actor 且实现了 InteractWithCrosshairsInterface:
       HUDPackgae.CrosshairsColor = Red   // 准星变红
   否则:
       HUDPackgae.CrosshairsColor = White
```

**`SetHUDCrosshairs(float DeltaTime)`** — 计算准星扩散：
```
SetHUDCrosshairs(DeltaTime)
├─ 从 EquippedWeapon 读取五块准星纹理，否则全设 nullptr（不绘制）
│
├─ CrosshairVelocityFactor = 映射 [0, MaxWalkSpeed] → [0, 1]
│     └─ 跑得越快，扩散越大
│
├─ CrosshairInAirFactor:
│     ├─ 腾空: 插值到 2.25（快速扩散）
│     └─ 落地: 插值回 0（快速收敛，30f 速度）
│
├─ CrosshairAimFactor:
│     ├─ 瞄准中: 插值到 0.75（缩小扩散）
│     └─ 不瞄准: 插值回 0
│
├─ CrosshairShootFactor: 插值回 0（40f 速度，自然恢复）
│
├─ HUDPackgae.CrosshairSpread = 0.5 + VelocityFactor + InAirFactor - AimFactor + ShootFactor
│
└─ HUD->SetHUDPackage(HUDPackgae)   // 推送给 HUD 绘制
```

> 💡 扩散公式：`0.5(基准) + 移动 + 腾空 - 瞄准 + 射击`。最小值 ≈ 0（瞄准静止），最大值 ≈ 4+（腾空奔跑射击）。

**`InterpFOV(float DeltaTime)`**：
```
InterpFOV(DeltaTime)
├─ if (bAiming):
│      CurrentFOV → EquippedWeapon->GetZoomedFOV()    // 默认 30°
└─ else:
       CurrentFOV → DefaultFOV                          // 回到默认
└─ Character->GetFollowCamera()->SetFieldOfView(CurrentFOV)
```

#### 新增 RPC

**`ServerFire(FVector_NetQuantize TraceHitTarget)`** — ServerRPC：
```cpp
void ServerFire_Implementation(const FVector_NetQuantize& TraceHitTarget)
{
    MulticastFire(TraceHitTarget);  // 服务器收到客户端开火 → 多播给所有客户端
}
```

**`MulticastFire(FVector_NetQuantize TraceHitTarget)`** — NetMulticast RPC：
```cpp
void MulticastFire_Implementation(const FVector_NetQuantize& TraceHitTarget)
{
    if (EquippedWeapon == nullptr) return;
    Character->PlayFireMontage(bAiming);         // 播放开火动画
    EquippedWeapon->Fire(TraceHitTarget);         // 武器开火（动画+弹壳+弹丸）
}
```

> 💡 `FVector_NetQuantize` 是 UE 对 FVector 的网络优化版本，精度降低但带宽节省。

#### 开火 RPC 调用链

```
客户端 FireButtonPressed
    ├─ 本地 TraceUnderCrosshairs → 拿到 HitTarget
    └─ ServerFire(HitTarget) ──→ 服务器 ServerFire_Implementation
                                       └─ MulticastFire(HitTarget) ──→ 所有客户端
                                                                          ├─ PlayFireMontage
                                                                          └─ Weapon->Fire(HitTarget)
                                                                                ├─ 播放 FireAnimation
                                                                                ├─ 生成弹壳 Casing
                                                                                └─ [ProjectileWeapon] 生成弹丸 Projectile
```

---

### 🔄 改动：武器 — Weapon.h / Weapon.cpp

#### 新增成员

| 变量 | 类型 | 作用 |
|------|------|------|
| `FireAnimation` | `UAnimationAsset*` | 开火时播放的武器动画（如枪栓后座） |
| `CasingClass` | `TSubclassOf<ACasing>` | 弹壳蓝图类 |
| `CrosshairsCenter` | `UTexture2D*` | 准星中心纹理 |
| `CrosshairsLeft/Right/Top/Bottom` | `UTexture2D*` | 准星四翼纹理 |
| `ZoomedFOV` | `float` (默认 30°) | ADS 时的视场角 |
| `ZoomeInterpSpeed` | `float` (默认 20) | FOV 插值速度 |

#### 新增方法

**`virtual void Fire(const FVector& HitTarget)`**：
```cpp
void AWeapon::Fire(const FVector& HitTarget)
{
    // 1. 播放武器动画（如枪栓后座）
    if (FireAnimation)
        WeaponMesh->PlayAnimation(FireAnimation, false);

    // 2. 从 AmmoEject Socket 生成弹壳
    if (CasingClass)
    {
        const USkeletalMeshSocket* AmmoEjectSocket = WeaponMesh->GetSocketByName("AmmoEject");
        FTransform SocketTransform = AmmoEjectSocket->GetSocketTransform(WeaponMesh);
        World->SpawnActor<ACasing>(CasingClass, SocketTransform.GetLocation(), SocketTransform.GetRotation().Rotator());
    }
}
```

> 💡 `virtual` 关键字表示子类可以覆写。`AProjectileWeapon` 调用 `Super::Fire()` 后再加上生成弹丸的逻辑。

#### 新增 Getter

```cpp
FORCEINLINE float GetZoomedFOV() const { return ZoomedFOV; }
FORCEINLINE float GetZoomInterpSpeed() const { return ZoomeInterpSpeed; }
```

---

### 🔄 改动：角色 — BlasterCharacter

#### 新增接口实现

```cpp
class ABlasterCharacter : public ACharacter, public IInteractWithCrosshairsInterface
```

#### 新增输入绑定

```cpp
PlayerInputComponent->BindAction("Fire", IE_Pressed,  this, &ABlasterCharacter::FireButtonPressed);
PlayerInputComponent->BindAction("Fire", IE_Released, this, &ABlasterCharacter::FireButtonReleased);
```

#### 新增方法

| 方法 | 说明 |
|------|------|
| `FireButtonPressed()` | 转发给 `Combat->FireButtonPressed(true)` |
| `FireButtonReleased()` | 转发给 `Combat->FireButtonPressed(false)` |
| `PlayFireMontage(bool bAiming)` | 根据是否瞄准，在 `FireWeaponMontage` 中跳到 "RifleAim" 或 "RifleHip" Section |
| `PlayHitReactMontage()` | 播放受击动画，"From Front" Section |
| `MulticastHit_Implementation()` | NetMulticast RPC → 调用 `PlayHitReactMontage()` |
| `HideCameraIfCharacterClose()` | 摄像机太近时隐藏自己身体（避免遮挡视线） |
| `GetHitTarget()` | 返回 `Combat->HitTarget` |
| `GetFollowCamera()` | 返回 `FollowCamera` 指针 |

#### 构造函数新增

```cpp
GetMesh()->SetCollisionObjectType(ECC_SkeletalMesh);   // ★ 关键：自定义碰撞类型
GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);  // 挡 Visibility 射线
```

**碰撞体系变更的意义**：

| 之前 (Day03) | 现在 (Day04) |
|-------------|-------------|
| 骨骼网格用默认碰撞类型 (Pawn) | 骨骼网格用自定义 `ECC_SkeletalMesh` |
| 无法区分"打到人"和"打到其他" | `Projectile` 可以只 Block `ECC_SkeletalMesh` |
| — | `LineTrace` 的 `ECC_Visibility` 也能命中角色网格 |

> ⚠️ `RotationRate` 从 `FRotator(0.f, 0.f, 850.f)` 改为 `FRotator(0.f, 850.f, 0.f)`，转身速率从 Z(偏航) 轴移到了 Y(俯仰) 轴。**这可能是一个 bug** — 通常情况下角色转身应该绕 Z 轴。

---

### 🔄 改动：动画实例 — BlasterAnimInstance

#### 新增变量

| 变量 | 类型 | 作用 |
|------|------|------|
| `RightHandRotation` | `FRotator` | 右手朝向目标点的旋转，驱动 Aim IK |
| `bLocallyControlled` | `bool` | 是否本地控制（当前只有蓝图中使用） |

#### 新增逻辑

**左手 IK 条件更严格**：
```cpp
// Day03: EquippedWeapon->GetWeaponMesh() && BlasterCharacter->GetMesh()
// Day04: 新增条件 → EquippedWeapon->GetAttachParentActor() == BlasterCharacter
```
确保武器真的挂在角色身上（避免刚装备/卸下瞬间的闪烁）。

**右手朝向目标 — Aim IK**（本地控制时）：
```cpp
if (BlasterCharacter->IsLocallyControlled())
{
    const FTransform RH = BlasterCharacter->GetMesh()->GetSocketTransform("hand_r", RTS_World);
    const FVector H = RH.GetLocation();                    // 右手位置
    const FVector T = BlasterCharacter->GetHitTarget();    // 瞄准目标点
    RightHandRotation = UKismetMathLibrary::FindLookAtRotation(H, T);  // 右手看向目标
}
```

> 💡 白话：本地玩家的右手骨骼会朝向准星瞄准的目标点。配合动画蓝图的 **FABRIK** 或 **Two Bone IK**，实现"枪指哪打哪"的效果。

---

## 🏗️ Day 04 架构关系图

```
                        ┌─── Day 04 新增 ───┐

[客户端输入 - 鼠标左键]
    └─ FireButtonPressed
          └─ CombatComponent::FireButtonPressed(true)
                ├─ TraceUnderCrosshairs ──→ ScreenCenter → LineTrace(Visibility)
                │     └─ HitTarget (世界坐标)
                │     └─ 命中 InteractWithCrosshairsInterface? → 准星变红
                │
                ├─ ServerFire(HitTarget) ──→ 服务器 ──→ MulticastFire ──→ 所有客户端
                │                                              ├─ PlayFireMontage
                │                                              └─ Weapon::Fire(HitTarget)
                │                                                    ├─ 播放 FireAnimation
                │                                                    ├─ 生成 Casing (弹壳)
                │                                                    └─ [ProjectileWeapon] 生成 Projectile
                │                                                          └─ OnHit → MulticastHit()
                │                                                                  └─ PlayHitReactMontage()
                └─ CrosshairShootFactor = 0.75f

[TickComponent - 每帧，仅本地控制]
    ├─ TraceUnderCrosshairs ──→ 更新 HitTarget
    ├─ SetHUDCrosshairs ──→ 计算 Spread → BlasterHUD::DrawHUD
    └─ InterpFOV ──→ ADS 时平滑缩放相机 FOV

[BlasterAnimInstance]
    └─ IsLocallyControlled 时:
          RightHandRotation = FindLookAtRotation(右手, HitTarget)  ★ 手瞄向目标
```

---

## 📊 网络复制/ RPC 完整清单

| 变量/函数 | 类型 | 方向 | 条件 | 变更 |
|-----------|------|------|------|------|
| `OverlappingWeapon` | 变量复制 | Server → Owner Client | `COND_OwnerOnly` | — |
| `WeaponState` | 变量复制 | Server → All Clients | — | — |
| `EquippedWeapon` | 变量复制 | Server → All Clients | — | — |
| `bAiming` | 变量复制 | Server → All Clients | — | — |
| `ServerEquipButtonPressed` | ServerRPC | Client → Server | Reliable | — |
| `ServerSetAiming` | ServerRPC | Client → Server | Reliable | — |
| **`ServerFire`** | 🆕 ServerRPC | Client → Server | Reliable | 客户端请求服务器开火 |
| **`MulticastFire`** | 🆕 NetMulticast RPC | Server → All Clients | Reliable | 服务器通知所有端播放开火 |
| **`MulticastHit`** | 🆕 NetMulticast RPC | Server → All Clients | UnReliable | 受击动画（不保证送达） |

> 💡 `MulticastHit` 用 `UnReliable` 因为受击动画丢了也不影响游戏逻辑 — 弹丸碰撞检测在服务器端，伤害处理后续加入。

---

## 📐 碰撞通道体系（Day04 新增）

```
ECC_GameTraceChannel1 → ECC_SkeletalMesh   (角色骨骼网格)
ECC_GameTraceChannel2 → ECC_HitBox         (受击判定盒，暂未使用)

Projectile 碰撞:
  SetCollisionObjectType(ECC_WorldDynamic)
  SetCollisionResponseToAllChannels(ECR_Ignore)
  SetCollisionResponseToChannel(ECC_Visibility,   ECR_Block)
  SetCollisionResponseToChannel(ECC_WorldStatic,  ECR_Block)
  SetCollisionResponseToChannel(ECC_SkeletalMesh, ECR_Block)  ← 打到人

Character 碰撞:
  GetMesh()->SetCollisionObjectType(ECC_SkeletalMesh)          ← 标识自己
  GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block)  ← 可被射线命中
  GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore)
```

---

## 📝 Day 03 → Day 04 进度变化

| 功能 | Day 03 | Day 04 |
|------|--------|--------|
| 角色移动 + 视角 | ✅ | ✅ |
| 动画数据采集 | ✅ | ✅ |
| 武器拾取/装备 | ✅ | ✅ |
| 大厅 → 战斗切换 | ✅ | ✅ |
| 头顶网络角色显示 | ✅ | ✅ |
| 武器状态机 | ✅ | ✅ |
| 蹲伏 | ✅ | ✅ |
| 瞄准（ADS）+ 行走速度 | ✅ | ✅ + FOV 缩放 |
| 动画：Aim Offset / TurnInPlace | ✅ | ✅ |
| 动画：左手 IK | ✅ | ✅ (更严格 guard) |
| 动画：右手 Aim IK | ⬜ | ✅ |
| **射击系统** | ⬜ | ✅ |
| ├─ 射线追踪 (TraceUnderCrosshairs) | ⬜ | ✅ |
| ├─ 准星 HUD（五点扩散） | ⬜ | ✅ |
| ├─ 开火 RPC（ServerFire → MulticastFire） | ⬜ | ✅ |
| ├─ 开火动画蒙太奇（腰射/ADS 分支） | ⬜ | ✅ |
| ├─ 武器开火动画 (FireAnimation) | ⬜ | ✅ |
| ├─ 弹壳抛射 (Casing + 物理) | ⬜ | ✅ |
| ├─ 弹丸发射 (ProjectileWeapon → Projectile) | ⬜ | ✅ |
| ├─ 受击反馈 (MulticastHit → HitReactMontage) | ⬜ | ✅ |
| ├─ 准星颜色变化 (瞄准敌人变红) | ⬜ | ✅ |
| └─ 摄像机靠近时隐藏身体 | ⬜ | ✅ |
| **自定义碰撞通道** | ⬜ | ✅ ECC_SkeletalMesh / ECC_HitBox |
| **PlayerController 子类** | ⬜ | ✅ (空壳) |
| **InteractWithCrosshairsInterface** | ⬜ | ✅ (空壳) |
| 换弹 | ⬜ | ⬜ |
| 血量/伤害/死亡 | ⬜ | ⬜ |
| 弹药系统 | ⬜ | ⬜ |

---

## 🔑 Day 04 核心技术要点

1. **开火 RPC 双跳模式**：`Client → ServerFire → MulticastFire → All Clients`。客户端本地不做开火逻辑（防止作弊），而是把屏幕中心射线命中点发送给服务器，服务器通过 Multicast 让所有人看到开火效果。

2. **射线追踪避让角色**：`TraceUnderCrosshairs` 中的 Start 不是简单的相机位置，而是 `相机位置 + 方向 * (到角色距离 + 100)`。这避免了射线从角色 Capsule 内部开始时直接命中自己而检测不到前方的敌人。

3. **准星扩散公式**：`0.5 + Velocity + InAir - Aim + Shoot`。每个因子独立插值避免突变（如 InAir 用 2.25f 速度快速散开但落地用 30f 快速收敛），手感平滑。

4. **武器开火虚函数分层**：`AWeapon::Fire` 是 `virtual` → 基类负责视觉效果 → `AProjectileWeapon::Fire` 调用 `Super::Fire` 后加上弹丸生成。未来加 `AHitscanWeapon` 只需覆写 `Fire` 做 LineTrace 伤害。

5. **弹丸只服务器生成**：`if (!HasAuthority()) return;` — 客户端不生成弹丸。服务器生成后，弹丸的 `ProjectileMovementComponent` 和碰撞会随 Actor 复制同步到客户端（客户端看到弹丸飞）。

6. **自定义碰撞通道**：`ECC_SkeletalMesh` 让弹丸可以精确地区分"打到角色身体"和"打到环境"，后续伤害系统依赖于此。

7. **FVector_NetQuantize**：`ServerFire` 的参数用 `FVector_NetQuantize` 而非普通 `FVector`，牺牲毫米级精度换取更小的网络带宽。
