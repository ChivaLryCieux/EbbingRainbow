# Ebbing Rainbow（虹不我与）

> **UE 5.9 第一人称动作肉鸽射击游戏（Roguelike FPS）**
>
> **玩法参考**：3D 版 **《元气骑士》** ＋ 第一人称 **《雨中冒险 2》**  
> **视觉风格**：**《Blackshard》** —— 巨构清水混凝土、高反差黑白建筑语言、克制的室内光槽与虹彩点缀，追求静谧、庄严、有神性的空间气质。
>
> **项目演进**：早期围绕同一世界观探索过多种玩法原型（3D WFC 回合制战棋、银河军团即时指挥、无人机搜打撤、9×9 围棋科技考古解谜与银河股市终端）；现已正式收敛并确立为**第一人称动作肉鸽射击**核心循环，早期原型代码与策划档案统一封存于 [`Source/EbbingRainbow/Legacy/`](Source/EbbingRainbow/Legacy/) 与 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md)。

---

## 核心循环：三层连战（圣殿 → 山谷 → 轨道）

在《虹不我与》中，玩家持全自动步枪从封闭圣殿出发，逐层击败弹幕机械与试炼核心、拾取物理掉落的黑白渐变藏品立方体强化构筑，最终穿越山谷与零重力轨道完成整局连战：

> **快速试玩**  
> - 在 UE 5.9 编辑器中打开 `/Game/Battle/Maps/Lvl_Hall`（备战大厅），第一人称漫游至接驳台按 `F` 呼出 `2.39:1` 出击面板点击「出发」；或直接打开 `/Game/Battle/Maps/Lvl_Sanctum` 点击 Play（也可运行 [`Scripts/Sanctum/play_sanctum.ps1`](Scripts/Sanctum/play_sanctum.ps1)）。  
> - 固定种子 `10` 可在一局圣殿中同时体验双渠水钟厅、石碑档案馆与回声剧场；命令行支持 `/Game/Battle/Maps/Lvl_Sanctum?SanctumSeed=10`。  
> - 详尽键位、规则与无头验证命令见 [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md)。

### 第一层 · 封闭圣殿箱庭（`Lvl_Sanctum`，`Sanctum/`）

玩家置身于一座看不到天空的巨型清水混凝土神殿，在双路汇合的 **7、9 或 11 间随机箱庭**中探索与交战：

- **第一人称机动与枪械循环**：装备全自动步枪（`Rifle_1`，30 发弹匣、后坐力反馈、`R` 手动或空匣自动换弹、`Shift` 疾跑与动态 FOV 拉升），在 10 类结构迥异的立体箱庭中穿行。
- **自主巡逻无人机群**：每间战斗箱庭配置 **4～6 架**（终门 6 架、中空圣殿/倒塔厅 5 架、其余战斗室 4 架）自主漫游、视线索敌的无人机（敏捷游隼型 `drone_concept` 与重型哨卫型 `scifi_drone`），具备蓄能前摇与可走位躲避的**非追踪弹幕**，击毁后触发物理坠落与翻滚残骸。
- **钥匙试炼与共鸣压力**：每个试炼、印记与终门房间内生成悬浮的金色立方体「钥匙」。靠近按 `F` 取走钥匙即可激活试炼（每次开战会抬升全局共鸣压力 `Pressure`，增强后续遭遇强度；驻足看建筑、选遗物或折返不加压），刷出环绕飞行的金色立方体试炼敌人并发射弹幕与地面共鸣光圈。
- **物理黑白藏品立方体（`ASanctumRelicDrop`）**：击破试炼最后一个金色核心后，在击败位置掉落一颗**带碰撞与物理模拟、呈柔和黑白渐变呼吸光效的立方体**。靠近按 `F` 即可打开三选一藏品 HUD，叠加步枪伤害（`Power`）、射速与换弹速率（`Haste`）或生命上限与回复（`Vitality`）。
- **双路印记与隐藏藏室**：两条支路各有一枚印记，拿到任意一枚即可开启终门；折返拿下第二枚可多一次遗物构筑。部分倒塔厅上层高廊藏有隐藏藏室，靠近遗物按 `F` 可直接拾取额外强化；银树花园每局提供一次全额回血。

### 第二层 · 异星山谷（`Lvl_NatureLevel`，`NatureGameMode`）

穿越终门后自动携带剩余生命、生命上限与全部遗物进入第二层，随机抽取**白昼或黄昏**天气以及相隔至少 50 米的出生点与轨道传送门：

- 无人机会在周围空地分批增援，HUD 顶部实时指示传送门方位与距离，按住 `Tab` 查看雷达态势。
- **击毁第 4 与第 8 架无人机**时，在最后击毁的无人机位置掉落**物理黑白渐变藏品立方体**（靠近按 `F` 打开三选一 HUD）。
- 击毁全部 8 架无人机后传送门充能变为青色，靠近按 `F` 升空前往第三层。

### 第三层 · 轨道失重区（`Lvl_Orbital`，`Orbital/`）

基于统一 FPS 战斗内核拓展的**多向人工重力 ＋ 6DOF 零重力太空飘浮**终局关卡，亦可单独打开 `/Game/Battle/Maps/Lvl_Orbital` 自由探索，或运行 [`Scripts/Orbital/orbital_smoke.ps1`](Scripts/Orbital/orbital_smoke.ps1) 进行自动化验证：

- **多向人工重力与 6DOF 零重力移动**：
  - `UOrbitalGravitySubsystem` + `AOrbitalGravityZone` 统一支持 `DirectionalBox`（任意 3D 朝向舱段重力，含 `1.25G ↓`、`90° 侧壁 →`、`180° 倒悬 ↑`）、`SphericalPoint`（Cube-Sphere 可降落巨构星球重力井，带高度衰减）及 `CentrifugalRing`（径向离心重力）。
  - 离舱进入 0G 太空后切换为自定义 `MOVE_Custom (ZeroG)` 全四元数无万向节锁控制，支持三轴喷气推进、360° 滚转、惯性阻尼开关、反向制动与开火牛顿反冲。
- **两颗非随机巨构星球（冰川星 `Planet_Glacier` ＋ 赤砾星 `Planet_Caldera`）**：
  - 采用 [`Scripts/Orbital/bake_orbital_heights.py`](Scripts/Orbital/bake_orbital_heights.py) 确定性烘焙的 16-bit 等距圆柱高度图（`glacier.u16`、`caldera.u16`）与 Cube-Sphere 焊接网格（`UOrbitalTerrainMesh` 通过 Blake3 `GetMeshId()` 隔离 Chaos 碰撞体缓存），配合双尺度世界坐标三平面材质 `M_OrbitalStrata`（冰川星配备冰盆高光与倾斜尘环，赤砾星配备多层撞击坑与低洼地热脉络，无大气球壳），地表布置极地观测站与斜向粗野主义勘测方尖碑。
- **分形粗野主义空间站、巨型离心回廊与随机卫星**：
  - 沿用第一层箱庭材质（`M_TemplePrecast`、`M_SanctumAshlar`、`M_TempleInlay`）与构件（`SM_SanctumArch`、`SM_SanctumTetra`、`frac_03`），引入面向 3D 任意法向面的 `FOrbitalPanelField` 递归 BSP 浮雕与写实透明玻璃材质 `MI_GlassClean_NoCaustic`；离心回廊内置 0G 八角轴心核与 4 条径向高空桁架辐条；每局随机生成 4～6 座多原型卫星（太阳能阵列 / 玻璃观测舱 / 竖向中继塔）。
- **关卡大纲实时预览与尺度调节（`AOrbitalPlanetActor` / `AOrbitalCentrifugeActor`）**：
  - 两颗星球与离心环已直接置于 `Lvl_Orbital` 关卡大纲，支持编辑器视口 `W/E/R` 拖拽与细节面板实时预览并调整尺寸、位置与重力参数，进入 PIE / 运行时自动消费大纲配置并同步碰撞体、星环与自适应环段平滑度。
- **零重力敌机、藏品与终局目标**：外太空与碎裂环脊巡逻着零重力弹幕无人机（`ASanctumDrone`），击毁无人机与部分信标核心后会掉落 0G 悬停的黑白渐变藏品立方体（按 `F` 打开三选一构筑）。沿琥珀色太空路标追击并摧毁全部 **9 个信标核心**（`AOrbitalTargetCore`），连战模式下自动结算并返回大厅 `Lvl_Hall`。

| 按键 | 第一/二层（圣殿 / 山谷） | 第三层（轨道重力场内） | 第三层（0G 太空飘浮） |
| :--- | :--- | :--- | :--- |
| `WASD` | 地面移动 | 沿当前重力地面移动 | 6DOF 相机空间前后左右喷气 |
| `Space` / `Ctrl`（`C`） | 跳跃 / — | 跳跃（长按空中喷气辅助） | 上升 / 下降喷气推进 |
| `Q` / `E` | — / — | — | 逆时针 / 顺时针 360° 滚转 |
| `F` | 通用交互（钥匙、藏品立方体、藏室、银树、传送门；大厅同为 `F`） | 通用交互（拾取掉落藏品立方体） | 通用交互（拾取 0G 悬停藏品立方体） |
| `Left Shift` | 疾跑（带 FOV 拉升） | 疾跑 | 强力喷气加速 |
| `鼠标左键` / `R` | 全自动步枪射击 / 换弹 | 同左 | 射击（带牛顿反冲）/ 换弹 |
| `鼠标右键` / `X` | — | — | 反向制动（快速归零相对速度） |
| `V` / `B` / `H` | — / — / 地图或失败界面回大厅 | 开关 0G 阻尼 / 召回主舱 / — | 同左 |
| `Tab` / `1 2 3` | 按住看拓扑地图与种子 / 选藏品 | — | — |

---

## 文档导航

### 核心主线文档

| 文档 | 内容 |
| :--- | :--- |
| [`AGENTS.md`](AGENTS.md) | **工程与 Agent 规范**：路径约定、UE 5.9 编译命令、无头烟测、MCP / SteerAgents 工作流与编码避坑清单 |
| [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md) | **三层连战试玩指南**：入口、键位、圣殿箱庭机制、藏品掉落与自动化烟测说明 |
| [`Docs/Design_TempleInterior.md`](Docs/Design_TempleInterior.md) | **第一层空间设计案**：*Blackshard* 巨构美学、体验目标、封闭箱庭与生成算法原则 |
| [`Docs/Sanctum_Catalog.md`](Docs/Sanctum_Catalog.md) | **圣殿数据总表**：10 类箱庭 / 遗物 / 怪物池 CSV 源表说明与热重载工作流 |
| [`Docs/Orbital_Redesign.md`](Docs/Orbital_Redesign.md) | **第三关重构方案**：球面高度图、双尺度三平面材质、分形粗野主义与透明玻璃建筑管线 |
| [`Docs/TempleInteriorStudy.html`](Docs/TempleInteriorStudy.html) | **交互式平面推演**：双路楼层连通图与局部 WFC 平面概念推演工具（浏览器直接打开） |

### 专项视听与渲染文档

| 文档 | 内容 |
| :--- | :--- |
| [`Docs/Audio_SacredMusic.md`](Docs/Audio_SacredMusic.md) | 原创程序化神性配乐系统（`Audio/ERSacredMusicSubsystem`）与 D Dorian 音色层 |
| [`Docs/PainterlyStyle.md`](Docs/PainterlyStyle.md) | Painterly 厚涂手绘屏幕空间后处理风格说明 |

### 早期玩法原型归档（已停止迭代）

| 文档 | 内容 |
| :--- | :--- |
| [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) | **早期原型总档案**：4 个局内玩法原型（3D WFC 回合制战棋、银河军团指挥、无人机搜打撤、9×9 围棋解谜）+ 1 个局外系统（银河股市）＋ 旧 UI 美学规范与旧案烟测索引 |

---

## 技术架构与代码布局

### 六大核心子系统

1. **跨关状态与战役流（`Campaign/ERRunSubsystem`）**
   - `UERRunSubsystem`（`UGameInstanceSubsystem`）作为跨大厅与三层关卡的唯一真相源，集中管理生命、生命上限、藏品叠层、`FERComputedStats` 动态属性、重试快照，以及 `Lvl_Hall` → `Lvl_Sanctum` → `Lvl_NatureLevel` → `Lvl_Orbital` 关卡跳转与 Travel 参数同步。
2. **数据驱动藏品与属性管线（`Sanctum/SanctumCatalog` ＋ `UERRunSubsystem`）**
   - `FSanctumCatalog` 开发期热读 [`Content/Sanctum/Data/DT_Sanctum*.csv`](Content/Sanctum/Data/)，打包期回退 `UDataTable`；支持动态藏品表、多维属性增益（`DamageBonus`、`FireRateMultBonus`、`ReloadSpeedMultBonus`、`MoveSpeedMultBonus`、`JetpackFuelMultBonus` 与生命上限/回复）及按层过滤（`AllowedLayers`），经 `UERRunSubsystem` 统一重算并实时驱动武器、机动与喷气推进属性。
3. **统一 FPS 角色与战斗组件栈（`Campaign/ERFirstPersonCharacter` ＋ `Campaign/ERHealthComponent`）**
   - `AERFirstPersonCharacter` 为局外大厅 `AHallFirstPersonCharacter` 与局内三层战斗角色 `ASanctumCharacter` / `AOrbitalCharacter` 提供一致的第一人称骨架、视角与基础移动（零 `Legacy/` 依赖），默认角色骨骼网格采用 [`Content/Characters/Meridian/SK_C3_Paradox/`](Content/Characters/Meridian/SK_C3_Paradox/)（`M_Meridian_PBR` + `MI_SK_C3_Paradox`，复用 `SK_Mannequin` 骨架、`PA_Mannequin` 物理资产与 `HandGrip_R` / `HandGrip_L` Socket，原 `SKM_Manny_Simple` 保留供 `Legacy/` 阵营染色）；`UERHealthComponent` 统一承接标准 `TakeDamage` 并将生命变化同步回 `UERRunSubsystem`。
4. **战斗弹丸池与程序化声景底座（`Campaign/ERProjectilePoolSubsystem` ＋ `Audio/`）**
   - `UERProjectilePoolSubsystem`（`UWorldSubsystem`）托管 192 槽 `ASanctumProjectile` 复用池与共享 `UMaterialInstanceDynamic` 缓存；`UERProceduralAudioSubsystemBase`（`Audio/ERProceduralAudioBase`）为 `USanctumAudioSubsystem` 与 `UOrbitalAudioSubsystem` 提供共用 16-bit PCM DSP 内存合成与 2D/3D 播放池；`UERSacredMusicSubsystem` 零 `Legacy/` 依赖、实时驱动跨层 D Dorian 神性配乐混音，无声或 `-nullrhi` 环境下自动静默。
5. **平级三层 GameMode 与独立烟测驱动（`Campaign/ERLayerGameModeBase` ＋ `Campaign/Tests/ERSmokeDriverSubsystem`）**
   - `AERLayerGameModeBase` 让圣殿（`ASanctumGameMode`）、山谷（`ANatureGameMode`）与轨道（`AOrbitalGameMode`）平级复用统一交互键 `F`（大厅同步为 `F`，轨道召回为 `B`）、掉落藏品拾取、三选一构筑与结算流转；`UERSmokeDriverSubsystem`（`UTickableWorldSubsystem`）仅在非 Shipping 且携带烟测命令行参数时创建，将 `SanctumSmoke`、`CampaignSmoke`、`OrbitalSmoke`、`OrbitalViewSmoke` 状态机与业务 `GameMode` 完全隔离。
6. **分层 HUD 架构（`Campaign/ERLayerHUD`）**
   - `AERLayerHUD` 统一绘制三层共享战斗界面（血条、藏品叠层栏、弹匣/换弹状态、受击反馈、掉落交互提示、三选一弹窗与胜负结算）；各层派生 `ASanctumHUD`、`ANatureHUD`、`AOrbitalHUD` 仅叠加本层专属 Overlay（圣殿拓扑图、山谷雷达与传送门方位、轨道重力/0G 遥测与路标）。

### 特色管线：可扩展箱庭生成与无头烟测

- **可扩展箱庭生成管线（`SanctumPlan` ＋ `Sanctum/Architecture/`）**：`SanctumPlan` 通过双随机流确定性规划双路汇合的 7/9/11 室房间图并做图论可达性校验（楼层拓扑与单室 `DetailSeed` 解耦）；`FSanctumRoomRegistry` 将 10 类箱庭拆分为可注册生成器与有序装饰 Pass，外观由 `UInstancedStaticMeshComponent` 合批，行走面/掩体与装饰细节碰撞分离。
- **多层级无头自动化烟测**：覆盖 [`Scripts/Sanctum/sanctum_smoke.ps1`](Scripts/Sanctum/sanctum_smoke.ps1)（10,000 组规划 + 实景碰撞/Recast 导航 + 输入闭环）、[`Scripts/Sanctum/campaign_smoke.ps1`](Scripts/Sanctum/campaign_smoke.ps1)（山谷到轨道连战回大厅闭环）与 [`Scripts/Orbital/orbital_smoke.ps1`](Scripts/Orbital/orbital_smoke.ps1)（支持 `-Mode Orbital / View / Campaign`）。

### Source 目录布局

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 一律使用模块相对路径（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Campaign/` | **跨关六大核心公共底座**：跨关状态与战役流（`ERRunSubsystem`）、192 槽弹丸对象池（`ERProjectilePoolSubsystem`）、统一生命组件（`ERHealthComponent`）、通用第一人称角色底座（`ERFirstPersonCharacter`）、平级三层模式与分层 HUD 基类（`ERLayerGameModeBase`、`ERLayerHUD`）、独立无头烟测驱动（`Tests/ERSmokeDriverSubsystem`） |
| `Sanctum/` | **肉鸽 FPS 主线（第一、二层与通用战斗实体）**：楼层规划（`SanctumPlan`）、建筑管线（`Architecture/`）、数据总表（`SanctumCatalog`）、角色与步枪（`SanctumCharacter`、`SanctumRifle`）、弹幕无人机与共用池弹丸（`SanctumEnemy`）、物理黑白渐变藏品掉落（`SanctumRelicDrop`）、程序化音效（`SanctumAudio`）、过渡加载屏（`SanctumLoadingScreen`）、大厅接驳台（`SanctumDispatchActor`、`SanctumDispatchPanel`）、圣殿/山谷局内循环与 HUD（`SanctumGameMode`、`NatureGameMode`、`ASanctumHUD`、`ANatureHUD`）、烟测实现（`Tests/SanctumSmoke.cpp`、`Tests/CampaignSmoke.cpp`） |
| `Orbital/` | **第三层 · 轨道失重区（`Lvl_Orbital`）**：通用重力场与采样服务（`OrbitalGravityZone`、`OrbitalGravitySubsystem`）、6DOF 零重力移动与四元数第一人称控制（`OrbitalMovementComponent`、`OrbitalPlayerController`、`OrbitalCharacter`）、分形粗野主义空间站/离心回廊/星球建造（`OrbitalBuilder`、`OrbitalStation`、`OrbitalTerrain` / `OrbitalTerrainMesh`、`OrbitalEditableActors`、`OrbitalSceneBuilder`）、程序化喷气音效（`OrbitalAudio`）、HUD 遥测与路标（`OrbitalHUD`）、轨道模式入口（`OrbitalGameMode`）及轨道烟测实现（`Tests/OrbitalSmoke.cpp`、`Tests/OrbitalViewSmoke.cpp`） |
| `Core/` | 日志分类 `ERLog`、调试开关 `ERDebug`、资产目录 `ERAssetCatalog`、碰撞通道 `ERCollisionChannels` |
| `Audio/` | 共用程序化 PCM 合成底座 `ERProceduralAudioBase` 与神性配乐子系统 `ERSacredMusicSubsystem` |
| `Rendering/` | Painterly 后处理子系统 `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather` |
| `UI/` | 公共基础界面层（`Common/`、`Primitives/`、`Motion/`） |
| `Legacy/` | 早期玩法原型归档（`Battle/`、`Run/`、`WFC/`、`Campaign/`、`Legion/`、`Experimental/`、`DroneSystem/`、`RelicDeck/`、`Stock/`、`Hall/`、`Spine/`、`Atrium/`、`Motorcycle/`、`ThirdPerson/`、`UI/`） |

---

## 空间与 UI/UX 美学规范（*Blackshard* 方向）

### 空间与美术验收基准

- **严格封闭室内**：走廊、主厅和上层回廊具备完整外壳，门洞、深井和灯室保持明确的内外边界，所有合法站位均不可见天空或虚空漏缝。
- **巨构尺度与回望**：从低拱廊进入挑高主厅时能一眼辨认远方地标，沿楼梯、侧龛与连桥探索后能回望来时入口。
- **黑白材质与克制光效**：清水混凝土、玄武岩/墨黑深槽与金属嵌条建立明度秩序，仅用墙后灯室、反射槽、地板嵌线与少量冷青/暖金微光指引路线与交互。
- **差异化构筑与走法**：多局种子应切实改变分支、捷径、藏室与室内楼梯桥位；每轮遗物叠加能显著改变交战节奏。

### UI/UX 美学规范

- **核心原则：「自解释的 UI/UX，使用图形而非文字」**。
- **HUD 禁令**：禁止将文字解释说明、按键教学面板或长句播报提示写在实时 HUD 上；状态、目标、交互、冷却与方向引导一律通过极简几何图元、键帽图标（如 `[F]`、`[R]`、`[V]`、`[H]`）、数字刻度、进度条、色彩语义与世界空间标记直观表达（仅在遗物三选一、大厅终端等全屏功能面板中保留精炼名称与数值）。

---

## 跨设备 Clone 与环境配置

1. **Git LFS 拉取**：项目资产（包含默认角色网格与材质 [`Content/Characters/Meridian/`](Content/Characters/Meridian/) `SK_C3_Paradox`，以及战斗依赖的 Fab 资产：`Content/Fab/Drone_Concept`、`Content/Fab/Sci_Fi_Drone` 与配好 `M_Rifle1_PBR` 4K 材质的 `Content/Fab/FPS_Guns_4K_-_Rifle_1`）由 Git LFS 管理，克隆后执行：
   ```powershell
   git lfs install
   git lfs pull
   ```
   （若后续重新导入覆盖了 `Rifle_1`，可运行 [`Scripts/Sanctum/fix_rifle1_materials.py`](Scripts/Sanctum/fix_rifle1_materials.py) 重连 4K PBR 贴图与法线属性；如需从外部 Meridian 源工程重新导出厘米尺度 FBX 并导入 UE 5.9，见 [`Scripts/Characters/export_meridian_fbx.py`](Scripts/Characters/export_meridian_fbx.py) 与 [`Scripts/Characters/import_meridian.py`](Scripts/Characters/import_meridian.py)。）
2. **外部插件 `SteerAgents`**：
   - `EbbingRainbow.uproject` 启用了独立插件 `SteerAgents`（通过目录联接 `Plugins/SteerAgents` 挂载，未随本仓提交）。
   - 新设备克隆后可先克隆 `SteerAgents` 到工程根目录或同级父目录，再运行一键环境脚本完成环境变量、联接、`EditorSettings.ini` 与 Python 客户端配置：
     ```powershell
     powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
     ```
   - 不使用编辑器自动化时，也可在 `EbbingRainbow.uproject` 中临时将其设为 `"Enabled": false`。
3. **第三方插件 `SpinePlugin`**：源码与资产已随仓库提交于 `Plugins/SpinePlugin/`，可直接随 UE 5.9 编译。
4. **大厅 `Sci-fi Interior 20` 8K 贴图说明**：可选入口大厅 `Lvl_Hall` 使用的 `Sci-fi Interior 20` 45 张 8K 贴图未入库，不影响直接启动 `Lvl_Sanctum` / `Lvl_NatureLevel` / `Lvl_Orbital` 主线战斗。

> 路径约定、编译命令、UE 5.9 诊断工具与编码规范详见 [`AGENTS.md`](AGENTS.md)。

---

## 版权与合规

- 配乐与声景均为 100% 原创程序化 DSP 合成（包含 `/Game/Audio/Music/` 神性配乐与运行时合成的战斗/轨道音效），零第三方版权、零 AI 生成，无需 Steam AI 内容披露，溯源见 [`Content/Audio/Music/PROVENANCE.md`](Content/Audio/Music/PROVENANCE.md)。
