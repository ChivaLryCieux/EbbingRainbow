# 架构与源码地图

本文记录当前太空 FPS + RPG 主线的公共子系统与模块边界。当前核心关卡是 `Lvl_Cosmos`（含其圣匣）；`Lvl_Hall`、`Lvl_Woodland`、`Lvl_Sanctum` 是场景测试关卡，其中 `Lvl_Sanctum` 与轨道圣匣共用 `ASanctumEncounter`、生成器和视觉装配。实际玩法见[试玩指南](Gameplay_Sanctum.md)，空间实现见[圣殿空间设计](Design_TempleInterior.md)与[轨道运行架构](Orbital_Runtime.md)。

## 共享底座与单向依赖边界

轨道关、圣匣与场景测试关卡共享以下六组设施。宿主只提供场景接入与生命周期，不另建状态、输入、藏品或结算真相源。依赖关系严格遵守单向原则：**非 `Tests/` 的 `Campaign/` 文件不 `#include "Sanctum/..."` 或 `"Orbital/..."`；非 `Tests/` 的 `Sanctum/` 文件不 `#include "Orbital/..."`；所有活跃模块不 `#include "Legacy/..."`。**

1. **跨关状态与事件闭环（`Campaign/ERRunSubsystem`）**  
   `UERRunSubsystem`（`UGameInstanceSubsystem`）集中管理生命、生命上限、藏品叠层、`FERComputedStats` 动态属性（含 `WeaponDamage`、`FireRateMult`、`ReloadSpeedMult`、`MagazineBonus`、`MoveSpeedMult`、`JetpackFuelMult`）、重试快照和 Travel 参数解析。受击/死亡通过 `OnPlayerDamaged` / `OnPlayerDied` 委托广播，由 `AERLayerGameModeBase` 响应受击红屏、音效与死亡停控；遗物目录热重载通过 `FERRelicCatalog::OnCatalogReloaded` 自动重算属性。

2. **数据驱动藏品与属性管线（`Campaign/ERRelicCatalog` + `Sanctum/SanctumCatalog` + `UERRunSubsystem`）**  
   `ER::Campaign::FERRelicCatalog` 承载跨关遗物结构 `FSanctumRelicRow`（含 `MagazineBonus` 与 `AllowedLayers`）并热读 `Content/Sanctum/Data/DT_SanctumRelics.csv`，打包期回退 `UDataTable` 与内置默认值；`FSanctumCatalog` 聚焦圣殿房型与怪物表并转发遗物查询。数据维护见[圣殿数据总表](Sanctum_Catalog.md)。

3. **统一 FPS 角色与战斗组件栈（`Campaign/ERFirstPersonCharacter` + `Campaign/ERHealthComponent` + `Campaign/ERCombatInterfaces`）**  
   `AERFirstPersonCharacter` 提供第一人称骨架、视角、移动及武器/生命虚钩子（`DoStopFiring`、`DoReload`、`GetHealthComponent`、`GetWeaponHUDState`），不依赖 `Sanctum/` 或 `Legacy/`；`UERHealthComponent` 承接伤害并同步到 `UERRunSubsystem` 与 `OnDamaged` 事件，不直接耦合音频或 GameMode；`IERCombatEnemy` 为 HUD/底座提供只读敌人查询接口。  
   在 `Lvl_Cosmos` 中，`AOrbitalCharacter` 已拆分为三个职责正交的组件：`UOrbitalReferenceFrameComponent`（星体参考系随动、速度守恒、引力采样与姿态对齐）、`UOrbitalJetpackComponent`（6DOF 推力、燃料、Caldera 引力井与阑宿五热危害）和 `UOrbitalTargetingComponent`（天体目标锁定与相对速度遥测）。

4. **战斗弹丸池、掉落与程序化声景（`Campaign/ERProjectile*` + `Campaign/ERRelicDrop` + `Audio/`）**  
   `ASanctumProjectile` 独立于 `Campaign/ERProjectile.h/.cpp`；`UERProjectilePoolSubsystem`（`UWorldSubsystem`）托管 192 槽复用池、`ActiveProjectiles` 活跃表（按参考系 O(active) 回收，含溢出弹丸）与共享 MID 缓存。`ASanctumRelicDrop` 位于 `Campaign/ERRelicDrop.h/.cpp`，通过 GameMode 虚钩子接入轨道引力与随动宿主。`Audio/ERCombatAudio`（`USanctumAudioSubsystem`）与 `UOrbitalAudioSubsystem` 共用 `UERProceduralAudioSubsystemBase` 16-bit PCM DSP 合成底座；`UERSacredMusicSubsystem` 实时驱动跨层配乐。

5. **职责归位的宿主 GameMode / PlayerController / 奖励子系统与独立烟测驱动**  
   - `AERLayerPlayerController`（`Campaign/ERLayerPlayerController`）承接 `EnhancedInput` 映射注册、输入模式/光标切换、暂停控制与每帧按键/奖励命中路由；`AOrbitalPlayerController` 继承该基类并放开 6DOF 俯仰/滚转限制。  
   - `UERRewardSubsystem`（`Campaign/ERRewardSubsystem`）托管掉落物生命周期、拾取检测、三选一弹窗状态及卡片几何矩形单一真相源（`GetRewardCardRect` / `HitTestRewardCard`）。  
   - `AERLayerGameModeBase` 收敛为关卡生命周期、加载屏（`Campaign/ERLoadingScreen`）、态势查询与事件响应基类，通过虚钩子协调 `ASanctumGameMode`、`ANatureGameMode`、`AOrbitalGameMode`。  
   - `AOrbitalStageActor`（`Orbital/OrbitalSceneBuilder`）将可射击目标拆至 `OrbitalTargetCore`，天空与星环构建拆至 `OrbitalSkyBuilder`，Oasis 窗光调度拆至 `OrbitalOasisSunlight`，并在自身内聚 `TryHitTargetCoreInRestFrame`。  
   - `UERSmokeDriverSubsystem`（`Campaign/Tests/ERSmokeDriverSubsystem`）隔离非 Shipping 烟测；轨道烟测按域拆分为 `OrbitalSmoke.cpp`（主运动/飞船/行星）、`OrbitalSmoke_Checks.cpp`（拓扑与材质校验）与 `OrbitalSmoke_Reliquary.cpp`（圣匣战斗与折返刷新）。  
   - [`ASanctumEncounter`](../Source/EbbingRainbow/Sanctum/SanctumEncounter.h) 持有单个箱庭的规划、守卫、试炼、门禁、掉落与全部圣殿视觉构件；`Lvl_Sanctum` 与第五轨道圣匣共用同一实现。

6. **分层 HUD（`Campaign/ERLayerHUD` + `UI/Visor/ERVisor`）**  
   `AERLayerHUD` 通过 `AERFirstPersonCharacter::GetWeaponHUDState`、`IERCombatEnemy`、`FERRelicCatalog` 与 `UERRewardSubsystem::GetRewardCardRect` 绘制共享血条、藏品栏、弹匣/换弹、受击反馈、交互、三选一与结算，并通过 `GetChromeScale()` / `GetInteractPromptY()` / `IsMonochromeHUD()` 钩子适配轨道层，零 `Sanctum/` 反向依赖；`ASanctumHUD`、`ANatureHUD`、`AOrbitalHUD` 仅叠加本层 Overlay，轨道面罩投影、高清抗锯齿矢量/2× 曲面文字与薄膜彩虹干涉见[凹面面罩式 HUD](Visor_HUD.md)。

## Source 目录布局

所有路径下表均相对 `Source/EbbingRainbow/`。`EbbingRainbow.Build.cs` 只挂模块根，所有 `#include` 使用模块相对路径。

| 目录 | 职责 |
| :--- | :--- |
| `Campaign/` | 跨关公共底座：`ERRunSubsystem`、`ERRelicCatalog`、`ERFirstPersonCharacter`、`ERHealthComponent`、`ERCombatInterfaces`、`ERProjectile`、`ERProjectilePoolSubsystem`、`ERRelicDrop`、`ERRewardSubsystem`、`ERItemCatalog`（可堆叠道具注册表）、`ERInventorySubsystem`（50 格背包与右键菜单）、`ERItemPickup`（自动吸附拾取物）、`ERWeaponCatalog`（武器注册表）、`ERWeaponSubsystem`（解锁/装备与装备库模态）、`ERWeaponStation`（装备库方块 Actor）、`ERLoadingScreen`、`ERLayerPlayerController`、`ERLayerGameModeBase`、`ERLayerHUD`、`Tests/ERSmokeDriverSubsystem` |
| `Sanctum/` | 圣匣遭遇与共享圣殿内容：`SanctumPlan`、`Architecture/`、`SanctumCatalog`（房型/敌人表）、角色与步枪、无人机（`SanctumEnemy` / `Flight` / `Weapons` / `Wreck` / `Exhaust`）、`Lvl_Sanctum` 与 `Lvl_Woodland` 的 GameMode/HUD、`Tests/` |
| `Orbital/` | 轨道关：`OrbitalSolarSystem`、`OrbitalDetailGrid`、`OrbitalLocalISM`、参考系/喷气/锁定三组件与 `OrbitalCharacter`、`OrbitalMovementComponent`、`OrbitalTargetCore`、`OrbitalMonolithCube`（方柱灯顶部可射击方块，掉落铀电池）、`OrbitalSkyBuilder`、`OrbitalOasisSunlight`、`OrbitalSceneBuilder`、`OrbitalStation`、`OrbitalReliquary`、Oasis 与 `OrbitalMeadowStreamer`、音频、HUD、GameMode/Controller 和 `Tests/` |
| `Arena/` | 独立 Boss 试验场：`ArenaGameMode` / `ArenaChamber` / `ArenaLayout`、`AQueenBoss`、`AArenaMissile` / 预警环 / 冲击波、测试无人机、`ArenaHUD`、编辑器预览容器与 `Tests/ArenaSmokeSubsystem`；单向依赖 `Campaign/` 与公共战斗底座，不反向被任何关卡引用 |
| `Core/` | `ERLog`、`ERDebug`、`ERAssetCatalog`、`ERCollisionChannels` |
| `Audio/` | 共用程序化 PCM 合成底座、`ERCombatAudio`（`USanctumAudioSubsystem`）与 `ERSacredMusicSubsystem` |
| `Rendering/` | `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather`（沿用的基础设施名称，不表示恢复军团玩法） |
| `UI/` | 公共界面层 `Common/`（含 `ERMuralPool`）、`Primitives/`、`Motion/`、`Visor/`（凹面面罩投影与高清抗锯齿绘制器）、`FrontEnd/`（Hall 与 Cosmos 共用的标题/暂停前端 `ERHallHUD`、`ERHallButton`；动作由宿主通过回调注入，不依赖 Legacy） |
| `Legacy/` | 已归档原型代码（含迁回的 `Legacy/Hall/SanctumDispatch*` 与 `SanctumCharacterSelect*`）；活跃模块禁止 `#include "Legacy/..."`，详见[旧案索引](Deprecated/README.md) |

关键入口：

- 公共角色：[`ERFirstPersonCharacter`](../Source/EbbingRainbow/Campaign/ERFirstPersonCharacter.h)
- 跨关状态：[`ERRunSubsystem`](../Source/EbbingRainbow/Campaign/ERRunSubsystem.h)
- 遗物目录：[`ERRelicCatalog`](../Source/EbbingRainbow/Campaign/ERRelicCatalog.h)
- 奖励子系统：[`ERRewardSubsystem`](../Source/EbbingRainbow/Campaign/ERRewardSubsystem.h)
- 公共控制器：[`ERLayerPlayerController`](../Source/EbbingRainbow/Campaign/ERLayerPlayerController.h)
- 弹丸与复用池：[`ERProjectile`](../Source/EbbingRainbow/Campaign/ERProjectile.h) · [`ERProjectilePoolSubsystem`](../Source/EbbingRainbow/Campaign/ERProjectilePoolSubsystem.h)
- 轨道角色与组件：[`OrbitalCharacter`](../Source/EbbingRainbow/Orbital/OrbitalCharacter.h) · [`OrbitalReferenceFrameComponent`](../Source/EbbingRainbow/Orbital/OrbitalReferenceFrameComponent.h) · [`OrbitalJetpackComponent`](../Source/EbbingRainbow/Orbital/OrbitalJetpackComponent.h) · [`OrbitalTargetingComponent`](../Source/EbbingRainbow/Orbital/OrbitalTargetingComponent.h)
- 轨道场景：[`OrbitalSceneBuilder`](../Source/EbbingRainbow/Orbital/OrbitalSceneBuilder.h) · [`OrbitalTargetCore`](../Source/EbbingRainbow/Orbital/OrbitalTargetCore.h)

## 主线扩展约定

### 圣殿规划与建筑

- `SanctumPlan` 通过双随机流确定性规划双路汇合的 7 / 9 / 11 室图并验证可达性，楼层拓扑与单室 `DetailSeed` 解耦。
- `FSanctumRoomRegistry` 把 10 类箱庭拆为可注册的 `FSanctumRoomGenerator` 与有序装饰 Pass。新增房型同时登记枚举、CSV 行与生成器，并补充碰撞 / Recast 烟测。
- 未用门洞用同厚实体墙封闭，圆孔和顶槽接背室或挡板；行走面 / 掩体与装饰网格的碰撞分离。外观使用实例化合批，细节变化不得消费主规划或掉落随机流。
- `Lvl_Sanctum` 是圣匣的场景测试关卡，初始化仅首次使用 [`create_sanctum.py`](../Scripts/Sanctum/create_sanctum.py)。复制 `.umap` 必须使用编辑器 `duplicate_asset`。
- `Scripts/WFC/*_temple_*.py` 属于被复用的旧神殿素材与原型管线，详案已归档到[旧 WFC 神殿实验](Deprecated/Gameplay_WFC_Temple.md)，不要把旧战棋关卡当作当前入口。

### 战斗与对象生命周期

- 主战斗弹丸统一由 `UERProjectilePoolSubsystem` 复用，敌弹沿 `ER_TRACE_BATTLELOS` 扫掠；不要另建每发都 Spawn / Destroy 的平行池。
- 生命、藏品、任务核心和结算状态由常驻系统管理。可流送卸载的 Actor 不得成为唯一状态载体，轨道的局部生成边界见[内容接入](Orbital_Runtime.md#为天体增加内容)。
- 新烟测接入 `ERSmokeDriverSubsystem` 或对应模块 `Tests/`，不污染 GameMode 的正常 PIE 流程。

## 文档分工

| 主题 | 权威文档 |
| :--- | :--- |
| 玩家规则与操作 | [圣匣试玩与场景测试关卡指南](Gameplay_Sanctum.md) |
| 房型、藏品、敌人数值 | [圣殿数据总表](Sanctum_Catalog.md) |
| 建筑与素材 | [圣殿空间设计](Design_TempleInterior.md) · [素材登记](Sanctum_Art.md) |
| 轨道坐标、流送、光照 | [轨道运行与内容接入](Orbital_Runtime.md) |
| 轨道美术、地形和生态 | [轨道重构设计](Orbital_Redesign.md) |
| 自动化入口与诊断 | [开发与自动化](Development.md) |
