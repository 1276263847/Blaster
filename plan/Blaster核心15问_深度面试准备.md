# Blaster 项目核心 15 问 — 深度面试准备

> 基于 Blaster 多人射击游戏的真实代码,筛选 15 个最核心、最能体现技术深度的问答点。
> 每题包含「情景」「回答」「深入追问」三个层次,模拟真实面试节奏。

---

## Q1:你的项目是什么网络架构?为什么不用 Dedicated Server?

### 情景
面试官看了你的简历,问你项目的网络架构选型理由。

### 回答
基于 UE5 的 Listen Server + Steam P2P,AppId 480。

选 Listen Server 的原因:
1. **规模适配**:2-4 人小规模对战,不需要 7×24 运行的专用服务器
2. **部署成本**:玩家自己开房即可,不需要公网 IP,Steam 提供免费的中继服务
3. **开发便捷**:Host 同时是服务器和客户端,调试方便

不用 Dedicated Server 的代价:
- Host 退出全员断线
- Host 有延迟优势(本地操作零延迟,其他玩家有网络延迟)
- 无法承载大规模(32+ 人)

### 深入追问

**问:如果 Host 突然断线,客户端会怎样?**
答:Steam 会话失效,客户端收到 `OnDestroySessionComplete`。当前项目没有做断线重连——如果要加,需要服务器保留 PlayerState 30 秒,客户端重连后复用 `ClientJoinMidgame` 同步当前状态。

**问:Listen Server 中 Host 的延迟优势怎么消除?**
答:Host 本地操作零延迟,对远程玩家不公平。缓解方法:
- 远程玩家用客户端预测(项目已做:开枪/换弹本地先执行)
- 远程玩家用 SSR 补偿命中判定
- 极端情况:Host 只当服务器,不参与对战(但这就变成 Dedicated Server 了)

---

## Q2:你的时间同步算法是怎样的?Delta 值 2-3 秒正常吗?

### 情景
面试官对你的 SSR 实现感兴趣,追问时间同步细节。你提到 Delta 值 2-3 秒,面试官质疑"不应该这么大"。

### 回答
NTP 式算法,四步:
```
客户端发请求(T1) → 服务器记录收到时间(T2) → 客户端记录收到回复时间(T3)
RTT = T3 - T1
SingleTripTime = RTT / 2
CurrentServerTime = T2 + SingleTripTime
Delta = CurrentServerTime - T3
```

**Delta 值 2-3 秒是正常的,但这不是"误差"**。Delta 是服务器和客户端 `GetTimeSeconds()` 的起点差——ServerTravel 时服务器先加载完地图,`TimeSeconds` 先从 0 开始,客户端晚 2-3 秒才加载完。Delta 补偿的就是这个起点差。

真正的同步误差来自 RTT/2 的不对称估算,只有几十毫秒。

### 深入追问

**问:为什么每 5 秒还要再同步?**
答:理论上两端 `TimeSeconds` 流逝速度相同(都是 1 秒/秒),Delta 应该恒定。但实际有微小**时钟漂移**——客户端帧率波动导致 DeltaTime 积分和真实时间有偏差。每 5 秒重新算 Delta 修正这个漂移,正常情况下两次 Delta 差值只有几毫秒。

**问:SSR 中 HitTime 为什么是 `GetServerTime() - SingleTripTime`?**
答:客户端看到的敌人位置是 `SingleTripTime` 秒前的(网络延迟)。开枪时瞄准的是延迟前的位置,所以 SSR 需要回溯到"看到敌人那一刻"的服务器时间。`GetServerTime()` 是当前服务器时间,减去 `SingleTripTime` 得到"延迟前"的服务器时间。

---

## Q3:详细说说 Server-Side Rewind 的完整流程

### 情景
面试官想深入考察你对延迟补偿的理解,这是项目最复杂的系统。

### 回答
解决"客户端打中了但服务器判 miss"的问题。

**数据结构**:每个角色挂一个 `LagCompensationComponent`,服务器每帧记录自己的 18 个 HitBox 位置,存入双向链表,最多 4 秒。

**完整流程**:
```
客户端开枪:
  TraceUnderCrosshairs 找命中点
  HitTime = GetServerTime() - SingleTripTime
  → ServerScoreRequest(HitCharacter, Start, HitLocation, HitTime, Weapon)

服务器:
  1. GetFrameToCheck(HitTime)
     在目标角色帧历史中找到 HitTime 对应帧
     (或两个相邻帧之间插值)
  2. ConfirmHit:
     a. CacheBoxPositions(保存当前 HitBox 位置)
     b. MoveBoxes(把 HitBox 移到历史帧位置)
     c. 关闭 Mesh 碰撞,只开 HitBox
     d. LineTrace(先 head,后 body)
     e. ResetHitBoxes(恢复 HitBox 到当前位置)
  3. 命中 → ApplyDamage → ReceiveDamage → 击杀链路
```

### 深入追问

**问:为什么要先 head 后 body 两步检测?**
答:如果同时开启 head 和 body hitbox,射线可能同时穿过两者,无法区分爆头还是身体命中。先只开 head——命中即爆头;没中再开 body(关 head)检测身体。

**问:为什么每次 return 前都要 ResetHitBoxes?**
答:HitBox 被移到了历史位置,必须恢复到当前位置,否则角色本帧后续碰撞会出错。三个 return 点(head 命中、body 命中、未命中)都调了 ResetHitBoxes,保证无论结果如何都恢复。

**问:帧历史用双向链表而不是 TArray?**
答:帧历史的操作是"头部插入新帧 + 尾部删除旧帧"。双向链表头尾操作都是 O(1),TArray 头部插入是 O(n)。代价是链表内存不连续,缓存不友好,但 240 个节点的开销可忽略。

---

## Q4:三种武器类型的 SSR 有什么区别?

### 情景
面试官想考察你对不同武器命中判定差异的理解。

### 回答

| 类型 | 检测方式 | 结果结构 | 关键差异 |
|------|---------|---------|---------|
| HitScan | 单条 LineTrace | `{bHitConfirmed, bHeadShot}` | 瞬间命中,直线 |
| Shotgun | 多条 LineTrace ×2 轮 | `{HeadShots[TMap], BodyShots[TMap]}` | 10 颗弹丸,批量统计 |
| Projectile | `PredictProjectilePath` | `{bHitConfirmed, bHeadShot}` | 弹道弧线,有飞行时间 |

**Shotgun 的批量处理**:不是逐个角色做 10 次 LineTrace(10N 次),而是先对所有角色开 head 做 10 次 LineTrace,再开 body 做 10 次,共 20 次,与角色数无关。

**Projectile 的特殊性**:不能用直线检测,因为弹丸有飞行时间和重力。用 `PredictProjectilePath` 重新模拟弹道弧线。客户端需要传 `InitialVelocity` 给服务器,服务器用它重建弹道。

### 深入追问

**问:Projectile SSR 为什么客户端要传 InitialVelocity?**
答:服务器需要用和客户端相同的初始条件重新模拟弹道,保证结果一致。客户端本地生成的预测弹丸记录了起始位置和速度,SSR 请求时传这两个值。

**问:如果延迟超过 4 秒怎么办?**
答:`GetFrameToCheck` 返回空帧 → `ConfirmHit` 的 LineTrace 不会命中 → 返回未命中。安全降级,不会崩溃。这也是为什么要做高延迟动态开关——ping 超过 100ms 就关闭 SSR,退化为服务器直射。

---

## Q5:开火的三层调用结构是怎样的?为什么要这样设计?

### 情景
面试官想考察客户端预测模式的实现细节。

### 回答
```
本地客户端              服务器              其他客户端
  ① LocalFire(立即播放)
  ② ServerFire ────→  ③ MulticastFire ────→  ⑤ LocalFire(播放)
                       ④ 跳过本地(已播过)
```

```cpp
// CombatComponent.cpp
void UCombatComponent::FireHitScanWeapon() {
    if (!FatherCharacter->HasAuthority()) LocalFire(CrosshairHitTarget);  // ① 本地预测
    ServerFire(CrosshairHitTarget, EquippedWeapon->FireDelay);            // ② RPC
}

void UCombatComponent::MulticastFire_Implementation(...) {
    if (FatherCharacter->IsLocallyControlled() && !FatherCharacter->HasAuthority()) {
        return;  // ④ 跳过本地客户端
    }
    LocalFire(TraceHitTarget);  // ⑤ 其他客户端播放
}
```

### 深入追问

**问:MulticastFire 为什么要跳过本地客户端?**
答:本地在 ① 已经调了 LocalFire 播放开火动画和特效。Multicast 在所有端执行,不跳过会重复播放。这是"客户端预测"的标准做法——本地先做,服务器确认后通知其他端,自己不重复。

**问:为什么服务器收到 ServerFire 后不直接 LocalFire,而是先 Multicast?**
答:MulticastFire 会在所有端执行(包括服务器自己)。服务器自己执行 LocalFire 是为了在服务器端播放武器开火效果(弹壳、动画),用于 SSR 的命中检测。先 Multicast 保证所有端同时响应。

---

## Q6:ProjectileWeapon 为什么有四条生成路径?

### 情景
面试官对弹丸武器的复杂逻辑感兴趣。

### 回答
根据 SSR × 服务器/客户端 × 本地/非本地 = 4 种情况:

| 路径 | 角色 | 弹丸类 | 复制? | SSR? | 目的 |
|------|------|--------|-------|------|------|
| 1 | 服务器+Host | ProjectileClass | 是 | 否 | Host 无延迟,复制弹丸直接伤害 |
| 2 | 服务器+非Host | SSR弹丸 | 否 | 是 | 为远程客户端 SSR 提供弹道 |
| 3 | 客户端+本地 | SSR弹丸 | 否 | 是 | 本地预测,发起 SSR 请求 |
| 4 | 客户端+非本地 | SSR弹丸 | 否 | 否 | 纯视觉效果 |

### 深入追问

**问:为什么有两种弹丸类?**
答:
- `ProjectileClass`:复制弹丸,服务器生成后自动复制到所有客户端,碰撞造成伤害
- `ServerSideRewindProjectileClass`:非复制弹丸,只在本地生成,不复制,用于 SSR 弹道模拟

路径 3 的客户端本地生成非复制弹丸,只为了**让开枪玩家自己看到弹丸飞行**。真正的伤害由 `ProjectileServerScoreRequest` 在服务器上用 `PredictProjectilePath` 重新模拟弹道来做。

**问:路径 4 为什么不 SSR?**
答:路径 4 是 SimProxy(其他玩家的模拟代理)上的 Fire,只为了播放视觉效果。它不代表真正的射击——真正的射击由开枪玩家的客户端通过路径 3 发起 SSR。如果路径 4 也发起 SSR,会重复造成伤害。

---

## Q7:弹药同步为什么不用复制变量?AmmoNetSequence 是什么?

### 情景
面试官考察你对客户端预测在弹药同步中的应用。

### 回答
`Ammo` 不用 `Replicated`,用 `ClientUpdateAmmo` / `ClientAddAmmo` RPC 同步。

**为什么不用复制变量**:弹药需要客户端预测(本地先扣弹),用复制变量会覆盖预测值导致"回跳"——客户端扣弹后看到弹药数突然跳回,体验差。

**AmmoNetSequence 机制**:
```cpp
// Weapon.cpp
void AWeapon::SpendRound() {
    Ammo = FMath::Clamp(Ammo - 1, 0, MagCapacity);
    if (HasAuthority()) {
        ClientUpdateAmmo(Ammo);      // 服务器:通知客户端
    } else {
        ++AmmoNetSequence;            // 客户端:记录预测次数
    }
}

// 客户端收到 ClientUpdateAmmo:
void AWeapon::ClientUpdateAmmo_Implementation(int32 ServerAmmo) {
    Ammo = ServerAmmo - AmmoNetSequence;  // 减去未确认的消耗
    --AmmoNetSequence;
}
```

**场景**:客户端连开 3 枪,服务器可能只确认了第 1 枪:
```
客户端: 开枪1(Ammo=29, Seq=1) → 开枪2(Ammo=28, Seq=2) → 开枪3(Ammo=27, Seq=3)
服务器确认开枪1: ClientUpdateAmmo(29)
客户端收到: Ammo = 29 - 2 = 27  ← 修正为正确值!
```

### 深入追问

**问:如果服务器确认速度跟不上客户端开枪速度怎么办?**
答:AmmoNetSequence 会累积。每收到一次 `ClientUpdateAmmo`,Seq 减 1。如果客户端开枪太快(Rapid Fire),Seq 可能涨到 5-6,但只要服务器持续确认,最终会归零。如果服务器停止确认(网络断开),Seq 会一直涨,客户端弹药数会不准——但这种情况已经有更大的网络问题了。

**问:这和 UE 的 FSavedMove 有什么关系?**
答:思路一致,都是"记录预测状态 + 服务器确认时修正"。UE 的 `CharacterMovementComponent` 用 `FSavedMove` 记录每次移动输入,服务器确认后回滚不匹配的预测并重放。AmmoNetSequence 是这个模式的简化版——只记录次数,不记录完整状态。

---

## Q8:bCauseAuthDamage 是什么?为什么 Host 直接伤害?

### 情景
面试官考察 HitScanWeapon::Fire 中伤害判定的网络逻辑。

### 回答
```cpp
bool bCauseAuthDamage = !bUseServerSideRewind || OwnerPawn->IsLocallyControlled();

if (HasAuthority() && bCauseAuthDamage) {
    // 服务器直接造成伤害
    ApplyDamage(HitCharacter, Damage, ...);
}
if (!HasAuthority() && bUseServerSideRewind) {
    // 客户端发起 SSR 请求
    ServerScoreRequest(HitCharacter, Start, HitLocation,
        GetServerTime() - SingleTripTime, this);
}
```

四种情况:

| SSR | 端 | 本地控制? | 结果 |
|-----|-----|---------|------|
| 关闭 | 服务器 | - | 直接伤害 |
| 开启 | 服务器 | 是(Host) | 直接伤害(无延迟) |
| 开启 | 服务器 | 否 | 不伤害,等 SSR |
| 开启 | 客户端 | 是 | 发起 SSR 请求 |
| 开启 | 客户端 | 否 | 不处理(纯视觉) |

### 深入追问

**问:为什么 Host(SSR 开启)直接伤害?**
答:Host 是 Listen Server 的本地玩家,服务器和客户端在同一进程,延迟为 0。Host 看到的就是服务器真实状态,不需要 SSR。`IsLocallyControlled()` 为 true 时直接造成伤害。

**问:为什么 SimProxy 上的 Fire 不造成伤害?**
答:SimProxy 是其他玩家的模拟代理,它的 `Weapon::Fire` 是通过 MulticastFire 触发的,只播放视觉效果。如果 SimProxy 也造成伤害,会导致重复伤害——同一个射击事件被多个端处理。伤害判定由开枪玩家的客户端通过 SSR 请求,或由服务器直接处理。

---

## Q9:高延迟时 SSR 怎么动态关闭?

### 情景
面试官考察你对降级策略的理解。

### 回答
```
客户端 CheckPing(每帧)
  → GetCompressedPing() * 4 > 100ms?
    → ServerReportPingStatus(true) → 服务器
      → HighPingDelegate.Broadcast(true)
        → Weapon::OnPingTooHigh(true)
          → bUseServerSideRewind = false  ← SSR 关闭!
```

SSR 关闭后:`bCauseAuthDamage = !false || ... = true` → 服务器直接伤害,不走 SSR。

### 深入追问

**问:`GetCompressedPing() * 4` 为什么要乘 4?**
答:`GetCompressedPing()` 返回 `uint8`(0-255),UE 内部把 ping 压缩为 `ping/4` 存储。读取时要 `* 4` 还原真实 ping 值。`HighPingThreshold = 100`(毫秒),所以 `GetCompressedPing() * 4 > 100` 表示 ping 超过 100ms。

**问:SSR 关闭后玩家体验会怎样?**
答:退化为"服务器权威直射"——客户端看到打中但服务器上敌人已经移动了,就 miss。这是"高延迟下宁可打不中,也不要打中后没伤害"的取舍。SSR 关闭后不再有"客户端打中但服务器判 miss"的挫败感,但延迟期间的命中会丢失。

**问:武器装备/丢弃时高延迟委托怎么管理?**
答:`OnEquipped` 时绑定 `HighPingDelegate`,`OnDropped` 时解绑。只有主武器(Equipped)才可能开枪需要 SSR,背包上的副武器和地上的武器不需要。

---

## Q10:OnRep 为什么只做视觉/HUD 更新?服务器本地玩家怎么处理?

### 情景
面试官考察你对 UE 复制系统的理解。

### 回答
**OnRep 设计原则:只做视觉/HUD 更新,不做权威逻辑。**

以 `OnRep_Health` 为例:
```cpp
void ABlasterCharacter::OnRep_Health(float LastHealth) {
    UpdateHUDHealth();           // 刷 HUD
    if (Health < LastHealth)
        PlayHitReactMontage();    // 受击动画
}
```

OnRep 不做:伤害计算、血量归零判定、触发击杀。这些在服务器的 `ReceiveDamage` 中做。

**服务器本地玩家的陷阱**:服务器上本地玩家直接赋值复制变量不触发 OnRep。两种处理方式:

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
    if (FatherCharacter->IsLocallyControlled()) {
        bAiming = bAimingButtonPressed;  // 用按钮状态覆盖复制值
    }
}
```

### 深入追问

**问:为什么 OnRep_Health 不检查死亡?**
答:`Health <= 0` 的死亡判定只在服务器的 `ReceiveDamage` 中做。客户端通过 OnRep 收到 `Health = 0` 后不自己触发死亡,而是等服务器的 `MulticastElim` 来播放死亡表现。如果 OnRep 也检查死亡,可能导致客户端"提前"播放死亡动画,和服务器不同步。

**问:OnRep_Aiming 为什么要用 bAimingButtonPressed 覆盖?**
答:场景:玩家快速按下再松开瞄准键。
1. 按下:`SetAiming(true)` → `bAimingButtonPressed = true` → `ServerSetAiming(true)`
2. 松开:`SetAiming(false)` → `bAimingButtonPressed = false` → `ServerSetAiming(false)`
3. 服务器确认第一次:`bAiming = true` 复制回来 → `OnRep_Aiming` 触发

如果 OnRep 不覆盖,`bAiming` 会被设回 `true`(服务器还没处理第二次),导致瞄准状态"回跳"。用 `bAimingButtonPressed`(最新按钮状态)覆盖,保证本地状态与玩家操作一致。

---

## Q11:COND_OwnerOnly 是什么?哪些数据用它?

### 情景
面试官考察你对复制条件优化的理解。

### 回答
`COND_OwnerOnly`:只复制给拥有这个 Actor 的客户端。

三个属性用了 COND_OwnerOnly:

| 属性 | 为什么只给拥有者 |
|------|-----------------|
| OverlappingWeapon | 拾取提示只有自己看 |
| CarriedAmmo | 备用弹药是私人信息 |
| bUseServerSideRewind | SSR 开关只有拥有者用 |

对比无条件复制的:
- Health/Shield → 所有客户端需要(头顶 Widget 显示血条)
- EquippedWeapon → 所有客户端需要(看到别人拿什么武器)
- bAiming → 所有客户端需要(看到别人瞄准动画)

**原则:只有拥有者需要的数据用 COND_OwnerOnly,所有人都看到的无条件复制。**

### 深入追问

**问:10 人 × 3 个 OwnerOnly 属性能节省多少带宽?**
答:不用 COND_OwnerOnly,每个属性发给 10 个客户端 = 30 次传输。用 COND_OwnerOnly,只发给拥有者 = 10 次传输。节省 67%。

**问:OverlappingWeapon 为什么不复制给所有人?**
答:`OverlappingWeapon` 是"玩家正在看着的武器,还没捡起来"。其他玩家不需要看到你的拾取提示(只你有拾取按钮)。如果复制给所有人,每个人都会看到"按 E 拾取"的提示,但他们没有这个输入。

---

## Q12:PollInit 是什么?为什么要轮询初始化?

### 情景
面试官考察你对异步初始化依赖的处理能力。

### 回答
**问题**:很多对象的创建是异步的,依赖关系不保证顺序。比如:
- PlayerController 的 BeginPlay 时,Character 可能还没 Spawn
- Character 的 BeginPlay 时,PlayerState 可能还没复制过来
- CharacterOverlay Widget 在比赛开始(InProgress)后才创建

**解决方案**:用 `bInitializeXxx` 标志位缓存数据,每帧 Tick 轮询检查,就绪后补刷。

**PlayerController 的 PollInit**:
```cpp
void ABlasterPlayerController::PollInit() {
    if (CharacterOverlay == nullptr) {
        if (BlasterHUD && BlasterHUD->CharacterOverlay) {
            CharacterOverlay = BlasterHUD->CharacterOverlay;
            if (CharacterOverlay) {
                if(bInitializeHealth) SetHUDHealth(HUDHealth, HUDMaxHealth);
                if(bInitializeScore) SetHUDScore(HUDScore);
                // ... 补刷所有缓存数据
            }
        }
    }
}
```

**数据竞争场景**:
```
时刻1: 服务器复制 Health → OnRep_Health → SetHUDHealth
时刻2: SetHUDHealth 发现 CharacterOverlay == nullptr → 缓存 HUDHealth, bInitializeHealth=true
时刻3: 比赛开始 → AddCharacterOverlay → CharacterOverlay 创建
时刻4: 下一帧 Tick → PollInit → bInitializeHealth=true → SetHUDHealth(80, 100)
```

### 深入追问

**问:Character 的 PollInit 为什么调 AddToScore(0)?**
答:PlayerState 可能在 Character BeginPlay 之后才复制过来。等它就绪后,需要把当前 Score 刷到 HUD。`AddToScore(0)` 不改变分数,但会执行内部的 HUD 更新逻辑——"借函数刷 UI"的技巧,避免单独写一个 RefreshHUDScore()。

**问:为什么不用委托而是用轮询?**
答:UE 的属性复制没有"复制完成"的委托。只能用 OnRep(但 OnRep 在数据到达时触发,那时依赖对象可能还没创建)。轮询是最简单可靠的方式——每帧检查"依赖就绪了吗"。代价是每帧一次检查,但检查逻辑很轻(只是 nullptr 判断),可忽略。

---

## Q13:击杀完整链路是怎样的?涉及哪些系统?

### 情景
面试官考察多系统交互的理解。

### 回答
跨 5 个系统:
```
服务器 Character::ReceiveDamage
  │ 护盾扣减 → 血量扣减
  │ 血量 ≤ 0
  ↓
GameMode::PlayerElimated
  ├─→ AttackerPlayerState::AddToScore(+1) → 复制 → OnRep_Score → HUD
  ├─→ GameState::UpdateToScore → 复制 → TopScoringPlayers
  ├─→ VictimPlayerState::AddToDefeats(+1) → 复制 → OnRep_Defeats → HUD
  ├─→ Character::Elim
  │     ├─→ DropOrDestroyWeapon(主/副武器)
  │     ├─→ MulticastElim(全端:溶解+蒙太奇+禁输入)
  │     └─→ SetTimer(3秒 → ElimTimerFinished)
  │           └─→ GameMode::RequestRespawn(随机出生点重生)
  └─→ 遍历所有 PC::BroadcastElim
        └─→ ClientElimAnnouncement(击杀提示)
```

### 深入追问

**问:护盾扣减机制是怎样的?**
答:伤害先打护盾,护盾不够再溢出到血量。
- `Shield >= Damage`:护盾全吸收,血量不掉
- `Shield < Damage`:护盾清零,溢出部分 `(Damage - Shield)` 打血

**问:MulticastElim 为什么用 NetMulticast 而不是 Client RPC?**
答:死亡表现(溶解、蒙太奇、特效)需要所有客户端都看到。Client RPC 只发给指定客户端,NetMulticast 发给所有客户端。这是"全端可见事件"的标准做法。

**问:默认武器和拾取武器死亡时有什么区别?**
答:`bDestroyWeapon` 标志区分:
- 默认武器(`bDestroyWeapon=true`):死亡时直接 `Destroy()`,不留在地上
- 拾取武器(`bDestroyWeapon=false`):死亡时 `Dropped()`,掉到地上可被其他玩家捡

---

## Q14:所有 RPC 都用 Reliable 有什么问题?怎么优化?

### 情景
面试官考察你对网络优化的思考。

### 回答
全 Reliable 的原因:丢失会导致不同步(开枪丢失→弹药不扣,死亡丢失→看不到动画)。

**代价**:网络拥堵时 Reliable RPC 排队重传,可能导致延迟。

**优化方向**:
- 高频操作(开火)改 Unreliable + 服务器端验证
  - 客户端发 Unreliable `ServerFire`
  - 服务器自己维护开火节奏(检查 FireDelay)
  - 丢失的 RPC 由服务器端定时器补上(如果还按着开火键)
  - MulticastFire 保持 Reliable(视觉不能丢)
- 可以用 Unreliable 的:`ServerSetAiming`(瞄准状态也通过 `bAiming` 复制变量同步,RPC 丢了复制会修正)

### 深入追问

**问:Unreliable 的 ServerFire 丢了会怎样?**
答:客户端预测已经在本地播放了开火动画,服务器丢了 RPC 只是这次没造成伤害,不影响视觉。下次开枪时服务器重新同步弹药状态。玩家可能感觉"打中了但没伤害",但比 Reliable 排队导致整体延迟好。

**问:WithValidation 为什么只有开枪加了?**
答:`WithValidation` 生成 `_Validate` 函数,服务器在 `_Implementation` 前验证参数。`ServerFire_Validate` 检查客户端传来的 `FireDelay` 与服务器武器配置是否一致——防止改射速外挂。返回 false → UE 断开客户端连接。

只有开枪加验证:最容易被作弊的操作。其他 RPC(换弹、捡武器)风险较低。严格来说所有 Server RPC 都应该加验证(防作弊最佳实践)。

---

## Q15:你的项目有哪些已知问题?怎么改进?

### 情景
面试官考察你的代码批判能力和改进意识。

### 回答

**已知问题**:
```
1. GrenadeCount 未注册 DOREPLIFETIME(高)
   标了 ReplicatedUsing 但没 DOREPLIFETIME → 不会复制 → OnRep 永远不触发

2. SetHUDTime 服务器端公式错误(中)
   GetCountdownTime() + LevelStartingTime 多加了一个 LevelStartingTime

3. Menu::MenuTearDown 未解绑委托(中)
   5 个委托未移除,Subsystem 生命周期更长,潜在崩溃

4. 全 Reliable + 验证不全(中)
   高频操作应该考虑 Unreliable,所有 Server RPC 应加 Validate
```

**改进方向**:
```
SSR 优化(最值得聊):
  - 按需记录:只记录附近有敌人的角色(空间分区)
  - 降频记录:每 3 帧记一次,Catmull-Rom 插值补偿精度
  - HitBox 精简:18 个合并到 7 个关键部位
  - 弹丸 SSR:按实际飞行时间限制 MaxSimTime

客户端预测错误回滚:
  - 参考 UE CharacterMovementComponent 的 FSavedMove
  - 记录预测状态历史栈,服务器确认不匹配时回滚重放

32 人扩展:
  - Listen Server → Dedicated Server
  - SSR 降频,NetUpdateFrequency 按距离分级
  - 真正的 matchmaking

反作弊加强:
  - 所有 Server RPC 加 WithValidation
  - 服务器端移动验证(位置变化不能超过 MaxWalkSpeed * DeltaTime)
  - SSR 请求频率限制(防刷)
```

### 深入追问

**问:SSR 降频到 20Hz,插值精度够吗?**
答:20Hz 间隔 50ms,比 100ms 延迟小,插值仍可接受。用 Catmull-Rom 插值(比线性插值平滑)。关键是:SSR 的精度要求不需要 60Hz——玩家命中判定容差几十毫秒完全够。

**问:CombatComponent 职责过重怎么拆?**
答:当前 CombatComponent 管射击+换弹+换枪+扔雷+弹药,可以拆成:
- `FireComponent`(射击)
- `ReloadComponent`(换弹)
- `WeaponInventoryComponent`(主副武器管理)
- `ThrowableComponent`(手雷)

代价是组件间通信成本,但可维护性大幅提升。或者迁移到 GAS,用 GameplayAbility 天然分离这些功能。

---

## 速记表

| # | 问题 | 一句话答案 |
|---|------|-----------|
| Q1 | 网络架构 | Listen Server + Steam P2P,适合小规模,低成本 |
| Q2 | 时间同步 | NTP 式,Delta 2-3秒是起点差不是误差,真正误差几十毫秒 |
| Q3 | SSR 流程 | 记录4秒帧历史 → 回溯查找 → 移动HitBox → LineTrace → 恢复 |
| Q4 | 三种武器 SSR | HitScan 直线 / Shotgun 批量 / Projectile 弹道模拟 |
| Q5 | 开火三层调用 | 本地预测 → Server RPC → Multicast 广播,跳过本地 |
| Q6 | 弹丸四路径 | SSR × 服务器/客户端 × 本地/非本地 = 4 种生成方式 |
| Q7 | 弹药同步 | 不用复制变量,AmmoNetSequence 记录预测次数,服务器确认修正 |
| Q8 | bCauseAuthDamage | `!SSR \|\| IsLocallyControlled`,Host 直接伤害 |
| Q9 | 高延迟降级 | Ping>100ms → SSR关闭 → 服务器直射 |
| Q10 | OnRep 原则 | 只做视觉/HUD,不做权威逻辑;服务器本地玩家手动处理 |
| Q11 | COND_OwnerOnly | 私密数据只发给拥有者,节省 67% 带宽 |
| Q12 | PollInit | 异步依赖用轮询+标志位缓存,就绪后补刷 |
| Q13 | 击杀链路 | 5系统联动:伤害→计分→广播→死亡表现→重生 |
| Q14 | 全 Reliable | 保证正确性,优化方向是高频操作改 Unreliable |
| Q15 | 已知问题 | GrenadeCount 未注册 / 公式错误 / 委托未解绑 / 验证不全 |
