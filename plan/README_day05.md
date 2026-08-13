# Blaster 源码分析 — Day 05

> **主题**：伤害系统、血量、死亡淘汰、重生、弹药消耗、自动射击、溶解特效。从"能打"进化到"能杀死"。

---

## 📁 1. 当前目录结构

```
Source/Blaster/
├── Blaster.Build.cs
├── Blaster.h / .cpp                         # 未变
├── MyClass.h / .cpp                          # 空占位类，未变
├── Character/
│   ├── BlasterCharacter.h / .cpp             # ★ 大幅扩展（Day05 核心）
│   └── BlasterAnimInstance.h / .cpp          # ★ 扩展（+bRotateRootBone, +bElimmed）
├── BlasterComponent/
│   └── CombatComponent.h / .cpp              # ★ 扩展（自动射击系统）
├── BlasterType/
│   └── TurningInPlace.h                      # 未变
├── Weapon/
│   ├── Weapon.h / .cpp                       # ★ 大幅扩展（弹药系统、丢弃、FireDelay/bAutomatic）
│   ├── ProjectileWeapon.h / .cpp             # 未变
│   ├── Projectile.h / .cpp                   # ★ 扩展（+Damage 变量，OnHit 简化）
│   ├── ProjectileBullet.h / .cpp             # ★ 全新（弹丸子类）
│   └── Casing.h / .cpp                       # 未变
├── PlayerController/
│   └── BlasterPlayerController.h / .cpp      # ★ 大幅扩展（HUD Setter 方法）
├── PlayerState/                              # ★ 新增目录
│   └── BlasterPlayerState.h / .cpp           # ★ 全新
├── Interfaces/
│   └── InteractWithCrosshairsInterface.h/.cpp# 未变
├── GameMode/
│   ├── LobbyGameMode.h / .cpp                # 未变
│   └── BlasterGameMode.h / .cpp              # ★ 全新
└── HUD/
    ├── OverHeadWidget.h / .cpp               # 未变
    ├── BlasterHUD.h / .cpp                   # ★ 扩展（+CharacterOverlay）
    └── CharacterOverlay.h / .cpp             # ★ 全新
```

> ★ = Day05 新增或大幅改动（共 16 个文件涉及，其中 5 个全新文件）

---

## 🔍 2. 相比 Day04 的变化总览

| 模块 | Day04 状态 | Day05 状态 |
|------|-----------|-----------|
| 伤害/血量 | 不存在 | ReceiveDamage + Health 复制 + OnRep_Health |
| 击杀淘汰 | 不存在 | PlayerElimated + Elim + MulticastElim |
| 死亡溶解特效 | 不存在 | UTimelineComponent + DissolveCurve 驱动 |
| 重生 | 不存在 | RequestRespawn + RestartPlayerAtPlayerStart |
| 弹药系统 | 不存在 | Ammo + SpendRound + IsEmpty + SetHUDAmmo |
| 自动射击 | 不存在 | FireTimer + FireDelay + bAutomatic |
| 武器丢弃 | 只有状态枚举 | Dropped() + OnDropped() + 物理掉落 |
| HUD 覆盖层 | 不存在 | CharacterOverlay + SetHUDHealth/Score/Defeats/Ammo |
| PlayerState | 不存在 | BlasterPlayerState + Defeats 复制 |
| 模拟代理转身 | 不存在 | SimProxiesTurn + OnRep_ReplicatedMovement |
| bRotateRootBone | 不存在 | AO 静止站立 → BlendSpace Root Bone 控制 |
| 弹丸子类 | 不存在 | ProjectileBullet（OnHit 内伤害逻辑已注释）|

---

## 🆕 3. 全新文件详解

### 3.1 GameMode — BlasterGameMode

**继承链**：`AGameModeBase` → `AGameMode` → `ABlasterGameMode`

**职责**：管理 BlasterMap 内击杀淘汰 + 重生逻辑。

#### `PlayerElimated()`

```cpp
void ABlasterGameMode::PlayerElimated(
    ABlasterCharacter* ElimmedCharacter,
    ABlasterPlayerController* VictimController,
    ABlasterPlayerController* AttackerController)
```

执行流程：
```
PlayerElimated
├─ Cast AttackerController->PlayerState → AttackerPlayerState
├─ Cast VictimController->PlayerState  → VictimPlayerState
├─ 如果 AttackerPlayerState != VictimPlayerState（排除自杀）:
│      AttackerPlayerState->AddToScore(1.f)      // 击杀者 +1 分
└─ VictimPlayerState->AddToDefeats(1)            // 被击杀者 +1 败场
```

⚠️ **当前未完成**：
- `ElimmedCharacter->Elim()` 调用被注释（第 38 行），意味着死亡溶解特效链路**尚未接通**
- `UpdateToScore(AttackerPlayerState)` 调用被注释（无 GameState）
- `BroadcastElim(...)` 调用被注释（无击杀广播 UI）

#### `RequestRespawn()`

```cpp
void ABlasterGameMode::RequestRespawn(
    ABlasterCharacter* ElimmedCharacter,
    AController* ElimmedController)
```

```
RequestRespawn
├─ ElimmedCharacter->Reset()                     // 重置角色属性
├─ ElimmedCharacter->Destroy()                   // 销毁旧 Pawn
├─ GetAllActorsOfClass(APlayerStart)             // 查找所有出生点
├─ FMath::RandRange 随机选一个
└─ RestartPlayerAtPlayerStart(ElimmedController, PlayerStarts[Selection])
```

---

### 3.2 PlayerState — BlasterPlayerState

**继承链**：`AInfo` → `APlayerState` → `ABlasterPlayerState`

| 成员 | 访问 | 复制 | 说明 |
|------|------|------|------|
| `Character` | private | 否 | 指向所属角色（未使用） |
| `Controller` | private | 否 | 指向所属控制器（未使用） |
| `Defeats` | private | 🔴 ReplicatedUsing=OnRep_Defeats | 被击败次数 |

| 方法 | 当前状态 |
|------|----------|
| `AddToScore(float)` | **空实现** — 仅声明，未写入父类 Score |
| `AddToDefeats(int32)` | **空实现** — 仅声明，未写入 Defeats |
| `OnRep_Score()` override | **空实现** |
| `OnRep_Defeats()` | **空实现** |

> ⚠️ `PlayerElimated` 中调用了 `AddToScore(1.f)` 和 `AddToDefeats(1)`，但这两个函数体为空，**分数和败场实际上不会累加**。`APlayerState::Score` 自带复制（父类），`OnRep_Score` 覆写后可用于更新 HUD，但目前未实现。

---

### 3.3 ProjectileBullet — 子弹型弹丸

**继承链**：`AActor` → `AProjectile` → `AProjectileBullet`

```cpp
UCLASS()
class AProjectileBullet : public AProjectile
{
protected:
    virtual void OnHit(...) override;  // 仅覆写 OnHit
};
```

```cpp
void AProjectileBullet::OnHit(...)
{
    // 全部伤害逻辑已注释（约 30 行备用代码），包括：
    //   - BoneName 判断爆头（head → HeadShotDamage，否则 Damage）
    //   - UGameplayStatics::ApplyDamage 施加伤害
    //   - ServerSideRewind 延迟补偿逻辑
    //   - LagCompensation::ProjectileServerScoreRequest

    Super::OnHit(HitComp, OtherActor, OtherComp, NormalImpulse, Hit);
    // → AProjectile::OnHit → Destroy()
}
```

> 💡 注释中保留了完整的爆头判定 / ApplyDamage / 服务器回溯框架，等待后续启用。

---

### 3.4 CharacterOverlay — 战斗 HUD 覆盖层

**继承链**：`UObject` → `UWidget` → `UUserWidget` → `UCharacterOverlay`

所有子控件通过 `BindWidget` 自动绑定到蓝图中的同名控件：

| 控件 | 类型 | 显示内容 | 当前状态 |
|------|------|----------|----------|
| `HealthBar` | `UProgressBar*` | 血量百分比进度条 | ✅ 已使用 |
| `HealthText` | `UTextBlock*` | 血量数字（"75/100"） | ✅ 已使用 |
| `ShieldBar` | `UProgressBar*` | 护盾进度条 | 🔒 预留 |
| `ShieldText` | `UTextBlock*` | 护盾数字 | 🔒 预留 |
| `ScoreAmount` | `UTextBlock*` | 击杀得分 | ✅ 已使用 |
| `DefeatsAmount` | `UTextBlock*` | 被击败次数 | ✅ 已使用 |
| `WeaponAmmoAmount` | `UTextBlock*` | 当前弹匣弹药 | ✅ 已使用 |
| `CarriedAmmoAmount` | `UTextBlock*` | 携带弹药总数 | 🔒 预留 |
| `MatchCountdown` | `UTextBlock*` | 比赛倒计时 | 🔒 预留 |
| `GrenadesText` | `UTextBlock*` | 手雷数量 | 🔒 预留 |
| `HighPingImage` | `UImage*` | 高延迟图标 | 🔒 预留 |
| `HighPingAnimation` | `UWidgetAnimation*` | 高延迟闪烁动画 | 🔒 预留（BindWidgetAnim） |

---

## 🔄 4. 改动文件详解

---

### 4.1 BlasterCharacter — 角色（Day05 核心）

#### 4.1.1 新增成员变量一览

| 变量 | 类型 | UPROPERTY | 网络 | 说明 |
|------|------|-----------|------|------|
| `MaxHealth` | `float` | EditAnywhere | 否 | 最大血量，默认 100 |
| `Health` | `float` | ReplicatedUsing=OnRep_Health | 🔴 Server→All | 当前血量，默认 100 |
| `BlasterPlayerController` | `ABlasterPlayerController*` | 无 | 否 | 缓存控制器引用 |
| `bElimmed` | `bool` | 无 | 否 | 是否已死亡 |
| `ElimTimer` | `FTimerHandle` | 无 | — | 死亡→重生计时器 |
| `ElimDelay` | `float` | EditDefaultsOnly | 否 | 死亡后重生延迟，默认 3s |
| `DissolveTimeline` | `UTimelineComponent*` | VisibleAnywhere | 否 | 驱动溶解动画的时间轴 |
| `DissolveTrack` | `FOnTimelineFloat` | 无 | — | Timeline 浮点委托 |
| `DissolveCurve` | `UCurveFloat*` | EditAnywhere | 否 | 溶解曲线（蓝图配置） |
| `DynamicDissolveMaterialInstance` | `UMaterialInstanceDynamic*` | VisibleAnywhere | 否 | 运行时动态材质 |
| `DissolveMaterialInstance` | `UMaterialInstance*` | EditAnywhere | 否 | 溶解材质模板 |
| `ElimBotEffect` | `UParticleSystem*` | EditAnywhere | 否 | 淘汰机器人粒子 |
| `ElimBotEffectComponent` | `UParticleSystemComponent*` | VisibleAnywhere | 否 | 淘汰机器人粒子组件 |
| `ElimBotSound` | `USoundCue*` | EditAnywhere | 否 | 淘汰音效 |
| `BlasterPlayerState` | `ABlasterPlayerState*` | 无 | 否 | 玩家状态缓存 |
| `ElimMontage` | `UAnimMontage*` | EditAnywhere | 否 | 淘汰动画蒙太奇 |
| `bRotateRootBone` | `bool` | 无 | 否 | 站立静止时开启 Root Bone 旋转 |
| `TurnThreshold` | `float` | 无 | 否 | 模拟代理转身阈值，0.5° |
| `ProxyRotationLastFrame` | `FRotator` | 无 | — | 上一帧代理旋转 |
| `ProxyRotation` | `FRotator` | 无 | — | 当前代理旋转 |
| `ProxyYaw` | `float` | 无 | — | 代理旋转 Yaw 差 |
| `TimeSinceLastMovementReplication` | `float` | 无 | — | 距上次移动复制的时间 |

#### 4.1.2 新增方法：伤害与血量

**`ReceiveDamage()`** — 受击回调（由 `UGameplayStatics::ApplyDamage` 触发）：
```
ReceiveDamage(DamagedActor, Damage, DamageType, InstigatedBy, DamageCauser)
├─ Health = Clamp(Health - Damage, 0, MaxHealth)   // 只在服务器执行
├─ UpdateHUDHealth()                                // 刷新本地血条 UI
├─ PlayHitReactMontage()                           // 播放"被击中"动画
└─ if Health <= 0:
      ├─ 获取 BlasterPlayerController（受害者）
      ├─ Cast InstigatedBy → AttackController
      └─ BlasterGameMode->PlayerElimated(this, VictimController, AttackController)
```

> ⚠️ **关键未接通点**：`PlayerElimated` 中 `ElimmedCharacter->Elim()` 被注释，因此 **ReceiveDamage → 血量归零后，不会触发 Elim/MulticastElim/溶解特效**。只有分数/败场的 AddToScore/AddToDefeats（空函数）会被调用。

**`OnRep_Health(float LastHealth)`** — Health 复制到客户端时：
```cpp
void ABlasterCharacter::OnRep_Health(float LastHealth)
{
    PlayHitReactMontage();  // 客户端播放受击动画
}
```

**`UpdateHUDHealth()`**：
```cpp
BlasterPlayerController = BlasterPlayerController ? BlasterPlayerController
    : Cast<ABlasterPlayerController>(GetController());
if (BlasterPlayerController)
    BlasterPlayerController->SetHUDHealth(Health, MaxHealth);
```

#### 4.1.3 新增方法：淘汰系统

**`Elim()`** — 服务器调用：
```
Elim()
├─ if (有装备武器): Combat->EquippedWeapon->Dropped()  // 丢弃武器
├─ MulticastElim()                                     // 通知所有客户端
└─ SetTimer(ElimDelay=3s) → ElimTimerFinished()       // 3秒后重生
```

**`MulticastElim_Implementation()`** — 🔴 NetMulticast Reliable RPC：
```
MulticastElim（所有客户端执行）
├─ SetHUDWeaponAmmo(0)                               // 清空弹药显示
├─ bElimmed = true                                   // 标记已死亡
├─ PlayElimMontage()                                  // 播放淘汰蒙太奇
│
├─ 溶解特效：
│   ├─ DynamicDissolveMaterialInstance = Create(DissolveMaterialInstance)
│   ├─ GetMesh()->SetMaterial(0, DynamicDissolveMaterialInstance)
│   ├─ SetScalarParameter("Dissolve", 0.55f)         // 初始溶解 55%
│   ├─ SetScalarParameter("Glow", 200.f)             // 发光强度
│   └─ StartDissolve()                                // 启动 Timeline
│
├─ 禁用角色：
│   ├─ GetCharacterMovement()->DisableMovement()
│   ├─ StopMovementImmediately()
│   ├─ DisableInput(BlasterPlayerController)
│   ├─ GetCapsuleComponent()->SetCollisionEnabled(NoCollision)
│   └─ GetMesh()->SetCollisionEnabled(NoCollision)
│
└─ 特效/音效：
    ├─ SpawnEmitterAtLocation(ElimBotEffect, 头顶+200单位)
    └─ PlaySoundAtLocation(ElimBotSound)
```

**`ElimTimerFinished()`** — 3 秒后回调：
```
ElimTimerFinished
├─ GetWorld()->GetAuthGameMode<ABlasterGameMode>()
└─ BlasterGameMode->RequestRespawn(this, Controller)
```

**`Destroyed()` override**：
```cpp
void ABlasterCharacter::Destroyed()
{
    Super::Destroyed();
    if (ElimBotEffectComponent)
        ElimBotEffectComponent->DestroyComponent();  // 清理粒子组件
}
```

#### 4.1.4 新增方法：溶解特效

**`StartDissolve()`**：
```cpp
void ABlasterCharacter::StartDissolve()
{
    DissolveTrack.BindDynamic(this, &ABlasterCharacter::UpdateDissolveMaterial);
    if (DissolveCurve && DissolveTimeline)
    {
        DissolveTimeline->AddInterpFloat(DissolveCurve, DissolveTrack);
        DissolveTimeline->Play();  // Timeline 每帧回调 UpdateDissolveMaterial
    }
}
```

**`UpdateDissolveMaterial(float DissolveValue)`**：
```cpp
if (DynamicDissolveMaterialInstance)
    DynamicDissolveMaterialInstance->SetScalarParameterValue("Dissolve", DissolveValue);
```

> 💡 溶解曲线 `DissolveCurve` 在蓝图中配置，控制 0→1 的变化节奏。`UTimelineComponent` 自动根据曲线插值，每帧回调 `UpdateDissolveMaterial`。

#### 4.1.5 Tick 重构：本地 vs 模拟代理

```cpp
void ABlasterCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (GetLocalRole() > ROLE_SimulatedProxy && IsLocallyControlled())
    {
        AimOffset(DeltaTime);       // 本地控制 → 完整 AimOffset（含 TurnInPlace）
    }
    else
    {
        // 模拟代理（别人看到的我）
        TimeSinceLastMovementReplication += DeltaTime;
        if (TimeSinceLastMovementReplication > 0.25f)
        {
            OnRep_ReplicatedMovement();  // 每 0.25s 触发 SimProxiesTurn
        }
        CalculateAO_Pitch();            // 每帧计算 Pitch（模拟代理也需要）
    }

    HideCameraIfCharacterClose();       // 每帧（本地+代理）
    PollInit();                         // 每帧轮询 PlayerState 初始化
}
```

> 📐 **为什么**：Day04 所有角色每帧都执行 `AimOffset` → 模拟代理也尝试计算 `AO_Yaw`（但它的 `GetBaseAimRotation()` 不准确），导致旋转抖动。Day05 通过职责分离解决：
> - **本地控制**：完整 `AimOffset`（AO_Yaw/Pitch + TurnInPlace）
> - **模拟代理**：用 `ReplicatedMovement` 的旋转差判断转向 → `SimProxiesTurn`，只计算 Pitch

#### 4.1.6 SimProxiesTurn — 模拟代理转身

```
SimProxiesTurn()
├─ 没装备武器 → return
├─ bRotateRootBone = false                         // 代理不旋转 Root Bone
├─ float Speed = CalculateSpeed()
├─ 如果正在移动 → TurningInPlace = NotTurning, return
│
└─ 计算旋转差：
    ├─ ProxyRotationLastFrame = ProxyRotation
    ├─ ProxyRotation = GetActorRotation()
    ├─ ProxyYaw = NormalizedDeltaRotator(ProxyRotation, ProxyRotationLastFrame).Yaw
    │
    └─ |ProxyYaw| > TurnThreshold (0.5°):
        ├─ ProxyYaw >  0.5 → ETIP_Right
        ├─ ProxyYaw < -0.5 → ETIP_Left
        └─ 否则            → ETIP_NotTurning
```

> 💡 UE 会通过网络复制 `ReplicatedMovement`（含 Actor 旋转）。`OnRep_ReplicatedMovement` 触发后，通过"两帧旋转差"判断模拟代理是否在转身，驱动 `TurningInPlace` → 动画蓝图播放对应的转身动画。`TurnThreshold = 0.5°` 避免微小抖动误触发。

#### 4.1.7 AimOffset 重构

`CalculateSpeed()` 从 `AimOffset` 中提取：
```cpp
float ABlasterCharacter::CalculateSpeed()
{
    FVector Velocity = GetVelocity();
    Velocity.Z = 0.f;
    return Velocity.Size();
}
```

`CalculateAO_Pitch()` 从 `AimOffset` 中提取（本地+代理共用）：
```cpp
void ABlasterCharacter::CalculateAO_Pitch()
{
    AO_Pitch = GetBaseAimRotation().Pitch;
    if (AO_Pitch > 90.f && !IsLocallyControlled())
    {
        // 模拟代理的 Pitch 在 [270,360) → 映射到 [-90,0)
        FVector2D InRange(270.f, 360.f);
        FVector2D OutRange(-90.f, 0.f);
        AO_Pitch = FMath::GetMappedRangeValueClamped(InRange, OutRange, AO_Pitch);
    }
}
```

> 📐 **Pitch 映射**：UE 中 Pitch 使用 [0, 360) 范围（通过 `FRotator::CompressAxis` 或远端复制），模拟代理收到的是压缩后的值。当 Pitch > 270°（即低头 -90°~0°），需要映射回 [-90, 0) 供动画蓝图使用。

`AimOffset` 中新增 `bRotateRootBone` 控制：
```
if Speed == 0 && !bIsInAir:    // 站立静止
    bRotateRootBone = true     // ★ 新增：通知动画蓝图开启 Root Bone 旋转
    // ... 正常 TurnInPlace 逻辑
if Speed > 0 || bIsInAir:     // 移动或跳起
    bRotateRootBone = false    // ★ 新增：关闭 Root Bone 旋转
    // ... 重置 TurnInPlace
```

#### 4.1.8 构造与复制

```cpp
// 构造函数新增
DissolveTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("DissolveTimeline"));

// GetLifetimeReplicatedProps 新增
DOREPLIFETIME(ABlasterCharacter, Health);
```

#### 4.1.9 MulticastHit 被移除

```cpp
// Day04: NetMulticast UnReliable RPC
// Day05: 整体注释
/*
UFUNCTION(NetMulticast, UnReliable)
void MulticastHit();
*/
```

原因：功能被 `ReceiveDamage → OnRep_Health → PlayHitReactMontage` 取代，不再需要独立的 RPC。

---

### 4.2 CombatComponent — 战斗组件（自动射击）

#### 4.2.1 新增成员

```cpp
FTimerHandle FireTimer;
bool bCanFire = true;

void StartFireTimer();
void FireTimerFinished();
bool CanFire();
```

#### 4.2.2 FireButtonPressed 重构

```cpp
void UCombatComponent::FireButtonPressed(bool bPressed)
{
    bFireButtonPressed = bPressed;
    if (bFireButtonPressed)
    {
        Fire();  // Day04: 直接 ServerFire → Day05: 通过 Fire() 间接调用
    }
}
```

#### 4.2.3 核心：Fire() + 自动射击状态机

**`Fire()`** — 发射入口：
```
Fire()
├─ if (!CanFire()) return;          // ⚠️ CanFire 空函数体，永远"通过"
├─ bCanFire = false                 // 标记不可射击
├─ ServerFire(HitTarget)            // RPC → 服务器
├─ if (EquippedWeapon):
│      CrosshairShootFactor = 0.75f // 准星扩散
└─ StartFireTimer()                 // 启动射速计时器
```

**`StartFireTimer()`**：
```cpp
void UCombatComponent::StartFireTimer()
{
    if (EquippedWeapon == nullptr || Character == nullptr) return;
    bCanFire = false;  // 再次确保（与 Fire() 中重复）
    Character->GetWorldTimerManager().SetTimer(
        FireTimer,
        this,
        &UCombatComponent::FireTimerFinished,
        EquippedWeapon->FireDelay  // 武器射速（默认 0.15s）
    );
}
```

**`FireTimerFinished()`**：
```cpp
void UCombatComponent::FireTimerFinished()
{
    if (EquippedWeapon == nullptr) return;
    if (bFireButtonPressed && EquippedWeapon->bAutomatic)
    {
        Fire();  // 循环！全自动按住时每 FireDelay 秒发射一次
    }
    // ⚠️ bCanFire 没有在此处设回 true！
    //    注释中的代码是：bCanFire = true;
    //    但由于 CanFire() 是空函数，当前不影响运行
}
```

**`CanFire()`**：

```cpp
bool UCombatComponent::CanFire()
{
    // 函数体为空！无 return 语句！
    // 注释中的正确逻辑：
    //   if (EquippedWeapon == nullptr || FatherCharacter == nullptr) return false;
    //   if (bLocallyReloading) return false;
    //   return !EquippedWeapon->IsEmpty() && bCanFire && CombatState == ECS_Unoccupied;
}
```

> ⚠️ **严重 Bug**：`CanFire()` 声明返回 `bool`，但函数体为空（所有逻辑被注释）。C++ 中这是**未定义行为** — 寄存器中的垃圾值决定了能否开枪。注释里的意图很清晰：检查武器存在 + 不在换弹 + 弹药非空 + 状态空闲 + bCanFire。

#### 4.2.4 OnRep_EquippedWeapon 增强

```cpp
void UCombatComponent::OnRep_EquippedWeapon()
{
    if (EquippedWeapon && Character)
    {
        EquippedWeapon->SetWeaponState(EWS_Equipped);  // ★ 新增：客户端也设状态
        const USkeletalMeshSocket* HandSocket = ...;
        if (HandSocket)
            HandSocket->AttachActor(EquippedWeapon, Character->GetMesh());  // ★ 新增：客户端挂载
        Character->GetCharacterMovement()->bOrientRotationToMovement = false;
        Character->bUseControllerRotationYaw = true;
    }
}
```

> 🔧 **修复**：Day04 中客户端在 `OnRep_EquippedWeapon` 只设置了移动模式，不挂武器也不设状态，可能导致客户端武器不可见/状态不对。Day05 补全了完整的客户端装备流程。

#### 4.2.5 EquipWeapon 增强

```cpp
void UCombatComponent::EquipWeapon(AWeapon* WeaponToEquip)
{
    // ...
    if (EquippedWeapon)
    {
        EquippedWeapon->Dropped();  // ★ 新增：先丢弃旧武器
    }
    EquippedWeapon = WeaponToEquip;
    EquippedWeapon->SetWeaponState(EWS_Equipped);
    // ... AttachActor ...
    EquippedWeapon->SetOwner(Character);
    EquippedWeapon->SetHUDAmmo();  // ★ 新增：装备时更新弹药 HUD
    // ...
}
```

> 🔧 **防护**：Day04 直接覆盖 `EquippedWeapon` 而旧武器不处理。Day05 先 `Dropped()` 旧武器，确保旧武器回到物理掉落状态。

---

### 4.3 Weapon — 武器（弹药 / 丢弃 / 射速）

#### 4.3.1 新增成员

| 变量 | 类型 | 默认值 | UPROPERTY | 说明 |
|------|------|--------|-----------|------|
| `FireDelay` | `float` | 0.15s | EditAnywhere | 射击间隔（射速控制） |
| `bAutomatic` | `bool` | true | EditAnywhere | 是否全自动（按住连发） |
| `BlasterOwnerCharacter` | `ABlasterCharacter*` | — | 仅标记 | 缓存持有者角色 |
| `BlasterOwnerController` | `ABlasterPlayerController*` | — | 仅标记 | 缓存持有者控制器 |
| `Ammo` | `int32` | 30 | EditAnywhere | 当前弹匣弹药 ⚠️ **未注册复制** |
| `MagCapacity` | `int32` | 30 | EditAnywhere | 弹匣容量 |

#### 4.3.2 弹药系统

**`SpendRound()`**：
```cpp
void AWeapon::SpendRound()
{
    Ammo = FMath::Clamp(Ammo - 1, 0, MagCapacity);
    // 注释中的备选逻辑：
    //   SetHUDAmmo();
    //   if (HasAuthority()) ClientUpdateAmmo(Ammo);  // 通过 RPC 同步
    //   else ++AmmoNetSequence;
}
```

⚠️ **弹药不同步问题**：
- `Ammo` 是 `UPROPERTY(EditAnywhere)` 但**没有** `Replicated` / `ReplicatedUsing`
- `GetLifetimeReplicatedProps` 中**未注册** `Ammo`
- `OnRep_Ammo()` 已定义但**永远不会被调用**
- `SpendRound()` 在 `Weapon::Fire()` 中调用，而 `Fire()` 通过 `MulticastFire` RPC 在所有客户端执行 → 每个客户端**各自扣弹药**，不同步

> 📐 当前弹药同步依赖手动 `SetHUDAmmo()` 调用（在 `EquipWeapon` 和 `OnRep_Owner` 中），只有装备武器和 Owner 复制时更新。中途射击消耗的弹药，客户端之间不同步。

**`IsEmpty()`**：
```cpp
bool AWeapon::IsEmpty()
{
    return Ammo <= 0;
}
```

**`SetHUDAmmo()`**：
```cpp
void AWeapon::SetHUDAmmo()
{
    BlasterOwnerCharacter = BlasterOwnerCharacter ? BlasterOwnerCharacter
        : Cast<ABlasterCharacter>(GetOwner());
    if (BlasterOwnerCharacter)
    {
        BlasterOwnerController = BlasterOwnerController ? BlasterOwnerController
            : Cast<ABlasterPlayerController>(BlasterOwnerCharacter->GetController());
        if (BlasterOwnerController)
            BlasterOwnerController->SetHUDWeaponAmmo(Ammo);
    }
}
```

#### 4.3.3 武器丢弃系统

**`Dropped()`**：
```cpp
void AWeapon::Dropped()
{
    SetWeaponState(EWS_Dropped);           // → OnDropped()
    FDetachmentTransformRules DetachRules(EDetachmentRule::KeepWorld, true);
    WeaponMesh->DetachFromComponent(DetachRules);  // 保持世界位置脱离手部
    SetOwner(nullptr);
    BlasterOwnerCharacter = nullptr;
    BlasterOwnerController = nullptr;
}
```

**`OnDropped()`**（由 SetWeaponState → EWS_Dropped 触发）：
```cpp
void AWeapon::OnDropped()
{
    if (HasAuthority())
        AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);  // 重新启用拾取检测

    WeaponMesh->SetSimulatePhysics(true);                              // 开启物理模拟
    WeaponMesh->SetEnableGravity(true);                                // 开启重力
    WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    WeaponMesh->SetCollisionResponseToAllChannels(ECR_Block);
    WeaponMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);   // 不挡玩家
    WeaponMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); // 不挡相机
}
```

#### 4.3.4 OnRep_Owner 覆写

```cpp
void AWeapon::OnRep_Owner()
{
    Super::OnRep_Owner();
    if (Owner == nullptr)
    {
        BlasterOwnerCharacter = nullptr;
        BlasterOwnerController = nullptr;
    }
    else
    {
        BlasterOwnerCharacter = BlasterOwnerCharacter ? BlasterOwnerCharacter
            : Cast<ABlasterCharacter>(GetOwner());
        if (BlasterOwnerCharacter
            && BlasterOwnerCharacter->GetEquippedWeapon()
            && BlasterOwnerCharacter->GetEquippedWeapon() == this)
        {
            SetHUDAmmo();  // 当 Owner 复制且本武器是装备武器时，更新弹药 HUD
        }
    }
}
```

> 📐 `OnRep_Owner` 在 Owner 复制到客户端时触发。这是客户端首次知道"谁持有这把武器"的时刻，此时更新 HUD 弹药显示。

#### 4.3.5 Fire() 变更

```cpp
void AWeapon::Fire(const FVector& HitTarget)
{
    // 播放武器动画 + 生成弹壳（不变）
    if (FireAnimation)
        WeaponMesh->PlayAnimation(FireAnimation, false);
    if (CasingClass)
        // ... SpawnActor<ACasing> ...

    SpendRound();  // ★ 新增：每次开火消耗 1 发弹药
}
```

#### 4.3.6 SetWeaponState 新增分支

```cpp
case EWeaponState::EWS_Dropped:
    OnDropped();  // 启用物理 + 碰撞
    break;
```

---

### 4.4 Projectile — 弹丸基类

#### 变更

| 项目 | Day04 | Day05 |
|------|-------|-------|
| `Damage` 变量 | 不存在 | `UPROPERTY(EditAnywhere) float Damage;` |
| `OnHit` 逻辑 | 播放 ImpactParticles + ImpactSound + MulticastHit | **全部注释**，仅 `Destroy()` |

```cpp
void AProjectile::OnHit(...)
{
    // ImpactParticles 生成 → 已注释
    // ImpactSound 播放 → 已注释
    // MulticastHit 调用 → 已注释（被 ReceiveDamage 取代）
    Destroy();
}
```

---

### 4.5 BlasterPlayerController — 玩家控制器

Day04 的空壳类在 Day05 变为完整的 HUD 数据控制器：

```cpp
public:
    void SetHUDHealth(float Health, float MaxHealth);
    void SetHUDScore(float Score);
    void SetHUDDefeats(int32 Defeats);
    void SetHUDWeaponAmmo(int32 Ammo);
    virtual void OnPossess(APawn* InPawn) override;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY()
    class ABlasterHUD* BlasterHUD;
```

#### 统一懒缓存模式

所有 Setter 共用同一模式：
```cpp
BlasterHUD = BlasterHUD == nullptr ? Cast<ABlasterHUD>(GetHUD()) : BlasterHUD;
if (BlasterHUD && BlasterHUD->CharacterOverlay)
{
    if (BlasterHUD->CharacterOverlay-><Widget>)
    {
        // 设置文本/百分比
    }
}
// else: 如果 HUD/Overlay 尚未创建 → 跳过（注释中保留了延迟初始化变量）
```

| 方法 | 操作 |
|------|------|
| `SetHUDHealth` | `HealthBar->SetPercent(Health/MaxHealth)` + `HealthText->SetText("75/100")` |
| `SetHUDScore` | `ScoreAmount->SetText("1")` |
| `SetHUDDefeats` | `DefeatsAmount->SetText("0")` |
| `SetHUDWeaponAmmo` | `WeaponAmmoAmount->SetText("30")` |

#### OnPossess

```cpp
void ABlasterPlayerController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    ABlasterCharacter* BlasterCharacter = Cast<ABlasterCharacter>(InPawn);
    if (BlasterCharacter)
        SetHUDHealth(BlasterCharacter->GetHealth(), BlasterCharacter->GetMaxHealth());
}
```

> 📐 `OnPossess` 在服务器和客户端都会调用（当 Pawn 被复制/创建时）。接管角色时立即初始化血量显示。

---

### 4.6 BlasterHUD

```cpp
// .h 新增
UPROPERTY(EditAnywhere, Category = "Player Stats")
TSubclassOf<class UUserWidget> CharacterOverlayClass;  // 蓝图中指派

class UCharacterOverlay* CharacterOverlay;              // 运行时实例

protected:
    virtual void BeginPlay() override;
    void AddCharacterOverlay();
```

```cpp
void ABlasterHUD::BeginPlay()
{
    Super::BeginPlay();
    AddCharacterOverlay();  // HUD 创建时自动添加覆盖层
}

void ABlasterHUD::AddCharacterOverlay()
{
    APlayerController* PlayerController = GetOwningPlayerController();
    if (PlayerController && CharacterOverlayClass)
    {
        CharacterOverlay = CreateWidget<UCharacterOverlay>(PlayerController, CharacterOverlayClass);
        if (CharacterOverlay)
            CharacterOverlay->AddToViewport();
    }
}
```

> 📐 `CharacterOverlayClass` 在蓝图中配置，指向一个继承 `UCharacterOverlay` 的 Widget Blueprint。`BeginPlay` 时自动创建并添加到视口。

---

### 4.7 BlasterAnimInstance — 动画实例

新增两个 `BlueprintReadOnly` 变量：

```cpp
UPROPERTY(BlueprintReadOnly, ...)
bool bRotateRootBone;  // 来自 ShouldRotateRootBone() — 站立静止时为 true

UPROPERTY(BlueprintReadOnly, ...)
bool bElimmed;         // 来自 IsElimmed() — 死亡时为 true
```

在 `NativeUpdateAnimation` 中更新：
```cpp
bRotateRootBone = BlasterCharacter->ShouldRotateRootBone();
bElimmed = BlasterCharacter->IsElimmed();
```

> 💡 `bRotateRootBone` 通知动画蓝图是否在 BlendSpace 中启用 Root Bone 旋转。`bElimmed` 可触发死亡姿态/倒地动画。

---

## 🏗️ 5. 架构关系图

### 5.1 伤害 → 淘汰 → 重生（理论设计 / 当前未完整接通）

```
[伤害来源 - 未接通]
ProjectileBullet::OnHit → 所有逻辑被注释
    └─ [目标] UGameplayStatics::ApplyDamage()
              └─ BlasterCharacter::ReceiveDamage()        ✅ 已实现
                    ├─ Health = Clamp(Health - Damage)      ✅
                    ├─ UpdateHUDHealth()                    ✅
                    ├─ PlayHitReactMontage()                ✅
                    ├─ OnRep_Health → 客户端 PlayHitReact  ✅
                    └─ Health <= 0:
                          └─ GameMode::PlayerElimated()     ✅ 已实现
                                ├─ AddToScore(1)           ⚠️ 空函数
                                ├─ AddToDefeats(1)         ⚠️ 空函数
                                └─ ElimmedCharacter->Elim() ❌ 被注释！
                                      └─ [缺失] MulticastElim / 溶解 / 禁碰撞

[Elim 链路 - 已实现但未接通]
Elim() → MulticastElim() → ElimTimer(3s) → RequestRespawn()
  ✅         ✅                ✅              ✅
```

> ⚠️ **当前实际的死亡表现**：如果 ApplyDamage 被外部调用，血量归零后 PlayerElimated 执行了分数逻辑（空函数），但 `Elim()` 被注释导致**没有溶解特效、没有淘汰动画、没有物理禁用**。角色会继续站在场上。

### 5.2 自动射击状态机

```
FireButtonPressed(true)
    └─ Fire()
          ├─ CanFire()  ⚠️ 空函数（UB），编译后每次结果不确定
          ├─ bCanFire = false
          ├─ ServerFire(HitTarget)
          │     └─ MulticastFire → Character::PlayFireMontage + Weapon::Fire → SpendRound
          ├─ CrosshairShootFactor = 0.75f
          └─ StartFireTimer()
                └─ SetTimer(FireDelay, FireTimerFinished)
                      └─ FireTimerFinished()
                            ├─ if (按住 && bAutomatic) → Fire()  // 循环
                            └─ ⚠️ 注释中 bCanFire = true 未执行
```

### 5.3 HUD 数据流

```
[装备武器]                     [射击消耗]                     [受击]                    [击杀]
EquipWeapon                   Weapon::Fire               ReceiveDamage           PlayerElimated
    └─ SetHUDAmmo()               └─ SpendRound()            └─ UpdateHUDHealth()       └─ AddToScore/Defeats
        └─ PC->SetHUDWeaponAmmo                                    └─ PC->SetHUDHealth          (空函数)
            └─ HUD->CharOverlay                                         └─ CharOverlay
                ->WeaponAmmoAmount                                           ->HealthBar/HealthText
```

---

## 📊 6. 网络复制 / RPC 完整清单

| 变量/函数 | 类型 | 方向 | Day04 → Day05 |
|-----------|------|------|---------------|
| `OverlappingWeapon` | 变量复制 (COND_OwnerOnly) | Server → Owner | 不变 |
| `WeaponState` | 变量复制 | Server → All | 🆕 EWS_Dropped 分支实现 |
| `EquippedWeapon` | 变量复制 | Server → All | 🆕 OnRep 增强（挂载+状态） |
| `bAiming` | 变量复制 | Server → All | 不变 |
| **`Health`** | 🆕 变量复制 | Server → All | ReplicatedUsing=OnRep_Health |
| **`Defeats`** | 🆕 变量复制 | Server → All | ReplicatedUsing=OnRep_Defeats |
| `ServerEquipButtonPressed` | ServerRPC | Client → Server | 不变 |
| `ServerSetAiming` | ServerRPC | Client → Server | 不变 |
| `ServerFire` | ServerRPC | Client → Server | 不变 |
| `MulticastFire` | NetMulticast RPC | Server → All | 不变 |
| ~~`MulticastHit`~~ | ❌ 已移除 | — | 被 OnRep_Health 取代 |
| **`MulticastElim`** | 🆕 NetMulticast RPC | Server → All | Reliable |

⚠️ **未复制的变量**：
- `Ammo` — 在 Weapon.h 中声明为 `UPROPERTY(EditAnywhere)`，未注册复制，`OnRep_Ammo` 永远不触发
- `bElimmed` — 通过 `MulticastElim` RPC 在所有客户端设置，不走变量复制
- `bRotateRootBone` — 每个客户端独立计算，不需要复制

---

## 📋 7. 已知问题与未完成项

| # | 位置 | 问题 | 严重程度 |
|---|------|------|----------|
| 1 | `CombatComponent::CanFire()` | 空函数体，无 return 语句 — C++ 未定义行为 | 🔴 严重 |
| 2 | `CombatComponent::FireTimerFinished()` | `bCanFire` 从未设回 true（注释中 `bCanFire = true;` 未执行） | 🟡 中等 |
| 3 | `Weapon::Ammo` | 未注册网络复制，各客户端各自 `SpendRound()`，弹药不同步 | 🟡 中等 |
| 4 | `BlasterGameMode::PlayerElimated()` | `ElimmedCharacter->Elim()` 被注释 → 死亡溶解/禁用未接通 | 🔴 严重 |
| 5 | `BlasterPlayerState::AddToScore/AddToDefeats` | 空函数，分数和败场不累加 | 🟡 中等 |
| 6 | `BlasterPlayerState::OnRep_Score/OnRep_Defeats` | 空函数，HUD 不更新分数/败场 | 🟡 中等 |
| 7 | `ProjectileBullet::OnHit` | 所有伤害逻辑被注释（ApplyDamage + SSR + 爆头） | 🔴 严重（伤害链路断） |
| 8 | `Projectile::OnHit` | ImpactParticles / ImpactSound 被注释 | 🟢 轻微 |

---

## 🔑 8. Day05 核心技术要点

1. **ReceiveDamage 模式**：UE 的伤害系统通过 `UGameplayStatics::ApplyDamage()` 触发，角色覆写 `ReceiveDamage()` 处理。Health 通过 `ReplicatedUsing` 自动同步 → `OnRep_Health` 在所有客户端播放受击动画。

2. **MulticastElim 设计**：淘汰效果（动画、溶解、禁用碰撞）通过单次 `NetMulticast Reliable` RPC 广播，而非逐变量复制。Reliable 确保关键状态不丢失。

3. **Timeline 溶解**：`UTimelineComponent` + `UCurveFloat` 驱动 `Dissolve` 材质参数。`FOnTimelineFloat` 委托每帧回调 → `UpdateDissolveMaterial` 更新 `DynamicMaterialInstance` 的标量参数。

4. **模拟代理转身**：不依赖 Aim Offset（AO_Yaw 不复制），而是利用 UE 自动复制的 `ReplicatedMovement` 中的 Actor 旋转，通过两帧 `NormalizedDeltaRotator` 差判断转身方向。`TurnThreshold = 0.5°` 过滤微小抖动。

5. **Pitch 远程映射**：模拟代理收到的 Pitch 在 [0, 360) 范围，需将 [270, 360) 映射回 [-90, 0) 供动画蓝图使用。

6. **自动射击 Timer**：`SetTimer(FireDelay, FireTimerFinished)` 在每次射击后启动。`FireTimerFinished` 检查"按住 + 全自动"→ 循环调用 `Fire()`。半自动武器（`bAutomatic = false`）需松开再按。

7. **武器丢弃物理**：`EWS_Dropped` → `OnDropped()` 启用物理+重力+碰撞 → 武器真实落入场景。`AreaSphere` 重新启用拾取碰撞 → 其他玩家可以拾取。

8. **PollInit 模式**：`Tick` 中每帧轮询 `BlasterPlayerState`（`GetPlayerState<>`），因为 PlayerState 可能在 `BeginPlay` 之后才被创建/复制。这是 UE 多人游戏中常见的延迟初始化模式。
