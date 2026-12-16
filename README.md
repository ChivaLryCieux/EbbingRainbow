# Ebbing Rainbow (虹不我与)

> **开发主线 · 无天穹**
>
> UE 5.9 第一人称动作肉鸽。玩家在看不到天空的混凝土巨构中，寻找通路、取得印记、叠加遗物，最后开启终门。
>
> 历史原型（战棋、军事指挥、搜打撤、卡牌解谜四个局内玩法旧案与股价系统局外资源旧案）已统一归档至 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) 与 `Source/EbbingRainbow/Legacy/`，本文件仅保留当前主线策划与工程指引。

---

## 无天穹 · 第一人称封闭箱庭

**第一人称、封闭巨构、随机箱庭、肉鸽成长**

玩法参考 **3D 版《元气骑士》＋第一人称《雨中冒险 2》**。玩家在一座看不到天空的清水混凝土神殿里连续探索、实时战斗。每局重新拼接房间与走廊，每次选择遗物都可能改变下一场战斗的打法。画风目标：绝境北地 / 控制 / Blackshard——静谧、庄严、有神性。

> **当前可玩版本** · 在 UE 中打开 `/Game/Battle/Maps/Lvl_Hall` 从大厅进入第一人称后靠近接驳占位体按 `E` 呼出电影画幅出击面板点击「出发」，或直接打开 `/Game/Battle/Maps/Lvl_Sanctum` 按 Play（也可运行 `Scripts/Sanctum/play_sanctum.ps1`）。沿拱廊进入主殿，左键全自动步枪（`Rifle_1`）射击、`R` 换弹、`Shift` 疾跑、按住 `Tab` 查看楼层；在各箱庭中周旋于 4～6 架自主巡逻的弹幕无人机（`drone_concept` / `scifi_drone`）之间，寻找悬浮的金色立方体「钥匙」靠近按 `E` 取走并激活试炼——在击毁主动发射金色弹幕与地面共鸣光圈的多个金色立方体敌人的同时夺取印记与遗物，配合 18 种程序化战斗/交互音效与动态神性配乐完成整层通关。固定种子 `10` 可在一局中体验双渠水钟厅、石碑档案馆和回声剧场。
>
> [试玩指南](Docs/Gameplay_Sanctum.md) · [完整策划案](Docs/Design_TempleInterior.md) · [交互平面推演](Docs/TempleInteriorStudy.html)

### 从门口仰望，再走上那座桥

穿过净高 4 米的昏暗拱廊，转角后是一座高达 64 米的**中空圣殿**。圆孔巨墙背后亮着一间封闭灯室，深井对面，一棵银树标出了通往上层的楼梯。几分钟后，玩家站在刚才仰望的连桥上，能回头看见自己进来的那扇小门。

每座主厅都要有一处**进门时看得见、探索后走得到**的地标。**悬空修院**让上下两层围绕庭院相接，**倒塔厅**让钟塔从黑色顶板垂向地面，**地下回廊**让玩家在高处连廊与下沉水道之间选路。光从顶内反射槽和墙后灯室进入，少量花木与虹彩点亮黑白建筑。

箱庭库已有 **10 类房间**。灯塔螺旋梯可以接入悬廊、折返楼梯和藏室。双渠水钟厅有坝下横道，石碑档案馆有二层悬桥，回声剧场可以从观众席绕到后台。桥位、楼梯朝向与支路随种子变化。

### 一局怎么玩

- **武器与战斗循环。** 玩家默认装备自动步枪（`Rifle_1`，30 发弹匣、后坐力反馈、`R` 手动或空匣自动换弹、`Shift` 疾跑与 FOV 拉升反馈）；每间战斗箱庭配置 **4～6 架**（终门 6 架、中空圣殿/倒塔厅 5 架、其余战斗室 4 架）自主漫游、视线索敌、具备蓄能前摇与可躲避**非追踪弹幕**的无人机敌人（敏捷游隼型 `drone_concept` 与重型哨卫型 `scifi_drone`），击倒后触发物理坠落与翻滚残骸效果。
- **钥匙试炼与金色立方体敌人。** 每个试炼/印记/终门箱庭内会在确定性可达地标处生成悬浮的金色立方体「钥匙」；靠近按 `E` 取走钥匙后触发试炼，刷出 4～6 个环绕飞行的金色立方体敌人，主动发射水平扇形、扫射弧线与菱形金色弹幕并配合地面共鸣光圈攻击玩家；步枪击破全部金色立方体即可完成试炼并获得遗物/印记。
- **箱庭与掩体构造。** 地面由柏林噪声连续起伏砖石构成，配以侧壁/顶边斜插锥塔、中央呼吸浮动正四面体巨构以及带实体碰撞的倒塌门框、断拱、斜梁与碎石掩体；每层还会按种子在某间非降临室的封闭墙面上随机生成带玄武岩背框、黄铜压条与洗墙暖灯的巨幅肖像海报（`M_SanctumPoster` + `T_UI_SanctumDispatchPortrait`）。
- **选路与折返。** 每层生成 7、9 或 11 间箱庭，以封闭走廊双向连接。两条支路各有一枚印记，拿到任意一枚即可开启终门。折返取得第二枚，可多一次强化选择。
- **遗物叠加。** 主要遭遇结束后从三件遗物中选一件。可叠加步枪伤害（`Power`）、射速与换弹速率（`Haste`）或生命上限（`Vitality`）。后续计划拓展更多武器与机制流派遗物体系。
- **共鸣压力。** 取走钥匙开启试炼会提高后续挑战的压力。驻足看建筑、阅读遗物或原路返回都不会增加压力。

### 开发路线

1. **已完成单层闭环与空间/战斗/架构基础（P3 收束）。**
   - 房间拓扑、10 类封闭箱庭、2×7 侧廊 WFC、可走连桥/螺旋梯/隐藏藏室、柏林起伏地面与废墟掩体碰撞已落地；
   - 大厅 `2.39:1` 电影画幅接驳面板（`SanctumDispatchActor` / `SanctumDispatchPanel`）、独立角色与全自动步枪、4～6 架弹幕无人机、金色立方体钥匙试炼（弹幕 + 地面光圈）及 18 种程序化 DSP 音效与动态圣殿配乐已接入；
   - `Sanctum/` 已完成模块化建筑管线重构（`Sanctum/Architecture/`）、弹丸对象池与 `ER_TRACE_BATTLELOS` 通道优化，并彻底解除对 `Legacy/` 的全部代码依赖。
2. **下一步扩展局内战斗节奏与肉鸽构筑深度。** 推进方向包括：击破金色立方体触发清弹幕/破盾冲击波与击杀磁吸碎晶掉落；新增闪避冲刺（Dash）与右键蓄力棱镜重击；将 `DT_SanctumRelics.csv` 扩充为机制流派化的随机三选一遗物池（折射、回弹、冲刺增伤、碎印爆破、高空压制等）；并引入近逼追猎体与高空激光狙击点以放大立体空间战体验。
3. **远期推进多楼层战役、大厅局外循环与可选 NNE 评分。** 在多楼层递进与局外持久化存档跑通并收集足够玩家偏好数据后，再评估 NNE 候选排序模型收益。

---

## 🛰️ 轨道失重实验 Demo · 自定义重力与 6DOF 太空飘浮（`Lvl_Orbital`）

基于「无天穹」独立 FPS 基础设施（`ASanctumCharacter`、`ASanctumRifle`、`ASanctumProjectile`、`USanctumAudioSubsystem` 与 Enhanced Input）拓展的**多向人工重力 + 《星际拓荒》式 6DOF 零重力飘浮实验关卡**，源码位于 `Source/EbbingRainbow/Orbital/`。

> **快速试玩与验证**
> - 在 UE 编辑器中打开 `/Game/Battle/Maps/Lvl_Orbital` 点击 Play，或在工程根目录运行 `Scripts/Orbital/play_orbital.ps1`。
> - 无头回归验证：`Scripts/Orbital/orbital_smoke.ps1`（覆盖舱段定向重力、0G 6DOF 俯仰/滚转/推进/制动、步枪击碎核心、Cube-Sphere 星球南北极着陆与高度衰减、`CentrifugalRing` 离心矢量单元测试）。
> - 材质与空宿主地图初始化脚本：`Scripts/Orbital/create_orbital.py`（生成 `M_OrbitalUnlitTex`、`M_OrbitalRing`、`M_OrbitalPlanetSurface`、`M_OrbitalAtmosphere`、`M_OrbitalSkybox`）。

### 核心系统与机制

- **通用重力场与子系统（`AOrbitalGravityZone` + `UOrbitalGravitySubsystem`）**：
  - 抽象 `EOrbitalGravityShape` 统一管理三种重力原语，支持优先级仲裁与 `SampleGravity(WorldPoint)` 连续采样：
    - `DirectionalBox`：任意 3D 旋转朝向的盒体定向重力场，供空间站舱段使用。
    - `SphericalPoint`：球形点源引力井（含距地高度衰减曲线 `0.30x ~ 1.0x` 与可反转径向），供微型星球与奇点使用。
    - `CentrifugalRing`：沿局部环轴径向向外的圆环离心重力，已就绪用于后续离心环形空间站。
- **无万向节锁 6DOF 零重力移动与控制（`AOrbitalCharacter` / `AOrbitalPlayerController` / `UOrbitalMovementComponent`）**：
  - 绕过世界 Z 轴俯仰角限制，采用全四元数 `ViewQuat` / `BodyQuat` 驱动 360° 自由俯仰、偏航与滚转；进出重力场时自动将角色头顶平滑对齐目标重力反方向（球面跑动高速贴合，舱门进出柔和翻转）。
  - 舱内沿用 UE 5.9 `SetGravityDirection` 行走/跳跃（空中长按 `Space` 可触发喷气辅助），离舱后切换至自定义 `MOVE_Custom (ZeroG)` 牛顿惯性飘浮模式（含喷气燃料消耗与自动回充、0G 步枪开火牛顿反冲、可开关惯性阻尼）。
- **太空景观、可降落星球与 HUD**：
  - **三段不同重力朝向空间站舱段**（`舱段 A` `1.25G ↓`、`舱段 B` `90° 侧壁 1.25G →`、`舱段 C` `180° 倒悬 1.25G ↑`）与断裂环形桁架走廊。
  - **两颗 Cube-Sphere 程序化可降落微型星球**（`苍穹微星 [1.15G]`、`碎岩低重星 [0.48G]`），带 3D FBM 起伏地形碰撞、生物群落顶点色（`M_OrbitalPlanetSurface`）与球面 `Fresnel` 大气辉光壳（`M_OrbitalAtmosphere`）。
  - **宇宙天体与天空盒**：接入自定义天空盒贴图 `/Game/space`（`M_OrbitalSkybox`），搭配程序化旋转蓝橙行星、多层行星光环、卫星、远景旋转舰船与 9 个可射击击碎的 `AOrbitalTargetCore`。
  - **HUD 与程序化声效（`AOrbitalHUD` / `UOrbitalAudioSubsystem`）**：实时重力倍率与距地高度显示、0G 顺向 `PRO` / 逆向 `RET` 速度矢量投影、3D 太空路标、燃料与三轴 RCS 推力指示，以及冷气喷射/重力切换程序化 DSP 音效。

### 操作键位

| 按键 | 重力场内（舱段 / 星球表面） | 0G 太空飘浮（舱外） |
| :--- | :--- | :--- |
| `WASD` | 沿当前重力地面移动 | 6DOF 相机空间前后左右喷气 |
| `Space` / `Ctrl`（`C`） | 跳跃（长按 `Space` 空中喷气辅助） | 上升 / 下降喷气推进 |
| `Q` / `E` | — | 逆时针 / 顺时针 360° 自由滚转 |
| `Left Shift` | 疾跑 | 强力喷气加速 |
| `鼠标右键` / `X` | — | 反向制动（快速归零相对速度） |
| `鼠标左键` / `R` | 全自动步枪射击 / 换弹 | 射击（带牛顿后坐力反冲）/ 换弹 |
| `V` / `F` / `H` | 开关 0G 惯性阻尼 / 紧急召回舱段 A / 隐藏操作提示 | 同左 |

---

## 📚 文档导航

| 文档 | 内容 |
|---|---|
| [`AGENTS.md`](AGENTS.md) | **Agent 必读**：路径约定、编译命令、无天穹烟测、SteerAgents 用法与代码约定 |
| [`Docs/Design_TempleInterior.md`](Docs/Design_TempleInterior.md) | **主线策划** · 无天穹的玩法、建筑与生成方向 |
| [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md) | **主线试玩** · 入口、操作、箱庭与自动验证 |
| [`Docs/Sanctum_Catalog.md`](Docs/Sanctum_Catalog.md) | **主线策划总表** · 箱庭/遗物/怪物元信息表与 CSV→DataTable 数据化工作流 |
| [`Docs/TempleInteriorStudy.html`](Docs/TempleInteriorStudy.html) | 房间图与局部生成概念交互推演 |
| [`Docs/Audio_SacredMusic.md`](Docs/Audio_SacredMusic.md) | 程序化神性配乐系统（`Audio/ERSacredMusicSubsystem`） |
| [`Docs/PainterlyStyle.md`](Docs/PainterlyStyle.md) | Painterly 后处理风格说明 |
| [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) | **旧案归档**：战棋 / 军事指挥 / 搜打撤 / 卡牌解谜四个局内旧案与股价系统局外旧案（含 UI 规范与源码索引） |

---

## 🛠️ 技术架构细节与 Source 目录布局

### 核心架构设计

1. **可扩展箱庭生成管线（`SanctumPlan` + `Sanctum/Architecture/`）**
   - **双随机流确定性规划**：`SanctumPlan` 先生成双路汇合的 7/9/11 室房间图并做图论可达性自检；楼层拓扑流与单室细节流（`DetailSeed`）完全解耦，保证同一种子 100% 确定性复现。
   - **注册表驱动的房型与装饰 Pass**：`FSanctumRoomRegistry` 将 10 类箱庭拆分为 `SanctumRooms_Core` / `SanctumRooms_Extended` 的 `FSanctumRoomGenerator` 注册表，并与 `SanctumRoomDecorators` 的有序装饰 Pass（斜插锥塔、废墟掩体、悬浮四面体巨构、巨幅肖像海报）解耦。新增房型只需注册一条 `FSanctumRoomGenerator` 即可自动复用外壳、2×7 侧廊局部 WFC、壁龛与全部装饰 Pass；新增全局环境机制也只需追加一个 `FRoomStageFn`。
   - **外观与碰撞/导航分离**：`FSanctumBuilder` 将同类几何体合批为 `UInstancedStaticMeshComponent`，仅行走面、阶梯、桥梁与阻挡体生成 `BlockAll` 物理与 Recast 导航，复杂神殿装饰网格保持纯外观实例化。
2. **弹幕对象池与专用碰撞通道**
   - `ASanctumGameMode` 维护 192 槽 `ASanctumProjectile` 复用池与按颜色/自发光强度键索引的共享 `UMaterialInstanceDynamic` 缓存，消除高频开火与密集弹幕的 `SpawnActor`/`Destroy` 及动态材质分配开销。
   - 敌方弹幕统一沿专用通道 `ER_TRACE_BATTLELOS` 扫掠，无人机碰撞体默认对该通道 `ECR_Ignore`（死亡残骸同步关闭 `ECC_Visibility` 阻挡），无需每帧遍历敌方列表重建忽略名单。
3. **零旧案耦合与数据驱动**
   - `Sanctum/` 已彻底清零 `#include "Legacy/` 依赖，独立承载 `ASanctumCharacter`、`ASanctumRifle`、`USanctumLoadingScreen` 与通过 `OnInteractRequested` 委托解耦的 `ASanctumDispatchActor`。
   - `FSanctumCatalog` 支持开发期热读 `Content/Sanctum/Data/DT_Sanctum*.csv` 与打包期 `UDataTable` 兜底；`Config/DefaultGame.ini` 仅保留主线与入口大厅所需烹饪目录。
4. **程序化声景与动态配乐**
   - `USanctumAudioSubsystem` 开局在内存中按 D Dorian 调性预合成 18 种 16-bit PCM 音效（枪械、命中、钥匙圣钟、立方体蓄能/发弹/碎裂、光圈预警/引爆、无人机预警/开火/击毁、遗物与通关和弦），通过 `USoundWaveProcedural` 播放 2D/空间音效并在无声/无头环境下自动静默；`UERSacredMusicSubsystem` 的 `Sanctum` 情景根据试炼、交战与终门状态实时插值混音。
5. **自动化无头烟测**
   - `Sanctum/Tests/SanctumSmoke.cpp` 负责两级回归：10,000 组纯数据规划校验 + 100 层真实世界碰撞/Recast 跨层导航与钥匙校验（`-Samples 100`），以及模拟移动、拾取钥匙、射击击破、选遗物与通关的输入闭环验证（`-InputTest`）。

| 模块 | 技术方案 | 优势说明 |
|---|---|---|
| **游戏引擎** | Unreal Engine 5.9 | 现代渲染管线、Lumen 动态全局光照、Substrate 材质系统 |
| **无天穹生成** | `SanctumPlan` + `FSanctumRoomRegistry` + 局部 WFC | 运行时模块化拼接封闭楼层，支持种子复现、房型注册扩展与独立装饰 Pass |
| **第一人称战斗** | `ASanctumCharacter` / `ASanctumRifle` / 对象池弹丸 | 零旧案依赖的独立 FPS 栈，结合 `ER_TRACE_BATTLELOS` 高效弹幕扫掠 |
| **自定义重力与 6DOF** | `UOrbitalGravitySubsystem` + `UOrbitalMovementComponent` + 四元数视角 | 支持盒体/球面点源/离心环重力场、无锁 360° 太空喷气飘浮与 Cube-Sphere 微型星球 |
| **HUD 与界面基础** | `ASanctumHUD` + `USanctumLoadingScreen` + 公共 UMG / Slate 图元 | 实时地图、钥匙/目标与结算，通用图元与弹簧动效沉淀于 `UI/` |
| **视听表现** | `USanctumAudioSubsystem` + `UERSacredMusicSubsystem` + Painterly 后处理 | 100% 原创程序化 DSP 音效与配乐，可控冷峻建筑画风 |

### Source 目录布局

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 一律使用模块相对路径（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Sanctum/` | **当前唯一主线（无天穹）**：楼层规划（`SanctumPlan`）、可扩展建筑管线（`Architecture/`：`SanctumBuilder`、`SanctumRoomRegistry`、`SanctumRooms_Core`、`SanctumRooms_Extended`、`SanctumRoomDecorators`、`SanctumStageBuilder`）、数据总表（`SanctumCatalog`）、独立角色与步枪（`SanctumCharacter`、`SanctumRifle`）、弹幕无人机与对象池弹丸（`SanctumEnemy`）、程序化音效（`SanctumAudio`）、独立过渡加载屏（`SanctumLoadingScreen`）、大厅接驳台与电影画幅出击面板（`SanctumDispatchActor`、`SanctumDispatchPanel`）、局内循环/HUD（`SanctumGameMode`、`ASanctumHUD`）与无头烟测（`Tests/SanctumSmoke.cpp`） |
| `Orbital/` | **轨道失重实验 Demo（`Lvl_Orbital`）**：通用重力场与采样服务（`OrbitalGravityZone`、`OrbitalGravitySubsystem`）、6DOF 零重力移动与四元数第一人称控制（`OrbitalMovementComponent`、`OrbitalPlayerController`、`OrbitalCharacter`）、太空景观/断裂站段/Cube-Sphere 微型星球与目标核心（`OrbitalSceneBuilder`）、程序化喷气与重力音效（`OrbitalAudio`）、HUD 遥测与路标（`OrbitalHUD`）、入口与烟测状态机（`OrbitalGameMode`） |
| `Core/` | 日志分类 `ERLog`、调试开关 `ERDebug`、资产目录 `ERAssetCatalog`、碰撞通道 `ERCollisionChannels` |
| `Audio/` | 程序化神性配乐子系统 `ERSacredMusicSubsystem` |
| `Rendering/` | Painterly 后处理子系统 `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather` |
| `UI/` | 公共基础界面层（`Common/`、`Primitives/`、`Motion/`） |
| `Legacy/` | 历史旧案统一归档（`Battle/`、`Run/`、`WFC/`、`Campaign/`、`Legion/`、`Experimental/`、`DroneSystem/`、`RelicDeck/`、`Stock/`、`Hall/`、`Spine/`、`Atrium/`、`Motorcycle/`、`ThirdPerson/`、`UI/`） |

---

## 无天穹美术与空间验收

- **封闭空间。** 走廊、主厅和上层回廊都应具备完整外壳，门洞、深井和灯室保持明确的内外边界。
- **建筑尺度。** 从低拱廊进入挑高主厅时能辨认远处地标，沿楼梯、侧龛与连桥探索后能回望入口。
- **光照与细节。** 用墙后灯室、反射槽和近地刻线指路。坐台、植被与壁龛提供近身参照，黑白混凝土维持整体明度关系。
- **走法差异。** 用多个种子检查分支、捷径和回访是否真的改变路线，并验证各层通路、印记与终门。

---

## 🛠️ 跨设备 Clone 与环境补齐说明

1. **Git LFS 拉取**：本项目资产（包括无天穹主线战斗依赖的三套 Fab 资产：`Content/Fab/Drone_Concept`、`Content/Fab/Sci_Fi_Drone` 与已配好 `M_Rifle1_PBR` 4K 材质的 `Content/Fab/FPS_Guns_4K_-_Rifle_1`）均由 Git LFS 管理，克隆前请先安装 `git-lfs`，拉取后执行：
   ```powershell
   git lfs install
   git lfs pull
   ```
   （若后续重新从 Fab 导入覆盖了 `Rifle_1`，可运行 `Scripts/Sanctum/fix_rifle1_materials.py` 一键重连 4K PBR 贴图与法线属性。）
2. **外部插件 `SteerAgents`**：
   - `EbbingRainbow.uproject` 启用了独立仓库插件 `SteerAgents`（通过目录联接 `Plugins/SteerAgents -> <SteerAgents 仓库>` 挂载，未随本仓提交）。
   - 新设备克隆后，可先克隆 `SteerAgents`（到工程根目录 `SteerAgents/` 或父目录同级），再运行一键交接脚本自动检查并完成环境变量、`Plugins/SteerAgents` 联接、`EditorSettings.ini` 与 Python 客户端配置：
     ```powershell
     powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
     ```
   - 不需要编辑器自动化工具时，也可在 `EbbingRainbow.uproject` 中临时将其设为 `"Enabled": false`。
3. **第三方插件 `SpinePlugin`**：源码与所需资产已随仓库提交于 `Plugins/SpinePlugin/`，新设备直接用 UE 5.9 编译即可。
4. **旧案大厅资产说明**：`Lvl_Hall`（旧案入口大厅）所使用的 `Sci-fi Interior 20` 8K 贴图未入库（需从 Fab 补齐），不影响主线「无天穹」运行。

> 路径约定、构建命令、SteerAgents 操作方式与全部已知坑见 [`AGENTS.md`](AGENTS.md)。

---

## 📄 许可与合规

- 配乐与声景为 100% 原创程序化 DSP 合成（包含 `/Game/Audio/Music/` 神性配乐与 `/Game/Audio/Recycle/` 声景），零第三方版权、零 AI 生成，无需 Steam AI 内容披露，溯源见 [`Content/Audio/Music/PROVENANCE.md`](Content/Audio/Music/PROVENANCE.md)。
