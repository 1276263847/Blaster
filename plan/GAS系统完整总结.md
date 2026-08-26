# Blaster GAS 系统完整总结

> 基于 Lyra 最佳实践，为 Blaster 项目搭建的 Gameplay Ability System 框架。
> 包含核心概念、核心代码、核心问答、未来改进四个部分。

---

## 目录

- [一、文件结构](#一文件结构)
- [二、核心概念](#二核心概念)
- [三、核心代码](#三核心代码)
- [四、新旧系统对比](#四新旧系统对比)
- [五、核心问答题](#五核心问答题)
- [六、未来改进方向](#六未来改进方向)
- [七、速记表](#七速记表)

---

## 一、文件结构

### 新建的 GAS 文件

```
Source/Blaster/AbilitySystem/
├── BlasterGameplayTags.h/.cpp              ← Native Tag 定义(Input/State/Event)
├── BlasterAbilitySystemComponent.h/.cpp    ← 自定义 ASC(输入缓冲+互斥+动态Tag)
├── BlasterEffectContext.h/.cpp             ← 自定义 EffectContext(携带武器+爆头)
├── Attributes/
│   ├── BlasterAttributeSet.h/.cpp          ← 属性集基类
│   ├── BlasterHealthSet.h/.cpp             ← Health/MaxHealth/Damage/Healing
│   └── BlasterCombatSet.h/.cpp             ← Shield/MaxShield/ShieldDamage
├── Abilities/
│   ├── BlasterGameplayAbility.h/.cpp       ← 技能基类(Policy+Group)
│   ├── GA_Fire.h/.cpp                      ← 开火技能(WhileInputActive)
│   └── GA_Reload.h/.cpp                    ← 换弹技能(OnInputTriggered)
├── Execution/
│   └── GEC_Damage.h/.cpp                   ← 伤害执行计算(护盾优先扣减)
└── Effects/
    ├── GE_Heal.h/.cpp                      ← 治疗效果(Instant)
    ├── GE_ShieldReplenish.h/.cpp           ← 护盾恢复(Instant)
    ├── GE_SpeedBuff.h/.cpp                ← 加速 buff(Duration 30s + Tag)
    └── GE_JumpBuff.h/.cpp                  ← 跳跃 buff(Duration 30s + Tag)

修改的现有文件:
├── Blaster.Build.cs                        ← 添加 GAS 模块依赖
├── PlayerState/BlasterPlayerState.h/.cpp   ← 挂载 ASC + AttributeSet + GiveAbility
├── GameMode/BlasterGameMode.cpp            ← BeginPlay 初始化 Tag
└── Character/BlasterCharacter.h            ← 添加 GAS 输入函数声明
```

---

## 二、核心概念

### 2.1 GAS 五件套

```
ASC (AbilitySystemComponent)     ← 中枢，管理 Ability/Effect/Tag
GA  (GameplayAbility)            ← 技能，定义"做什么"
GE  (GameplayEffect)             ← 效果，定义"改什么属性/加什么 Tag"
GT  (GameplayTag)                ← 标签，状态/互斥/分类
AS  (AttributeSet)               ← 属性集，定义"有哪些数值"
```

### 2.2 OwnerActor vs AvatarActor

```
OwnerActor (PlayerState):  ASC 的"宿主"，决定 ASC 生命周期
AvatarActor (Character):   ASC 的"操作对象"，实际执行逻辑的 Pawn

核心价值: Character 死亡重生，ASC 在 PlayerState 上存活
          → 技能/属性/冷却全保留，只换 AvatarActor

InitAbilityActorInfo(Owner, Avatar) 绑定两者:
  → 服务器端: OwnerActor 直接赋值不触发 OnRep,需要手动处理
  → 重生时: 只换 AvatarActor,Owner 不变,所有 Ability 收到 OnPawnAvatarSet
```

### 2.3 ActivationPolicy（激活时机）

```
OnInputTriggered    ← 按下激活一次（换弹、扔手雷）
WhileInputActive    ← 按住持续激活（开火、瞄准）
OnSpawn             ← 角色生成时自动激活（被动技能）

判断标准:
  需要 Cost(弹药/法力)        → 用 GA
  需要 Cooldown(射击间隔)     → 用 GA
  需要互斥(不能同时开火换弹)   → 用 GA
  简单输入(移动/跳跃/蹲下)     → 直接调函数,不用 GA
  UI 交互                     → 直接调 Widget,不用 GA
```

### 2.4 ActivationGroup（互斥规则）

```
Independent           ← 独立运行，不互斥（瞄准）
Exclusive_Replaceable ← 互斥，新激活会取消旧的（开火、换弹）
Exclusive_Blocking    ← 互斥，运行时阻止所有其他 Exclusive（大招）

互斥逻辑:
  Independent + 任何           → 不互斥(共存)
  Replaceable + Replaceable   → 新的取消旧的(替换)
  Replaceable + Blocking      → 新的取消旧的(替换)
  Blocking + 任何             → Blocking 运行时,其他 Exclusive 都不能激活
```

### 2.5 元属性（Meta Attribute）

```
Damage/Healing 不是持久状态，是"事件"
  GE_Damage 写 Damage += 20
  → PostGameplayEffectExecute 中: Health -= Damage, SetDamage(0)
  → 用完即清，不持久化

好处: 可以在 PreExecute 中修改伤害(减伤/免疫)，不影响最终血量
对比旧系统: ApplyDamage 直接改 Health,无法拦截
```

### 2.6 GE 的三种 Duration

```
Instant   ← 瞬时，应用一次立即消失（伤害、治疗、护盾恢复）
Duration  ← 持续 N 秒，到期自动移除（加速 buff、换弹状态）
Infinite  ← 永久，手动移除（被动技能、装备属性）

Duration GE 到期自动移除原理:
  GAS 框架内部管理 Duration 计时
  每帧 ASC::Tick 检查过期 GE → 自动移除
  GE 移除 → 持有的 Tag 自动消失 → Modifier 停止生效
  不需要手写 FTimerHandle + Reset
```

### 2.7 Stacking（叠加策略）

```
AggregateBySource  ← 同一来源叠加（同一个玩家的多次减速）
AggregateByTarget  ← 同一目标叠加
NoStacking         ← 不叠加，刷新时间

GE_SpeedBuff 配置:
  StackingType = AggregateByTarget
  StackLimitCount = 1                    ← 最多 1 层
  StackDurationRefreshPolicy = Refresh   ← 再次拾取刷新时间

对比旧系统:
  旧: 第二次拾取直接覆盖 Timer,不叠加
  新: 配置化,可以叠加层数或刷新时间,不用改代码
```

---

## 三、核心代码

### 3.1 ASC 挂载与初始化

```cpp
// BlasterPlayerState.cpp — 构造函数
ABlasterPlayerState::ABlasterPlayerState()
{
    AbilitySystemComponent = CreateDefaultSubobject<UBlasterAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
    AbilitySystemComponent->SetIsReplicated(true);
    AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

    HealthSet = CreateDefaultSubobject<UBlasterHealthSet>(TEXT("HealthSet"));
    CombatSet = CreateDefaultSubobject<UBlasterCombatSet>(TEXT("CombatSet"));
}

// PostInitializeComponents — 初始化 + 授予 Ability
void ABlasterPlayerState::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (AbilitySystemComponent)
    {
        AbilitySystemComponent->InitAbilityActorInfo(this, GetPawn());
        GrantDefaultAbilities();    // GiveAbility
        ApplyDefaultEffects();      // 应用初始 GE
    }
}
```

### 3.2 GiveAbility（授予技能）

```cpp
void ABlasterPlayerState::GrantDefaultAbilities()
{
    if (!GetWorld()->GetAuthGameMode()) return;  // 只在服务器

    for (const auto& AbilityClass : DefaultAbilities)
    {
        if (AbilityClass)
        {
            // 创建 Spec(GA的实例化描述符)
            // Spec 包含: Ability指针 + Level + InputID + Handle
            FGameplayAbilitySpec Spec(AbilityClass, 1, 0, this);
            AbilitySystemComponent->GiveAbility(Spec);  // 存入 ASC::Items
        }
    }
}
```

### 3.3 输入处理（Tag 驱动 + 缓冲）

```cpp
// 按键 → Tag → 加入缓冲
void UBlasterAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
    for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
    {
        if (AbilitySpec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
        {
            InputPressedSpecHandles.AddUnique(AbilitySpec.Handle);
            InputHeldSpecHandles.AddUnique(AbilitySpec.Handle);
        }
    }
}

// 每帧集中处理
void UBlasterAbilitySystemComponent::ProcessAbilityInput(float DeltaTime, bool bGamePaused)
{
    // 1. WhileInputActive: 按住期间激活
    for (InputHeldSpecHandles)
        if (Policy == WhileInputActive && !IsActive)
            AbilitiesToActivate.Add(Handle);

    // 2. OnInputTriggered: 按下激活
    for (InputPressedSpecHandles)
        if (Policy == OnInputTriggered && !IsActive)
            AbilitiesToActivate.Add(Handle);

    // 3. 统一激活
    for (AbilitiesToActivate)
        TryActivateAbility(Handle);

    // 4. 清空缓冲
    InputPressedSpecHandles.Reset();
    InputReleasedSpecHandles.Reset();
}
```

### 3.4 互斥管理

```cpp
bool UBlasterAbilitySystemComponent::IsActivationGroupBlocked(EBlasterAbilityActivationGroup Group) const
{
    if (Group == Independent) return false;
    return (ActivationGroupCounts[Exclusive_Blocking] > 0);
}

void UBlasterAbilitySystemComponent::AddAbilityToActivationGroup(...)
{
    ActivationGroupCounts[Group]++;
    if (Group == Exclusive_Replaceable || Group == Exclusive_Blocking)
        CancelActivationGroupAbilities(Exclusive_Replaceable, ...);  // 取消旧的
    ensure(ActivationGroupCounts[Exclusive_Blocking] <= 1);  // 同时只能一个 Blocking
}
```

### 3.5 HealthSet（属性集 + 元属性转换）

```cpp
// 属性定义
UPROPERTY(ReplicatedUsing = OnRep_Health)
FGameplayAttributeData Health;        // 持久属性

UPROPERTY(meta = (HideFromModifiers))
FGameplayAttributeData Damage;        // 元属性(用完即清)

// GE 应用后:把 Damage 转成 -Health
void UBlasterHealthSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
    if (Data.EvaluatedData.Attribute == GetDamageAttribute())
    {
        SetHealth(FMath::Clamp(GetHealth() - GetDamage(), 0.f, GetMaxHealth()));
        SetDamage(0.f);  // 清零元属性
    }
    OnHealthChanged.Broadcast(Instigator, Causer, nullptr, GetHealth() - HealthBeforeChange);
    if (GetHealth() <= 0.f && !bOutOfHealth)
        OnOutOfHealth.Broadcast(Instigator, Causer, nullptr, ...);
}

// Clamp
void UBlasterHealthSet::ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const
{
    if (Attribute == GetHealthAttribute())
        NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
    else if (Attribute == GetMaxHealthAttribute())
        NewValue = FMath::Max(NewValue, 1.f);
}
```

### 3.6 GEC_Damage（伤害计算 + 武器引用）

```cpp
void UGEC_Damage::Execute_Implementation(...) const
{
    // 从 EffectContext 读取武器和爆头标记
    const FBlasterEffectContext* BlasterContext = static_cast<const FBlasterEffectContext*>(EffectContext.Get());
    if (BlasterContext)
    {
        if (const AWeapon* Weapon = BlasterContext->GetWeapon())
        {
            bIsHeadShot = BlasterContext->IsHeadShot();
            Damage = bIsHeadShot ? Weapon->GetHeadShotDamage() : Weapon->GetDamage();
        }
    }

    // 护盾优先扣减
    if (CurrentShield >= Damage)
    {
        OutExecutionOutput.AddOutputModifier(ShieldDamage, Additive, Damage);
        DamageToHealth = 0;  // 护盾全吸收
    }
    else
    {
        OutExecutionOutput.AddOutputModifier(ShieldDamage, Additive, CurrentShield);
        DamageToHealth = Damage - CurrentShield;  // 溢出打血
    }

    // 溢出部分扣血
    if (DamageToHealth > 0)
        OutExecutionOutput.AddOutputModifier(HealthSet.Damage, Additive, DamageToHealth);
}
```

### 3.7 BlasterEffectContext（携带武器+爆头）

```cpp
// 自定义 EffectContext,让 GEC_Damage 能读取武器属性
USTRUCT()
struct FBlasterEffectContext : public FGameplayEffectContext
{
    const AWeapon* GetWeapon() const { return Weapon.Get(); }
    void SetWeapon(const AWeapon* InWeapon) { Weapon = InWeapon; }

    bool IsHeadShot() const { return bIsHeadShot; }
    void SetHeadShot(bool bInHeadShot) { bIsHeadShot = bInHeadShot; }

protected:
    TWeakObjectPtr<const AWeapon> Weapon;  // 武器弱引用
    bool bIsHeadShot = false;              // 爆头标记
};

// 武器命中时创建 Context:
BlasterContext->SetWeapon(this);       // 武器引用
BlasterContext->SetHeadShot(bHeadShot);  // 爆头标记
// → GEC_Damage 从 Context 读武器,用 Weapon->GetDamage()
// → 不同武器不同伤害,数据驱动
```

### 3.8 GA_Fire（开火技能）

```cpp
UGA_Fire::UGA_Fire(...)
{
    ActivationPolicy = WhileInputActive;        // 按住激活
    ActivationGroup = Exclusive_Replaceable;      // 互斥可替换
    NetExecutionPolicy = LocalPredicted;         // 客户端预测
}

void UGA_Fire::ActivateAbility(...)
{
    Super::ActivateAbility(...);
    FireOnce();  // 立即射第一发
}

void UGA_Fire::InputReleased(...)
{
    Super::InputReleased(...);
    EndAbility(...);  // 松开 → 结束
}

void UGA_Fire::FireOnce()
{
    if (!CanFire()) return;
    // 根据武器类型分发
    switch (FireType) {
        case HitScan:   FireHitScan(target); break;
        case Projectile: FireProjectile(target); break;
        case Shotgun:   FireShotgun(); break;
    }
}
```

### 3.9 GA_Reload（换弹技能）

```cpp
UGA_Reload::UGA_Reload(...)
{
    ActivationPolicy = OnInputTriggered;         // 按下一次
    ActivationGroup = Exclusive_Replaceable;      // 互斥可替换
}

void UGA_Reload::ActivateAbility(...)
{
    HandleReload();                    // 播放换弹蒙太奇
    BlasterASC->AddDynamicTagGameplayEffect(State.Reloading);  // 加 Tag
    // 蒙太奇结束 → OnReloadMontageEnded
}

void UGA_Reload::OnReloadMontageEnded()
{
    Combat->UpdateAmmoValues();        // 更新弹药
    BlasterASC->RemoveDynamicTagGameplayEffect(State.Reloading);  // 移除 Tag
    EndAbility(...);                   // 结束
}
```

### 3.10 GE_SpeedBuff（加速效果）

```cpp
UGE_SpeedBuff::UGE_SpeedBuff()
{
    DurationPolicy = HasDuration;
    DurationMagnitude = FScalableFloat(30.f);           // 持续 30 秒

    InheritableOwnedTagsContainer.AddTag(State.SpeedBuff); // 加 Tag

    StackingType = AggregateByTarget;                    // 按目标叠加
    StackLimitCount = 1;                                  // 最多 1 层
    StackDurationRefreshPolicy = Refresh;                 // 再次拾取刷新时间
    // 到期自动移除，不需要手写 Reset
}

// 对比旧系统(BuffComponent):
// 旧: SetTimer(30s) + MulticastSpeedBuff + ResetSpeeds (手动管理)
// 新: GE Duration 30s + Tag (框架自动管理)
```

---

## 四、新旧系统对比

| 维度 | 旧系统(手写) | 新系统(GAS) |
|------|-------------|-------------|
| 属性管理 | float + 手动 Clamp | AttributeSet + 自动 Clamp + 事件 |
| 伤害计算 | ReceiveDamage 手写 | GE_Damage + GEC_Damage + PostExecute |
| 状态互斥 | CombatState enum + switch | ActivationGroup + Tag |
| Buff | Timer + Multicast + Reset | Duration GE(自动到期) |
| 网络同步 | 手写 Replicated + OnRep + RPC | ASC 自动同步 |
| 客户端预测 | 手写 AmmoNetSequence | FPredictionKey 框架回滚 |
| 重生 | 状态全丢,重新初始化 | ASC 在 PlayerState,状态保留 |
| 输入 | EnhancedInput 直接调函数 | Tag 驱动 + 缓冲 + 集中处理 |
| 伤害值 | 写死在武器代码中 | 从 EffectContext 读武器属性 |
| Buff 叠加 | 不支持(直接覆盖) | StackingType 配置 |
| 特效音效 | 硬编码在武器代码 | (未来: GameplayCue 解耦) |

---

## 五、核心问答题

### Q1: 为什么 ASC 挂在 PlayerState 而不是 Character?

```
PlayerState 跨重生存活，Character 死了重生只换 AvatarActor。
ASC/属性/Ability/Cooldown 全保留，不会因死亡丢失。

旧系统(CombatComponent 在 Character 上):
  死亡 → CombatComponent 销毁 → CarriedAmmo 丢失 → 需要重新 SpawnDefaultWeapon

新系统(ASC 在 PlayerState 上):
  死亡 → Character 销毁 → PlayerState 还在 → ASC 保留
  重生 → 只换 AvatarActor → 调 InitAbilityActorInfo(PS, 新Character)
```

### Q2: OwnerActor 和 AvatarActor 有什么区别?

```
OwnerActor = PlayerState，ASC 的宿主，决定生命周期
AvatarActor = Character，当前操作的 Pawn，实际执行逻辑
InitAbilityActorInfo(Owner, Avatar) 绑定两者

关键: 服务器本地玩家直接赋值复制变量不触发 OnRep
     需要在 Setter 中手动处理 或 OnRep 中覆盖预测值
```

### Q3: 什么是元属性?为什么 Damage 是元属性?

```
元属性不持久化，用完即清。
GE_Damage 写 Damage += 20 → PostExecute 中 Health -= 20, SetDamage(0)

好处:
  1. 可以在 PreExecute 中修改伤害(减伤/免疫)
  2. 不影响最终血量(Health 才是持久状态)
  3. 用完即清,不会累积

对比旧系统: ApplyDamage 直接改 Health,无法拦截
```

### Q4: ActivationGroup 怎么实现互斥?

```
Independent: 永不阻止
Replaceable: 有 Blocking 在跑就阻止；新 Replaceable 激活会取消旧的
Blocking: 有任何 Exclusive 在跑就阻止；运行时阻止所有其他 Exclusive

场景演示:
  开火中按换弹 → GA_Reload 激活 → 取消 GA_Fire (都是 Replaceable)
  开火中按瞄准 → GA_Aim 激活 (Independent) → GA_Fire 继续 (不互斥)
  大招中按开火 → GA_Fire 尝试激活 → 被 Blocking 阻止
```

### Q5: GA 是怎么被激活的?

```
① GiveAbility(授予): PlayerState::PostInitializeComponents → GiveAbility → 存入 ASC::Items
② 按键 → Tag: EnhancedInput → AbilityInputTagPressed(InputTag.Fire)
③ 输入缓冲: ASC 把匹配的 Spec Handle 加入 InputPressedSpecHandles
④ 每帧处理: ProcessAbilityInput → 根据 Policy 决定激活 → TryActivateAbility
⑤ 激活检查: CanActivateAbility(检查 Cost/Cooldown/Group)
⑥ 执行: ActivateAbility → FireOnce/HandleReload
⑦ 结束: 松开按键 → EndAbility

Spec 是什么: GA 的"实例化描述符"，记录 Handle/Level/InputID/激活状态
GiveAbility 做了什么: 分配 Handle + 存入 Items + 创建实例 + 回调 OnGiveAbility + 复制到客户端
```

### Q6: GE_Damage 的伤害值从哪来?

```
不在 GE 蓝图中写死。
武器命中时创建 BlasterEffectContext:
  → SetWeapon(this)      ← 武器引用
  → SetHeadShot(true)    ← 爆头标记
GEC_Damage::Execute 从 Context 读武器:
  → Damage = bHeadShot ? Weapon->GetHeadShotDamage() : Weapon->GetDamage()

不同武器不同伤害:
  AssaultRifle: Damage=20, HeadShot=40
  SniperRifle:  Damage=80, HeadShot=200
  → 数据驱动,换武器自动用对应伤害值
```

### Q7: Duration GE 到期后怎么自动移除?

```
GAS 框架内部管理 Duration 计时。
GE 应用时 ASC 记录到期时间。
每帧 ASC::Tick 检查过期 GE → 自动移除。
GE 移除 → 持有的 Tag 自动消失 → Modifier 停止生效。
不需要手写 FTimerHandle + Reset。

对比旧系统:
  旧: SetTimer(30s) + ResetSpeeds + MulticastSpeedBuff (3 个函数)
  新: GE Duration=30s (1 个配置,框架全自动)
```

### Q8: 属性变化的完整链路是怎样的?

```
ApplyGameplayEffect(GE_Damage)
  → PreGameplayEffectExecute(保存旧值,可修改伤害)
  → Modifier 应用(Damage += 20,写元属性)
  → PostGameplayEffectExecute(Damage→-Health, 清零元属性, 广播事件)
  → PreAttributeChange(Clamp 0~MaxHealth)
  → PostAttributeChange(同步关联属性,如 MaxHealth 变→Health 也调)
  → DOREPLIFETIME 自动复制到客户端
  → OnRep_Health(GAMEPLAYATTRIBUTE_REPNOTIFY + 广播委托)
  → HUD 更新 / 死亡检测
```

### Q9: GA 之间设置了哪些关系?

```
GA_Fire:   WhileInputActive + Exclusive_Replaceable
GA_Reload: OnInputTriggered + Exclusive_Replaceable
GA_Aim:    WhileInputActive + Independent (待创建)

两者都是 Replaceable → 互斥:
  开火中换弹 → 取消开火
  换弹中开火 → 取消换弹

GA_Aim 是 Independent → 不互斥:
  可以边开火边瞄准
```

### Q10: 为什么不用 GA 实现移动和跳跃?

```
GA 适合: 有 Cost/Cooldown/互斥/预测回滚的战斗技能
移动/跳跃: 简单输入，直接改 CharacterMovement，没有 Cost/Cooldown
用 GA 反而增加开销，不划算

判断标准:
  需要 Cost(消耗弹药)    → 用 GA
  需要 Cooldown(射击间隔) → 用 GA
  需要互斥(不能同时做)   → 用 GA
  简单输入(改速度/改状态) → 直接调函数
  UI 交互                 → 直接调 Widget
```

### Q11: GAS 的预测机制是怎样的?

```
GAS 内置 FPredictionKey:
  客户端 TryActivateAbility 时生成 PredictionKey
  客户端预测执行(本地先做)
  服务器确认后:
    → 匹配 → 预测成功，保留
    → 不匹配 → 预测失败，框架自动回滚

对比旧系统:
  旧: 手写 AmmoNetSequence 记录预测次数
  新: FPredictionKey 框架自动管理回滚
```

### Q12: 当前 GAS 系统还缺什么?

```
已实现:
  ✅ ASC + AttributeSet 基础设施
  ✅ Tag 定义系统
  ✅ GA_Fire / GA_Reload
  ✅ GEC_Damage 伤害计算
  ✅ 4 种 Buff Effect
  ✅ GiveAbility 授予逻辑
  ✅ BlasterEffectContext(武器+爆头)

待实现(蓝图层):
  ⬜ 输入绑定(EnhancedInput → AbilityInputTagPressed)
  ⬜ ProcessAbilityInput 每帧调用
  ⬜ 蓝图资产(BP_GA_xxx / BP_GE_xxx)

待实现(C++层):
  ⬜ 重生时重置属性(GE_Respawn)
  ⬜ HUD 绑定 OnHealthChanged 委托
  ⬜ Cost/Cooldown GE 配置

未来改进:
  ⬜ AbilityTask(异步蒙太奇)
  ⬜ GameplayCue(特效解耦)
  ⬜ GameplayEvent(Ability 间通信)
```

---

## 六、未来改进方向

### 6.1 AbilityTask（异步任务）⭐⭐⭐

**当前问题**：GA_Fire 的 ActivateAbility 是同步的——立即执行 FireOnce 然后结束，蒙太奇没有回调。

**改进**：用 AbilityTask 播放蒙太奇并等待结束：

```cpp
// 当前(同步):
void UGA_Fire::ActivateAbility(...)
{
    FireOnce();       // 立即执行
    EndAbility(...);  // 立即结束
}

// 改进(异步):
void UGA_Fire::ActivateAbility(...)
{
    // 启动 AbilityTask: 播蒙太奇并等待
    UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::PlayMontageAndWait(
        this, TEXT("FireMontage"), FireMontage, 1.f);
    Task->OnCompleted.AddDynamic(this, &UGA_Fire::OnMontageEnded);
    Task->ReadyForActivation();
    // Ability 保持激活,直到蒙太奇播完
}

void UGA_Fire::OnMontageEnded()
{
    EndAbility(...);  // 蒙太奇播完才结束
}
```

**常用 AbilityTask**：
```
UAbilityTask_PlayMontageAndWait   ← 播蒙太奇并等待结束
UAbilityTask_WaitTargetData        ← 等待目标数据(SSR 用)
UAbilityTask_WaitDelay             ← 延时等待
UAbilityTask_WaitInputPress        ← 等待按键(连击技能)
UAbilityTask_ApplyGameplayEffect   ← 异步应用 GE
```

**价值**：让复杂技能（连击、蓄力、多段）有统一的生命周期管理。

---

### 6.2 GameplayCue（特效/音效解耦）⭐⭐⭐

**当前问题**：特效和音效硬编码在武器代码中。

```cpp
// 当前 HitScanWeapon::Fire:
if (MuzzleFlash) UGameplayStatics::SpawnEmitterAtLocation(..., MuzzleFlash, ...);
if (FireSound) UGameplayStatics::PlaySoundAtLocation(..., FireSound, ...);
if (ImpactParticles) UGameplayStatics::SpawnEmitterAtLocation(..., ImpactParticles, ...);
// → 改特效要改 C++ 代码
```

**改进**：用 GameplayCue 配置化管理：

```
// GE_Damage 蓝图配置:
GameplayCues:
  GameplayCue.Damage.Impact → BP_GC_Damage_Impact(粒子+音效)
  GameplayCue.Damage.Muzzle → BP_GC_Muzzle(枪口火光)

// GEC_Damage::Execute 触发 Cue:
OutExecutionOutput.AddOutputModifier(
    FGameplayEffectModifierEvaluatedData(
        GameplayCue.Damage.Impact,  // 触发 Cue
        ...
    )
);
// CueManager 自动查找对应 BP_GC,播放特效/音效
```

**价值**：
- 改特效不用碰 C++ 代码（策划在蓝图中配）
- 一个 GE 可以触发多个 Cue（枪口火光 + 命中粒子 + 音效）
- 客户端自动同步播放

---

### 6.3 GameplayEvent（Ability 间通信）⭐⭐

**当前问题**：Ability 之间直接调函数，硬耦合。

```cpp
// 当前 GA_Fire 直接调 CombatComponent:
CombatComponent->LocalFire(target);
CombatComponent->ServerFire(target, delay);
```

**改进**：用 Tag + EventData 解耦：

```cpp
// GA_Fire 发送事件:
FGameplayEventData EventData;
EventData.EventTag = GameplayEvent.Fire;
EventData.Instigator = GetAvatarActorFromActorInfo();
EventData.Target = HitCharacter;
UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(
    GetAvatarActorFromActorInfo(), GameplayEvent.Fire, EventData);

// 其他 Ability 监听:
UAbilityTask_WaitGameplayEvent* WaitTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(...);
WaitTask->EventReceived.AddDynamic(this, &UGA_Reload::OnFireEvent);
```

**应用场景**：
- 击中敌人 → 发送 `GameplayEvent.Hit` → 触发命中特效
- 装备武器 → 发送 `GameplayEvent.Equip` → 触发被动技能
- 死亡 → 发送 `GameplayEvent.Death` → 触发死亡表现

**价值**：Ability 间解耦，新增监听者不用修改发送方。

---

### 6.4 Cost/Cooldown GE 配置 ⭐⭐

**当前问题**：GA_Fire 没有配置 Cost/Cooldown，弹药检查和射速靠旧系统 CombatComponent。

**改进**：在 GA_Fire 蓝图中配置：

```
Cost GameplayEffect: BP_GE_FireCost
  → Modifier: WeaponAmmo -= 1 (每次扣 1 发)
  → 激活前自动检查弹药够不够

Cooldown GameplayEffect: BP_GE_FireCooldown
  → Duration: 0.15秒 (FireDelay)
  → 激活前自动检查冷却
  → 期内不能再次激活
```

**价值**：框架自动管理弹药检查和射速限制，不用手写 CanFire/StartFireTimer。

---

### 6.5 重生重置属性 ⭐⭐

**当前问题**：Character 死亡后 AttributeSet 保留在 PlayerState，重生后 Health 仍然是 0。

**改进**：创建 GE_Respawn，重生时应用：

```cpp
// GE_Respawn:
//   Instant
//   Modifier: Health = MaxHealth (Override)
//   Modifier: Shield = MaxShield (Override)

// BlasterGameMode::RequestRespawn 中:
void ABlasterGameMode::RequestRespawn(...)
{
    ElimmedCharacter->Reset();
    ElimmedCharacter->Destroy();

    // 重置 GAS 属性
    ABlasterPlayerState* PS = ElimmedController->GetPlayerState<ABlasterPlayerState>();
    if (PS && PS->GetAbilitySystemComponent())
    {
        PS->GetAbilitySystemComponent()->ApplyGameplayEffectToSelf(GE_Respawn, 1.0f, Context);
    }

    RestartPlayerAtPlayerStart(ElimmedController, PlayerStarts[Selection]);
}
```

---

### 6.6 HUD 绑定属性委托 ⭐

**当前问题**：HealthSet 的 OnHealthChanged 委托已定义但没人绑定。

**改进**：在 PlayerController 或 Character 中绑定：

```cpp
// BlasterPlayerController 或 BlasterCharacter:
void ABlasterCharacter::PostInitializeComponents()
{
    Super::PostInitializeComponents();

    ABlasterPlayerState* PS = GetPlayerState<ABlasterPlayerState>();
    if (PS && PS->GetHealthSet())
    {
        PS->GetHealthSet()->OnHealthChanged.AddDynamic(this, &ABlasterCharacter::OnHealthChanged);
        PS->GetHealthSet()->OnOutOfHealth.AddDynamic(this, &ABlasterCharacter::OnOutOfHealth);
    }
}

void ABlasterCharacter::OnHealthChanged(UAttributeSet* Set, AActor* Instigator, AActor* Causer, float Delta)
{
    UpdateHUDHealth();  // 刷血条
}

void ABlasterCharacter::OnOutOfHealth(UAttributeSet* Set, AActor* Instigator, AActor* Causer, float Delta)
{
    // 触发死亡逻辑
    Elim(false);
}
```

---

## 七、速记表

```
五件套:   ASC(中枢) + GA(技能) + GE(效果) + Tag(标签) + AS(属性)
挂载:     ASC + AS 在 PlayerState 上，跨重生存活
Owner:    PlayerState(宿主) vs Character(操作对象)
激活:     GiveAbility → 按键 → Tag → 缓冲 → ProcessInput → TryActivate
互斥:     Independent/Replaceable/Blocking 三级
元属性:   Damage/Healing 用完即清，PostExecute 转换
GE模式:   Instant(瞬时) / Duration(限时) / Infinite(永久)
伤害值:   从 BlasterEffectContext 读武器，不写死
不用GA:   移动/跳跃/蹲下/UI(无 Cost/Cooldown)
EffectContext: 携带武器引用+爆头标记，让 GEC_Damage 读真实伤害
Spec:     GA的实例化描述符(Handle/Level/InputID/激活状态)
GiveAbility: 分配Handle + 存入Items + 创建实例 + 回调OnGiveAbility
预测:     FPredictionKey 框架自动回滚(替代手写 AmmoNetSequence)

未来改进:
  AbilityTask   → 异步蒙太奇(PlayMontageAndWait)
  GameplayCue   → 特效音效解耦(配置化管理)
  GameplayEvent → Ability间通信(Tag+EventData)
  Cost/Cooldown → 框架自动检查(替代手写CanFire)
  GE_Respawn    → 重生重置属性
  HUD绑定       → OnHealthChanged委托
```
