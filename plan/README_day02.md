# Blaster 源码分析 — Day 02

> 从拾取检测 → 武器装备、瞄准、动画融合。新增 CombatComponent，重构武器状态机，动画系统全面升级。

---

## 📁 1. 当前目录结构

```
Source/
├── Blaster.Target.cs
├── BlasterEditor.Target.cs
└── Blaster/
    ├── Blaster.Build.cs
    ├── Blaster.h / .cpp
    ├── MyClass.h / .cpp                    # 空占位类（未变）
    ├── Character/
    │   ├── BlasterCharacter.h / .cpp       # ★ 大幅扩展
    │   └── BlasterAnimInstance.h / .cpp    # ★ 大幅扩展
    ├── BlasterComponent/                   # ★ 新增目录
    │   └── CombatComponent.h / .cpp        # ★ 全新文件
    ├── Weapon/
    │   └── Weapon.h / .cpp                # ★ 大幅扩展
    ├── GameMode/
    │   └── LobbyGameMode.h / .cpp          # 未变
    └── HUD/
        └── OverHeadWidget.h / .cpp         # 未变
```

> ★ = Day 02 新增或大幅改动的文件

---

## 🔍 2. 相比 Day 01 的新增/改动

### 🆕 全新：战斗组件 — CombatComponent.h / CombatComponent.cpp

- **它是干什么的**：从 `BlasterCharacter` 中抽离出来的战斗逻辑专属组件。继承 `UActorComponent`，挂载到角色上。负责**武器装备、瞄准状态管理**，全部逻辑走网络复制。

- **为什么抽离成组件**：角色类太容易膨胀，UE 的组件模式让战斗逻辑独立封装。只暴露 `friend class ABlasterCharacter` 允许角色访问私有成员。

- **关键变量**：

  | 变量 | 复制 | 作用 |
  |------|------|------|
  | `Character` | 否 | 指向拥有此组件的角色，在 `PostInitializeComponents` 里赋值 |
  | `EquippedWeapon` 🔴 | `ReplicatedUsing` | 当前装备的武器，复制时回调 `OnRep_EquippedWeapon` |
  | `bAiming` 🔴 | `Replicated` | 是否在瞄准（ADS），通过 `ServerSetAiming` RPC 从客户端同步到服务器 |

- **关键函数**：

  | 函数 | 网络 | 作用 |
  |------|------|------|
  | `EquipWeapon(AWeapon*)` | 服务器执行 | 核心装备逻辑：设 `EWeaponState::EWS_Equipped` → 挂载到 `RightHandSocket` → 设 Owner → 关闭 `bOrientRotationToMovement`，开启 `bUseControllerRotationYaw` |
  | `SetAiming(bool)` | 客户端调用 | 本地设 `bAiming` 并立即调 `ServerSetAiming` RPC |
  | `ServerSetAiming_Implementation` | 🔴 ServerRPC | 服务器端确认瞄准状态，复制给其他客户端 |
  | `OnRep_EquippedWeapon` | 🔴 复制回调 | 装备武器时：关闭 `bOrientRotationToMovement`，开启 `bUseControllerRotationYaw`（瞄准模式转身） |

- **装备逻辑流程**：
  ```
  EquipWeapon(WeaponToEquip)
    ├─ EquippedWeapon = WeaponToEquip
    ├─ WeaponToEquip->SetWeaponState(EWS_Equipped)
    │    ├─ Hide PickupWidget
    │    └─ AreaSphere->SetCollisionEnabled(NoCollision)  // 不让别人再捡
    ├─ AttachActor 到角色 RightHandSocket（武器跟手）
    └─ 角色转身模式：bOrientRotationToMovement = false
                     bUseControllerRotationYaw = true
  ```

---

### 🔄 改动：玩家角色 — BlasterCharacter.h / BlasterCharacter.cpp

**新增组件**：

| 变量 | 类型 | 作用 |
|------|------|------|
| `Combat` 🔴 | `UCombatComponent*` | 战斗组件，构造时创建，`SetIsReplicated(true)` |

**新增输入绑定**：

| 输入 Action | 绑定函数 | 按键 |
|-------------|---------|------|
| `Equip` | `EquipButtonPressed` | E |
| `Crouch` | `CrouchButtonPressed` | Ctrl / C |
| `Aim` (按下) | `AimButtonPressed` | 右键按下 |
| `Aim` (松开) | `AimButtonReleased` | 右键松开 |

**新增函数**：

| 函数 | 网络 | 作用 |
|------|------|------|
| `PostInitializeComponents()` | — | 组件初始化完成后，把 `this` 赋值给 `Combat->Character`，打通组件到角色的引用 |
| `EquipButtonPressed()` | 🔴 | 按 E：服务器直接装备，客户端走 `ServerEquipButtonPressed` RPC |
| `ServerEquipButtonPressed_Implementation()` | 🔴 ServerRPC | 客户端请求服务器执行 `Combat->EquipWeapon(OverlappingWeapon)` |
| `CrouchButtonPressed()` | — | 切换蹲伏状态：`Crouch()` / `UnCrouch()` |
| `AimButtonPressed()` / `AimButtonReleased()` | — | 委托给 `Combat->SetAiming(true/false)` |
| `IsWeaponEquipped()` | — | 返回 `Combat && Combat->EquippedWeapon` 是否有效，供动画实例查询 |
| `IsAiming()` | — | 返回 `Combat && Combat->bAiming`，供动画实例查询 |

**构造函数新增**：
- `GetCharacterMovement()->NavAgentProps.bCanCrouch = true` — 启用蹲伏能力

---

### 🔄 改动：武器 Actor — Weapon.h / Weapon.cpp

**WeaponState 从"定义但不用" → "正式驱动逻辑"**：

| 新增 | 说明 |
|------|------|
| `WeaponState` 加了 `ReplicatedUsing = OnRep_WeaponState` | 🔴 状态变更自动同步所有客户端 |
| `SetWeaponState(EWeaponState)` | 服务器设置状态 + 本地立即响应 |
| `OnRep_WeaponState()` | 🔴 复制回调：客户端收到状态变化后执行 |
| `GetAreaSphere()` | `FORCEINLINE` getter，供外部关闭碰撞用 |

**`SetWeaponState` 逻辑**：
```cpp
WeaponState = State;
switch (WeaponState)
{
case EWS_Equipped:           // 被装备时
    ShowPickupWidget(false); // 隐藏 "按E拾取"
    AreaSphere->SetCollisionEnabled(NoCollision); // 关闭碰撞，防止多人重复拾取
    break;
}
```

**`OnRep_WeaponState` 逻辑**（客户端收到复制时）：
```cpp
case EWS_Equipped:
    ShowPickupWidget(false); // 客户端也隐藏拾取提示
    break;
```

- `GetLifetimeReplicatedProps`：新增 `DOREPLIFETIME(AWeapon, WeaponState)`

---

### 🔄 改动：动画实例 — BlasterAnimInstance.h / BlasterAnimInstance.cpp

**新增动画变量**（全部 `BlueprintReadOnly`）：

| 变量 | 类型 | 作用 |
|------|------|------|
| `bWeaponEquipped` | `bool` | 是否装备了武器 → 动画蓝图切换持武器/空手姿态 |
| `bIsCrouched` | `bool` | 是否蹲伏中 → 动画蓝图切换蹲姿 |
| `bAiming` | `bool` | 是否瞄准中 → 动画蓝图切换 ADS 姿态 |
| `YawOffset` | `float` | 移动方向 vs 瞄准方向的 Yaw 差值 → BlendSpace 扫射混合（-180°~180° 选择对应动画） |
| `Lean` | `float` | 转身角速度（度/秒）→ 角色快速转身时的倾斜动画，限制 ±90° |

**新增内部变量**：
| 变量 | 作用 |
|------|------|
| `CharacterRotationLastFrame` / `CharacterRotation` / `DeltaRotation` | 逐帧记录角色朝向，用于计算 Lean |

**`NativeUpdateAnimation` 新增逻辑**：

1. **数据采集**：
   ```cpp
   bWeaponEquipped = BlasterCharacter->IsWeaponEquipped();
   bIsCrouched     = BlasterCharacter->bIsCrouched;
   bAiming         = BlasterCharacter->IsAiming();
   ```

2. **YawOffset 计算**（扫射混合）：
   ```cpp
   AimRotation = GetBaseAimRotation();           // 相机朝向
   MovementRotation = MakeRotFromX(Velocity);     // 实际移动方向
   DeltaRot = NormalizedDeltaRotator(MovementRotation, AimRotation);
   DeltaRotation = RInterpTo(DeltaRotation, DeltaRot, DeltaTime, 6.0);
   YawOffset = DeltaRotation.Yaw;
   ```
   > 白话：计算"你在往哪走"和"你在看哪"之间的角度差，平滑插值后给 BlendSpace 选动画。

3. **Lean 计算**（转身倾斜）：
   ```cpp
   CharacterRotationLastFrame = CharacterRotation;
   CharacterRotation = GetActorRotation();
   Delta = NormalizedDeltaRotator(CharacterRotation, CharacterRotationLastFrame);
   Target = Delta.Yaw / DeltaTime;               // 角速度
   Interp = FInterpTo(Lean, Target, DeltaTime, 6.0);
   Lean = Clamp(Interp, -90, 90);
   ```
   > 白话：算出每帧你转了多少度，除以时间得到角速度，平滑后限制在 ±90°，动画蓝图用来做转身时的身体倾斜。

---

## 🏗️ Day 02 架构关系图

```
[客户端输入]                    [服务器权威]                  [动画表现]
                                                           BlasterAnimInstance
按 E ──→ EquipButtonPressed ──→ ServerEquipButtonPressed     ├─ Speed
         ├─ HasAuthority?        └─ Combat::EquipWeapon()     ├─ bIsInair
         │  直接装备                  ├─ SetWeaponState       ├─ bIsAccelerating
         └─ 否则 RPC                    (EWS_Equipped)        ├─ bWeaponEquipped ★
                                          │                   ├─ bIsCrouched ★
右键 ──→ AimButtonPressed               │  复制到所有客户端    ├─ bAiming ★
         └─ Combat::SetAiming(true)      │  ├─ OnRep_WeaponState ├─ YawOffset ★
              ├─ 本地 bAiming=true       │  └─ OnRep_EquippedWeapon └─ Lean ★
              └─ ServerSetAiming RPC ──→ 服务器确认
                                         复制给其他客户端

AWeapon (bReplicates)
├─ WeaponState 复制 ──→ OnRep_WeaponState (客户端)
├─ SetWeaponState:
│    └─ EWS_Equipped: HideWidget + 关碰撞
└─ AreaSphere → 仅在服务器触发 Overlap
```

---

## 📊 网络复制/ RPC 完整清单

| 变量/函数 | 类型 | 方向 | 条件 |
|-----------|------|------|------|
| `OverlappingWeapon` | 变量复制 | Server → Owner Client | `COND_OwnerOnly` |
| `WeaponState` | 变量复制 | Server → All Clients | — |
| `EquippedWeapon` | 变量复制 | Server → All Clients | — |
| `bAiming` | 变量复制 | Server → All Clients | — |
| `ServerEquipButtonPressed` | ServerRPC | Client → Server | Reliable |
| `ServerSetAiming` | ServerRPC | Client → Server | Reliable |

---

## 📝 Day 01 → Day 02 进度变化

| 功能 | Day 01 | Day 02 |
|------|--------|--------|
| 角色移动 + 视角 | ✅ | ✅ |
| 动画数据采集（Speed/跳跃/加速） | ✅ | ✅ |
| 武器拾取检测 | ✅ | ✅ |
| 大厅 → 战斗切换 | ✅ | ✅ |
| 头顶网络角色显示 | ✅ | ✅ |
| 武器状态机 | ⬜ 定义但未用 | ✅ EWS_Equipped 驱动逻辑 |
| 按 E 装备武器 | ⬜ | ✅ 含 RPC + 复制 |
| 武器挂载到骨骼 | ⬜ | ✅ RightHandSocket |
| 蹲伏 | ⬜ | ✅ Toggle Crouch |
| 瞄准（ADS） | ⬜ | ✅ 按住右键 + RPC |
| 动画：武器装备检测 | ⬜ | ✅ bWeaponEquipped |
| 动画：蹲伏检测 | ⬜ | ✅ bIsCrouched |
| 动画：瞄准检测 | ⬜ | ✅ bAiming |
| 动画：扫射混合（YawOffset） | ⬜ | ✅ |
| 动画：转身倾斜（Lean） | ⬜ | ✅ |
| 射击 | ⬜ | ⬜ |
| 换弹 | ⬜ | ⬜ |
| 血量/伤害/死亡 | ⬜ | ⬜ |

---

## 🔑 Day 02 核心技术要点

1. **组件化重构**：战斗逻辑从 Character 抽到 `UCombatComponent`，用 `friend class` 保持封装。
2. **RPC 模式**：`EquipButtonPressed` → 客户端立即本地处理 + RPC 服务器确认。`AimButtonPressed` → 组件本地设值 + ServerRPC 同步。
3. **Equip 流程**：服务器权威装备 → 挂骨骼 → 设状态 → 关碰撞 → 复制 OnRep 通知所有客户端。
4. **YawOffset**：移动方向 vs 瞄准方向的差值，驱动 8 方向 BlendSpace 扫射混合。
5. **Lean**：用逐帧旋转差 / DeltaTime 算出角速度，驱动转身倾斜动画。
