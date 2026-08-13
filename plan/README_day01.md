# Blaster 源码分析 — Day 01

> Unreal Engine 5.5 第三人称多人射击游戏 · C++ 模块：Blaster（Runtime）

---

## 📁 1. 目录结构

```
Source/
├── Blaster.Target.cs                  # Game 打包目标
├── BlasterEditor.Target.cs            # Editor 启动目标
└── Blaster/
    ├── Blaster.Build.cs               # 模块构建依赖
    ├── Blaster.h                      # 模块头文件
    ├── Blaster.cpp                    # 模块注册入口
    ├── MyClass.h / .cpp               # 空占位类（无逻辑）
    ├── Character/
    │   ├── BlasterCharacter.h / .cpp  # 玩家角色
    │   └── BlasterAnimInstance.h / .cpp # 动画蓝图 C++ 基类
    ├── Weapon/
    │   └── Weapon.h / .cpp            # 武器 Actor
    ├── GameMode/
    │   └── LobbyGameMode.h / .cpp     # 大厅游戏模式
    └── HUD/
        └── OverHeadWidget.h / .cpp    # 头顶 UI 控件
```

---

## 🔍 2. 代码核心作用详解

### 模块入口 — Blaster.h / Blaster.cpp

- **它是干什么的**：整个游戏模块的注册入口，不继承任何类，只是通过宏把模块注册到 UE 引擎里。
- `IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Blaster, "Blaster")`：告诉 UE："Blaster" 是这个项目的主游戏模块，用默认实现。

---

### 构建配置 — Blaster.Build.cs

- **它是干什么的**：告诉 UBT（Unreal Build Tool）这个模块需要链接哪些引擎模块。继承 `ModuleRules`。
- **PublicDependencyModuleNames**：`Core`、`CoreUObject`、`Engine`、`InputCore`、`EnhancedInput` —— 基础运行时 + 增强输入系统。
- 注释里提示了 Slate UI 和 OnlineSubsystem 可按需启用。

---

### 打包目标 — Blaster.Target.cs / BlasterEditor.Target.cs

- **它是干什么的**：定义编译目标。继承 `TargetRules`。
- **BlasterTarget**：`TargetType.Game` → 用于打包出最终游戏 .exe。
- **BlasterEditorTarget**：`TargetType.Editor` → 用于在编辑器里运行。
- 都用 `BuildSettingsVersion.V5`，`EngineIncludeOrderVersion.Unreal5_5`。

---

### 空占位类 — MyClass.h / MyClass.cpp

- **它是干什么的**：一个纯粹的占位类，只有空的构造函数和析构函数，没有任何逻辑。可能是创建项目时自动生成的模板，暂时保留备用。

---

### 玩家角色 — BlasterCharacter.h / BlasterCharacter.cpp

- **它是干什么的**：玩家操控的角色。继承自 UE 标准角色类 `ACharacter`。负责**移动、视角、武器拾取检测**。**同时运行在服务器和客户端**，但武器拾取的权威逻辑在服务器。

- **关键组件（在构造函数里创建）**：

  | 变量 | 类型 | 作用 |
  |------|------|------|
  | `CameraBoom` | `USpringArmComponent` | 第三人称相机摇臂，挂在角色骨骼上，臂长 600，使用控制器旋转 |
  | `FollowCamera` | `UCameraComponent` | 跟随相机，挂在摇臂末端 |
  | `OverHeadWidget` | `UWidgetComponent` | 头顶悬浮控件，显示网络角色信息 |
  | `OverlappingWeapon` 🔴 | `AWeapon*` | **网络复制变量**，记录当前角色踩到的武器 |

- **关键函数**：

  | 函数 | 作用 |
  |------|------|
  | `MoveForward(float)` | 前后移动：取控制器 Yaw 方向的 X 轴，加移动输入 |
  | `MoveRight(float)` | 左右移动：取控制器 Yaw 方向的 Y 轴，加移动输入 |
  | `Turn(float)` / `LookUp(float)` | 鼠标水平/垂直旋转 |
  | `SetOverlappingWeapon(AWeapon*)` | 🔴 服务器设置重叠武器 → 本地玩家立即显示/隐藏拾取提示。非本地玩家等复制 |
  | `OnRep_OverlappingWeapon(AWeapon*)` | 🔴 **复制回调**：当 `OverlappingWeapon` 从服务器复制到客户端时触发，切换拾取提示的显示/隐藏 |
  | `GetLifetimeReplicatedProps(...)` | 🔴 注册复制规则：`OverlappingWeapon` 仅复制给**所属玩家**（`COND_OwnerOnly`） |

- **网络架构总结**：
  ```
  服务器：AreaSphere 碰撞 → Weapon::OnSphereOverlap
        → BlasterCharacter::SetOverlappingWeapon(this)
        → 设置 OverlappingWeapon 变量
        → 自动复制给 Owner 客户端
        → 客户端：OnRep_OverlappingWeapon 触发
        → ShowPickupWidget(true/false)
  ```

---

### 动画蓝图 C++ 基类 — BlasterAnimInstance.h / BlasterAnimInstance.cpp

- **它是干什么的**：为动画蓝图提供 C++ 数据源的中间层。继承 `UAnimInstance`。每帧从角色身上采集移动数据，暴露给动画蓝图做 BlendSpace / 状态机驱动。**纯客户端**的东西（动画不需要网络同步）。

- **关键变量**（全部 `BlueprintReadOnly`，动画蓝图里直接读）：

  | 变量 | 作用 |
  |------|------|
  | `BlasterCharacter` | 指向拥有此动画实例的角色，通过 `TryGetPawnOwner()` 获取 |
  | `Speed` | 水平速度大小（忽略 Z 轴），驱动走/跑/停的 BlendSpace |
  | `bIsInair` | 是否在空中（`IsFalling()`），驱动跳跃/下落状态 |
  | `bIsAccelerating` | 是否正在加速（当前加速度 > 0），用于区分"正在移动"和"正在改变方向" |

- **关键函数**：

  | 函数 | 作用 |
  |------|------|
  | `NativeInitializeAnimation()` | 初始化时获取角色引用 |
  | `NativeUpdateAnimation(float)` | 每帧刷新 Speed / bIsInair / bIsAccelerating，动画蓝图据此做混合 |

---

### 武器 Actor — Weapon.h / Weapon.cpp

- **它是干什么的**：场景中可拾取的武器。继承 `AActor`。**开启网络复制**（`bReplicates = true`），碰撞检测只在**服务器**上开启，保证拾取逻辑的权威性。

- **武器状态枚举 `EWeaponState`**（已定义但尚未在逻辑中使用）：
  - `EWS_Initial` — 初始
  - `EWS_Equipped` — 已装备
  - `EWS_Dropped` — 已丢弃

- **关键组件**：

  | 变量 | 类型 | 作用 |
  |------|------|------|
  | `WeaponMesh` | `USkeletalMeshComponent` | 武器骨骼网格，作为 RootComponent |
  | `AreaSphere` | `USphereComponent` | 拾取检测球，**仅在服务器上启用碰撞** |
  | `PickupWidget` | `UWidgetComponent` | 拾取提示 UI（如"按 E 拾取"），初始隐藏 |
  | `WeaponState` | `EWeaponState` | 当前武器状态（预留） |

- **碰撞设定（构造函数）**：
  - WeaponMesh：完全关闭碰撞（`NoCollision`）
  - AreaSphere：初始也关闭，等 `BeginPlay` 在服务器上再开启

- **关键函数**：

  | 函数 | 作用 |
  |------|------|
  | `BeginPlay()` | 🔴 **`HasAuthority()` 判断**：服务器上开启 AreaSphere 碰撞 + 绑定重叠事件；所有端隐藏 PickupWidget |
  | `OnSphereOverlap(...)` | 🔴 **仅服务器调用**：检测到玩家进入 → 调用角色的 `SetOverlappingWeapon(this)` |
  | `OnSphereEndOverlap(...)` | 🔴 **仅服务器调用**：检测到玩家离开 → 调用角色的 `SetOverlappingWeapon(nullptr)` |
  | `ShowPickupWidget(bool)` | 显示/隐藏拾取提示（被角色和复制回调驱动） |

- **网络架构总结**：
  ```
  武器 Actor（bReplicates=true，服务器权威）
  │
  ├─ BeginPlay: HasAuthority() → 开启碰撞事件（仅服务器）
  ├─ 玩家踩到武器 → OnSphereOverlap（仅服务器）
  │    └─ BlasterCharacter::SetOverlappingWeapon(this)
  │         ├─ 本地玩家：立即 ShowPickupWidget(true)
  │         └─ 非本地玩家：等 OverlappingWeapon 复制后 OnRep 触发
  └─ 玩家离开 → OnSphereEndOverlap（仅服务器）
       └─ BlasterCharacter::SetOverlappingWeapon(nullptr) → 隐藏提示
  ```

---

### 大厅游戏模式 — LobbyGameMode.h / LobbyGameMode.cpp

- **它是干什么的**：大厅关卡的 GameMode。继承 `AGameMode`。**纯服务器端**逻辑，负责检测玩家人数并在满员时切换到战斗地图。

- **关键函数**：

  | 函数 | 作用 |
  |------|------|
  | `PostLogin(APlayerController*)` | 🔴 **服务器回调**：每次有玩家加入大厅时触发。读取 `GameState->PlayerArray` 人数，≥2 人时执行 `World->ServerTravel("/Game/Maps/BlasterMap?listen")` 无缝切换到战斗地图 |

- **逻辑流程**：
  ```
  玩家1 加入大厅 → PostLogin → PlayerArray.Num() = 1 → 等待
  玩家2 加入大厅 → PostLogin → PlayerArray.Num() = 2 → bUseSeamlessTravel = true
                                                      → ServerTravel("BlasterMap?listen")
  ```

---

### 头顶 UI 控件 — OverHeadWidget.h / OverHeadWidget.cpp

- **它是干什么的**：漂浮在角色头顶的 UMG 控件。继承 `UUserWidget`。**纯客户端 UI**，用于调试显示玩家的网络角色（Server / Client / 等等）。

- **关键组件**：

  | 变量 | 类型 | 作用 |
  |------|------|------|
  | `DisplayText` | `UTextBlock*` | UMG 绑定的文本块，`BindWidget` 自动关联 |

- **关键函数**：

  | 函数 | 作用 |
  |------|------|
  | `SetDisplayText(FString)` | 设置显示文本 |
  | `ShowPlayerNetRole(APawn*)` | 拿到 Pawn 的 `RemoteRole`，转成字符串显示。注释掉的代码是之前的 `LocalRole` 版本 |
  | `NativeDestruct()` | 控件销毁时从父容器移除，防止泄漏 |

- **网络角色说明**：
  - `ROLE_Authority` — 服务器
  - `ROLE_AutonomousProxy` — 本地玩家在客户端上的代理（可以自主移动）
  - `ROLE_SimulatedProxy` — 其他玩家在客户端上的代理（只能模拟）
  - `ROLE_None` — 无角色

---

## 🏗️ 整体架构关系图

```
[服务器]
  LobbyGameMode (AGameMode)
    └─ PostLogin: 2人 → ServerTravel → BlasterMap
  Weapon (AActor, bReplicates)
    └─ AreaSphere 碰撞检测（服务器专属）
       └─ BlasterCharacter::SetOverlappingWeapon()
            └─ OverlappingWeapon 复制 (COND_OwnerOnly)
                 │
[客户端] ← ← ← ← ← 网络复制 ← ← ← ← ← [服务器]
  BlasterCharacter (ACharacter)
    ├─ OnRep_OverlappingWeapon → 显示拾取提示
    ├─ MoveForward/MoveRight/Turn/LookUp（输入）
    ├─ CameraBoom + FollowCamera（第三人称相机）
    └─ OverHeadWidget → ShowPlayerNetRole（调试显示）
  BlasterAnimInstance (UAnimInstance)
    └─ NativeUpdateAnimation: Speed/bIsInair/bIsAccelerating
       └─ 驱动动画蓝图 BlendSpace/状态机
  OverHeadWidget (UUserWidget)
    └─ 头顶显示 RemoteRole（调试用）
```

---

## 📝 当前开发进度总结

| 功能 | 状态 | 说明 |
|------|------|------|
| 角色移动 + 视角 | ✅ 完成 | WASD 移动 + 鼠标旋转 |
| 动画数据采集 | ✅ 完成 | Speed / 跳跃 / 加速 |
| 武器拾取检测 | ✅ 完成 | 服务器权威碰撞 + 复制回调 |
| 大厅 → 战斗切换 | ✅ 完成 | 2 人即出发 |
| 头顶网络角色显示 | ✅ 可调试 | 当前显示 RemoteRole |
| 武器状态机 | ⬜ 已定义枚举 | EWeaponState 尚未使用 |
| 武器拾取输入 | ⬜ 未实现 | 只有检测，没有"按键拾取"逻辑 |
| 武器装备/丢弃 | ⬜ 未实现 | 需要对接 EWeaponState + 输入 |
| 射击 | ⬜ 未实现 | 没有任何开火逻辑 |
| 多人会话插件 | ⬜ 已引入 | Plugins/MultiplayerSessions 目录存在，尚未在代码中使用 |
