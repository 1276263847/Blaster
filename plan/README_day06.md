# Blaster 源码分析 — Day 06

> **主题**：换弹系统、武器类型、战斗状态机、比赛流程（热身→战斗→冷却）、客户端-服务器时间同步、击杀榜、中局加入、IK 手部瞄准。

---

## 📁 1. 当前目录结构

```
Source/Blaster/
├── Blaster.Build.cs
├── Blaster.h / .cpp                             # 未变
├── MyClass.h / .cpp                              # 空占位类，未变
├── Character/
│   ├── BlasterCharacter.h / .cpp                 # ★ 大幅扩展（bDisableGameplay、换弹、RotateInPlace）
│   └── BlasterAnimInstance.h / .cpp              # ★ 扩展（FABRIK/AimOffsets IK、RightHandRotation）
├── BlasterComponent/
│   └── CombatComponent.h / .cpp                  # ★ 核心改动（换弹系统、CombatState、CarriedAmmo）
├── BlasterType/
│   ├── TurningInPlace.h                          # 未变
│   └── CombatState.h                             # ★ 全新（ECombatState 枚举）
├── Weapon/
│   ├── Weapon.h / .cpp                           # ★ 扩展（WeaponType、AddAmmo、EquipSound、GetAmmo/MagCapacity）
│   ├── WeaponTypes.h                             # ★ 全新（EWeaponType 枚举 + TRACE_LENGTH/CUSTOM_DEPTH 宏）
│   ├── ProjectileWeapon.h / .cpp                 # 未变
│   ├── Projectile.h / .cpp                       # 未变
│   ├── ProjectileBullet.h / .cpp                 # 未变
│   ├── ProjectileRocket.h / .cpp                 # ★ 全新（火箭弹空壳子类）
│   └── Casing.h / .cpp                           # 未变
├── PlayerController/
│   └── BlasterPlayerController.h / .cpp          # ★ 大幅扩展（时间同步、比赛状态、PollInit、HUD倒计时）
├── PlayerState/
│   └── BlasterPlayerState.h / .cpp               # 小幅改动（OnRep_Score 改为 override）
├── Interfaces/
│   └── InteractWithCrosshairsInterface.h/.cpp    # 未变
├── GameMode/
│   ├── LobbyGameMode.h / .cpp                    # 未变
│   └── BlasterGameMode.h / .cpp                  # ★ 大幅扩展（比赛状态机、Tick 倒计时、OnMatchStateSet）
├── GameState/                                    # ★ 新增目录
│   └── BlasterGameState.h / .cpp                 # ★ 全新（TopScoringPlayers 排行榜）
└── HUD/
    ├── OverHeadWidget.h / .cpp                   # 未变
    ├── BlasterHUD.h / .cpp                       # ★ 扩展（Announcement 公告板）
    ├── CharacterOverlay.h / .cpp                 # 未变
    └── Announcement.h / .cpp                     # ★ 全新（热身/冷却公告 Widget）
```

> ★ = Day06 新增或大幅改动（共 22 个涉及文件，其中 5 个全新文件）

---

## 🔍 2. 相比 Day05 的变化总览

| 模块 | Day05 状态 | Day06 状态 |
|------|-----------|-----------|
| 换弹系统 | 不存在 | Reload + ServerReload + AmountToReload + CarriedAmmo |
| 武器类型枚举 | 不存在 | EWeaponType（7 种武器 + MAX） |
| 战斗状态机 | 不存在 | ECombatState + OnRep_CombatState + 状态门控 |
| 比赛状态机 | 无 Tick | WaitingToStart → InProgress → Cooldown → Restart |
| 比赛倒计时 | 不存在 | WarmupTime/MatchTime/CooldownTime + HUD 显示 MM:SS |
| 客户端时间同步 | 不存在 | ServerRequestServerTime → ClientServerDelta |
| 中局加入 | 不存在 | ServerCheckMatchState → ClientJoinMidgame |
| 公告板 Widget | 不存在 | UAnnouncement（热身倒计时 + 获胜者公告） |
| 冷却阶段 + 胜者榜 | 不存在 | HandleCooldown + TopScoringPlayers |
| 击杀榜 GameState | 不存在 | BlasterGameState + UpdateToScore |
| 全局禁用输入 | 不存在 | bDisableGameplay（Replicated）— 死亡/冷却时锁定 |
| IK 手部瞄准 | 不存在 | RightHandRotation + FindLookAtRotation + FABRIK 门控 |
| Bug 修复 | CanFire() 空函数体（UB） | ✅ 有真实实现 |
| Bug 修复 | bCanFire 永远不恢复 true | ✅ FireTimerFinished 设回 true |
| Bug 修复 | MulticastFire 无状态检查 | ✅ 检查 CombatState == ECS_Unoccupied |
| 弹药耗尽自动换弹 | 不存在 | ✅ FireTimerFinished → Reload() |
| 拾取空武器自动换弹 | 不存在 | ✅ EquipWeapon → if IsEmpty → Reload() |

---

## 🆕 3. 全新文件详解

### 3.1 WeaponTypes.h — 武器类型枚举

```cpp
UENUM(BlueprintType)
enum class EWeaponType : uint8 {
    EWT_AssaultRifle    UMETA(DisplayName = "Assault Rifle"),
    EWT_RocketLauncher  UMETA(DisplayName = "Rocket Launcher"),
    EWT_Pistol          UMETA(DisplayName = "Pistol"),
    EWT_SMG             UMETA(DisplayName = "Submachine Gun"),
    EWT_Shotgun         UMETA(DisplayName = "Shotgun"),
    EWT_Sniper          UMETA(DisplayName = "Sniper Rifle"),
    EWT_GrenadeLauncher UMETA(DisplayName = "Grenade Launcher"),
    EMT_MAX             UMETA(DisplayName = "DefaultMax")
};
```

同时搬入了原本散落在 CombatComponent 中的宏：
```cpp
#define TRACE_LENGTH 80000.f
#define CUSTOM_DEPTH_PURPLE 250
#define CUSTOM_DEPTH_BLUE 251
#define CUSTOM_DEPTH_TAN 252
```

> 📐 `EWeaponType` 是 Day06 多个系统的枢纽：换弹蒙太奇 SectionName 映射、CarriedAmmoMap 的键、`EquipWeapon` 时按类型获取携带弹药量。所有武器子类在蓝图中设置此枚举值。

---

### 3.2 CombatState.h — 战斗状态枚举

```cpp
UENUM(BlueprintType)
enum class ECombatState : uint8 {
    ECS_Unoccupied       UMETA(DisplayName = "Unoccupied"),
    ECS_Reloading        UMETA(DisplayName = "Reloading"),
    ECS_ThrowingGrenade  UMETA(DisplayName = "Throwing Grenade"),
    ECS_SwappingWeapons  UMETA(DisplayName = "Swapping Weapons"),
    ECS_MAX              UMETA(DisplayName = "Default Max"),
};
```

**状态机流转（Day06 已实现）**：

```
ECS_Unoccupied ──[Reload()]──▶ ECS_Reloading ──[FinishReloading()]──▶ ECS_Unoccupied
     ▲                                                                     │
     └────────────────────[自动射击循环]────────────────────────────────────┘
```

**各状态门控**：

| 状态 | 允许开火 (`CanFire`) | 允许 MulticastFire | FABRIK | AimOffsets |
|------|---------------------|---------------------|--------|------------|
| `ECS_Unoccupied` | ✅（条件满足时） | ✅ | ✅ | ✅ |
| `ECS_Reloading` | ❌ | ❌ | ❌ | ❌ |
| `ECS_ThrowingGrenade` | 🔒 预留 | 🔒 预留 | — | — |
| `ECS_SwappingWeapons` | 🔒 预留 | 🔒 预留 | — | — |

---

### 3.3 Announcement — 公告板 Widget

**继承链**：`UUserWidget` → `UAnnouncement`

```cpp
UCLASS()
class UAnnouncement : public UUserWidget
{
    UPROPERTY(meta = (BindWidget)) UTextBlock* WarmupTime;      // "00:10" 倒计时
    UPROPERTY(meta = (BindWidget)) UTextBlock* AnnouncementText; // "New Match Starts In:"
    UPROPERTY(meta = (BindWidget)) UTextBlock* InfoText;         // "Winner: PlayerName"
};
```

**生命周期**：
- 创建：`ClientJoinMidgame` 中当 `MatchState == WaitingToStart` → `BlasterHUD::AddAnnouncement()`
- 隐藏：`HandleMatchHasStarted()` → `SetVisibility(Hidden)`
- 重新显示：`HandleCooldown()` → 显示获胜者信息
- 移除：`HandleMatchHasStarted()` 不移除（仅隐藏），后续 `HandleCooldown` 重新可见

---

### 3.4 BlasterGameState — 游戏状态（击杀榜）

**继承链**：`AGameStateBase` → `AGameState` → `ABlasterGameState`

```cpp
UPROPERTY(Replicated)
TArray<ABlasterPlayerState*> TopScoringPlayers;  // 当前最高分玩家列表

float TopScore = 0.f;  // 当前最高分（不复制，各端独立维护）
```

**`UpdateToScore()`** 算法：

```
UpdateToScore(ScoringPlayer)
├─ 如果 TopScoringPlayers 为空（第一个得分的玩家）:
│      TopScoringPlayers.Add(ScoringPlayer), TopScore = GetScore()
├─ 如果 ScoringPlayer->GetScore() == TopScore:
│      TopScoringPlayers.AddUnique(ScoringPlayer)          // 平局，加入列表
└─ 如果 ScoringPlayer->GetScore() > TopScore:
       TopScoringPlayers.Empty()                           // 清空旧榜
       TopScoringPlayers.AddUnique(ScoringPlayer)          // 新榜首
       TopScore = ScoringPlayer->GetScore()
```

调用链：`PlayerElimated → GameState->UpdateToScore(AttackerPlayerState)`

> 💡 冷却阶段显示获胜者时，通过 `BlasterGameState->TopScoringPlayers` 获取所有并列最高分玩家。

---

### 3.5 ProjectileRocket — 火箭弹占位

**继承链**：`AActor` → `AProjectile` → `AProjectileRocket`

```cpp
UCLASS()
class AProjectileRocket : public AProjectile
{
    GENERATED_BODY()
    // 空壳，等待后续实现（火箭飞行/爆炸逻辑）
};
```

> 💡 与 `ProjectileBullet` 同为 `AProjectile` 的子类，但 `.cpp` 为空，仅用于蓝图继承。

---

## 🔄 4. 改动文件详解

---

### 4.1 CombatComponent — 战斗组件（换弹系统 + 状态机，Day06 核心）

#### 4.1.1 新增成员一览

| 变量/方法 | 类型 | 网络 | 说明 |
|-----------|------|------|------|
| `CarriedAmmo` | `int32` | 🔴 ReplicatedUsing=OnRep_CarriedAmmo (COND_OwnerOnly) | 当前持有武器类型的携带弹药 |
| `CarriedAmmoMap` | `TMap<EWeaponType, int32>` | 否（server-only） | 按武器类型存储携带弹药量 |
| `StartingARCarriedAmmo` | `int32` (EditAnywhere) | 否 | AR 初始携带弹药，默认 30 |
| `CombatState` | `ECombatState` | 🔴 ReplicatedUsing=OnRep_CombatState | 当前战斗状态，默认 ECS_Unoccupied |
| `Reload()` | `void` | — | 触发换弹（本地调用 → ServerReload RPC） |
| `FinishReloading()` | `void` (BlueprintCallable) | — | 换弹动画完成回调（AnimNotify 调用） |
| `ServerReload()` | Server RPC | Client→Server | 服务器执行换弹逻辑 |
| `HandleReload()` | `void` | — | 播放换弹蒙太奇 |
| `AmountToReload()` | `int32` | — | 计算本次应装填弹药数 |
| `OnRep_CarriedAmmo()` | `UFUNCTION` | — | 携带弹药复制回调 |
| `OnRep_CombatState()` | `UFUNCTION` | — | 战斗状态复制回调 |
| `InitializeCarriedAmmo()` | `void` | — | 初始化弹药 Map（仅 AR 30 发） |
| `UpdateAmmoValues()` | `void` | — | 刷新弹药值 |

#### 4.1.2 换弹流程

```
[按下 R]
ReloadButtonPressed
  └─ Combat->Reload()
        ├─ 条件检查: CarriedAmmo > 0 && CombatState != ECS_Reloading
        └─ ServerReload() ──────────────────────────────────────────────────── RPC → Server
              ├─ ReloadAmount = AmountToReload()
              │     └─ RoomInMag = MagCapacity - GetAmmo()
              │     └─ AmountCarried = CarriedAmmoMap[WeaponType]
              │     └─ Least = Min(RoomInMag, AmountCarried)
              │     └─ return Clamp(RoomInMag, 0, Least)
              │
              ├─ CarriedAmmoMap[WeaponType] -= ReloadAmount
              ├─ CarriedAmmo = CarriedAmmoMap[WeaponType]     // 触发 OnRep_CarriedAmmo → HUD 更新
              ├─ SetHUDCarriedAmmo(CarriedAmmo)                // 服务器本地更新 HUD
              ├─ EquippedWeapon->AddAmmo(-ReloadAmount)
              │     └─ Ammo = Clamp(Ammo + AmmoToAdd, 0, MagCapacity)
              │     └─ SetHUDAmmo()                            // 更新弹药 HUD
              │
              ├─ CombatState = ECS_Reloading                  // 触发 OnRep_CombatState
              │     └─ [客户端] HandleReload() → PlayReloadMontage()
              └─ HandleReload()                               // 服务器本地播放动画
                    └─ Character->PlayReloadMontage()
                          └─ 按 EWeaponType 选择 SectionName:
                                AssaultRifle → "Rifle"
                                RocketLauncher → "RocketLauncher"
                                Pistol/SMG → "Pistol"
                                Shotgun → "Shotgun"
                                Sniper → "SniperRifle"
                                GrenadeLauncher → "GrenadeLauncher"


[换弹动画结束 → AnimNotify 调用 FinishReloading()]
FinishReloading()
  ├─ if HasAuthority():
  │     CombatState = ECS_Unoccupied     // 触发 OnRep_CombatState
  │     UpdateAmmoValues()               // 二次确认弹药（防御性）
  └─ if bFireButtonPressed:
        Fire()                           // 换弹期间按住开火 → 自动续射
```

#### 4.1.3 AmountToReload — 弹药计算核心

```cpp
int32 UCombatComponent::AmountToReload()
{
    int32 RoomInMag = EquippedWeapon->GetMagCapacity() - EquippedWeapon->GetAmmo();
    if (CarriedAmmoMap.Contains(EquippedWeapon->GetWeaponType())) {
        int32 AmountCarried = CarriedAmmoMap[EquippedWeapon->GetWeaponType()];
        int32 Least = FMath::Min(RoomInMag, AmountCarried);
        return FMath::Clamp(RoomInMag, 0, Least);
    }
    return 0;
}
```

```
例: MagCapacity=30, Ammo=5, CarriedAmmo[AR]=30
    → RoomInMag = 30-5 = 25
    → AmountCarried = 30
    → Least = Min(25, 30) = 25
    → 装填 25 发 → Ammo = 5+25 = 30, CarriedAmmo = 30-25 = 5
```

> 📐 `Clamp(RoomInMag, 0, Least)` 确保返回值在 [0, Least] 范围且不超过 RoomInMag。当 `AmountCarried < RoomInMag`（携带弹药不够装满弹匣）时，只装填携带量。

#### 4.1.4 OnRep_CombatState — 状态复制驱动

```cpp
void UCombatComponent::OnRep_CombatState()
{
    switch (CombatState)
    {
    case ECombatState::ECS_Reloading:
        HandleReload();           // 播放换弹蒙太奇
        break;
    case ECombatState::ECS_Unoccupied:
        if (bFireButtonPressed)   // 换弹完成时如果按住开火 → 自动续射
            Fire();
        break;
    }
}
```

> 📐 `OnRep_CombatState` 在**所有客户端**触发（非 OwnerOnly）。当服务器设置 `CombatState = ECS_Reloading` 时，所有客户端播放换弹动画。当换弹结束设回 `ECS_Unoccupied`，自动续射。

#### 4.1.5 初始化弹药

```cpp
void UCombatComponent::InitializeCarriedAmmo()
{
    CarriedAmmoMap.Emplace(EWeaponType::EWT_AssaultRifle, StartingARCarriedAmmo);  // 30
    // 其他武器类型的初始弹药尚未配置（注释中）
}
```

> ⚠️ 目前只有 AR 的携带弹药被初始化。其他武器类型（Pistol、SMG、Shotgun 等）在 `CarriedAmmoMap` 中不存在，`AmountToReload()` 中的 `Contains` 检查会返回 0。

#### 4.1.6 EquipWeapon 增强

```
EquipWeapon (Day06 新增步骤)
├─ ... (Day05 原有流程: Dropped 旧武器、挂载、SetOwner) ...
├─ if CarriedAmmoMap.Contains(WeaponType):
│      CarriedAmmo = CarriedAmmoMap[WeaponType]    // 切换到该武器类型的携带弹药
├─ Controller->SetHUDCarriedAmmo(CarriedAmmo)      // ★ 新增：更新 HUD 携带弹药
├─ if EquippedWeapon->EquipSound:                   // ★ 新增：播放装备音效
│      PlaySoundAtLocation(EquipSound, ...)
└─ if EquippedWeapon->IsEmpty():                   // ★ 新增：拾起空武器自动换弹
       Reload()
```

#### 4.1.7 Bug 修复汇总

| Bug (Day05) | Day06 状态 |
|-------------|-----------|
| `CanFire()` 空函数体，UB | ✅ 真实实现：`!IsEmpty() && bCanFire && CombatState == ECS_Unoccupied` |
| `bCanFire` 在 `FireTimerFinished` 从未设回 true | ✅ 第 490 行：`bCanFire = true;` |
| `MulticastFire` 无状态检查 | ✅ 增加 `CombatState == ECombatState::ECS_Unoccupied` 门控 |
| 弹药耗尽不自停 | ✅ `FireTimerFinished` 末尾 `if IsEmpty() → Reload()` |
| `CrosshairAimFactor` 插值目标 bug | ⚠️ 仍存在：第 419 行插值到 `CrosshairInAirFactor` 而非 `0.f`（应为 `0.f`） |

---

### 4.2 BlasterCharacter — 角色（bDisableGameplay + 换弹 + IK）

#### 4.2.1 bDisableGameplay — 全局输入禁用

```cpp
UPROPERTY(Replicated)
bool bDisableGameplay = false;
```

**设置时机**：
- `MulticastElim()` → `bDisableGameplay = true`（死亡时禁用）
- `HandleCooldown()` → `BlasterCharacter->bDisableGameplay = true`（冷却时禁用）

**门控位置**（所有输入函数开头检查）：
- `MoveForward()` / `MoveRight()` / `Turn()` / `LookUp()` 等移动
- `EquipButtonPressed()` / `CrouchButtonPressed()` / `ReloadButtonPressed()`
- `AimButtonPressed()` / `AimButtonReleased()`
- `FireButtonPressed()` / `FireButtonReleased()`
- `Jump()`
- `RotateInPlace()` — 新增方法

> 📐 Day05 用 `DisableInput(PlayerController)` 禁用输入。Day06 改为 `bDisableGameplay` 标志 + `Replicated`，确保**所有客户端**（不仅是控制端）的角色副本也禁用输入。`MulticastElim` 中不再调用 `DisableInput`，改为 `bDisableGameplay = true` + `Combat->FireButtonPressed(false)` 强制松开扳机。

#### 4.2.2 RotateInPlace — 提取的转身方法

```cpp
void ABlasterCharacter::RotateInPlace(float DeltaTime)
{
    if (bDisableGameplay) {                            // ★ 新增：禁用时重置
        bUseControllerRotationYaw = false;
        TurningInPlace = ETIP_NotTurning;
        return;
    }
    if (GetLocalRole() > ROLE_SimulatedProxy && IsLocallyControlled())
        AimOffset(DeltaTime);                          // 本地：完整 AimOffset
    else {
        TimeSinceLastMovementReplication += DeltaTime;
        if (TimeSinceLastMovementReplication > 0.25f)
            OnRep_ReplicatedMovement();                // 代理：SimProxiesTurn
        CalculateAO_Pitch();
    }
}
```

> 💡 将 Tick 中的转身逻辑提取为独立函数，方便动画蓝图通过事件图表调用（而非每帧 Tick）。

#### 4.2.3 PlayReloadMontage — 按武器类型选择动画段

```cpp
void ABlasterCharacter::PlayReloadMontage()
{
    // 播放 ReloadMontage，按 EquippedWeapon->GetWeaponType() 选择 SectionName:
    //   AssaultRifle → "Rifle"
    //   RocketLauncher → "RocketLauncher"
    //   Pistol / SMG → "Pistol"
    //   Shotgun → "Shotgun"
    //   Sniper → "SniperRifle"
    //   GrenadeLauncher → "GrenadeLauncher"
    AnimInstance->Montage_JumpToSection(SectionName, ReloadMontage);
}
```

> 📐 一个蒙太奇资产 `ReloadMontage` 内含多个 Section，每个 Section 对应一种武器的换弹动画。`Montage_JumpToSection` 跳转到匹配的 Section。

#### 4.2.4 PlayHitReactMontage 修正

```cpp
// Day05：仅播放蒙太奇
AnimInstance->Montage_Play(HitReactMontage);

// Day06：播放 + 跳转到 "From Front" Section
AnimInstance->Montage_Play(HitReactMontage);
AnimInstance->Montage_JumpToSection(FName("From Front"), HitReactMontage);
```

#### 4.2.5 MulticastElim 变更

Day06 新增：
- `bDisableGameplay = true;` — 全局禁用
- `Combat->FireButtonPressed(false);` — 强制松开开火键
- 注释掉 `DisableInput` 调用（由 bDisableGameplay 替代）
- 注释掉 EnhancedInput 失活代码

#### 4.2.6 Destroyed 增强

```cpp
void ABlasterCharacter::Destroyed()
{
    Super::Destroyed();
    if (ElimBotEffectComponent)
        ElimBotEffectComponent->DestroyComponent();

    // ★ Day06 新增：比赛未进行中时销毁武器装备
    ABlasterGameMode* BlasterGameMode = Cast<ABlasterGameMode>(UGameplayStatics::GetGameMode(this));
    bool bMatchNotInProgress = BlasterGameMode && BlasterGameMode->GetMatchState() != MatchState::InProgress;
    if (Combat && Combat->EquippedWeapon && bMatchNotInProgress)
        Combat->EquippedWeapon->Destroy();
}
```

> 📐 比赛进行中死亡 → 武器掉落保留在场景。比赛外（冷却/离开）→ 武器直接销毁，防止遗留。

---

### 4.3 Weapon — 武器（WeaponType + AddAmmo + EquipSound）

#### 新增成员

| 变量/方法 | 说明 |
|-----------|------|
| `EWeaponType WeaponType` | EditAnywhere，蓝图中设置武器类型 |
| `USoundCue* EquipSound` | EditAnywhere，装备音效 |
| `AddAmmo(int32 AmmoToAdd)` | 增加弹药（换弹时调用），Clamp 到 [0, MagCapacity] |
| `GetWeaponType()` | FORCEINLINE 访问器 |
| `GetAmmo()` | FORCEINLINE 访问器 |
| `GetMagCapacity()` | FORCEINLINE 访问器 |

#### AddAmmo

```cpp
void AWeapon::AddAmmo(int32 AmmoToAdd)
{
    Ammo = FMath::Clamp(Ammo + AmmoToAdd, 0, MagCapacity);
    SetHUDAmmo();  // 更新 HUD 弹药显示
}
```

> ⚠️ `Ammo` 仍然**未注册网络复制**。`AddAmmo` 在 `ServerReload` RPC 中调用 → 只在服务器执行，客户端通过 `OnRep_Ammo()`（空函数，从未触发）不同步。但弹药 HUD 通过 `SetHUDAmmo()` 手动更新，依赖 Owner 复制后的 `SetHUDAmmo()` 调用。

---

### 4.4 BlasterAnimInstance — IK 手部瞄准 + 状态门控

#### 4.4.1 新增成员

```cpp
UPROPERTY(BlueprintReadOnly)
bool bUseFABRIK;          // 非换弹时启用 FABRIK IK

UPROPERTY(BlueprintReadOnly)
bool bUseAimOffsets;      // 非换弹且非禁用游戏时启用 AimOffsets

UPROPERTY(BlueprintReadOnly)
bool bTransformRightHand;  // 预留
```

#### 4.4.2 IK 右手瞄准

```cpp
// NativeUpdateAnimation 中新增
if (bWeaponEquipped && EquippedWeapon && ...)
{
    // 左手 IK：从武器 LeftHandSocket 获取世界变换 → 转换到骨骼空间
    LeftHandTransform = EquippedWeapon->GetWeaponMesh()
        ->GetSocketTransform(FName("LeftHandSocket"), RTS_World);
    // TransformToBoneSpace: 从世界空间 → hand_r 骨骼局部空间
    BlasterCharacter->GetMesh()->TransformToBoneSpace(
        FName("hand_r"), LeftHandTransform.GetLocation(),
        FRotator::ZeroRotator, OutPosition, OutRotation);
    LeftHandTransform.SetLocation(OutPosition);
    LeftHandTransform.SetRotation(FQuat(OutRotation));

    // 右手瞄准旋转：右手 → 目标点
    if (BlasterCharacter->IsLocallyControlled())
    {
        FTransform RH = BlasterCharacter->GetMesh()->GetSocketTransform(FName("hand_r"), RTS_World);
        RightHandRotation = UKismetMathLibrary::FindLookAtRotation(RH.GetLocation(), BlasterCharacter->GetHitTarget());
    }
}
```

#### 4.4.3 状态门控

```cpp
bUseFABRIK = BlasterCharacter->GetCombatState() != ECombatState::ECS_Reloading;
bUseAimOffsets = BlasterCharacter->GetCombatState() != ECombatState::ECS_Reloading
                 && !BlasterCharacter->GetDisableGameplay();
```

> 📐 换弹时 IK 关闭 → 手部跟随换弹动画。死亡/冷却（bDisableGameplay=true）时 AimOffsets 也关闭 → 避免死亡后瞄准偏移。

---

### 4.5 BlasterGameMode — 比赛状态机

#### 4.5.1 比赛状态扩展

```cpp
namespace MatchState {
    extern BLASTER_API const FName Cooldown;  // UE 内置只有 WaitingToStart/InProgress/WaitingPostMatch
}
```

**完整状态流转**：

```
WaitingToStart ──[倒计时结束]──▶ InProgress ──[比赛时间到]──▶ Cooldown ──[冷却结束]──▶ RestartGame()
     │                              │                          │
     │ 热身 10s                     │ 战斗 120s                 │ 冷却 10s
     │ 显示 Announcement            │ 显示 CharacterOverlay    │ 显示 Announcement + 获胜者
     │                              │ 显示 MatchCountdown      │
```

#### 4.5.2 Tick 倒计时逻辑

```cpp
void ABlasterGameMode::Tick(float DeltaTime)
{
    if (MatchState == MatchState::WaitingToStart)
    {
        CountdownTime = WarmupTime - GetWorld()->GetTimeSeconds();  // 从 10 倒数
        if (CountdownTime <= 0.f) StartMatch();
    }
    else if (MatchState == MatchState::InProgress)
    {
        CountdownTime = WarmupTime + MatchTime - (GetWorld()->GetTimeSeconds() - LevelStartingTime);
        if (CountdownTime <= 0.f) SetMatchState(MatchState::Cooldown);
    }
    if (MatchState == MatchState::Cooldown)
    {
        CountdownTime = CooldownTime + WarmupTime + MatchTime - (GetWorld()->GetTimeSeconds() - LevelStartingTime);
        if (CountdownTime <= 0.f) RestartGame();
    }
}
```

构造：`bDelayedStart = true;` — 使用 UE 内置延迟启动机制。
`BeginPlay`：`LevelStartingTime = GetWorld()->GetTimeSeconds();`

#### 4.5.3 OnMatchStateSet

```cpp
void ABlasterGameMode::OnMatchStateSet()
{
    Super::OnMatchStateSet();
    for (所有 PlayerController)
    {
        BlasterPlayer->OnMatchStateSet(MatchState);
        if (MatchState == WaitingToStart)
            BlasterPlayer->SetHUDMatchCountdown(WarmupTime);    // 热身倒计时
        else if (MatchState == InProgress)
            BlasterPlayer->SetHUDMatchCountdown(0.f);           // 清除倒计时
    }
}
```

#### 4.5.4 PlayerElimated 增强

```cpp
// Day05：UpdateToScore 被注释
// Day06：已启用
ABlasterGameState* BlasterGameState = GetGameState<ABlasterGameState>();
if (BlasterGameState)
    BlasterGameState->UpdateToScore(AttackerPlayerState);

// Elim 调用仍被注释
// ElimmedCharacter->Elim(false);
// 注意：参数从无参变为 Elim(false)，暗示未来可能有不丢弃武器的"软淘汰"
```

---

### 4.6 BlasterPlayerController — 控制器（时间同步 + 比赛管理）

#### 4.6.1 时间同步系统

**目标**：让所有客户端显示与服务器一致的倒计时。

```
[客户端]                          [服务器]
ReceivedPlayer()
  └─ ServerRequestServerTime(T_client)
       ─────────────────────────────▶  ServerRequestServerTime_Implementation(T_client)
                                          ServerTimeOfReceipt = GetWorld()->GetTimeSeconds()
       ◀─────────────────────────────  ClientReportServerTime(T_client, ServerTimeOfReceipt)

ClientReportServerTime_Implementation:
  RoundTripTime = GetWorld()->GetTimeSeconds() - TimeOfClientRequest
  SingleTripTime = RoundTripTime * 0.5f
  CurrentServerTime = TimeServerReceivedClientRequest + SingleTripTime
  ClientServerDelta = CurrentServerTime - GetWorld()->GetTimeSeconds()
```

**GetServerTime()**：
```cpp
float ABlasterPlayerController::GetServerTime()
{
    if (HasAuthority()) return GetWorld()->GetTimeSeconds();
    return GetWorld()->GetTimeSeconds() + ClientServerDelta;  // 客户端时间 + 偏移 = 服务器时间
}
```

**定期重同步**：
```cpp
void CheckTimeSync(float DeltaTime)
{
    TimeSyncRunningTime += DeltaTime;
    if (IsLocalController() && TimeSyncRunningTime >= TimeSyncFrequency)  // 每 5s 同步一次
    {
        ServerRequestServerTime(GetWorld()->GetTimeSeconds());
        TimeSyncRunningTime = 0.f;
    }
}
```

#### 4.6.2 中局加入

```
ServerCheckMatchState()  ←── 在 BeginPlay 中调用
  └─ 获取 GameMode 的 WarmupTime/MatchTime/CooldownTime/LevelStartingTime/MatchState
  └─ ClientJoinMidgame(State, Warmup, Match, Cooldown, StartingTime)  ←── Client RPC

ClientJoinMidgame_Implementation:
  └─ 接收比赛参数
  └─ OnMatchStateSet(MatchState)
  └─ if WaitingToStart: BlasterHUD->AddAnnouncement()
```

> 📐 中局加入的玩家通过 `ClientJoinMidgame` 获取当前比赛状态和时间参数，确保倒计时显示一致。

#### 4.6.3 MatchState 复制

```cpp
UPROPERTY(ReplicatedUsing = OnRep_MatchState)
FName MatchState;

void OnRep_MatchState()
{
    if (MatchState == InProgress) HandleMatchHasStarted();
    if (MatchState == Cooldown) HandleCooldown();
}
```

**MatchState 的两条同步路径**：
1. `GameMode::OnMatchStateSet()` → 遍历 PlayerController → `OnMatchStateSet(MatchState)` → 服务器本地
2. `BlasterGameMode` (AGameMode 父类) 自动复制 `MatchState` → `OnRep_MatchState` → 客户端

#### 4.6.4 HandleMatchHasStarted / HandleCooldown

```
HandleMatchHasStarted():
  BlasterHUD->AddCharacterOverlay()            // 添加战斗 HUD
  BlasterHUD->Announcement->SetVisibility(Hidden)  // 隐藏公告板

HandleCooldown():
  BlasterHUD->CharacterOverlay->RemoveFromParent()  // 移除战斗 HUD
  if (Announcement):
      SetVisibility(Visible)
      AnnouncementText = "New Match Starts In:"
      InfoText = 从 BlasterGameState->TopScoringPlayers 构建获胜者文本
  if (BlasterCharacter):
      BlasterCharacter->bDisableGameplay = true       // 禁用输入
      BlasterCharacter->GetCombat()->FireButtonPressed(false)  // 松开开火
```

#### 4.6.5 SetHUDTime — 倒计时 HUD 更新

```cpp
void ABlasterPlayerController::SetHUDTime()
{
    // 按 MatchState 计算剩余时间
    float TimeLeft = ...;  // 公式同 BlasterGameMode::Tick

    uint32 SecondsLeft = FMath::CeilToInt(TimeLeft);

    if (HasAuthority()) {
        // 服务器直接用 GameMode 的 CountdownTime（更准确）
        SecondsLeft = FMath::CeilToInt(BlasterGameMode->GetCountdownTime() + LevelStartingTime);
    }

    if (CountdownInt != SecondsLeft) {  // 只在秒数变化时更新（减少 UI 刷新）
        if (WaitingToStart || Cooldown)
            SetHUDAnnouncementCountdown(TimeLeft);   // MM:SS 格式
        if (InProgress)
            SetHUDMatchCountdown(TimeLeft);
    }
    CountdownInt = SecondsLeft;
}
```

#### 4.6.6 PollInit — 延迟初始化

```cpp
void ABlasterPlayerController::PollInit()
{
    if (CharacterOverlay == nullptr) {
        if (BlasterHUD && BlasterHUD->CharacterOverlay) {
            CharacterOverlay = BlasterHUD->CharacterOverlay;
            if (CharacterOverlay) {
                // 应用所有积攒的延迟初始化值
                if (bInitializeHealth) SetHUDHealth(HUDHealth, HUDMaxHealth);
                if (bInitializeScore) SetHUDScore(HUDScore);
                if (bInitializeDefeats) SetHUDDefeats(HUDDefeats);
            }
        }
    }
}
```

> 📐 当 `SetHUDHealth/Score/Defeats` 在 `CharacterOverlay` 创建之前被调用时，值被缓存。`PollInit` 在 Tick 中每帧检查，一旦 `CharacterOverlay` 可用就立即应用缓存值。这是 UE 多人游戏中处理"Widget 尚未创建但数据已到达"的标准模式。

#### 4.6.7 已知问题

- `SetHUDScore` 的 else 分支错误地设置了 `bInitializeDefeats = true`（应为 `bInitializeScore`）
- `SetHUDDefeats` 的 else 分支错误地设置了 `bInitializeScore = true`（应为 `bInitializeDefeats`）
- 这导致 `PollInit` 中 Score/Defeats 的延迟初始化逻辑交叉错位

---

### 4.7 BlasterHUD — HUD 公告板

```cpp
// 新增
UPROPERTY(EditAnywhere, Category = "Announcements")
TSubclassOf<UUserWidget> AnnouncementClass;

UPROPERTY()
class UAnnouncement* Announcement;

void AddAnnouncement();
```

```cpp
void ABlasterHUD::AddAnnouncement()
{
    APlayerController* PlayerController = GetOwningPlayerController();
    if (PlayerController && AnnouncementClass) {
        Announcement = CreateWidget<UAnnouncement>(PlayerController, AnnouncementClass);
        if (Announcement)
            Announcement->AddToViewport();
    }
}
```

**创建时机变更**：
- Day05: `BlasterHUD::BeginPlay()` → `AddCharacterOverlay()` — HUD 一创建就添加战斗 UI
- Day06: `HandleMatchHasStarted()` → `AddCharacterOverlay()` — 比赛开始才添加战斗 UI
- Day06: `ClientJoinMidgame` → `AddAnnouncement()` — 热身阶段或中局加入时添加公告板

> 📐 现在 `BlasterHUD::BeginPlay()` 仍调用 `AddCharacterOverlay()`（第 12 行），但 `HandleMatchHasStarted()` 也调用 `AddCharacterOverlay()`，存在**重复创建风险**。

---

## 🏗️ 5. 架构关系图

### 5.1 比赛生命周期

```
                         LevelStartingTime
                              │
    ┌─────────────────────────▼──────────────────────────────────────────┐
    │                     WaitingToStart (10s)                            │
    │  GameMode::Tick → CountdownTime = WarmupTime - GetTimeSeconds()     │
    │  PC::SetHUDTime → SetHUDAnnouncementCountdown("00:10"→"00:00")     │
    │  HUD: Announcement 可见                                             │
    │  倒计时归零 → StartMatch()                                          │
    └─────────────────────────┬──────────────────────────────────────────┘
                              │ OnMatchStateSet(InProgress)
                              ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                     InProgress (120s)                                │
    │  GameMode::Tick → CountdownTime = 130 - (GetTimeSeconds() - LvStart)│
    │  PC::HandleMatchHasStarted()                                        │
    │    ├─ AddCharacterOverlay()                                         │
    │    └─ Announcement->SetVisibility(Hidden)                            │
    │  PC::SetHUDTime → SetHUDMatchCountdown("02:00"→"00:00")            │
    │  倒计时归零 → SetMatchState(Cooldown)                                │
    └─────────────────────────┬──────────────────────────────────────────┘
                              │ OnMatchStateSet(Cooldown)
                              ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                     Cooldown (10s)                                   │
    │  GameMode::Tick → CountdownTime = 140 - (GetTimeSeconds() - LvStart)│
    │  PC::HandleCooldown()                                               │
    │    ├─ CharacterOverlay->RemoveFromParent()                          │
    │    ├─ Announcement 重新可见                                          │
    │    ├─ InfoText = "Winner: PlayerName" (从 TopScoringPlayers)        │
    │    └─ BlasterCharacter->bDisableGameplay = true                     │
    │  倒计时归零 → RestartGame()                                         │
    └─────────────────────────────────────────────────────────────────────┘
```

### 5.2 换弹系统完整流程

```
┌─ 触发方式 ─────────────────────────────────────────────────────────────┐
│ 1. 玩家按 R → ReloadButtonPressed → Combat->Reload()                    │
│ 2. 拾取武器时空弹药 → EquipWeapon → if IsEmpty → Reload()               │
│ 3. 弹匣打空 → FireTimerFinished → if IsEmpty → Reload()                 │
└─────────────────────────────────────────────────────────────────────────┘

Reload()
  ├─ 条件: CarriedAmmo > 0 && CombatState != ECS_Reloading
  └─ ServerReload() ──RPC──▶ 服务器
        ├─ AmountToReload() 计算装填量
        ├─ CarriedAmmoMap[WeaponType] -= ReloadAmount
        ├─ CarriedAmmo = CarriedAmmoMap[WeaponType]  ──复制──▶ OnRep_CarriedAmmo → HUD
        ├─ Weapon->AddAmmo(-ReloadAmount)  ──▶ Ammo += ReloadAmount, SetHUDAmmo
        └─ CombatState = ECS_Reloading  ──复制──▶ OnRep_CombatState → HandleReload
                                                          └─ PlayReloadMontage
                                                                └─ Montage_JumpToSection(武器类型)

动画结束 → AnimNotify: FinishReloading()
  ├─ HasAuthority:
  │     CombatState = ECS_Unoccupied
  │     UpdateAmmoValues()
  └─ if bFireButtonPressed: Fire()  // 自动续射
```

### 5.3 时间同步架构

```
[客户端 A]                              [服务器]                           [客户端 B]

ReceivedPlayer                         GetWorld()->GetTimeSeconds()
  T_clientA ──ServerRequestServerTime──▶ ServerTimeReceived
                                        ◀──ClientReportServerTime(T_clientA, ServerTimeReceived)
  RTT = GetTimeSec() - T_clientA
  SingleTrip = RTT * 0.5
  ServerTime = ServerTimeReceived + SingleTrip
  ClientServerDelta = ServerTime - GetTimeSec()

GetServerTime():
  if HasAuthority: GetTimeSec()
  else: GetTimeSec() + ClientServerDelta

每 5s CheckTimeSync → 重新校准 ClientServerDelta
```

### 5.4 HUD 数据流（Day06 版）

```
[装备武器]                  [射击消耗]                 [换弹]                     [受击]                    [击杀]
EquipWeapon                Weapon::Fire              ServerReload              ReceiveDamage             PlayerElimated
├─ SetHUDAmmo()            └─ SpendRound()           ├─ CarriedAmmo复制         ├─ SetHUDHealth           ├─ AddToScore
├─ SetHUDCarriedAmmo                                 ├─ SetHUDCarriedAmmo      │                          ├─ AddToDefeats
├─ EquipSound                                       ├─ AddAmmo→SetHUDAmmo     │                          └─ GameState::
└─ if IsEmpty:Reload()                              └─ CombatState复制          │                             UpdateToScore
                                                                                │
                                                                                ▼
                                                                          [倒计时/比赛状态]
                                                                          GameMode::Tick
                                                                          PC::SetHUDTime
                                                                          ├─ SetHUDMatchCountdown
                                                                          └─ SetHUDAnnouncementCountdown
```

---

## 📊 6. 网络复制 / RPC 完整清单

| 变量/函数 | 类型 | 方向 | Day05 → Day06 |
|-----------|------|------|---------------|
| `OverlappingWeapon` | 变量复制 (COND_OwnerOnly) | Server→Owner | 不变 |
| `WeaponState` | 变量复制 | Server→All | 不变 |
| `EquippedWeapon` | 变量复制 | Server→All | 不变 |
| `bAiming` | 变量复制 | Server→All | 不变 |
| `Health` | 变量复制 (ReplicatedUsing) | Server→All | 不变 |
| `Defeats` | 变量复制 | Server→All | 不变 |
| **`bDisableGameplay`** | 🆕 变量复制 | Server→All | ★ |
| **`CarriedAmmo`** | 🆕 变量复制 (COND_OwnerOnly) | Server→Owner | ReplicatedUsing=OnRep_CarriedAmmo |
| **`CombatState`** | 🆕 变量复制 | Server→All | ReplicatedUsing=OnRep_CombatState |
| **`TopScoringPlayers`** | 🆕 变量复制 | Server→All | BlasterGameState |
| **`MatchState`** | 🆕 变量复制 | Server→All | BlasterPlayerController, ReplicatedUsing=OnRep_MatchState |
| `ServerEquipButtonPressed` | ServerRPC | Client→Server | 不变 |
| `ServerSetAiming` | ServerRPC | Client→Server | 不变 |
| `ServerFire` | ServerRPC | Client→Server | 不变 |
| `MulticastFire` | NetMulticast RPC | Server→All | 🆕 +CombatState=ECS_Unoccupied 门控 |
| `MulticastElim` | NetMulticast RPC | Server→All | 🆕 +bDisableGameplay + FireButtonPressed(false) |
| **`ServerReload`** | 🆕 ServerRPC | Client→Server | Reliable |
| **`ServerRequestServerTime`** | 🆕 ServerRPC | Client→Server | Reliable，时间同步 |
| **`ClientReportServerTime`** | 🆕 ClientRPC | Server→Client | Reliable，时间同步 |
| **`ServerCheckMatchState`** | 🆕 ServerRPC | Client→Server | Reliable，中局加入 |
| **`ClientJoinMidgame`** | 🆕 ClientRPC | Server→Client | Reliable，中局加入 |

---

## 📋 7. 已知问题与未完成项

| # | 位置 | 问题 | 严重程度 |
|---|------|------|----------|
| 1 | `BlasterGameMode::PlayerElimated` | `ElimmedCharacter->Elim()` 仍被注释 — 死亡消除链路未接通 | 🔴 严重 |
| 2 | `BlasterPlayerState::AddToScore/AddToDefeats` | 函数体仍为空 — 分数/败场不累加 | 🔴 严重 |
| 3 | `BlasterPlayerState::OnRep_Score/OnRep_Defeats` | 函数体仍为空 — HUD 不更新分数/败场 | 🟡 中等 |
| 4 | `BlasterPlayerController::SetHUDScore/SetHUDDefeats` | else 分支变量名交叉错误（Score 设 Defeats，Defeats 设 Score） | 🟡 中等 |
| 5 | `Weapon::Ammo` | 仍未注册网络复制，OnRep_Ammo 空函数从不触发 | 🟡 中等 |
| 6 | `BlasterHUD::BeginPlay` | 调用 `AddCharacterOverlay()` 与 `HandleMatchHasStarted()` 重复 | 🟡 中等 |
| 7 | `CombatComponent::InitializeCarriedAmmo` | 只初始化 AR 弹药，其他 6 种武器类型未配置 | 🟢 轻微 |
| 8 | `CombatComponent::SetHUDCrosshairs` | `CrosshairAimFactor` 插值目标为 `CrosshairInAirFactor` 而非 `0.f`（第 419 行） | 🟢 轻微 |
| 9 | `ProjectileBullet::OnHit` | 伤害逻辑仍全部注释 — 子弹无法造成伤害 | 🔴 严重 |
| 10 | `ProjectileRocket` | 空壳类，无火箭飞行/爆炸逻辑 | 🟢 轻微（预留） |
| 11 | `BlasterPlayerController::BeginPlay` | `ServerCheckMatchState()` 被调用了两次（第 21 行和第 30 行） | 🟢 轻微 |

---

## 🔑 8. Day06 核心技术要点

1. **战斗状态机模式**：`ECombatState` + `OnRep_CombatState` 驱动所有客户端的行为同步。`CombatState` 通过 Reliable 复制，所有客户端在 `OnRep_CombatState` 中响应状态变化（播放动画、续射等）。

2. **换弹弹药计算**：`AmountToReload()` 采用"弹匣空缺 vs 携带弹药"的最小值算法。`CarriedAmmoMap` 按武器类型分储弹药，支持多武器各自独立弹药池。

3. **比赛状态机三层时间**：`WarmupTime(10s) → MatchTime(120s) → CooldownTime(10s)`，从 `LevelStartingTime` 统一基准计算。`bDelayedStart = true` 让 UE 在等待玩家加入后再启动。

4. **客户端-服务器时间同步**：`ServerRequestServerTime` → `ClientReportServerTime` → `ClientServerDelta`。每 5 秒自动重同步。`GetServerTime()` 返回统一的时间基准供倒计时使用。

5. **中局加入同步**：`ServerCheckMatchState` + `ClientJoinMidgame` 确保后加入的玩家收到完整的比赛状态（当前阶段 + 各阶段时长 + 起始时间），倒计时与已在场玩家一致。

6. **`bDisableGameplay` 模式**：通过 Replicated 变量全局禁用角色输入，替代 `DisableInput`（仅限控制端）。死亡时（MulticastElim）和冷却时（HandleCooldown）均设置。

7. **IK 右手瞄准**：`FindLookAtRotation(hand_r, HitTarget)` 计算右手朝向目标点的旋转，驱动动画蓝图的 Transform Bone 节点，实现手部跟随准星。

8. **延迟初始化 PollInit 模式**：`BlasterPlayerController::PollInit()` 解决了 HUD Widget 创建时机晚于数据到达的竞态。各 Setter 在 Widget 不可用时缓存值，PollInit 每帧检查并应用。

9. **Bug 修复**：Day05 最严重的 `CanFire()` 空函数体（UB）已修复为真实条件检查。`bCanFire` 在 `FireTimerFinished` 中正确恢复。`MulticastFire` 增加状态门控，防止换弹时射击。
