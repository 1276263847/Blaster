二、《Blaster多人射击游戏》（C++/UE5）
基于UE5/C++实现的第三人称多人射击游戏框架，涵盖网络复制架构、武器系统与比赛流程控制。

网络复制架构：基于UE Replicated变量与RPC体系，实现武器状态、血量、弹药、战斗状态的多端同步。设计客户端-服务器NTP式时间同步（ServerRequestServerTime→ClientReportServerTime→ClientServerDelta），每5秒自动校准，确保倒计时一致。支持中局加入时比赛状态全量同步。

武器弹药系统：实现装备、丢弃、射击、换弹与弹药管理全链路。设计EWeaponType枚举支持突击步枪、火箭筒、手枪等7种武器类型，CarriedAmmoMap按武器类型分储弹药池。换弹采用"弹匣空缺vs携带弹药"最小值算法（AmountToReload），支持拾取空武器自动换弹与弹药耗尽自动换弹。

战斗状态机：设计ECombatState枚举（Unoccupied/Reloading/ThrowingGrenade/SwappingWeapons），通过OnRep_CombatState驱动所有客户端同步响应——播放换弹蒙太奇、自动续射、IK与AimOffsets门控，防止换弹期间射击与动画穿插。

比赛流程系统：实现热身（10s）→战斗（120s）→冷却（10s）完整比赛状态机。BlasterGameMode::Tick统一计算CountdownTime，BlasterPlayerController::OnRep_MatchState驱动HUD切换（公告板→战斗界面→获胜榜）。BlasterGameState维护TopScoringPlayers实时击杀排行榜。

角色动画与交互：结合Enhanced Input与C++动画蓝图，实现基于FABRIK的左右手IK瞄准、AimOffsets偏移、转身状态机（TurningInPlace）与平滑动作切换。bDisableGameplay全局输入禁用标志，死亡/冷却时锁定所有操作。
