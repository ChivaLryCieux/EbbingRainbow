# 架构与源码地图

本文记录当前 FPS 主线的公共子系统与模块边界。实际玩法见[试玩指南](Gameplay_Sanctum.md)，各层的深入实现分别见[圣殿空间设计](Design_TempleInterior.md)与[轨道运行架构](Orbital_Runtime.md)。

## 三层公共底座

大厅与三层关卡共享以下六组设施。层内模块只实现本层规则与表现，不另建跨关状态、输入、藏品或结算真相源。

1. **跨关状态与战役流（`Campaign/ERRunSubsystem`）**  
   `UERRunSubsystem`（`UGameInstanceSubsystem`）集中管理生命、生命上限、藏品叠层、`FERComputedStats` 动态属性、重试快照，以及 `Lvl_Hall` → `Lvl_Sanctum` → `Lvl_NatureLevel` → `Lvl_Orbital` 的关卡跳转和 Travel 参数同步。

2. **数据驱动藏品与属性管线（`Sanctum/SanctumCatalog` + `UERRunSubsystem`）**  
   `FSanctumCatalog` 开发期热读 `Content/Sanctum/Data/DT_Sanctum*.csv`，打包期回退 `UDataTable`；支持多维属性增益与按层过滤（`AllowedLayers`）。`UERRunSubsystem` 统一重算属性，实时驱动武器、机动和喷气推进。数据维护见[圣殿数据总表](Sanctum_Catalog.md)。

3. **统一 FPS 角色与战斗组件栈（`Campaign/ERFirstPersonCharacter` + `Campaign/ERHealthComponent`）**  
   `AERFirstPersonCharacter` 为大厅与战斗角色提供一致的第一人称骨架、视角和基础移动，不依赖 `Legacy/`。默认角色使用 `Content/Characters/Meridian/SK_C3_Paradox/`，复用 `SK_Mannequin` 骨架、物理资产与手部 Socket；`UERHealthComponent` 统一承接 `TakeDamage` 并同步生命到 `UERRunSubsystem`。

4. **战斗弹丸池与程序化声景（`Campaign/ERProjectilePoolSubsystem` + `Audio/`）**  
   `UERProjectilePoolSubsystem`（`UWorldSubsystem`）托管 192 槽 `ASanctumProjectile` 复用池与共享 MID 缓存；`UERProceduralAudioSubsystemBase` 为圣殿与轨道音效提供共用的 16-bit PCM DSP 合成和播放池；`UERSacredMusicSubsystem` 实时驱动跨层 D Dorian 配乐，无声或 NullRHI 环境自动静默。

5. **平级三层 GameMode 与独立烟测驱动（`Campaign/ERLayerGameModeBase` + `Campaign/Tests/ERSmokeDriverSubsystem`）**  
   `AERLayerGameModeBase` 让圣殿、山谷与轨道复用统一 `F` 交互、藏品拾取、三选一构筑和结算流转。`UERSmokeDriverSubsystem` 仅在非 Shipping 且携带对应命令行参数时创建，把 `SanctumSmoke`、`CampaignSmoke`、`OrbitalSmoke`、`OrbitalViewSmoke` 状态机与业务 GameMode 隔离。

6. **分层 HUD（`Campaign/ERLayerHUD`）**  
   `AERLayerHUD` 绘制共享血条、藏品栏、弹匣 / 换弹、受击反馈、交互、三选一与结算；`ASanctumHUD`、`ANatureHUD`、`AOrbitalHUD` 仅叠加拓扑图、雷达与传送门方位、重力 / 0G 遥测和路标等本层 Overlay。

## Source 目录布局

所有路径下表均相对 `Source/EbbingRainbow/`。`EbbingRainbow.Build.cs` 只挂模块根，所有 `#include` 使用模块相对路径。

| 目录 | 职责 |
| :--- | :--- |
| `Campaign/` | 跨关六大公共底座：状态与属性、弹丸池、生命组件、第一人称角色、GameMode / HUD 基类、独立烟测驱动 |
| `Sanctum/` | 第一、二层与通用战斗实体：`SanctumPlan`、`Architecture/`、`SanctumCatalog`、角色与步枪、无人机、藏品、音频、加载屏、大厅接驳台、两层 GameMode / HUD、`Tests/` |
| `Orbital/` | 第三层：`OrbitalSolarSystem`、`OrbitalDetailGrid`、`OrbitalLocalISM`、重力场与 6DOF 移动、星球与站体建造、Oasis 与 `OrbitalMeadowStreamer`、音频、HUD、GameMode 和 `Tests/` |
| `Core/` | `ERLog`、`ERDebug`、`ERAssetCatalog`、`ERCollisionChannels` |
| `Audio/` | 共用程序化 PCM 合成底座与 `ERSacredMusicSubsystem` |
| `Rendering/` | `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather`（沿用的基础设施名称，不表示恢复军团玩法） |
| `UI/` | 公共界面层 `Common/`、`Primitives/`、`Motion/` |
| `Legacy/` | 已归档原型代码；`Sanctum/` 与 `Orbital/` 禁止 `#include "Legacy/..."`，详见[旧案索引](Deprecated/README.md) |

关键入口：

- 公共角色：[`ERFirstPersonCharacter`](../Source/EbbingRainbow/Campaign/ERFirstPersonCharacter.h)
- 跨关状态：[`ERRunSubsystem`](../Source/EbbingRainbow/Campaign/ERRunSubsystem.h)
- 弹丸池：[`ERProjectilePoolSubsystem`](../Source/EbbingRainbow/Campaign/ERProjectilePoolSubsystem.h)
- 楼层规划：[`SanctumPlan`](../Source/EbbingRainbow/Sanctum/SanctumPlan.cpp)
- 轨道场景：[`OrbitalSceneBuilder`](../Source/EbbingRainbow/Orbital/OrbitalSceneBuilder.cpp)

## 主线扩展约定

### 圣殿规划与建筑

- `SanctumPlan` 通过双随机流确定性规划双路汇合的 7 / 9 / 11 室图并验证可达性，楼层拓扑与单室 `DetailSeed` 解耦。
- `FSanctumRoomRegistry` 把 10 类箱庭拆为可注册的 `FSanctumRoomGenerator` 与有序装饰 Pass。新增房型同时登记枚举、CSV 行与生成器，并补充碰撞 / Recast 烟测。
- 未用门洞用同厚实体墙封闭，圆孔和顶槽接背室或挡板；行走面 / 掩体与装饰网格的碰撞分离。外观使用实例化合批，细节变化不得消费主规划或掉落随机流。
- `Lvl_Sanctum` 初始化仅首次使用 [`create_sanctum.py`](../Scripts/Sanctum/create_sanctum.py)。复制 `.umap` 必须使用编辑器 `duplicate_asset`。
- `Scripts/WFC/*_temple_*.py` 属于被复用的旧神殿素材与原型管线，详案已归档到[旧 WFC 神殿实验](Deprecated/Gameplay_WFC_Temple.md)，不要把旧战棋关卡当作当前入口。

### 战斗与对象生命周期

- 主战斗弹丸统一由 `UERProjectilePoolSubsystem` 复用，敌弹沿 `ER_TRACE_BATTLELOS` 扫掠；不要另建每发都 Spawn / Destroy 的平行池。
- 生命、藏品、任务核心和结算状态由常驻系统管理。可流送卸载的 Actor 不得成为唯一状态载体，轨道的局部生成边界见[内容接入](Orbital_Runtime.md#为天体增加内容)。
- 新烟测接入 `ERSmokeDriverSubsystem` 或对应模块 `Tests/`，不污染 GameMode 的正常 PIE 流程。

## 文档分工

| 主题 | 权威文档 |
| :--- | :--- |
| 玩家规则与操作 | [三层连战试玩指南](Gameplay_Sanctum.md) |
| 房型、藏品、敌人数值 | [圣殿数据总表](Sanctum_Catalog.md) |
| 建筑与素材 | [圣殿空间设计](Design_TempleInterior.md) · [素材登记](Sanctum_Art.md) |
| 轨道坐标、流送、光照 | [轨道运行与内容接入](Orbital_Runtime.md) |
| 轨道美术、地形和生态 | [轨道重构设计](Orbital_Redesign.md) |
| 自动化入口与诊断 | [开发与自动化](Development.md) |
