# Blaster GAS 迁移文档

> 基于 Lyra 的 GAS 最佳实践,为 Blaster 项目搭建完整的 Gameplay Ability System 框架。
> 本文档说明新旧系统的对应关系,帮助理解迁移过程。

---

## 一、文件清单

### 新建的 GAS 文件

```
Source/Blaster/AbilitySystem/
├── BlasterGameplayTags.h/.cpp              ← Tag 定义(Input/State/Event)
├── BlasterAbilitySystemComponent.h/.cpp    ← 自定义 ASC
├── Attributes/
│   ├── BlasterAttributeSet.h/.cpp          ← 属性集基类
│   ├── BlasterHealthSet.h/.cpp             ← Health/MaxHealth/Damage/Healing
│   └── BlasterCombatSet.h/.cpp            ← Shield/MaxShield/ShieldDamage
├── Abilities/
│   ├── BlasterGameplayAbility.h/.cpp       ← 技能基类
│   ├── GA_Fire.h/.cpp                      ← 开火技能
│   └── GA_Reload.h/.cpp                    ← 换弹技能
├── Execution/
│   └── GEC_Damage.h/.cpp                   ← 伤害执行计算
└── Effects/
    ├── GE_Heal.h/.cpp                      ← 治疗效果
    ├── GE_ShieldReplenish.h/.cpp           ← 护盾恢复
    ├── GE_SpeedBuff.h/.cpp                ← 加速buff
    └── GE_JumpBuff.h/.cpp                  ← 跳跃buff
```

### 修改的现有文件

| 文件 | 修改内容 |
|------|---------|
| `Blaster.Build.cs` | 添加 GAS 模块依赖 |
| `PlayerState/BlasterPlayerState.h/.cpp` | 挂载 ASC + AttributeSet |
| `GameMode/BlasterGameMode.cpp` | BeginPlay 初始化 Tag |

---

## 二、新旧系统对应关系

### 属性迁移

| 旧系统(手写) | 新系统(GAS) | 说明 |
|---------------|-------------|------|
| `BlasterCharacter::Health` | `UBlasterHealthSet::Health` | 持久属性,带 Clamp |
| `BlasterCharacter::MaxHealth` | `UBlasterHealthSet::MaxHealth` | 最大血量 |
| `BlasterCharacter::Shield` | `UBlasterCombatSet::Shield` | 护盾 |
| `BlasterCharacter::MaxShield` | `UBlasterCombatSet::MaxShield` | 最大护盾 |
| `ApplyDamage(Damage)` | `UBlasterHealthSet::Damage`(元属性) | 用完即清 |
| `Heal(HealAmount)` | `UBlasterHealthSet::Healing`(元属性) | 用完即清 |

### 技能迁移

| 旧系统(手写) | 新系统(GAS) | 激活策略 | 激活组 |
|---------------|-------------|---------|--------|
| `CombatComponent::Fire()` | `UGA_Fire` | WhileInputActive | Exclusive_Replaceable |
| `CombatComponent::Reload()` | `UGA_Reload` | OnInputTriggered | Exclusive_Replaceable |
| `CombatComponent::SetAiming()` | (蓝图创建 `GA_Aim`) | WhileInputActive | Independent |
| `CombatComponent::ThrowGrenade()` | (蓝图创建 `GA_ThrowGrenade`) | OnInputTriggered | Exclusive_Replaceable |
| `BlasterCharacter::Jump()` | (蓝图创建 `GA_Jump`) | OnInputTriggered | Independent |

### 伤害逻辑迁移

| 旧系统(手写) | 新系统(GAS) | 说明 |
|---------------|-------------|------|
| `ReceiveDamage()` | `GEC_Damage::Execute()` | 护盾扣减 + 血量扣减 |
| `ApplyDamage()` | `ApplyGameplayEffectToTarget(GE_Damage)` | 触发伤害 GE |
| `OnRep_Health()` | `OnRep_Health`(AttributeSet) + `OnHealthChanged` 委托 | 自动复制 |

### Buff 迁移

| 旧系统(BuffComponent) | 新系统(GAS) | 说明 |
|----------------------|-------------|------|
| `Heal() + HealRampUp()` | `GE_Heal`(Instant 或 Duration+Period) | 渐变回血 |
| `ReplenishShield()` | `GE_ShieldReplenish`(Instant) | 护盾恢复 |
| `BuffSpeed() + ResetSpeeds()` | `GE_SpeedBuff`(Duration 30s + Tag) | 到期自动移除 |
| `BuffJump() + ResetJump()` | `GE_JumpBuff`(Duration 30s + Tag) | 到期自动移除 |
| `MulticastSpeedBuff()` | ASC 自动同步 Tag | 不用手写 RPC |

---

## 三、核心设计决策

### 1. ASC 挂在 PlayerState 上

**原因**:角色死亡重生时 Character 销毁,ASC 在 PlayerState 上存活,所有 Ability/属性/冷却保留。

**对比旧系统**:
- 旧:CombatComponent 在 Character 上,死亡后状态全丢,重生要重新 SpawnDefaultWeapon
- 新:ASC 在 PlayerState 上,重生后只换 AvatarActor,Ability/属性全保留

### 2. 输入用 Tag 驱动

**原因**:
- 输入缓冲:按一次键,一帧内所有匹配的 Ability 都能收到
- 集中处理:在 `ProcessAbilityInput` 统一激活,避免冲突
- 可配置:Ability 在蓝图中配置 InputTag

**对比旧系统**:
- 旧:EnhancedInput 直接调 `FireButtonPressed(true)` → `Fire()`
- 新:EnhancedInput → `AbilityInputTagPressed(InputTag.Fire)` → `ProcessAbilityInput` → `TryActivateAbility(GA_Fire)`

### 3. ActivationGroup 互斥

**原因**:替代 `CombatState` 枚举的硬编码 switch-case,数据驱动。

| 旧系统 | 新系统 |
|--------|--------|
| `ECS_Unoccupied` | 无 Tag |
| `ECS_Reloading` | `State.Reloading` Tag |
| `ECS_ThrowingGrenade` | `State.ThrowingGrenade` Tag |
| `ECS_SwappingWeapons` | `State.SwappingWeapons` Tag |
| switch-case 检查 | `IsActivationGroupBlocked()` |

### 4. 元属性设计

Damage 和 Healing 是元属性(不持久化,用完即清):
- GE_Damage 修改 `Damage` 属性(不直接改 Health)
- `PostGameplayEffectExecute` 把 Damage 转成 `-Health`
- `SetDamage(0)` 清零元属性

**好处**:可以在 `PreGameplayEffectExecute` 中修改伤害值(减伤/护盾吸收),不影响最终血量。

### 5. Buff 用 Duration GE 替代 Timer

**旧系统**:
```cpp
FTimerHandle SpeedBuffTimer;
SetTimer(SpeedBuffTimer, &ResetSpeeds, 30.f);
MulticastSpeedBuff(1600, 800);  // 手动 RPC 同步
```

**新系统**:
```cpp
GE_SpeedBuff(Duration=30s, Tag=State.SpeedBuff);
// 到期自动移除,Tag 自动消失,ASC 自动同步
// 不需要 Timer、不需要 Reset、不需要 RPC
```

---

## 四、蓝图创建指南

在 UE 编辑器中创建以下蓝图资产:

### 1. GameplayAbility 蓝图

> **重要原则:什么该用 GA,什么不该用**
>
> | 该用 GA | 不该用 GA |
> |---------|----------|
> | 开火(有 Cost/Cooldown/预测) | 移动(WASD,直接改 CharacterMovement) |
> | 换弹(有状态互斥) | 跳跃(简单跳跃,直接改 Z 速度) |
> | 瞄准(有状态管理) | 蹲下(简单状态切换) |
> | 扔手雷(有 Cost/动画事件) | 基础 UI 交互(菜单/按钮) |
> | 技能/大招(有复杂逻辑) | 拾取(直接调 EquipWeapon) |
>
> **判断标准:**
> - 需要 Cost(弹药/法力) → 用 GA
> - 需要 Cooldown(射击间隔) → 用 GA
> - 需要互斥(不能同时开火和换弹) → 用 GA
> - 需要预测回滚(伤害/弹药) → 用 GA
> - 简单输入(改速度/改状态) → 直接用 EnhancedInput 调函数
> - UI 交互 → 用 EnhancedInput 直接调 Widget 函数

| 蓝图名 | 父类 | 关键配置 | 说明 |
|--------|------|---------|------|
| `BP_GA_Fire` | `UGA_Fire` | InputTag = InputTag.Fire | 有 Cost(弹药)+ Cooldown(射速) |
| `BP_GA_Reload` | `UGA_Reload` | InputTag = InputTag.Reload, ReloadMontage | 有状态互斥 |
| `BP_GA_Aim` | `UBlasterGameplayAbility` | InputTag = InputTag.Aim, ActivationPolicy = WhileInputActive | 有状态管理 + 可能影响散射 |
| `BP_GA_ThrowGrenade` | `UBlasterGameplayAbility` | InputTag = InputTag.ThrowGrenade | 有 Cost(手雷数)+ 蒙太奇事件 |

**不用 GA 的功能(保持 EnhancedInput 直接调函数)**:
- 移动(Move/Look)→ `ABlasterCharacter::MoveForward/LookUp`
- 跳跃 → `ABlasterCharacter::Jump` (UE 内置,直接改 JumpZVelocity)
- 蹲下 → `ABlasterCharacter::Crouch` (UE 内置)
- 拾取武器 → `ABlasterCharacter::EquipButtonPressed` (直接调,无 Cost/Cooldown)
- 菜单/计分板 → Widget 的 SetVisibility

### 2. GameplayEffect 蓝图

| 蓝图名 | 父类 | 关键配置 |
|--------|------|---------|
| `BP_GE_Damage` | `UGameplayEffect` | Instant, Modifier: Damage +20, ExecutionCalc = GEC_Damage |
| `BP_GE_Heal` | `UGE_Heal` | Instant, Healing +100 |
| `BP_GE_ShieldReplenish` | `UGE_ShieldReplenish` | Instant, Shield +50 |
| `BP_GE_SpeedBuff` | `UGE_SpeedBuff` | Duration 30s, Tag = State.SpeedBuff |
| `BP_GE_JumpBuff` | `UGE_JumpBuff` | Duration 30s, Tag = State.JumpBuff |
| `BP_GE_ReloadState` | `UGameplayEffect` | Duration, Tag = State.Reloading |

### 3. 授予 Ability

在 `BlasterPlayerState::PostInitializeComponents` 或 `BlasterCharacter::PossessedBy` 中:

```cpp
// 给 ASC 授予默认 Ability
TSubclassOf<UGameplayAbility> FireAbilityClass = UGA_Fire::StaticClass();
AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(FireAbilityClass, 1, 0, this));
```

或在蓝图中用 `GiveAbility` 节点。

---

## 五、新旧系统对比总结

| 维度 | 旧系统(手写) | 新系统(GAS) |
|------|-------------|-------------|
| 属性管理 | float + 手动 Clamp | AttributeSet + 自动 Clamp + 事件 |
| 伤害计算 | ReceiveDamage 手写 | GE_Damage + GEC_Damage + PostExecute |
| 状态互斥 | CombatState enum + switch-case | ActivationGroup + Tag 关系映射 |
| Buff | Timer + Multicast + Reset | Duration GE(自动到期移除) |
| 网络同步 | 手写 Replicated + OnRep + RPC | ASC 自动同步 |
| 客户端预测 | 手写 AmmoNetSequence | FPredictionKey 框架回滚 |
| 重生 | 状态全丢,重新初始化 | ASC 在 PlayerState,状态保留 |
| 输入处理 | EnhancedInput 直接调函数 | Tag 驱动 + 缓冲 + 集中处理 |
| 冷却 | StartFireTimer 手动 | CooldownGameplayEffect 框架自动 |
| 成本检查 | CanFire 手动检查 | CostGameplayEffect 框架自动 |

---

## 六、后续迁移路径

### 已完成(C++ 框架)
- ✅ ASC + AttributeSet 基础设施
- ✅ Tag 定义系统
- ✅ GA_Fire / GA_Reload
- ✅ GEC_Damage 伤害计算
- ✅ 4 种 Buff Effect

### 待迁移(蓝图层)
- ⬜ 创建 BP_GA_Fire / BP_GA_Reload 蓝图,配置 InputTag 和蒙太奇
- ⬜ 创建 BP_GE_Damage 蓝图,配置伤害值和 ExecutionCalc
- ⬜ 在 PlayerState/Character 中 GiveAbility
- ⬜ Pickup 调用改为 ApplyGameplayEffectToTarget

### 待迁移(C++ 层)
- ⬜ BlasterCharacter 的 Health/Shield 属性改为从 AttributeSet 读取
- ⬜ ReceiveDamage 完全移除,由 GEC_Damage 替代
- ⬜ CombatState 枚举改为 Tag 检查
- ⬜ BuffComponent 完全移除,由 GE 替代
- ⬜ 输入系统从 EnhancedInput 直接调用改为 Tag 驱动

### 完整迁移后可删除
- `CombatState` 枚举(用 Tag 替代)
- `BuffComponent`(用 GE 替代)
- `ReceiveDamage`(用 GEC_Damage 替代)
- `StartFireTimer`(用 Cooldown GE 替代)
- `AmmoNetSequence`(用 FPredictionKey 替代)
