# Blaster

基于 **Unreal Engine 5.5 + C++** 实现的第三人称多人射击游戏框架，采用 **Listen Server + Steam P2P** 网络架构。项目完整覆盖网络复制、武器系统、延迟补偿与比赛流程控制。

## 技术栈

| 项目 | 说明 |
|------|------|
| 引擎 | Unreal Engine 5.5 |
| 语言 | C++ / Blueprint |
| 网络架构 | Listen Server + Steam P2P（AppId 480） |
| 在线子系统 | OnlineSubsystemSteam |
| 会话插件 | MultiplayerSessions（自研 GameInstanceSubsystem） |
| 输入系统 | Enhanced Input |

## 核心功能

- **网络复制架构**：基于 Replicated 变量与 RPC 体系，实现武器状态、血量、弹药、战斗状态的多端同步；NTP 式时间同步每 5 秒自动校准。
- **武器弹药系统**：7 种武器类型（突击步枪、火箭筒、手枪等），支持装备 / 丢弃 / 射击 / 换弹全链路，按武器类型分储弹药池。
- **战斗状态机**：`Unoccupied / Reloading / ThrowingGrenade / SwappingWeapons`，通过 `OnRep_CombatState` 驱动各端动画同步。
- **Server-Side Rewind (SSR)**：服务器记录过去 4 秒 HitBox 位置，命中后回溯重判，消除延迟造成的"打中却判 miss"。
- **比赛流程**：热身（10s）→ 战斗（120s）→ 冷却（10s）完整状态机，含实时击杀排行榜与中途加入状态同步。
- **角色动画**：FABRIK 双手 IK 瞄准、AimOffsets 偏移、转身状态机，结合 Enhanced Input 与 C++ 动画蓝图。

## 源码结构

```
Source/Blaster/
├── GameMode/          BlasterGameMode, LobbyGameMode
├── Character/         BlasterCharacter, BlasterAnimInstance
├── PlayerController/  BlasterPlayerController
├── PlayerState/       BlasterPlayerState
├── GameState/         BlasterGameState
├── BlasterComponent/  CombatComponent, BuffComponent, LagCompensationComponent
├── Weapon/            Weapon, HitScanWeapon, Shotgun, ProjectileWeapon, Projectile 系列
├── Pickups/           Pickup, Health/Shield/Speed/Jump/AmmoPickup, PickupSpawnPoint
├── HUD/               BlasterHUD, CharacterOverlay, Announcement, ElimAnnouncement 等
├── BlasterType/       CombatState, TurningInPlace
└── Interfaces/        InteractWithCrosshairsInterface

Plugins/MultiplayerSessions/
├── MultiplayerSessionsSubsystem  会话创建 / 查找 / 加入 / 销毁
└── Menu                          主机 / 加入菜单 UI

plan/                             项目开发文档与知识总结
```

## 构建与运行

1. 安装 **Unreal Engine 5.5** 并安装 **Visual Studio 2022**（含 C++ 工具链）。
2. 右键 `Blaster.uproject` → **Generate Visual Studio project files**。
3. 打开 `Blaster.sln` 编译，或直接双击 `Blaster.uproject` 启动编辑器。
4. 运行前确保 **Steam 客户端已启动**（会话系统使用 Steam P2P，AppId 480）。
5. 进入游戏后在主菜单选择 **Host**（主机）或 **Join**（加入）开始联机。

> 单机调试：也可在编辑器里直接 Play，跳过会话菜单直接进入比赛地图。

## 说明

- 本仓库仅包含**源码与配置**；`Content/` 资源、`Binaries/`、`Intermediate/`、`Build/`、`Saved/` 等构建产物均未上传（见 `.gitignore`）。
- 更详细的实现原理、网络复制策略与已知问题，请参阅 [`plan/`](plan/) 目录下的文档。

## 许可证

本项目仅用于学习与演示。
