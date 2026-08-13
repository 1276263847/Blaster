# Blaster 项目待完善蓝图清单

> 本文档基于源码 `UPROPERTY` 声明与现有 `.uasset` 蓝图二进制内容的对比分析生成。
> 目的:让游戏能完整运行,所有蓝图字段均能被 C++ BindWidget / 运行时逻辑正确访问。

---

## 一、完全缺失的蓝图(需新建)

以下蓝图在 `Content/Blueprint/` 下均不存在,源码类已实现,必须新建对应的 Blueprint 资产并配置字段。

### 1. Pickup 拾取物蓝图(共 5 个,全部缺失)

源码基类:`APickup`(`Source/Blaster/Pickups/Pickup.h`)
公共字段(基类 `APickup` 中,所有 Pickup 都需配置):

| 字段 | 类型 | 说明 |
|------|------|------|
| `PickupEffect` | NiagaraSystem | 拾取特效(EditAnywhere) |
| `PickupSound` | SoundCue | 拾取音效(EditAnywhere) |
| `PickupMesh` | StaticMeshComponent | 拾取物网格(EditAnywhere) |
| `OverlapSphere` | SphereComponent | 碰撞球(EditAnywhere) |

> 注:`PickupEffectComponent` 是运行时组件,不需要在蓝图中赋值。

#### 1.1 `BP_HealthPickup`(父类:AHealthPickup)
- 新建路径:`Content/Blueprint/Pickups/BP_HealthPickup`
- 私有字段:

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `HealAmount` | float | 100 | 治疗量 |
| `HealingTime` | float | 5 | 治疗持续时间(秒) |

#### 1.2 `BP_ShieldPickup`(父类:AShieldPickup)
- 新建路径:`Content/Blueprint/Pickups/BP_ShieldPickup`
- 私有字段:

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `ShieldReplenishAmount` | float | 50 | 护盾恢复量 |
| `ShieldReplenishTime` | float | 5 | 护盾恢复持续时间(秒) |

#### 1.3 `BP_SpeedPickup`(父类:ASpeedPickup)
- 新建路径:`Content/Blueprint/Pickups/BP_SpeedPickup`
- 私有字段:

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `BaseSpeedBuff` | float | 1600 | 站立移速加成 |
| `CrouchSpeedBuff` | float | 800 | 蹲伏移速加成 |
| `SpeedBuffTime` | float | 30 | 加速持续时间(秒) |

#### 1.4 `BP_JumpPickup`(父类:AJumpPickup)
- 新建路径:`Content/Blueprint/Pickups/BP_JumpPickup`
- 私有字段:

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `JumpZVelocityBuff` | float | 2000 | 跳跃 Z 速度加成 |
| `JumpBuffTime` | float | 30 | 跳跃加成持续时间(秒) |

#### 1.5 `BP_AmmoPickup`(父类:AAmmoPickup)
- 新建路径:`Content/Blueprint/Pickups/BP_AmmoPickup`
- 私有字段:

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `AmmoAmount` | int32 | 30 | 补给弹药数 |
| `WeaponType` | EWeaponType | EWT_AssaultRifle | 弹药所属武器类型 |

> `EWeaponType` 可选值:`EWT_AssaultRifle` / `EWT_RocketLauncher` / `EWT_Pistol` / `EWT_SMG` / `EWT_Shotgun` / `EWT_Sniper` / `EWT_GrenadeLauncher`

---

### 2. `BP_PickupSpawnPoint`(父类:APickupSpawnPoint)— 缺失

- 新建路径:`Content/Blueprint/Pickups/BP_PickupSpawnPoint`
- 源码:`Source/Blaster/Pickups/PickupSpawnPoint.h`
- 字段:

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `PickupClasses` | TArray<TSubclassOf<APickup>> | 空 | 可生成的 Pickup 类数组,需把上面 5 个 BP_Pickup 都加进去 |
| `SpawnPickupTimeMin` | float | 5 | 最小刷新间隔(秒) |
| `SpawnPickupTimeMax` | float | 10 | 最大刷新间隔(秒) |

> 关键:`PickupClasses` 必须添加全部 5 个 Pickup 蓝图引用,否则 SpawnPoint 不会生成任何拾取物。

---

### 3. `WBP_ElimAnnouncement`(父类:UElimAnnouncement)— 缺失

- 新建路径:`Content/Blueprint/HUD/WBP_ElimAnnouncement`
- 源码:`Source/Blaster/HUD/ElimAnnouncement.h`
- BindWidget 控件:

| 控件名 | UMG 类型 | 说明 |
|--------|----------|------|
| `AnnouncementBox` | HorizontalBox | 击杀公告容器 |
| `AnnouncementText` | TextBlock | "A 击杀了 B" 文本 |

> 该 Widget 必须新建,否则 `BP_BlasterHUD` 的 `ElimAnnouncementClass` 无可填引用。

---

## 二、现有蓝图需补全的字段

### 1. `WBP_CharacterOverlay`(父类:UCharacterOverlay)

- 路径:`Content/Blueprint/HUD/WBP_CharacterOverlay.uasset`(已存在)
- 源码:`Source/Blaster/HUD/CharacterOverlay.h`
- 当前缺失 6 个 BindWidget 控件,**必须新增**:

| 控件名 | UMG 类型 | 用途 |
|--------|----------|------|
| `ShieldBar` | ProgressBar | 护盾条 |
| `ShieldText` | TextBlock | 护盾数值文本 |
| `MatchCountdown` | TextBlock | 比赛倒计时文本 |
| `GrenadesText` | TextBlock | 手雷数量文本 |
| `HighPingImage` | Image | 高延迟警示图标 |
| `HighPingAnimation` | WidgetAnimation | 高延迟图标闪烁动画 |

> 已存在的控件(无需修改):`HealthBar`、`HealthText`、`ScoreAmount`、`DefeatsAmount`、`WeaponAmmoAmount`、`CarriedAmmoAmount`
>
> `HighPingAnimation` 必须在 UMG 中创建一个动画并命名为 `HighPingAnimation`,它会自动绑定到 `BindWidgetAnim`。

---

### 2. `BP_BlasterHUD`(父类:ABlasterHUD)

- 路径:`Content/Blueprint/HUD/BP_BlasterHUD.uasset`(已存在)
- 源码:`Source/Blaster/HUD/BlasterHUD.h`
- 缺失字段:

| 字段 | 类型 | 应填值 | 说明 |
|------|------|--------|------|
| `AnnouncementClass` | TSubclassOf<UUserWidget> | `WBP_Annoucement` | 热身公告板 Widget |
| `ElimAnnouncementClass` | TSubclassOf<UElimAnnouncement> | `WBP_ElimAnnouncement`(需先新建) | 击杀提示 Widget |

> 已存在但需确认:`CharacterOverlayClass` 应指向 `WBP_CharacterOverlay`。
> `ElimAnnouncementTime`(默认 2.5)与 `CrosshairSpreadMax`(默认 16)保持默认即可。

---

### 3. `BP_BlasterGameMode`(父类:ABlasterGameMode)

- 路径:`Content/Blueprint/GameModes/BP_BlasterGameMode.uasset`(已存在)
- 源码:`Source/Blaster/GameMode/BlasterGameMode.h`
- 缺失字段(全部为 EditDefaultsOnly,需在蓝图中设置):

| 字段 | 类型 | 推荐值 | 说明 |
|------|------|--------|------|
| `WarmupTime` | float | 10 | 热身时间(秒) |
| `MatchTime` | float | 120 | 比赛时间(秒) |
| `CooldownTime` | float | 10 | 冷却时间(秒) |

> 这三个值若不设置将使用 C++ 默认值(10/120/10),但建议在蓝图中显式配置以保证可调性。

---

### 4. 武器蓝图字段补全

所有武器蓝图路径:`Content/Blueprint/Weapon/`
源码基类:`AWeapon`(`Source/Blaster/Weapon/Weapon.h`)

#### 4.1 通用字段(所有武器都需配置,来自 `AWeapon`)

| 字段 | 类型 | 说明 | 分类 |
|------|------|------|------|
| `CrosshairCenter` | Texture2D | 准星中心 | Crosshairs |
| `CrosshairLeft` | Texture2D | 准星左 | Crosshairs |
| `CrosshairRight` | Texture2D | 准星右 | Crosshairs |
| `CrosshairTop` | Texture2D | 准星上 | Crosshairs |
| `CrosshairBottom` | Texture2D | 准星下 | Crosshairs |
| `ZoomedFOV` | float | 瞄准 FOV(默认 30) | - |
| `ZoomInterpSpeed` | float | FOV 插值速度(默认 20) | - |
| `FireDelay` | float | 射击间隔(默认 0.15) | Combat |
| `bAutomatic` | bool | 是否自动射击(默认 true) | Combat |
| `EquipSound` | SoundCue | 装备音效 | - |
| `FireType` | EFireType | 武器类型(见下表) | - |
| `bUseScatter` | bool | 是否散布(默认 false) | Weapon Scatter |
| `DistanceToSphere` | float | 散布球距离(默认 1000) | Weapon Scatter |
| `SphereRadius` | float | 散布球半径(默认 75) | Weapon Scatter |
| `Damage` | float | 伤害(默认 20) | Weapon Properties |
| `bUseServerSideRewind` | bool | 是否启用 SSR(默认 false) | Weapon Properties |
| `HeadShotDamage` | float | 爆头伤害(默认 40) | - |
| `FireAnimation` | AnimationAsset | 开火动画 | Weapon Properties |
| `CasingClass` | TSubclassOf<ACasing> | 弹壳类 | - |
| `Ammo` | int32 | 当前弹匣弹药(默认 30) | - |
| `MagCapacity` | int32 | 弹匣容量(默认 30) | - |
| `WeaponType` | EWeaponType | 武器枚举(见下表) | Weapon Properties |

#### 4.2 各武器蓝图专属配置

| 蓝图名 | 父类 | `FireType` | `WeaponType` | 专属字段 |
|--------|------|-----------|--------------|----------|
| `BP_AssaultRifle` | AHitScanWeapon | EFT_HitScan | EWT_AssaultRifle | ImpactParticles / HitSound / BeamParticles / MuzzleFlash / FireSound(HitScanWeapon 字段) |
| `BP_Pistol` | AHitScanWeapon | EFT_HitScan | EWT_Pistol | 同上 |
| `BP_SniperRfile` | AHitScanWeapon | EFT_HitScan | EWT_Sniper | 同上 |
| `BP_SubmachineGun` | AHitScanWeapon | EFT_HitScan | EWT_SMG | 同上 |
| `BP_Shotgun` | AShotgun | EFT_Shotgun | EWT_Shotgun | 同上 + `NumberOfPellets`(uint32,默认 10) |
| `BP_Rocket_lancher` | AProjectileWeapon | EFT_Projectile | EWT_RocketLauncher | `ProjectileClass`(BP_Rocket) / `ServerSideRewindProjectileClass` / `ProjectileSpeed`(默认 3000) |
| `BP_GrenadeLaucher` | AProjectileWeapon | EFT_Projectile | EWT_GrenadeLauncher | `ProjectileClass`(BP_ProjectileGrenade) / `ServerSideRewindProjectileClass` / `ProjectileSpeed`(默认 3000) |

#### 4.3 HitScanWeapon 额外字段

| 字段 | 类型 | 说明 |
|------|------|------|
| `ImpactParticles` | ParticleSystem | 命中粒子 |
| `HitSound` | SoundCue | 命中音效 |
| `BeamParticles` | ParticleSystem | 弹道粒子 |
| `MuzzleFlash` | ParticleSystem | 枪口火光 |
| `FireSound` | SoundCue | 开火音效 |

#### 4.4 ProjectileWeapon 额外字段

| 字段 | 类型 | 说明 |
|------|------|------|
| `ProjectileClass` | TSubclassOf<AProjectile> | 正常发射的弹丸类 |
| `ServerSideRewindProjectileClass` | TSubclassOf<AProjectile> | SSR 用的弹丸类 |
| `ProjectileSpeed` | float | 弹丸速度(默认 3000) |

#### 4.5 重点:`BP_AssaultRifle`(已知字段大量缺失)

经二进制内容提取分析,`BP_AssaultRifle.uasset` 当前仅配置了 `WeaponMesh`,以下字段几乎全部缺失,必须补全:
- 全部 5 个准星贴图(`CrosshairCenter/Left/Right/Top/Bottom`)
- `ZoomedFOV`、`ZoomInterpSpeed`、`FireDelay`、`bAutomatic`
- `EquipSound`、`FireType`、`WeaponType`
- `Damage`、`HeadShotDamage`、`bUseServerSideRewind`
- `FireAnimation`、`CasingClass`、`Ammo`、`MagCapacity`
- HitScanWeapon 的 5 个特效/音效字段

> 建议先完整配置 `BP_AssaultRifle` 作为参考,再批量配置其他武器蓝图。
> **其他 6 个武器蓝图极可能有同样问题,需逐一检查。**

---

## 三、优先级与执行顺序

| 优先级 | 任务 | 原因 |
|--------|------|------|
| P0 | 新建 `WBP_ElimAnnouncement` | `BP_BlasterHUD.ElimAnnouncementClass` 依赖它 |
| P0 | 补全 `WBP_CharacterOverlay` 6 个控件 | HUD 运行时 BindWidget 会报错/空指针 |
| P0 | 补全 `BP_BlasterHUD` 的 2 个 Class | 没有公告板和击杀提示无法显示 |
| P1 | 新建 5 个 Pickup 蓝图 | 拾取物系统完全无法工作 |
| P1 | 新建 `BP_PickupSpawnPoint` 并填 `PickupClasses` | 没有它地图不会刷新任何拾取物 |
| P1 | 补全 `BP_AssaultRifle` 全部字段 | 默认武器,不配置无法正常射击 |
| P2 | 补全其他 6 个武器蓝图字段 | 保证所有武器可用 |
| P2 | 设置 `BP_BlasterGameMode` 时间字段 | 比赛流程时间(可选,C++ 已有默认值) |

---

## 四、UMG BindWidget 命名规则提醒

- 控件名必须与 C++ 中 `UPROPERTY(meta = (BindWidget))` 声明的变量名**完全一致**(区分大小写)。
- `BindWidgetAnim` 的动画名必须与 C++ 变量名一致(如 `HighPingAnimation`)。
- 若 C++ 变量类型为 `UProgressBar*`,UMG 控件必须是 ProgressBar 类型,不能是其他。
- 控件创建后需在 UMG 的"Is Variable"处打勾。

---

## 五、验证清单

完成后,启动游戏并检查:
- [ ] 进入比赛后,HUD 显示血条/护盾条/倒计时/弹药数/手雷数
- [ ] 高延迟时右上角出现闪烁的 HighPing 图标
- [ ] 热身阶段显示公告板(WBP_Annoucement)
- [ ] 击杀时左上角出现击杀提示(WBP_ElimAnnouncement)
- [ ] 地图上刷新拾取物(Health/Shield/Speed/Jump/Ammo)
- [ ] 拾取后消失,过一段时间重新刷新
- [ ] 突击步枪可正常射击,有准星/枪口火光/弹道/命中粒子/弹壳
- [ ] 比赛流程 热身→战斗→冷却 正常切换
