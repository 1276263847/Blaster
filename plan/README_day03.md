# Blaster 源码分析 — Day 03

> 瞄准偏移 (Aim Offset)、原地转身动画、左手 IK、行走速度分级。动画系统从"能跑"进化到"姿态精确"。

---

## 📁 1. 当前目录结构

```
Source/
├── Blaster.Target.cs
├── BlasterEditor.Target.cs
└── Blaster/
    ├── Blaster.Build.cs
    ├── Blaster.h / .cpp
    ├── MyClass.h / .cpp                          # 空占位类（未变）
    ├── Character/
    │   ├── BlasterCharacter.h / .cpp             # ★ 大幅扩展
    │   └── BlasterAnimInstance.h / .cpp          # ★ 大幅扩展
    ├── BlasterComponent/
    │   └── CombatComponent.h / .cpp              # ★ 扩展
    ├── BlasterType/                              # ★ 新增目录
    │   └── TurningInPlace.h                      # ★ 全新文件
    ├── Weapon/
    │   └── Weapon.h / .cpp                       # 未变
    ├── GameMode/
    │   └── LobbyGameMode.h / .cpp                # 未变
    └── HUD/
        └── OverHeadWidget.h / .cpp               # 未变
```

> ★ = Day 03 新增或大幅改动的文件

---

## 🔍 2. 相比 Day 02 的新增/改动

### 🆕 全新：BlasterType 目录 — TurningInPlace.h

这是 Day 03 新增的目录和文件，定义了一个独立的枚举类型，供角色和动画实例共用。

```cpp
UENUM(BlueprintType)
enum class ETurningInPlace : uint8
{
    ETIP_Left        UMETA(DisplayName = "Turning Left"),
    ETIP_Right       UMETA(DisplayName = "Turning Right"),
    ETIP_NotTurning  UMETA(DisplayName = "Not Turning"),

    ETIP_MAX         UMETA(DisplayName = "DefaultMAX")
};
```

**作用**：角色在原地待机时，如果 AimRotation 偏离超过 ±90°，进入转身状态。动画蓝图读取这个枚举，播放对应的左转/右转/静止动画。把它抽成独立头文件是为了让 AnimInstance 和 Character 都能 include 而不产生循环依赖。

---

### 🔄 改动：玩家角色 — BlasterCharacter.h / BlasterCharacter.cpp

#### 新增成员变量

| 变量 | 类型 | 作用 |
|------|------|------|
| `AO_Yaw` | `float` | Aim Offset Yaw — 瞄准方向与角色朝向的 Yaw 差值，驱动 BlendSpace 的 Aim Offset |
| `InterpAO_Yaw` | `float` | AO_Yaw 的插值中间值，用于转身动画期间平滑回到 0 |
| `AO_Pitch` | `float` | Aim Offset Pitch — 瞄准方向的 Pitch 角度，驱动 BlendSpace 上下瞄准 |
| `StartingAimRotation` | `FRotator` | 记录"静止瞬间"的瞄准方向，作为 AO_Yaw 的基准 |
| `TurningInPlace` | `ETurningInPlace` | 当前转身状态（左转/右转/未转身） |

#### 新增/改动方法

| 方法 | 状态 | 说明 |
|------|------|------|
| `Tick(float)` | 🆕 重写 | 每帧调用 `AimOffset(DeltaTime)` |
| `AimOffset(float)` | 🆕 | **Day 03 核心逻辑** — 计算瞄准偏移和原地转身 |
| `TurnInPlace(float)` | 🆕 | 判断转身方向 + 平滑插值回正 |
| `Jump()` | 🆕 重写 | 蹲伏状态下先站立再跳，避免蹲跳 bug |
| `GetAO_Yaw()` | 🆕 | `FORCEINLINE` getter，供 AnimInstance 读取 |
| `GetAO_Pitch()` | 🆕 | `FORCEINLINE` getter，供 AnimInstance 读取 |
| `GetEquippedWeapon()` | 🆕 | 返回 `Combat->EquippedWeapon`，供 AnimInstance 做左手 IK |
| `GetTurningInPlace()` | 🆕 | `FORCEINLINE` getter，供 AnimInstance 读取转身状态 |

#### 构造函数新增

```cpp
GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);  // 胶囊体忽略摄像机
GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);              // 骨骼网格忽略摄像机
GetCharacterMovement()->RotationRate = FRotator(0.f, 0.f, 850.f);              // 转身速度
TurningInPlace = ETurningInPlace::ETIP_NotTurning;                             // 初始：未转身
NetUpdateFrequency = 66.f;                                                     // 网络更新频率 66Hz
MinNetUpdateFrequency = 33.f;                                                  // 最低 33Hz
```

> ⚠️ 摄像机碰撞通道的设置解决了近距离时摄像机被角色身体遮挡的问题。

#### AimOffset 逻辑详解（Day 03 核心）

```
AimOffset(DeltaTime)
├─ 条件：没有装备武器 → 直接 return（不需要瞄准偏移）
│
├─ 情况 A：静止站立（Speed == 0 && 没有跳起）
│   ├─ 计算 AO_Yaw = 当前 AimRotation.Yaw - StartingAimRotation.Yaw
│   │   └─ StartingAimRotation 在"刚停下来那一刻"记录
│   ├─ 如果 TurningInPlace == NotTurning：同步 InterpAO_Yaw = AO_Yaw
│   ├─ bUseControllerRotationYaw = true（角色面朝相机方向）
│   └─ TurnInPlace(DeltaTime)：检测是否超过 ±90° 触发转身
│
└─ 情况 B：移动中或跳起
    ├─ 重置 StartingAimRotation = 当前 AimRotation（为下次停下做准备）
    ├─ AO_Yaw = 0（移动中 BlendSpace 接管，不需要 Aim Offset）
    ├─ bUseControllerRotationYaw = true
    └─ TurningInPlace = NotTurning
```

```
TurnInPlace(DeltaTime)
├─ AO_Yaw > 90°   → TurningInPlace = ETIP_Right（身体右转追上瞄准方向）
├─ AO_Yaw < -90°  → TurningInPlace = ETIP_Left（身体左转追上瞄准方向）
├─ 如果正在转身：
│   ├─ InterpAO_Yaw 插值回 0（平滑转正）
│   ├─ AO_Yaw = InterpAO_Yaw
│   └─ 当 |AO_Yaw| < 15° 时：转身完成，重置 StartingAimRotation
```

**AO_Pitch 特殊处理**（非本地控制的客户端）：
```cpp
if (AO_Pitch > 90.f && !IsLocallyControlled())
{
    // 把 [270°, 360°) 映射到 [-90°, 0)
    // 原因：UE 的 FRotator Pitch 在复制后可能以 (270~360) 表示负角度
    FVector2D InRange(270.f, 360.f);
    FVector2D OutRange(-90.f, 0.f);
    AO_Pitch = FMath::GetMappedRangeValueClamped(InRange, OutRange, AO_Pitch);
}
```

---

### 🔄 改动：战斗组件 — CombatComponent.h / CombatComponent.cpp

#### 新增成员变量

| 变量 | 类型 | 默认值 | 作用 |
|------|------|--------|------|
| `BaseWalkSpeed` | `float` | 600.f | 普通行走速度 |
| `AimWalkSpeed` | `float` | 450.f | 瞄准时行走速度（更慢，更精确） |

#### 方法改动

**`BeginPlay()`** — 新增：
```cpp
if (Character)
{
    Character->GetCharacterMovement()->MaxWalkSpeed = BaseWalkSpeed;
    // 确保游戏开始时使用正常行走速度（之前可能被蓝图改过）
}
```

**`SetAiming(bool)`** — 新增速度切换：
```cpp
void UCombatComponent::SetAiming(bool bIsAiming)
{
    bAiming = bIsAiming;
    ServerSetAiming(bIsAiming);
    if (Character)  // ← 新增：本地立即改速度
    {
        Character->GetCharacterMovement()->MaxWalkSpeed = bIsAiming ? AimWalkSpeed : BaseWalkSpeed;
    }
}
```

**`ServerSetAiming_Implementation`** — 新增速度同步：
```cpp
void UCombatComponent::ServerSetAiming_Implementation(bool bIsAiming)
{
    bAiming = bIsAiming;
    if (Character)  // ← 新增：服务器端也改速度
    {
        Character->GetCharacterMovement()->MaxWalkSpeed = bIsAiming ? AimWalkSpeed : BaseWalkSpeed;
    }
}
```

> 💡 设计意图：客户端本地立即改速度（手感好），服务器 RPC 确认后复制 `bAiming` 给其他客户端时，其他客户端通过 OnRep 也能获得对应的速度。

---

### 🔄 改动：动画实例 — BlasterAnimInstance.h / BlasterAnimInstance.cpp

#### 新增变量

| 变量 | 类型 | 用途 |
|------|------|------|
| `EquippedWeapon` | `AWeapon*` | 指向当前装备的武器，用于获取左手 IK Socket 位置 |
| `AO_Yaw` 🔵 | `float` | 从 Character 读取的 Aim Offset Yaw，驱动 BlendSpace |
| `AO_Pitch` 🔵 | `float` | 从 Character 读取的 Aim Offset Pitch，驱动 BlendSpace |
| `LeftHandTransform` 🔵 | `FTransform` | 左手在世界空间的 Transform，IK 用 |
| `TurningInPlace` 🔵 | `ETurningInPlace` | 从 Character 读取的转身状态，选播转身动画 |

> 🔵 = `BlueprintReadOnly`，暴露给动画蓝图

#### NativeUpdateAnimation 新增逻辑

**数据采集新增**：
```cpp
EquippedWeapon = BlasterCharacter->GetEquippedWeapon();     // 新增
bWeaponEquipped = BlasterCharacter->IsWeaponEquipped();     // 原有
TurningInPlace = BlasterCharacter->GetTurningInPlace();     // 新增

AO_Yaw   = BlasterCharacter->GetAO_Yaw();    // 新增
AO_Pitch = BlasterCharacter->GetAO_Pitch();  // 新增
```

**左手 IK Transform 计算**（Day 03 关键新增）：
```cpp
// 只在装备了武器且有有效 WeaponMesh 时计算
if (bWeaponEquipped && EquippedWeapon && EquippedWeapon->GetWeaponMesh() && BlasterCharacter->GetMesh())
{
    // 1. 获取武器上 LeftHandSocket 的世界空间 Transform
    LeftHandTransform = EquippedWeapon->GetWeaponMesh()->GetSocketTransform(
        FName("LeftHandSocket"), ERelativeTransformSpace::RTS_World);

    // 2. 把世界空间位置转换到角色右手的骨骼空间
    FVector OutPosition;
    FRotator OutRotation;
    BlasterCharacter->GetMesh()->TransformToBoneSpace(
        FName("hand_r"),
        LeftHandTransform.GetLocation(),
        FRotator::ZeroRotator,
        OutPosition,
        OutRotation);

    // 3. 用骨骼空间的结果更新 LeftHandTransform
    LeftHandTransform.SetLocation(OutPosition);
    LeftHandTransform.SetRotation(FQuat(OutRotation));
}
```

> 💡 白话解释：武器上有一个 `LeftHandSocket` 标记了左手该握的位置。这段代码把这个位置从世界空间转换到"相对于右手骨骼"的局部空间。动画蓝图用这个 Transform 驱动 **Two Bone IK** 节点，让左手自动吸附到武器握把上。

---

## 🏗️ Day 03 架构关系图

```
                          ┌─── 新增功能 ───┐

[BlasterCharacter::Tick]
    └─ AimOffset(DeltaTime)  ★ 每帧计算
           │
           ├─ Ao_Yaw / AO_Pitch ──→ BlasterAnimInstance ──→ BlendSpace Aim Offset
           │                                                    ├─ 上下瞄准
           │                                                    └─ 左右瞄准
           │
           └─ TurnInPlace(DeltaTime)  ★ 原地转身检测
                  │
                  └─ ETurningInPlace ──→ BlasterAnimInstance ──→ 转身动画序列
                                                                   ├─ ETIP_Left
                                                                   ├─ ETIP_Right
                                                                   └─ ETIP_NotTurning

[BlasterAnimInstance::NativeUpdateAnimation]
    └─ 左手 IK ★
          ├─ 从 EquippedWeapon 获取 LeftHandSocket 世界位置
          ├─ 转换到 hand_r 骨骼空间
          └─ LeftHandTransform ──→ 动画蓝图 Two Bone IK ──→ 左手吸附到武器

[CombatComponent::SetAiming / ServerSetAiming]  ★ 速度分级
    ├─ 不瞄准: MaxWalkSpeed = BaseWalkSpeed (600)
    └─ 瞄准中: MaxWalkSpeed = AimWalkSpeed (450)
```

---

## 📊 网络复制/ RPC 完整清单（含更新说明）

| 变量/函数 | 类型 | 方向 | 条件 | 变更 |
|-----------|------|------|------|------|
| `OverlappingWeapon` | 变量复制 | Server → Owner Client | `COND_OwnerOnly` | — |
| `WeaponState` | 变量复制 | Server → All Clients | — | — |
| `EquippedWeapon` | 变量复制 | Server → All Clients | — | — |
| `bAiming` | 变量复制 | Server → All Clients | — | 现在同时影响行走速度 |
| `BaseWalkSpeed` | **不复制** | — | — | 🆕 服务器本地设定值 |
| `AimWalkSpeed` | **不复制** | — | — | 🆕 服务器本地设定值 |
| `ServerEquipButtonPressed` | ServerRPC | Client → Server | Reliable | — |
| `ServerSetAiming` | ServerRPC | Client → Server | Reliable | 🆕 现在同时同步行走速度 |

> ⚠️ `BaseWalkSpeed` / `AimWalkSpeed` 不复制。每个客户端和服务器的 CombatComponent 各自保持默认值（600/450）。`MaxWalkSpeed` 本身也不复制 — 它是通过 `bAiming` 的复制间接在各端设置的：`SetAiming` 本地设一次，`ServerSetAiming` 服务器确认时再设一次，其他客户端收到 `OnRep_bAiming` 后也需要相应处理。

---

## 📝 Day 02 → Day 03 进度变化

| 功能 | Day 02 | Day 03 |
|------|--------|--------|
| 角色移动 + 视角 | ✅ | ✅ |
| 动画数据采集（Speed/跳跃/加速） | ✅ | ✅ |
| 武器拾取检测 | ✅ | ✅ |
| 大厅 → 战斗切换 | ✅ | ✅ |
| 头顶网络角色显示 | ✅ | ✅ |
| 武器状态机 | ✅ | ✅ |
| 按 E 装备武器 | ✅ | ✅ |
| 武器挂载到骨骼 | ✅ | ✅ |
| 蹲伏 | ✅ | ✅ |
| 瞄准（ADS） | ✅ 基础 | ✅ 含行走速度分级 |
| 动画：武器装备检测 | ✅ | ✅ |
| 动画：蹲伏检测 | ✅ | ✅ |
| 动画：瞄准检测 | ✅ | ✅ |
| 动画：扫射混合（YawOffset） | ✅ | ✅ |
| 动画：转身倾斜（Lean） | ✅ | ✅ |
| 动画：Aim Offset（AO_Yaw/Pitch） | ⬜ | ✅ |
| 动画：原地转身（TurnInPlace） | ⬜ | ✅ |
| 动画：左手 IK（LeftHandTransform） | ⬜ | ✅ |
| 碰撞：胶囊体/网格忽略摄像机 | ⬜ | ✅ |
| 网络：更新频率优化（66Hz/33Hz） | ⬜ | ✅ |
| 移动：转身速率配置（850°/s） | ⬜ | ✅ |
| 蹲跳 bug 修复（先站后跳） | ⬜ | ✅ |
| 射击 | ⬜ | ⬜ |
| 换弹 | ⬜ | ⬜ |
| 血量/伤害/死亡 | ⬜ | ⬜ |

---

## 🔑 Day 03 核心技术要点

1. **Aim Offset 机制**：`AimOffset()` 在 `Tick` 中每帧计算。核心思想是"静止时瞄准方向偏离角色朝向多少度"→ 驱动 BlendSpace 的 Aim Offset 节点 → 角色站立时可以上下左右小幅度调整瞄准而身体不动。只有装备武器后才计算（没武器不需要）。

2. **TurnInPlace 机制**：当 Aim Offset 超过 ±90° 时，角色不可能只靠上半身瞄准了 — 必须整个身体转过来。`TurnInPlace` 检测到这个阈值 → 设置 `ETurningInPlace` 枚举 → 动画蓝图播放转身动画 → `InterpAO_Yaw` 平滑插值回 0 → 当偏移 < 15° 时转身完成。

3. **AO_Pitch 网络修正**：UE 的 FRotator 在网络复制后可能把负的 Pitch 表示为 270°~360° 的值。在非本地控制的代理上做映射 `[270, 360) → [-90, 0)` 让动画蓝图能正确读取。

4. **左手 IK**：武器模型上挂了一个 `LeftHandSocket` 标记握把位置。AnimInstance 在每帧把这个世界位置转换到右手骨骼空间 → 传给动画蓝图的 Two Bone IK 节点 → 左手自动吸附到正确的握枪位置。只在 `bWeaponEquipped && EquippedWeapon && WeaponMesh` 都有效时才计算。

5. **瞄准速度分级**：ADS 时 `MaxWalkSpeed` 从 600 降到 450。客户端本地立即切速度（手感即时），服务器通过 RPC 确认并复制 `bAiming` 给第三方客户端。`BaseWalkSpeed` / `AimWalkSpeed` 是 `EditAnywhere`，可在蓝图中调整。

6. **摄像机碰撞**：胶囊体和骨骼网格都设置为 `Ignore` 摄像机通道 → 近距离时摄像机不会因为碰到角色身体而弹跳。
