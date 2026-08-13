# Blaster 多人射击游戏 — 代码知识总结

> 基于 UE5.5 + C++ 实现的第三人称多人 FPS,Listen Server + Steam P2P 架构。
> 本文档按代码真实执行流程组织,涵盖从启动到战斗的完整链路。

---

## 目录

- [一、项目架构总览](#一项目架构总览)
- [二、游戏启动与会话建立](#二游戏启动与会话建立)
- [三、比赛地图初始化链路](#三比赛地图初始化链路)
- [四、比赛状态机与时间同步](#四比赛状态机与时间同步)
- [五、战斗系统完整调用链](#五战斗系统完整调用链)
- [六、Server-Side Rewind (SSR)](#六server-side-rewind-ssr)
- [七、击杀完整链路](#七击杀完整链路)
- [八、网络复制策略](#八网络复制策略)
- [九、客户端预测与服务器权威](#九客户端预测与服务器权威)
- [十、已知问题](#十已知问题)

---

## 一、项目架构总览

### 技术栈

| 项目 | 说明 |
|------|------|
| 引擎 | UE5.5 |
| 语言 | C++ + Blueprint |
| 网络架构 | Listen Server + Steam P2P (AppId 480) |
| 在线子系统 | OnlineSubsystemSteam |
| 会话插件 | MultiplayerSessions (自研 GameInstanceSubsystem) |
| 输入系统 | Enhanced Input |

### 源码结构

```
Source/Blaster/
├── GameMode/          BlasterGameMode, LobbyGameMode
├── Character/         BlasterCharacter, BlasterAnimInstance
├── PlayerController/  BlasterPlayerController
├── PlayerState/       BlasterPlayerState
├── GameState/         BlasterGameState
├── BlasterComponent/  CombatComponent, BuffComponent, LagCompensationComponent
├── Weapon/            Weapon, HitScanWeapon, Shotgun, ProjectileWeapon, Projectile系列
├── Pickups/           Pickup, HealthPickup, ShieldPickup, SpeedPickup, JumpPickup, AmmoPickup, PickupSpawnPoint
├── HUD/               BlasterHUD, CharacterOverlay, Announcement, ElimAnnouncement, OverHeadWidget, ReturnToMenu
├── BlasterType/       CombatState, TurningInPlace
└── Interfaces/        InteractWithCrosshairsInterface

Plugins/MultiplayerSessions/
├── MultiplayerSessionsSubsystem  (会话创建/查找/加入/销毁)
└── Menu                           (主机/加入菜单 UI)
```

### 核心系统一览

| 系统 | 核心类 | 关键能力 |
|------|--------|---------|
| 网络会话 | MultiplayerSessionsSubsystem | Steam 会话创建/查找/加入/销毁 |
| 比赛流程 | BlasterGameMode | 热身→战斗→冷却三阶段状态机 |
| 时间同步 | BlasterPlayerController | NTP 式时间同步,5秒校准 |
| 战斗系统 | CombatComponent | 开火/换弹/瞄准/换枪/扔雷 |
| 武器系统 | Weapon + 3个子类 | HitScan/Projectile/Shotgun |
| 延迟补偿 | LagCompensationComponent | 服务器端回旋(SSR) |
| 击杀流程 | GameMode + Character + PlayerState | 伤害→计分→广播→重生 |
| 拾取系统 | Pickup + PickupSpawnPoint | 5种道具 + 随机刷新 |
| HUD | BlasterHUD + Widget | 公告板/战斗界面/准星/击杀提示 |

---

## 二、游戏启动与会话建立

### 2.1 流程图

```
[启动游戏]
    ↓
GameStartupMap → 创建 Menu Widget → MenuSetup()
    ↓
┌─ 点 Host ─────────────┐  ┌─ 点 Join ────────────────┐
│ HostButtonClicked()    │  │ JoinButtonClicked()       │
│ → CreateSession()      │  │ → FindSessions()          │
│ → Steam 异步创建       │  │ → Steam 异步搜索          │
│ → OnCreateSession()    │  │ → OnFindSessions()        │
│ → ServerTravel(Lobby)  │  │ → 匹配 MatchType          │
│                        │  │ → JoinSession()           │
│                        │  │ → OnJoinSession()         │
│                        │  │ → ClientTravel(服务器地址) │
└────────────────────────┘  └───────────────────────────┘
    ↓
进入 Lobby 地图
    ↓
LobbyGameMode::PostLogin() 等到 2 人
    ↓
bUseSeamlessTravel=true → ServerTravel(BlasterMap)
    ↓
进入比赛
```

### 2.2 核心知识点

**会话系统架构:GameInstanceSubsystem + 两层委托**

```
Steam 异步操作完成
  → UE 内部委托 → Subsystem::OnXxxComplete() 回调
  → 广播自定义委托 MultiplayerOnXxxComplete
  → Menu::OnXxx() 被调用
```

两层委托的原因:UE 内部委托不适合直接暴露给业务层,自定义委托做了一层转发和解耦。

**bCreateSessionOnDestroy 机制**

Steam 不允许在已存在会话时直接 Create。设计:
1. 发现已有会话 → 设 `bCreateSessionOnDestroy=true`,记住参数
2. 调 `DestroySession()`(异步)
3. 销毁完成回调 → 检查标志 → 重新调 `CreateSession()`

**委托绑定差异**

| 绑定方式 | 适用委托类型 | 原因 |
|----------|-------------|------|
| `AddDynamic` | DYNAMIC_MULTICAST | 支持蓝图,函数需 `UFUNCTION()` |
| `AddUObject` | 普通 MULTICAST | 纯 C++,可传复杂类型参数 |

Find/Join 用非 Dynamic 委托,因为参数(`TArray<FOnlineSessionSearchResult>`)是纯 C++ 类型。

**ServerTravel vs ClientTravel**

- `ServerTravel`:服务器带着所有客户端旅行到新地图(Host 用)
- `ClientTravel`:客户端自己旅行到指定地址(Join 用)
- `?listen` URL 参数:旅行后以 Listen Server 模式运行

**bUseSeamlessTravel**

无缝旅行:后台加载新地图,迁移所有连接,玩家几乎无感知。从 Lobby 到比赛地图用无缝旅行。

---

## 三、比赛地图初始化链路

### 3.1 初始化时序

```
BlasterGameMode::BeginPlay()
  → LevelStartingTime = GetTimeSeconds()
  → bDelayedStart=true → MatchState = WaitingToStart

玩家连接:
  BlasterPlayerController::BeginPlay()
    → BlasterHUD = Cast<ABlasterHUD>(GetHUD())
    → ServerCheckMatchState()  ← RPC 到服务器拉取比赛状态

  BlasterCharacter 创建
    → PostInitializeComponents()  ← 组件关联 Character 指针
    → BeginPlay()
      → SpawnDefaultWeapon()     ← 仅服务器
      → UpdateHUDHealth/Shield/WeaponAmmo()
      → OnTakeAnyDamage 绑定     ← 仅服务器

  PlayerController::OnPossess(Character)
    → SetHUDHealth()

  Character::NotifyControllerChanged()
    → AddMappingContext()

  Character::SetupPlayerInputComponent()
    → 绑定 11 个输入 Action

  PlayerController::ReceivedPlayer()
    → ServerRequestServerTime()  ← 首次时间同步

每帧 Tick:
  → SetHUDTime()        更新倒计时
  → CheckTimeSync()     每5秒时间同步
  → PollInit()          轮询初始化
  → CheckPing()         高延迟检测
```

### 3.2 核心知识点

**bDelayedStart**

- `true`:MatchState 停在 `WaitingToStart`,等代码调 `StartMatch()` 才进入 `InProgress`
- 用于实现热身阶段

**PollInit 轮询初始化模式**

数据可能比 UI 先到,用标志位缓存,等 UI 就绪后补刷:

```
时刻1: 服务器复制 Health → OnRep_Health → SetHUDHealth
时刻2: SetHUDHealth 发现 CharacterOverlay == nullptr → 缓存 HUDHealth, bInitializeHealth=true
时刻3: 比赛开始 → AddCharacterOverlay → CharacterOverlay 创建
时刻4: 下一帧 Tick → PollInit → bInitializeHealth=true → SetHUDHealth(缓存值)
```

PlayerController 的 PollInit:等 CharacterOverlay 就绪后补刷 7 种 HUD 数据。
Character 的 PollInit:等 PlayerState 就绪后调 `AddToScore(0)` / `AddToDefeats(0)` 触发 HUD 刷新。

**组件关联:PostInitializeComponents**

在 `PostInitializeComponents` 中给 Combat/Buff/LagCompensation 关联 Character 指针,而不是构造函数。因为构造函数中组件自身的初始化可能还没完成。

**SpawnDefaultWeapon:仅服务器**

`GetGameMode` 在客户端返回 nullptr,所以天然只在服务器执行。服务器 Spawn 武器并 EquipWeapon,客户端通过复制拿到武器引用。

**伤害委托:仅服务器绑定**

```cpp
if (HasAuthority()) {
    OnTakeAnyDamage.AddDynamic(this, &ABlasterCharacter::ReceiveDamage);
}
```

伤害计算是服务器权威,客户端通过 `OnRep_Health` 响应血量变化。

---

## 四、比赛状态机与时间同步

### 4.1 比赛状态机

```
|← WarmupTime(10s）→|← MatchTime（120s）→|← CooldownTime（10s）→|
0                   10                    130                     140

WaitingToStart ──StartMatch()──→ InProgress ──SetMatchState(Cooldown)──→ Cooldown ──RestartGame──→ 回到起点
```

GameMode::Tick 每帧计算 CountdownTime,到 0 时推进状态。

**OnMatchStateSet 的两种触发路径**

| 路径 | 触发场景 | 执行端 |
|------|---------|--------|
| `OnMatchStateSet(State)` | GameMode 直接调用 | 服务器端 |
| `OnRep_MatchState()` | MatchState 属性复制到客户端 | 客户端 |

两条路径最终都调 `HandleMatchHasStarted()` / `HandleCooldown()`。

**HUD 切换**

- 热身(WaitingToStart):显示 Announcement(公告板)
- 战斗(InProgress):AddCharacterOverlay(血条/弹药/分数),隐藏公告板
- 冷却(Cooldown):移除 CharacterOverlay,公告板显示获胜者

### 4.2 时间同步

**NTP 式算法**

```
客户端                          服务器
  T1: 发请求(记录客户端时间)     →
                                T2: 收到(记录服务器时间)
  ←  T1, T2
  T3: 收到回复(记录客户端时间)

RTT = T3 - T1
SingleTripTime = RTT / 2
CurrentServerTime = T2 + SingleTripTime
Delta = CurrentServerTime - T3
```

**GetServerTime()**

```cpp
float GetServerTime() {
    if (HasAuthority()) return GetWorld()->GetTimeSeconds();           // 服务器直接返回
    return GetWorld()->GetTimeSeconds() + ClientServerDelta;          // 客户端:本地时间 + Delta
}
```

**Delta 值 vs 同步误差**

- **Delta 值**(2-3秒):服务器和客户端 `GetTimeSeconds()` 的起点差(ServerTravel 导致),正常且预期
- **同步误差**(几十毫秒):RTT/2 估算的不对称误差,这才是真正的精度

Delta 不是误差,补偿后精度是毫秒级。每 5 秒重新同步一次修正微小漂移。

**中途加入:ServerCheckMatchState**

```cpp
// 客户端 BeginPlay → ServerCheckMatchState (Server RPC)
// 服务器 → ClientJoinMidgame (Client RPC) 传回:MatchState + 4个时间参数
// 客户端收到 → OnMatchStateSet(手动触发) + AddAnnouncement
```

为什么不用属性复制:时间配置(`WarmupTime`/`MatchTime` 等)不是复制变量,且中途加入时 OnRep 不会再触发。

### 4.3 倒计时计算

```cpp
// 客户端
TimeLeft = WarmupTime - (GetServerTime() - LevelStartingTime);

// 服务器(直接用 GameMode 权威值)
SecondsLeft = CeilToInt(BlasterGameMode->GetCountdownTime());
```

---

## 五、战斗系统完整调用链

### 5.1 开火三层调用结构(客户端预测模式)

```
客户端(本地):
  FireHitScanWeapon()
    ① LocalFire(target)        ← 本地立即播放(预测)
    ② ServerFire(target, delay) ← RPC 到服务器

服务器收到 ServerFire:
  ③ MulticastFire(target)      ← 广播给所有客户端

其他客户端收到 MulticastFire:
  ④ 跳过本地客户端(已自己播过)
  ⑤ LocalFire(target)          ← 播放开火效果
```

**MulticastFire 跳过本地客户端的原因**:本地在 ① 已播放,不跳过会重复播放。

### 5.2 Fire 分发

```cpp
void Fire() {
    if (CanFire()) {
        switch (EquippedWeapon->FireType) {
            case EFT_Projectile: FireProjectileWeapon(); break;
            case EFT_HitScan:    FireHitScanWeapon();    break;
            case EFT_Shotgun:    FireShotgun();          break;
        }
        StartFireTimer();  // 设冷却
    }
}
```

**CanFire 条件**

- `bCanFire`:冷却完毕
- `CombatState == ECS_Unoccupied`:非换弹/扔雷/换枪
- `!IsEmpty()`:有弹药
- Shotgun 例外:换弹中也能开火(逐发装填)

### 5.3 HitScanWeapon::Fire 伤害判定

```cpp
bool bCauseAuthDamage = !bUseServerSideRewind || OwnerPawn->IsLocallyControlled();

if (HasAuthority() && bCauseAuthDamage) {
    // 服务器直接伤害
    ApplyDamage(HitCharacter, Damage, ...);
}
if (!HasAuthority() && bUseServerSideRewind) {
    // 客户端发起 SSR 请求
    ServerScoreRequest(HitCharacter, Start, HitLocation,
        GetServerTime() - SingleTripTime, this);
}
```

**bCauseAuthDamage 四种情况**

| SSR | 端 | 本地控制? | 结果 |
|-----|-----|---------|------|
| 关闭 | 服务器 | - | 直接伤害 |
| 开启 | 服务器 | 是(Host) | 直接伤害(无延迟) |
| 开启 | 服务器 | 否 | 不伤害,等 SSR |
| 开启 | 客户端 | 是 | 发起 SSR 请求 |
| 开启 | 客户端 | 否 | 不处理(纯视觉) |

**SSR 时间戳:`GetServerTime() - SingleTripTime`**

客户端看到的敌人位置是 `SingleTripTime` 秒前的,所以回溯到那个时刻。

### 5.4 ProjectileWeapon::Fire 四条路径

| 路径 | 角色 | 弹丸类 | 复制? | SSR? | 目的 |
|------|------|--------|-------|------|------|
| 1 | 服务器+Host | ProjectileClass | 是 | 否 | Host 无延迟,直接复制弹丸 |
| 2 | 服务器+非Host | SSR弹丸 | 否 | 是 | 为远程客户端 SSR 提供弹道 |
| 3 | 客户端+本地 | SSR弹丸 | 否 | 是 | 本地预测,发起 SSR |
| 4 | 客户端+非本地 | SSR弹丸 | 否 | 否 | 纯视觉效果 |

### 5.5 弹药同步:AmmoNetSequence

```
客户端连开3枪:
  开枪1: Ammo=29, Seq=1
  开枪2: Ammo=28, Seq=2
  开枪3: Ammo=27, Seq=3

服务器确认开枪1: ClientUpdateAmmo(29)
客户端收到:
  Ammo = 29
  Seq-- → Seq=2
  Ammo -= Seq → 29 - 2 = 27  ← 修正为正确值
```

### 5.6 Scatter(散布)机制

```
枪口 ──── DistanceToSphere ──── → 球(半径 SphereRadius)
  \                              /  ← 球内随机点
   → 实际射击方向
```

Shotgun 循环 `NumberOfPellets`(10)次生成 10 个随机方向。

### 5.7 准星动态扩散

```
CrosshairSpread = 0.5 + VelocityFactor + InAirFactor - AimFactor + ShootingFactor
```

| 因子 | 触发 | 效果 |
|------|------|------|
| VelocityFactor | 移动 | 速度越快扩散越大 |
| InAirFactor | 空中 | 大幅扩散(最大2.25) |
| AimFactor | 瞄准 | 收缩(最大0.5) |
| ShootingFactor | 射击 | 每次+0.5,逐渐衰减 |

### 5.8 换弹系统

```cpp
int32 AmountToReload() {
    int32 RoomInMag = MagCapacity - Ammo;      // 弹匣空缺
    int32 AmountCarried = CarriedAmmoMap[Type]; // 携带弹药
    return Min(RoomInMag, AmountCarried);       // 取最小值
}
```

换弹也是客户端预测:先播蒙太奇 + ServerReload,服务器设 `ECS_Reloading` 复制给所有客户端。

### 5.9 TraceUnderCrosshairs

从屏幕中心(准星)做射线,起点偏移 `DistanceToCharacter + 100` 跳过自身。命中实现 `InteractWithCrosshairsInterface` 的 Actor 时准星变红。

---

## 六、Server-Side Rewind (SSR)

### 6.1 要解决的问题

客户端看到的敌人位置是延迟前的,打中了但服务器判 miss。

**解决方案**:服务器记录过去 4 秒的 HitBox 位置,收到命中报告后回溯到开枪那一刻重新检测。

### 6.2 数据结构

```cpp
struct FBoxInformation {       // 单个 HitBox 快照
    FVector Location;
    FRotator Rotation;
    FVector BoxExtent;
};

struct FFramePackage {         // 一帧快照
    float Time;                // 服务器时间戳
    TMap<FName, FBoxInformation> HitBoxInfo;  // 18 个 HitBox
    ABlasterCharacter* Character;
};

TDoubleLinkedList<FFramePackage> FrameHistory;  // 双向链表(头部插入,尾部删除)
float MaxRecordTime = 4.f;                      // 最多保留 4 秒
```

### 6.3 SSR 完整流程

```
客户端开枪:
  ServerScoreRequest(HitCharacter, TraceStart, HitLocation, HitTime, Weapon)
    HitTime = GetServerTime() - SingleTripTime

服务器:
  1. GetFrameToCheck(HitTime)
     → 在目标帧历史中查找(或两帧间插值)
  2. ConfirmHit(FrameToCheck, ...)
     a. CacheBoxPositions(保存当前)
     b. MoveBoxes(移到历史帧位置)
     c. 关闭 Mesh 碰撞,只开 HitBox
     d. LineTrace(先 head,后 body)
     e. ResetHitBoxes(恢复)
  3. 如果命中 → ApplyDamage
```

### 6.4 三种武器类型的 SSR

| 类型 | 检测方式 | 结果 |
|------|---------|------|
| HitScan | 单条 LineTrace | `{bHitConfirmed, bHeadShot}` |
| Shotgun | 多条 LineTrace,先全 head 再全 body | `{HeadShots[TMap], BodyShots[TMap]}` |
| Projectile | `PredictProjectilePath` 弹道模拟 | `{bHitConfirmed, bHeadShot}` |

**先 head 后 body 的原因**:同时开启会无法区分爆头/身体。先只开 head,命中即爆头;没中再开 body(关 head)。

### 6.5 高延迟动态开关

```
客户端 CheckPing(每帧)
  → Ping > 100ms?
    → ServerReportPingStatus(true) → 服务器
      → HighPingDelegate.Broadcast(true)
        → Weapon::OnPingTooHigh(true)
          → bUseServerSideRewind = false  ← SSR 关闭
```

关闭后:服务器直接造成伤害(不经过 SSR),退化为服务器权威直射。

**CompressedPing**: `GetCompressedPing() * 4` 还原真实 ping 值(UE 内部压缩为 ping/4)。

### 6.6 HitBox 碰撞通道

自定义 `ECC_HitBox` 通道:
- ObjectType = ECC_HitBox
- 忽略所有通道,只响应 ECC_HitBox
- 默认 NoCollision,SSR 时临时开启

18 个 HitBox 对应角色骨骼:head, pelvis, spine_02, spine_03, upperarm_l/r, lowerarm_l/r, hand_l/r, backpack, blanket, thigh_l/r, calf_l/r, foot_l/r。

### 6.7 边界条件

| 情况 | 处理 |
|------|------|
| 帧历史为空 | 返回空帧 → 未命中(安全降级) |
| HitTime 超过 4 秒 | 返回空帧 → 未命中 |
| HitTime 比最新帧还新 | 用最新帧 |

---

## 七、击杀完整链路

### 7.1 流程图

```
服务器 Character::ReceiveDamage
  │ 护盾扣减 → 血量扣减
  │ 血量 ≤ 0
  ↓
GameMode::PlayerElimated
  ├─→ AttackerPlayerState::AddToScore(+1)  → 复制 Score → 客户端 OnRep_Score → HUD
  ├─→ GameState::UpdateToScore            → 复制 TopScoringPlayers
  ├─→ VictimPlayerState::AddToDefeats(+1) → 复制 Defeats → 客户端 OnRep_Defeats → HUD
  ├─→ Character::Elim
  │     ├─→ DropOrDestroyWeapon(主/副武器)
  │     ├─→ MulticastElim(所有端:溶解+蒙太奇+特效+禁输入)
  │     └─→ SetTimer(3秒 → ElimTimerFinished)
  │           └─→ GameMode::RequestRespawn(随机出生点重生)
  └─→ 遍历所有 PC::BroadcastElim
        └─→ ClientElimAnnouncement(每个客户端:显示击杀提示)
```

### 7.2 护盾机制

```cpp
if (Shield >= Damage) {
    Shield -= Damage;        // 护盾全吸收
    DamageToHealth = 0;
} else {
    DamageToHealth = Damage - Shield;  // 溢出打血
    Shield = 0;
}
Health -= DamageToHealth;
```

### 7.3 自杀处理

`AttackerPlayerState != VictimPlayerState` 时才加分。自杀(手雷炸自己)不加分,但死亡数+1。

### 7.4 MulticastElim

NetMulticast Reliable,所有端执行:
- 溶解特效(MaterialInstanceDynamic + Timeline)
- 死亡蒙太奇
- 禁用移动/输入/碰撞
- 击杀特效+音效

### 7.5 重生

```cpp
RequestRespawn:
  ElimmedCharacter->Reset();
  ElimmedCharacter->Destroy();
  RestartPlayerAtPlayerStart(ElimmedController, PlayerStarts[随机]);
```

新角色重新走 BeginPlay → SpawnDefaultWeapon → 绑定伤害委托。

### 7.6 击杀提示文案

5 种情况:你杀了人 / 你被杀了 / 你自杀了 / 别人自杀了 / 默认。

### 7.7 Cooldown 阶段

- 移除 CharacterOverlay
- 公告板显示获胜者(TopScoringPlayers)
- `bDisableGameplay = true` 禁用所有操作

---

## 八、网络复制策略

### 8.1 复制变量 vs RPC 选择原则

| | 复制变量 | RPC |
|--|---------|-----|
| 本质 | 持续同步的状态 | 一次性的事件通知 |
| 中途加入 | 自动收到当前值 | 错过就没了 |
| 适用 | Health, EquippedWeapon, MatchState | Fire, Elim, ElimAnnouncement |

**弹药用 RPC 而非复制变量的原因**:弹药需要客户端预测,用复制变量会覆盖预测值导致"回跳"。

### 8.2 Replicated 属性总表

| 类 | 属性 | 条件 | OnRep | 说明 |
|----|------|------|-------|------|
| BlasterCharacter | OverlappingWeapon | **OwnerOnly** | ShowPickupWidget | 拾取提示只有自己看 |
| | Health | 无条件 | UpdateHUD + HitReact | 所有人看(头顶血条) |
| | Shield | 无条件 | UpdateHUD + HitReact | 所有人看 |
| | bDisableGameplay | 无条件 | 无 | 冷却时禁用操作 |
| CombatComponent | EquippedWeapon | 无条件 | AttachToRightHand | 所有人看(手持武器) |
| | SecondaryWeapon | 无条件 | AttachToBackpack | 所有人看 |
| | bAiming | 无条件 | 本地覆盖 bAimingButtonPressed | 所有人看(瞄准动画) |
| | CarriedAmmo | **OwnerOnly** | SetHUDCarriedAmmo | 弹药数是私人信息 |
| | CombatState | 无条件 | 播放对应蒙太奇 | 所有人看 |
| | GrenadeCount | ⚠️**未注册** | UpdateHUDGrenades | Bug:没 DOREPLIFETIME |
| Weapon | WeaponState | 无条件 | OnWeaponStateSet | 所有人看 |
| | bUseServerSideRewind | **OwnerOnly** | 无 | SSR 开关 |
| PlayerController | MatchState | 无条件 | HandleMatchHasStarted/Cooldown | 比赛状态 |
| PlayerState | Defeats | 无条件 | SetHUDDefeats | 死亡数 |
| | Score | 继承 | SetHUDScore | 分数 |
| GameState | TopScoringPlayers | 无条件 | 无 | 排行榜 |

### 8.3 COND_OwnerOnly 设计逻辑

| 属性 | 为什么只给拥有者 |
|------|-----------------|
| OverlappingWeapon | 拾取提示只有自己需要 |
| CarriedAmmo | 备用弹药是私人信息 |
| bUseServerSideRewind | SSR 开关只有拥有者用 |

原则:只有拥有者需要的数据用 COND_OwnerOnly,所有人都看到的无条件复制。10 人 ×3 个 OwnerOnly 属性可节省 67% 带宽。

### 8.4 RPC 总表

| 类型 | 方向 | 何时用 | 示例 |
|------|------|--------|------|
| Server | 客户端→服务器 | 玩家输入/请求 | Fire, Reload, Equip, SSR请求 |
| Client | 服务器→指定客户端 | 私密数据/个人提示 | UpdateAmmo, ElimAnnouncement, 时间同步 |
| NetMulticast | 服务器→所有客户端 | 全端可见事件 | Elim, Fire动画, Buff |

全项目所有 RPC 都是 Reliable。只有 `ServerFire` / `ServerShotgunFire` 加了 `WithValidation`(防改射速外挂)。

### 8.5 WithValidation

```cpp
bool ServerFire_Validate(..., float FireDelay) {
    if (EquippedWeapon) {
        return FMath::IsNearlyEqual(EquippedWeapon->FireDelay, FireDelay, 0.01f);
    }
    return true;
}
```

验证客户端传来的 FireDelay 与服务器武器配置是否一致。返回 false → UE 断开客户端连接。

---

## 九、客户端预测与服务器权威

### 9.1 预测模式总结

| 操作 | 客户端预测 | 服务器权威 |
|------|-----------|-----------|
| 瞄准 | SetAiming 直接设值 + 改速度 | ServerSetAiming → 复制 |
| 开枪 | LocalFire 立即播放 | ServerFire → MulticastFire |
| 换弹 | HandleReload 立即播蒙太奇 | ServerReload → 复制 CombatState |
| 扣弹 | SpendRound 立即扣 | ClientUpdateAmmo 修正 |
| 扔雷 | 立即播蒙太奇 | ServerThrowGrenade → 复制 |

### 9.2 服务器本地玩家的特殊处理

**核心问题**:服务器上本地玩家直接赋值复制变量不触发 OnRep。

**模式一:Setter 中手动处理**
```cpp
void SetOverlappingWeapon(AWeapon* Weapon) {
    OverlappingWeapon = Weapon;
    if (IsLocallyControlled()) {  // 服务器本地玩家手动处理
        OverlappingWeapon->ShowPickupWidget(true);
    }
}
```

**模式二:OnRep 中覆盖预测值**
```cpp
void OnRep_Aiming() {
    if (IsLocallyControlled()) {
        bAiming = bAimingButtonPressed;  // 用按钮状态覆盖复制值
    }
}
```

### 9.3 预测冲突处理

| 场景 | 处理 |
|------|------|
| bAiming 冲突 | OnRep 用 bAimingButtonPressed 覆盖 |
| Ammo 冲突 | ClientUpdateAmmo 用 AmmoNetSequence 修正 |
| Health 冲突 | 不处理(直接用服务器值) |

Health 不预测的原因:血量是被动状态(被别人打),客户端无法预测。

### 9.4 OnRep 设计原则

- **只做**:视觉/HUD 更新
- **不做**:权威逻辑修改(伤害计算、死亡判定)
- 可用 LastValue 参数判断变化方向(如血量减少才播受击)

### 9.5 WeaponState 状态机

| 状态 | AreaSphere | Mesh物理 | CustomDepth | 高延迟委托 |
|------|-----------|---------|-------------|-----------|
| Equipped(右手) | NoCollision | NoCollision | 关 | 绑定 |
| EquippedSecondary(背包) | NoCollision | NoCollision | 开 | 解绑 |
| Dropped(地面) | QueryOnly | QueryAndPhysics+重力 | 开 | 解绑 |

### 9.6 CombatState 复制与动画同步

OnRep_CombatState 驱动远程客户端动画:
- ECS_Reloading → 播放换弹蒙太奇
- ECS_ThrowingGrenade → 播放扔雷蒙太奇 + 武器移左手 + 显示手雷
- ECS_SwappingWeapons → 播放换枪蒙太奇
- ECS_Unoccupied → 如果按着开火键自动开火

每个分支检查 `!IsLocallyControlled()`(本地已提前播放)。

---

## 十、已知问题

| # | 问题 | 文件 | 严重程度 | 说明 |
|---|------|------|---------|------|
| 1 | `GrenadeCount` 未注册 DOREPLIFETIME | CombatComponent.cpp:69-73 | 高 | 标了 `ReplicatedUsing` 但没 `DOREPLIFETIME`,不会复制,OnRep 永远不触发,手雷数不同步 |
| 2 | `SetHUDTime` 服务器端公式错误 | BlasterPlayerController.cpp:200 | 中 | `GetCountdownTime() + LevelStartingTime` 多加了一个 LevelStartingTime |
| 3 | `ProjectileWeapon::Fire` 残留调试日志 | ProjectileWeapon.cpp:17 | 低 | `UE_LOG(LogTemp, Warning, TEXT("Fired1"))` |
| 4 | `Menu::MenuTearDown` 未解绑委托 | Menu.cpp:165 | 中 | 5个委托未移除,Subsystem 生命周期更长,潜在崩溃 |

---

## 附录:关键数据流速查

### 输入到伤害(HitScan + SSR)

```
鼠标左键 → AttackButtonPressed → FireButtonPressed(true) → Fire()
  → FireHitScanWeapon()
    → LocalFire(target) → PlayFireMontage + Weapon::Fire(动画+弹壳+扣弹)
    → ServerFire(target, delay) → Server → MulticastFire → 其他客户端 LocalFire
      → HitScanWeapon::Fire
        → WeaponTraceHit(枪口→target)
        → 命中 Character?
          → SSR 开启 + 客户端:
            → ServerScoreRequest(HitCharacter, Start, HitLocation, GetServerTime()-SingleTripTime, Weapon)
              → 服务器 SSR 回溯 → ConfirmHit → ApplyDamage → ReceiveDamage → ...
          → SSR 关闭 / Host:
            → 服务器直接 ApplyDamage → ReceiveDamage → ...
```

### 时间同步

```
ReceivedPlayer() / 每5秒 → ServerRequestServerTime(T1)
  → 服务器: ServerTimeOfReceipt = T2 → ClientReportServerTime(T1, T2)
    → 客户端: RTT = T3-T1, SingleTrip = RTT/2, Delta = (T2+SingleTrip) - T3
      → GetServerTime() = GetTimeSeconds() + Delta
```

### 比赛状态流转

```
GameMode::BeginPlay → LevelStartingTime → bDelayedStart → WaitingToStart
  → Tick: CountdownTime = WarmupTime - elapsed → ≤0 → StartMatch()
    → InProgress → Tick: CountdownTime = WarmupTime+MatchTime-elapsed → ≤0 → SetMatchState(Cooldown)
      → Cooldown → Tick: CountdownTime = ...+CooldownTime-elapsed → ≤0 → RestartGame()
```
