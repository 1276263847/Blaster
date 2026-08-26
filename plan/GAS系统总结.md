# Blaster GAS 系统总结

> 基于 Lyra 最佳实践，为 Blaster 项目搭建的 Gameplay Ability System 框架。
> 包含核心概念、核心代码、核心问答三个部分。

---

## 一、文件结构

```
Source/Blaster/AbilitySystem/
├── BlasterGameplayTags.h/.cpp              ← 18 个 Native Tag 定义
├── BlasterAbilitySystemComponent.h/.cpp    ← 自定义 ASC
├── BlasterEffectContext.h/.cpp             ← 自定义 EffectContext(携带武器+爆头)
├── Attributes/
│   ├── BlasterAttributeSet.h/.cpp          ← 属性集基类
│   ├── BlasterHealthSet.h/.cpp             ← Health/MaxHealth/Damage/Healing
│   └── BlasterCombatSet.h/.cpp             ← Shield/MaxShield/ShieldDamage
├── Abilities/
│   ├── BlasterGameplayAbility.h/.cpp       ← 技能基类(Policy+Group)
│   ├── GA_Fire.h/.cpp                      ← 开火技能
│   └── GA_Reload.h/.cpp                    ← 换弹技能
├── Execution/
│   └── GEC_Damage.h/.cpp                   ← 伤害执行计算(护盾优先扣减)
└── Effects/
    ├── GE_Heal.h/.cpp                      ← 治疗效果
    ├── GE_ShieldReplenish.h/.cpp           ← 护盾恢复
    ├── GE_SpeedBuff.h/.cpp                ← 加速 buff
    └── GE_JumpBuff.h/.cpp                  ← 跳跃 buff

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
```

### 2.3 ActivationPolicy（激活时机）

```
OnInputTriggered    ← 按下激活一次（换弹、扔手雷）
WhileInputActive    ← 按住持续激活（开火、瞄准）
OnSpawn             ← 角色生成时自动激活（被动技能）
```

### 2.4 ActivationGroup（互斥规则）

```
Independent           ← 独立运行，不互斥（瞄准）
Exclusive_Replaceable ← 互斥，新激活会取消旧的（开火、换弹）
Exclusive_Blocking    ← 互斥，运行时阻止所有其他 Exclusive（大招）
```

### 2.5 元属性（Meta Attribute）

```
Damage/Healing 不是持久状态，是"事件"
  GE_Damage 写 Damage += 20
  → PostGameplayEffectExecute 中: Health -= Damage, SetDamage(0)
  → 用完即清，不持久化
```

### 2.6 GE 的三种 Duration

```
Instant   ← 瞬时，应用一次立即消失（伤害、治疗）
Duration  ← 持续 N 秒，到期自动移除（加速 buff）
Infinite  ← 永久，手动移除（被动技能）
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
    // WhileInputActive: 按住期间激活
    for (InputHeldSpecHandles)
        if (Policy == WhileInputActive && !IsActive)
            AbilitiesToActivate.Add(Handle);

    // OnInputTriggered: 按下激活
    for (InputPressedSpecHandles)
        if (Policy == OnInputTriggered && !IsActive)
            AbilitiesToActivate.Add(Handle);

    // 统一激活
    for (AbilitiesToActivate)
        TryActivateAbility(Handle);

    // 清空缓冲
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
```

### 3.6 GEC_Damage（伤害计算）

```cpp
void UGEC_Damage::Execute_Implementation(...) const
{
    // 从 EffectContext 读取武器和爆头标记
    const FBlasterEffectContext* BlasterContext = ...;
    if (const AWeapon* Weapon = BlasterContext->GetWeapon())
    {
        bIsHeadShot = BlasterContext->IsHeadShot();
        Damage = bIsHeadShot ? Weapon->GetHeadShotDamage() : Weapon->GetDamage();
    }

    // 护盾优先扣减
    if (CurrentShield >= Damage)
    {
        OutExecutionOutput.AddOutputModifier(ShieldDamage, Additive, Damage);
        DamageToHealth = 0;
    }
    else
    {
        OutExecutionOutput.AddOutputModifier(ShieldDamage, Additive, CurrentShield);
        DamageToHealth = Damage - CurrentShield;
    }

    // 溢出部分扣血
    if (DamageToHealth > 0)
        OutExecutionOutput.AddOutputModifier(HealthSet.Damage, Additive, DamageToHealth);
}
```

### 3.7 GA_Fire（开火技能）

```cpp
UGA_Fire::UGA_Fire(...)
{
    ActivationPolicy = WhileInputActive;        // 按住激活
    ActivationGroup = Exclusive_Replaceable;      // 互斥可替换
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
```

### 3.8 GE_SpeedBuff（加速效果）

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
| 重生 | 状态全丢 | ASC 在 PlayerState 保留 |
| 输入 | EnhancedInput 直接调函数 | Tag 驱动 + 缓冲 + 集中处理 |
| 伤害值 | 写死在武器代码中 | 从 EffectContext 读武器属性 |
| Buff 叠加 | 不支持(直接覆盖) | StackingType 配置 |

---

## 五、核心问答题

### Q1: 为什么 ASC 挂在 PlayerState 而不是 Character?

```
PlayerState 跨重生存活，Character 死了重生只换 AvatarActor。
ASC/属性/Ability/Cooldown 全保留，不会因死亡丢失。
```

### Q2: OwnerActor 和 AvatarActor 有什么区别?

```
OwnerActor = PlayerState，ASC 的宿主，决定生命周期
AvatarActor = Character，当前操作的 Pawn，实际执行逻辑
InitAbilityActorInfo(Owner, Avatar) 绑定两者
```

### Q3: 什么是元属性?为什么 Damage 是元属性?

```
元属性不持久化，用完即清。
GE_Damage 写 Damage += 20 → PostExecute 中 Health -= 20, SetDamage(0)
好处:可以在 PreExecute 中修改伤害(减伤/免疫)，不影响最终血量
```

### Q4: ActivationGroup 怎么实现互斥?

```
Independent: 永不阻止
Replaceable: 有 Blocking 在跑就阻止；新 Replaceable 激活会取消旧的
Blocking: 有任何 Exclusive 在跑就阻止；运行时阻止所有其他 Exclusive

场景: 开火中按换弹 → GA_Reload 激活 → 取消 GA_Fire
```

### Q5: GA 是怎么被激活的?

```
GiveAbility(授予) → 存入 ASC::Items
按键 → AbilityInputTagPressed(Tag) → 加入缓冲
每帧 ProcessAbilityInput → 根据 Policy 决定激活 → TryActivateAbility
  → CanActivateAbility(检查 Cost/Cooldown/Group)
  → ActivateAbility(执行逻辑)
松开 → AbilityInputTagReleased → EndAbility
```

### Q6: GE_Damage 的伤害值从哪来?

```
不在 GE 蓝图中写死。
武器命中时创建 BlasterEffectContext:
  → SetWeapon(this)      ← 武器引用
  → SetHeadShot(true)    ← 爆头标记
GEC_Damage::Execute 从 Context 读武器:
  → Damage = bHeadShot ? Weapon->GetHeadShotDamage() : Weapon->GetDamage()
不同武器不同伤害，数据驱动
```

### Q7: Duration GE 到期后怎么自动移除?

```
GAS 框架内部管理 Duration 计时。
GE 应用时 ASC 记录到期时间。
每帧 ASC::Tick 检查过期 GE → 自动移除。
GE 移除 → 持有的 Tag 自动消失 → Modifier 停止生效。
不需要手写 FTimerHandle + Reset。
```

### Q8: 属性变化的完整链路是怎样的?

```
ApplyGameplayEffect(GE_Damage)
  → PreGameplayEffectExecute(保存旧值)
  → Modifier 应用(Damage += 20)
  → PostGameplayEffectExecute(Damage→-Health, 清零, 广播)
  → PreAttributeChange(Clamp 0~MaxHealth)
  → PostAttributeChange(同步关联属性)
  → DOREPLIFETIME 复制到客户端
  → OnRep_Health(GAMEPLAYATTRIBUTE_REPNOTIFY + 广播委托)
  → HUD 更新
```

### Q9: GA 之间设置了哪些关系?

```
GA_Fire:   WhileInputActive + Exclusive_Replaceable
GA_Reload: OnInputTriggered + Exclusive_Replaceable

两者都是 Replaceable → 互斥:
  开火中换弹 → 取消开火
  换弹中开火 → 取消换弹

GA_Aim(待创建): WhileInputActive + Independent
  → 不互斥，可以边开火边瞄准
```

### Q10: 为什么不用 GA 实现移动和跳跃?

```
GA 适合:有 Cost/Cooldown/互斥/预测回滚的战斗技能
移动/跳跃:简单输入，直接改 CharacterMovement，没有 Cost/Cooldown
用 GA 反而增加开销，不划算

判断标准:
  需要 Cost(消耗弹药)    → 用 GA
  需要 Cooldown(射击间隔) → 用 GA
  需要互斥(不能同时做)   → 用 GA
  简单输入(改速度/改状态) → 直接调函数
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
  旧:手写 AmmoNetSequence 记录预测次数
  新:FPredictionKey 框架自动管理回滚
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

待实现:
  ⬜ 输入绑定(EnhancedInput → AbilityInputTagPressed)
  ⬜ ProcessAbilityInput 每帧调用
  ⬜ 蓝图资产(BP_GA_xxx / BP_GE_xxx)
  ⬜ 重生时重置属性(GE_Respawn)
  ⬜ HUD 绑定 OnHealthChanged 委托
  ⬜ Cost/Cooldown GE 配置
  ⬜ AbilityTask(PlayMontageAndWait 等)
```

---

## 六、速记表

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
```
