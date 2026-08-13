# Blaster 项目面试考察点

> 以面试官视角,针对 Blaster 多人射击游戏的代码实现,整理可能考察的问题方向与参考要点。
> 每题附「考察点」(面试官想听什么)和「参考答案」(应该怎么回答)。

---

## 目录

- [一、网络架构基础](#一网络架构基础)
- [二、时间同步](#二时间同步)
- [三、Server-Side Rewind (SSR)](#三server-side-rewind-ssr)
- [四、战斗系统](#四战斗系统)
- [五、客户端预测与服务器权威](#五客户端预测与服务器权威)
- [六、网络复制策略](#六网络复制策略)
- [七、比赛流程与状态机](#七比赛流程与状态机)
- [八、击杀链路](#八击杀链路)
- [九、性能与优化](#九性能与优化)
- [十、设计决策与权衡](#十设计决策与权衡)
- [十一、代码细节追问](#十一代码细节追问)
- [十二、开放性问题](#十二开放性问题)

---

## 一、网络架构基础

### Q1: 你的项目用的是什么网络架构?为什么选这个?

**考察点**:对 UE 网络架构的理解,能否说清各架构的适用场景

**参考答案**:
- Listen Server + Steam P2P,AppId 480
- Listen Server:一个玩家既当服务器又当客户端,适合小规模对战(2-4人)
- 不用 Dedicated Server 的原因:无需 7×24 运行,玩家自己开房即可,部署成本低
- P2P 通过 Steam 中继,不需要公网 IP

**可能的追问**:
- Listen Server 和 Dedicated Server 的区别?
- 如果玩家数增加到 32 人,架构需要怎么改?(答:Dedicated Server +负载均衡)
- Steam P2P 的 NAT 穿透原理?

---

### Q2: ServerTravel 和 ClientTravel 的区别?什么时候用哪个?

**考察点**:UE 旅行机制的理解

**参考答案**:
- `ServerTravel`:服务器带着所有已连接客户端一起旅行到新地图。Host 用这个,因为他是服务器
- `ClientTravel`:客户端自己旅行到指定地址。Join 玩家用这个,连接到 Host 的服务器
- `?listen` URL 参数:旅行后以 Listen Server 模式运行
- `bUseSeamlessTravel`:无缝旅行,后台加载新地图,玩家几乎无感知

---

### Q3: 你的会话系统是怎么设计的?

**考察点**:Online Subsystem 的理解,委托模式

**参考答案**:
- 自研 `MultiplayerSessionsSubsystem`(GameInstanceSubsystem 单例)
- 封装 Steam 会话的 Create/Find/Join/Destroy/Start
- 两层委托:UE 内部委托 → Subsystem 回调 → 广播自定义委托 → Menu 响应
- `bCreateSessionOnDestroy`:已有会话时先异步销毁再重建

**可能的追问**:
- 为什么用 GameInstanceSubsystem 而不是 Actor?(生命周期跟随 GameInstance,比 Actor 长)
- 会话设置里 `bUsesPresence` 和 `bShouldAdvertise` 各有什么用?

---

## 二、时间同步

### Q4: 你的时间同步是怎么实现的?

**考察点**:NTP 式时间同步算法的理解

**参考答案**:
- NTP 式算法:客户端发请求带 T1,服务器收到记 T2,客户端收回复记 T3
- `RTT = T3 - T1`,`SingleTripTime = RTT / 2`
- `CurrentServerTime = T2 + SingleTripTime`
- `Delta = CurrentServerTime - T3`(服务器时间 - 客户端时间)
- `GetServerTime() = GetTimeSeconds() + Delta`
- 首次在 `ReceivedPlayer()` 同步,之后每 5 秒(`TimeSyncFrequency`)校准一次

---

### Q5: 你的时间同步精度是多少?Delta 值大概多大?

**考察点**:区分"Delta 值"和"同步误差"(高频面试题)

**参考答案**:
- **Delta 值**(2-3秒):服务器和客户端 `GetTimeSeconds()` 的起点差。ServerTravel 时服务器先加载地图,`TimeSeconds` 先从 0 开始,客户端晚 2-3 秒才加载完。这是正常的起点差,不是误差
- **同步误差**(几十毫秒):`RTT/2` 估算的不对称误差,这才是真正的精度
- Delta 补偿后,客户端 `GetServerTime()` 和服务器时间的误差在几十毫秒级
- 关键:Delta 大 ≠ 精度差,Delta 只是"出生时间差"

**可能的追问**:
- 为什么 Delta 是 2-3 秒?(ServerTravel 时服务器先加载完地图)
- 为什么每 5 秒还要再同步?(修正时钟漂移:帧率波动导致 TimeSeconds 积分有微小偏差)
- 为什么不用 `GetRealTimeSeconds()`?(不受暂停/时间膨胀影响,但本项目 TimeDilation=1 且无暂停,GetTimeSeconds 也能工作)

---

### Q6: 时间同步在 SSR 中起什么作用?

**考察点**:时间同步的实际用途

**参考答案**:
- SSR 需要知道客户端"开枪那一刻"的服务器时间,才能在帧历史中找到对应帧
- 客户端传 `HitTime = GetServerTime() - SingleTripTime`(回溯到看到敌人的那一刻)
- 服务器用 HitTime 查帧历史,如果时间同步不准,查到的帧不对,命中判定就错
- 所以时间同步是 SSR 的基础

---

## 三、Server-Side Rewind (SSR)

### Q7: 什么是 Server-Side Rewind?为什么需要它?

**考察点**:延迟补偿的核心概念

**参考答案**:
- 问题:客户端看到的敌人位置是延迟前的,打中了但服务器判 miss
- 解决:服务器记录过去 4 秒的 HitBox 位置,收到命中报告后回溯到开枪那一刻重新检测
- 记录方式:每个角色每帧记录 18 个 HitBox 的位置/旋转/大小,存入双向链表
- 超过 4 秒的旧帧自动删除

---

### Q8: 详细说一下 SSR 的完整流程

**考察点**:对 SSR 实现细节的掌握

**参考答案**:
1. 服务器每帧 `SaveFramePackagePerTick`:记录所有角色的 18 个 HitBox 位置,加入链表头部
2. 客户端开枪:`ServerScoreRequest(HitCharacter, TraceStart, HitLocation, HitTime, Weapon)`
3. 服务器收到请求:`GetFrameToCheck(HitTime)` 在目标角色帧历史中查找对应帧(或两帧间插值)
4. `ConfirmHit`:CacheBoxPositions(保存当前) → MoveBoxes(移到历史帧) → LineTrace(先head后body) → ResetHitBoxes(恢复)
5. 确认命中:`ApplyDamage` → ReceiveDamage → 击杀链路

**可能的追问**:
- 为什么要插值?(HitTime 不一定正好落在某一帧上)
- 为什么要先 head 后 body?(同时开启无法区分爆头/身体)
- 为什么要 CacheBoxPositions + ResetHitBoxes?(HitBox 被移动了,必须恢复)

---

### Q9: 三种武器类型的 SSR 有什么区别?

**考察点**:对不同武器 SSR 实现的理解

**参考答案**:
- HitScan:单条 LineTrace,先 head 后 body
- Shotgun:多条 LineTrace(10颗弹丸),批量处理——先对所有角色开 head 做 10 次 LineTrace,再开 body 做 10 次。统计每个角色的爆头/身体命中次数
- Projectile:用 `PredictProjectilePath` 重新模拟弹道弧线(不是直线),因为弹丸有飞行时间和重力

**可能的追问**:
- Projectile SSR 为什么客户端要传 InitialVelocity?(服务器需要重新模拟弹道,需要初始速度向量)
- Shotgun 为什么批量处理而不是逐个角色?(减少 LineTrace 次数:20次 vs 10N次)

---

### Q10: 如果玩家延迟太高,SSR 怎么处理?

**考察点**:高延迟的降级策略

**参考答案**:
- 客户端每帧 `CheckPing`:`GetCompressedPing() * 4 > 100ms` → `ServerReportPingStatus(true)`
- 服务器广播 `HighPingDelegate` → 武器 `OnPingTooHigh(true)` → `bUseServerSideRewind = false`
- SSR 关闭后:服务器直接造成伤害(不回溯),退化为服务器权威直射
- 如果延迟超过 4 秒(MaxRecordTime),`GetFrameToCheck` 返回空帧,判定未命中(安全降级)
- `GetCompressedPing() * 4` 是因为 UE 内部把 ping 压缩为 ping/4 存储

---

### Q11: SSR 的 HitBox 碰撞通道是怎么设计的?

**考察点**:碰撞系统的理解

**参考答案**:
- 自定义 `ECC_HitBox` 碰撞通道
- HitBox 的 ObjectType = ECC_HitBox
- 忽略所有通道,只响应 ECC_HitBox(避免干扰正常游戏碰撞)
- 默认 NoCollision,只在 SSR 的 ConfirmHit 中临时开启
- SSR 时还要关闭角色 Mesh 碰撞(避免干扰射线检测)
- 18 个 HitBox 对应骨骼:head, pelvis, spine_02/03, upperarm/lowerarm/hand_l/r, backpack, blanket, thigh/calf/foot_l/r

---

## 四、战斗系统

### Q12: 开火的完整调用链是怎样的?

**考察点**:客户端预测模式的理解

**参考答案**:
- 三层调用结构:
  1. 客户端 `LocalFire(target)` —— 本地立即播放(预测)
  2. 客户端 `ServerFire(target, delay)` —— RPC 到服务器
  3. 服务器 `MulticastFire(target)` —— 广播给所有客户端
  4. 其他客户端收到 MulticastFire → `LocalFire(target)`
  5. 本地客户端被跳过(已自己播放过)
- 这是"客户端预测"模式:本地先做(零延迟),服务器确认后通知其他端

---

### Q13: bCauseAuthDamage 是什么?为什么要分四种情况?

**考察点**:伤害判定的网络逻辑

**参考答案**:
`bCauseAuthDamage = !bUseServerSideRewind || IsLocallyControlled()`

| SSR | 端 | 本地控制? | 结果 |
|-----|-----|---------|------|
| 关闭 | 服务器 | - | 直接伤害 |
| 开启 | 服务器 | 是(Host) | 直接伤害(Host无延迟) |
| 开启 | 服务器 | 否 | 不伤害,等 SSR |
| 开启 | 客户端 | 是 | 发起 SSR 请求 |
| 开启 | 客户端 | 否 | 不处理(纯视觉) |

- Host 无延迟,不需要 SSR,直接伤害
- 远程客户端发起 SSR 请求,由服务器回溯判定
- SimProxy(其他玩家的模拟代理)上的 Fire 只播放视觉效果,不造成伤害

---

### Q14: ProjectileWeapon 的 Fire 为什么有四条路径?

**考察点**:弹丸武器 SSR 的复杂逻辑

**参考答案**:
根据 SSR × 服务器/客户端 × 本地/非本地 = 4 种:

| 路径 | 角色 | 弹丸类 | SSR? | 目的 |
|------|------|--------|------|------|
| 1 | 服务器+Host | 复制弹丸 | 否 | Host无延迟,复制弹丸直接伤害 |
| 2 | 服务器+非Host | SSR弹丸 | 是 | 为远程客户端提供弹道模拟 |
| 3 | 客户端+本地 | SSR弹丸 | 是 | 本地预测,发起SSR |
| 4 | 客户端+非本地 | SSR弹丸 | 否 | 纯视觉效果 |

两种弹丸类:`ProjectileClass`(复制,直接伤害)和 `ServerSideRewindProjectileClass`(非复制,用于SSR弹道模拟)。

---

### Q15: 弹药同步是怎么做的?为什么不用复制变量?

**考察点**:客户端预测在弹药同步中的应用

**参考答案**:
- `Ammo` 不用 `Replicated`,用 `ClientUpdateAmmo` / `ClientAddAmmo` 两个 Client RPC
- 原因:弹药需要客户端预测(本地先扣弹),用复制变量会覆盖预测值导致"回跳"
- `AmmoNetSequence` 机制:客户端每次扣弹 `++AmmoNetSequence`,服务器确认后 `ClientUpdateAmmo` 来修正
- 修正公式:`Ammo = ServerAmmo - AmmoNetSequence`(减去未确认的消耗)

---

### Q16: 散布(Scatter)是怎么实现的?

**考察点**:射击精度系统

**参考答案**:
- 从枪口往前 `DistanceToSphere` 距离放一个半径 `SphereRadius` 的球
- 在球内随机取一个点,从枪口指向该点的方向就是实际射击方向
- `DistanceToSphere` 越大/`SphereRadius` 越小 → 更精准
- Shotgun 循环 10 次(`NumberOfPellets`)生成 10 个不同方向

---

## 五、客户端预测与服务器权威

### Q17: 哪些操作用了客户端预测?

**考察点**:预测模式的识别

**参考答案**:
- 瞄准:`SetAiming` 直接设值 + 改速度 + `ServerSetAiming`
- 开枪:`LocalFire` 立即播放 + `ServerFire`
- 换弹:`HandleReload` 立即播蒙太奇 + `ServerReload`
- 扣弹:`SpendRound` 立即扣 + `ClientUpdateAmmo` 修正
- 扔雷:立即播蒙太奇 + `ServerThrowGrenade`

核心原则:主动操作先本地执行(零延迟),服务器后确认。

---

### Q18: 服务器本地玩家的 OnRep 不触发,怎么处理?

**考察点**:UE 复制系统的经典陷阱

**参考答案**:
服务器上本地玩家直接赋值复制变量不会触发 OnRep。两种处理方式:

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

---

### Q19: 预测值和服务器值冲突时怎么处理?

**考察点**:预测冲突的解决策略

**参考答案**:
- `bAiming` 冲突:OnRep 用 `bAimingButtonPressed`(最新按钮状态)覆盖
- `Ammo` 冲突:用 `AmmoNetSequence` 修正
- `Health` 不预测:血量是被动状态,客户端无法预测,直接用服务器值
- `CombatState` 不处理:服务器是权威,本地蒙太奇已经播了

---

### Q20: 为什么 Health 不做客户端预测?

**考察点**:预测的适用范围

**参考答案**:
- 血量是"被动"状态(被别人打才变),客户端无法预测"我会被打了多少血"
- 对比开枪是"主动"操作,客户端知道自己开了枪,可以预测弹药和动画
- Health 直接用服务器复制值,OnRep 只刷 HUD 和播放受击动画

---

## 六、网络复制策略

### Q21: 复制变量和 RPC 怎么选择?

**考察点**:复制策略的设计原则

**参考答案**:
- **状态用复制变量**:持续同步的数据(Health, EquippedWeapon, MatchState),中途加入也能收到当前值
- **事件用 RPC**:一次性通知(Fire, Elim, ElimAnnouncement),错过就没了
- 弹药用 RPC 而非复制变量:需要客户端预测,复制变量会覆盖预测值

---

### Q22: COND_OwnerOnly 是什么?什么时候用?

**考察点**:复制条件的理解

**参考答案**:
- `COND_OwnerOnly`:只复制给拥有这个 Actor 的客户端
- 用于只有拥有者需要的数据:
  - `OverlappingWeapon`:拾取提示只有自己看
  - `CarriedAmmo`:弹药数是私人信息
  - `bUseServerSideRewind`:SSR 开关只有拥有者用
- 所有人都需要的数据(Health, EquippedWeapon, bAiming)用无条件复制
- 10人 × 3个 OwnerOnly 属性可节省 67% 带宽

---

### Q23: 为什么所有 RPC 都用 Reliable?有什么代价?

**考察点**:RPC 可靠性的权衡

**参考答案**:
- 全 Reliable 的原因:丢失会导致不同步(开枪丢失→弹药不扣,死亡丢失→看不到动画)
- 代价:网络拥堵时 Reliable RPC 排队重传,可能导致延迟
- 更优做法:高频操作(开火)用 Unreliable + 服务器端验证(自己维护开火节奏)
- 本项目为简单和正确性全用 Reliable

---

### Q24: WithValidation 是什么?为什么只有开枪加了?

**考察点**:RPC 验证机制

**参考答案**:
- `WithValidation` 生成 `_Validate` 函数,服务器在 `_Implementation` 前先验证参数
- `ServerFire_Validate` 检查客户端传来的 `FireDelay` 与服务器武器配置是否近似相等(误差<0.01)
- 返回 false → UE 断开客户端连接(零容忍)
- 防的是改射速外挂(把 FireDelay 篡改为 0.01 实现极速射击)
- 只有开枪加验证:最容易被作弊的操作。其他 RPC(换弹、捡武器)风险较低
- 严格来说所有 Server RPC 都应该加验证(防作弊最佳实践)

---

### Q25: MulticastFire 为什么要跳过本地客户端?

**考察点**:客户端预测与多播的协调

**参考答案**:
```cpp
void MulticastFire_Implementation(...) {
    if (IsLocallyControlled() && !HasAuthority()) {
        return;  // 跳过本地客户端
    }
    LocalFire(TraceHitTarget);
}
```
- 本地客户端在 `FireHitScanWeapon` 中已经调了 `LocalFire`(客户端预测)
- 如果 MulticastFire 再调一次,会重复播放开火动画和特效
- 所以跳过本地客户端,只给其他客户端播放

---

## 七、比赛流程与状态机

### Q26: 比赛状态机是怎么设计的?

**考察点**:GameMode 状态机

**参考答案**:
- 三阶段:WaitingToStart(热身10s) → InProgress(战斗120s) → Cooldown(冷却10s) → RestartGame
- `bDelayedStart = true`:MatchState 停在 WaitingToStart,等 `StartMatch()` 才进入 InProgress
- GameMode::Tick 每帧计算 CountdownTime,到 0 时推进状态
- Cooldown 是自定义 MatchState(`namespace MatchState { const FName Cooldown; }`)
- 时间计算:`CountdownTime = WarmupTime - (GetTimeSeconds() - LevelStartingTime)`

---

### Q27: MatchState 是怎么通知到客户端的?

**考察点**:复制与直接调用的分工

**参考答案**:
两条路径:
- `OnMatchStateSet(State)`:GameMode 遍历所有 PlayerController 直接调用(服务器端)
- `OnRep_MatchState()`:MatchState 复制到客户端触发(客户端)

为什么需要两条:
1. 服务器端 PlayerController 不触发 OnRep(本地赋值不算)
2. 两条路径最终都调 `HandleMatchHasStarted()` / `HandleCooldown()`,保证逻辑统一

---

### Q28: 中途加入的玩家怎么知道比赛状态?

**考察点**:中途加入处理

**参考答案**:
- `BlasterPlayerController::BeginPlay` → `ServerCheckMatchState()`(Server RPC)
- 服务器:`ServerCheckMatchState_Implementation` → 获取 GameMode 的 MatchState + 4个时间参数 → `ClientJoinMidgame`(Client RPC)
- 客户端:`ClientJoinMidgame_Implementation` → 设置时间参数 → 手动调 `OnMatchStateSet`(直接赋值不触发 OnRep)
- 为什么不用属性复制:时间配置不是复制变量,且 OnRep 不会再次触发

---

## 八、击杀链路

### Q29: 从受到伤害到重生的完整流程?

**考察点**:多系统交互

**参考答案**:
1. 服务器 `ReceiveDamage`:护盾扣减 → 血量扣减 → 血量归零
2. `GameMode::PlayerElimated`:
   - AttackerPlayerState::AddToScore(+1) → 复制 → 客户端 OnRep_Score → HUD
   - GameState::UpdateToScore → 复制 TopScoringPlayers
   - VictimPlayerState::AddToDefeats(+1) → 复制 → 客户端 OnRep_Defeats → HUD
   - Character::Elim → MulticastElim(所有端:溶解+蒙太奇+禁输入) → 3秒定时器
   - 遍历所有 PC::BroadcastElim → ClientElimAnnouncement(击杀提示)
3. 3秒后 `ElimTimerFinished` → `RequestRespawn` → Reset + Destroy + 随机出生点重生

---

### Q30: 护盾扣减机制是怎样的?

**考察点**:伤害计算逻辑

**参考答案**:
- 伤害先打护盾,护盾不够再溢出到血量
- `Shield >= Damage`:护盾全吸收,血量不掉
- `Shield < Damage`:护盾清零,溢出部分 `(Damage - Shield)` 打血

---

### Q31: MulticastElim 为什么用 NetMulticast 而不是 Client RPC?

**考察点**:RPC 类型选择

**参考答案**:
- 死亡表现(溶解、蒙太奇、特效)需要所有客户端都看到
- Client RPC 只发给指定客户端,NetMulticast 发给所有客户端
- 这是"全端可见事件"的标准做法

---

### Q32: 默认武器和拾取武器死亡时有什么区别?

**考察点**:武器掉落逻辑

**参考答案**:
- `bDestroyWeapon` 标志区分:
  - 默认武器(`bDestroyWeapon=true`):死亡时直接 `Destroy()`,不留在地上
  - 拾取武器(`bDestroyWeapon=false`):死亡时 `Dropped()`,掉到地上可被其他玩家捡

---

## 九、性能与优化

### Q33: SSR 的性能开销有多大?

**考察点**:性能意识

**参考答案**:
- 帧记录:每角色每帧记录 18 个 Box(36字节/个),4秒×60帧 = 8640字节/角色,10人约86KB
- 查找:链表遍历最多 240 个节点
- LineTrace:HitScan 2次/请求,Shotgun 20次/请求,Projectile 2次 PredictProjectilePath(较贵)
- 优化方向:降低帧记录频率(每N帧记录一次),减少 HitBox 数量,限制 SSR 请求频率

---

### Q34: 网络更新频率是怎么设置的?

**考察点**:网络优化

**参考答案**:
```cpp
SetNetUpdateFrequency(66.f);     // 每秒最多 66 次网络更新
SetMinNetUpdateFrequency(33.f);  // 最少 33 次
```
角色是高频同步对象(位置、旋转),需要较高更新频率。其他 Actor 可以更低。

---

### Q35: Tick 里的操作有哪些?有没有性能问题?

**考察点**:Tick 优化意识

**参考答案**:
PlayerController::Tick 每帧执行:
- `SetHUDTime()`:计算倒计时(轻量)
- `CheckTimeSync()`:累加计时器,每5秒才发 RPC(轻量)
- `PollInit()`:检查 CharacterOverlay/PlayerState 是否就绪,就绪后不再轮询(轻量)
- `CheckPing()`:读取 CompressedPing(轻量)

Character::Tick:
- `RotateInPlace`:AimOffset 计算(轻量)
- `HideCameraIfCharacterClose`:距离比较(轻量)
- `PollInit()`:PlayerState 就绪后不再轮询(轻量)

CombatComponent::Tick:
- `TraceUnderCrosshairs`:每帧射线检测(有一定开销)
- `SetHUDCrosshairs`:准星扩散计算(轻量)
- `InterpFOV`:FOV 插值(轻量)

LagCompensationComponent::Tick(仅服务器):
- `SaveFramePackagePerTick`:记录18个Box位置(有一定开销,但只在服务器)

---

## 十、设计决策与权衡

### Q36: 为什么用 Listen Server 而不是 Dedicated Server?

**考察点**:架构选型的理由

**参考答案**:
- 适合小规模(2-4人)对战
- 无需 7×24 运行的专用服务器,部署成本低
- 玩家自己开房即可,不需要公网 IP(Steam P2P 中继)
- 缺点:Host 退出则所有人断线,Host 有延迟优势

---

### Q37: 为什么 SSR 的 MaxRecordTime 设为 4 秒?

**考察点**:参数选择的理由

**参考答案**:
- 太短:延迟稍高就无法 SSR(100ms 延迟的玩家 SingleTripTime=50ms,远小于4秒)
- 太长:内存和查找开销增大,且太旧的帧意义不大(角色可能已移动很远)
- 4 秒主要应对网络抖动(偶尔 spike 到几百毫秒)
- 超过 4 秒的请求返回空帧,安全降级为未命中

---

### Q38: 为什么用双向链表存帧历史而不是 TArray?

**考察点**:数据结构选择

**参考答案**:
- 帧历史的操作模式:每帧头部插入新帧,定期尾部删除旧帧
- 双向链表:头/尾插入删除都是 O(1)
- TArray:头部插入 O(n),尾部插入 O(1) 但需要反向遍历查找
- 代价:链表内存不连续,缓存不友好。但帧数量不大(240个),影响可忽略

---

## 十一、代码细节追问

### Q39: PollInit 是什么?为什么要轮询?

**考察点**:异步初始化的处理

**参考答案**:
- 很多对象的创建是异步的,依赖关系不保证顺序
- PlayerController 的 PollInit:等 CharacterOverlay Widget 创建后,补刷缓存的 7 种 HUD 数据
- Character 的 PollInit:等 PlayerState 复制过来后,调 AddToScore(0)/AddToDefeats(0) 触发 HUD 刷新
- 用 `bInitializeXxx` 标志位缓存数据,就绪后补刷

---

### Q40: EquipWeapon 的主副武器逻辑是怎样的?

**考察点**:武器装备系统

**参考答案**:
```cpp
void EquipWeapon(AWeapon* WeaponToEquip) {
    if (EquippedWeapon != nullptr && SecondaryWeapon == nullptr) {
        EquipSecondaryWeapon(WeaponToEquip);  // 已有主武器,放副武器位
    } else {
        EquipPrimaryWeapon(WeaponToEquip);     // 放主武器位
    }
}
```
- 主武器:右手,`EWS_Equipped` 状态
- 副武器:背包,`EWS_EquippedSecondary` 状态
- 已有主+副时捡新武器:丢掉旧主武器,新武器放主手
- 按 Equip 键无目标武器时:切换主副(`SwapWeapons`)

---

### Q41: TraceUnderCrosshairs 为什么射线起点要偏移?

**考察点**:第三人称射线检测

**参考答案**:
- 第三人称相机在角色后方,直接从相机位置做射线会穿过自己的角色
- 偏移 `DistanceToCharacter + 100`:把起点推到角色前方 100 单位
- 加 `AddIgnoredActor(FatherCharacter)` 双保险

---

### Q42: InteractWithCrosshairsInterface 是什么?为什么是空的?

**考察点**:Marker Interface 模式

**参考答案**:
- 空接口(Marker Interface),`BlasterCharacter` 实现了它
- `TraceUnderCrosshairs` 检测命中物体是否实现了这个接口,是则准星变红
- 不需要 `Cast<ABlasterCharacter>`,更解耦
- 未来有其他可被瞄准的 Actor,只要实现接口即可

---

## 十二、开放性问题

### Q43: 如果要支持 32 人对战,代码需要改什么?

**考察点**:架构扩展能力

**参考答案要点**:
- 架构:Listen Server → Dedicated Server
- SSR:32 人的帧历史记录开销增大,需要优化(降低记录频率/按需记录)
- 网络:`NetUpdateFrequency` 可能需要降低,`COND_OwnerOnly` 更重要
- 匹配:需要真正的 matchmaking 而非简单的 "2人就开"
- 性能:Tick 中的 `TraceUnderCrosshairs` 和 `CheckPing` 可能需要降频
- 地图:需要更大的地图和更多出生点

---

### Q44: 项目有哪些可以改进的地方?

**考察点**:代码批判能力

**参考答案要点**:
- `GrenadeCount` 未注册 DOREPLIFETIME(手雷数不同步)
- `SetHUDTime` 服务器端公式多加了 LevelStartingTime
- `Menu::MenuTearDown` 未解绑 5 个委托(潜在崩溃)
- `ProjectileWeapon::Fire` 残留调试日志
- 所有 RPC 都是 Reliable,高频操作应该考虑 Unreliable + 服务器验证
- 只有开枪加了 WithValidation,其他 RPC 也应该加
- 缺少断线重连机制
- 缺少反作弊措施(只验证了 FireDelay)

---

### Q45: 你在这个项目中学到了什么?

**考察点**:学习总结能力

**参考答案要点**:
- UE 网络复制的完整体系:Replicated 属性、RPC、OnRep、COND 条件
- 客户端预测与服务器权威的协调模式
- 延迟补偿(SSR)的设计与实现
- 时间同步(NTP 式算法)在多人游戏中的应用
- 多系统交互的击杀链路设计
- GameInstanceSubsystem 封装在线功能的模式
- PollInit 处理异步初始化依赖的技巧

---

## 面试准备建议

1. **能画图**:比赛状态机、SSR 流程、开火三层调用、击杀链路,面试时能在白板上画出来
2. **能区分概念**:Delta 值 vs 同步误差、复制变量 vs RPC、客户端预测 vs 服务器权威
3. **能说设计原因**:为什么用 Listen Server、为什么 SSR 4秒、为什么弹药用 RPC、为什么 COND_OwnerOnly
4. **能指出问题**:知道项目的不足(GrenadeCount Bug、全 Reliable、验证不全),展示批判思维
5. **能谈改进**:32人怎么改、性能怎么优化、反作弊怎么加强
