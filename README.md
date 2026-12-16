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
> - 在 UE 5.9 编辑器中打开 `/Game/Battle/Maps/Lvl_Hall`（备战大厅），第一人称漫游至接驳台按 `E` 呼出 `2.39:1` 出击面板点击「出发」；或直接打开 `/Game/Battle/Maps/Lvl_Sanctum` 点击 Play（也可运行 [`Scripts/Sanctum/play_sanctum.ps1`](Scripts/Sanctum/play_sanctum.ps1)）。  
> - 固定种子 `10` 可在一局圣殿中同时体验双渠水钟厅、石碑档案馆与回声剧场；命令行支持 `/Game/Battle/Maps/Lvl_Sanctum?SanctumSeed=10`。  
> - 详尽键位、规则与无头验证命令见 [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md)。

### 第一层 · 封闭圣殿箱庭（`Lvl_Sanctum`，`Sanctum/`）

玩家置身于一座看不到天空的巨型清水混凝土神殿，在双路汇合的 **7、9 或 11 间随机箱庭**中探索与交战：

- **第一人称机动与枪械循环**：装备全自动步枪（`Rifle_1`，30 发弹匣、后坐力反馈、`R` 手动或空匣自动换弹、`Shift` 疾跑与动态 FOV 拉升），在 10 类结构迥异的立体箱庭中穿行。
- **自主巡逻无人机群**：每间战斗箱庭配置 **4～6 架**（终门 6 架、中空圣殿/倒塔厅 5 架、其余战斗室 4 架）自主漫游、视线索敌的无人机（敏捷游隼型 `drone_concept` 与重型哨卫型 `scifi_drone`），具备蓄能前摇与可走位躲避的**非追踪弹幕**，击毁后触发物理坠落与翻滚残骸。
- **钥匙试炼与共鸣压力**：每个试炼、印记与终门房间内生成悬浮的金色立方体「钥匙」。靠近按 `E` 取走钥匙即可激活试炼（每次开战会抬升全局共鸣压力 `Pressure`，增强后续遭遇强度；驻足看建筑、选遗物或折返不加压），刷出环绕飞行的金色立方体试炼敌人并发射弹幕与地面共鸣光圈。
- **物理黑白藏品立方体（`ASanctumRelicDrop`）**：击破试炼最后一个金色核心后，在击败位置掉落一颗**带碰撞与物理模拟、呈柔和黑白渐变呼吸光效的立方体**。靠近按 `E` 即可打开三选一藏品 HUD，叠加步枪伤害（`Power`）、射速与换弹速率（`Haste`）或生命上限与回复（`Vitality`）。
- **双路印记与隐藏藏室**：两条支路各有一枚印记，拿到任意一枚即可开启终门；折返拿下第二枚可多一次遗物构筑。部分倒塔厅上层高廊藏有隐藏藏室，靠近遗物按 `E` 可直接拾取额外强化；银树花园每局提供一次全额回血。

### 第二层 · 异星山谷（`Lvl_NatureLevel`，`NatureGameMode`）

穿越终门后自动携带剩余生命、生命上限与全部遗物进入第二层，随机抽取**白昼或黄昏**天气以及相隔至少 50 米的出生点与轨道传送门：

- 无人机会在周围空地分批增援，HUD 顶部实时指示传送门方位与距离，按住 `Tab` 查看雷达态势。
- **击毁第 4 与第 8 架无人机**时，在最后击毁的无人机位置掉落**物理黑白渐变藏品立方体**（靠近按 `E` 打开三选一 HUD）。
- 击毁全部 8 架无人机后传送门充能变为青色，靠近按 `E` 升空前往第三层。

### 第三层 · 轨道失重区（`Lvl_Orbital`，`Orbital/`）

基于独立 FPS 基础设施拓展的**多向人工重力 ＋ 6DOF 零重力太空飘浮**终局关卡，亦可单独打开 `/Game/Battle/Maps/Lvl_Orbital` 或运行 `Scripts/Orbital/play_orbital.ps1` 自由探索：

- **多向人工重力与 6DOF 零重力移动**：
  - `UOrbitalGravitySubsystem` + `AOrbitalGravityZone` 统一支持 `DirectionalBox`（任意 3D 朝向舱段重力，含 `1.25G ↓`、`90° 侧壁 →`、`180° 倒悬 ↑`）、`SphericalPoint`（Cube-Sphere 程序化可降落微型星球重力井，带高度衰减与大气辉光）及 `CentrifugalRing`（径向离心重力）。
  - 离舱进入 0G 太空后切换为自定义 `MOVE_Custom (ZeroG)` 全四元数无万向节锁控制，支持三轴喷气推进、360° 滚转、惯性阻尼开关、反向制动与开火牛顿反冲。
- **终局目标**：沿琥珀色太空路标追击并摧毁全部 **9 个信标核心**（`AOrbitalTargetCore`），连战模式下自动结算并返回大厅 `Lvl_Hall`。

| 按键 | 第一/二层（圣殿 / 山谷） | 第三层（轨道重力场内） | 第三层（0G 太空飘浮） |
| :--- | :--- | :--- | :--- |
| `WASD` | 地面移动 | 沿当前重力地面移动 | 6DOF 相机空间前后左右喷气 |
| `Space` / `Ctrl`（`C`） | 跳跃 / — | 跳跃（长按空中喷气辅助） | 上升 / 下降喷气推进 |
| `Q` / `E` | — / 交互（钥匙、掉落藏品立方体、藏室、银树、传送门） | — | 逆时针 / 顺时针 360° 滚转 |
| `Left Shift` | 疾跑（带 FOV 拉升） | 疾跑 | 强力喷气加速 |
| `鼠标左键` / `R` | 全自动步枪射击 / 换弹 | 同左 | 射击（带牛顿反冲）/ 换弹 |
| `鼠标右键` / `X` | — | — | 反向制动（快速归零相对速度） |
| `V` / `F` / `H` | — / — / 地图或失败界面回大厅 | 开关 0G 阻尼 / 召回主舱 / 隐藏提示 | 同左 |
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

### 核心架构特点

1. **可扩展箱庭生成管线（`SanctumPlan` + `Sanctum/Architecture/`）**
   - **双随机流确定性规划**：`SanctumPlan` 生成双路汇合的 7/9/11 室房间图并做图论可达性校验；楼层拓扑流与单室细节流（`DetailSeed`）解耦，保证同一种子 100% 确定性复现。
   - **注册表驱动的房型与装饰 Pass**：`FSanctumRoomRegistry` 将 10 类箱庭拆分为 `SanctumRooms_Core` / `SanctumRooms_Extended` 的 `FSanctumRoomGenerator` 注册表，并与 `SanctumRoomDecorators` 的有序装饰 Pass（斜插锥塔、废墟掩体、悬浮四面体巨构、巨幅肖像海报）解耦；外观由 `UInstancedStaticMeshComponent` 合批，行走面/阶梯/墙体与装饰细节碰撞分离。
2. **零 `Legacy/` 耦合的独立 FPS 与对象池战斗栈**
   - `ASanctumCharacter`、`ASanctumRifle`、`ASanctumRelicDrop`、`USanctumLoadingScreen` 与通过 `OnInteractRequested` 委托解耦的 `ASanctumDispatchActor` 完全独立于 `Legacy/`。
   - `ASanctumGameMode` 维护 192 槽 `ASanctumProjectile` 复用池与共享 `UMaterialInstanceDynamic` 缓存；敌方弹幕统一沿 `ER_TRACE_BATTLELOS` 扫掠，无人机残骸与掉落藏品立方体不阻挡枪线与敌弹视线。
3. **数据驱动与跨关继承**
   - `FSanctumCatalog` 开发期热读 [`Content/Sanctum/Data/DT_Sanctum*.csv`](Content/Sanctum/Data/)，打包期回退 `UDataTable`；`FRun` 通过关卡 Travel 参数在 `Lvl_Sanctum` → `Lvl_NatureLevel` → `Lvl_Orbital` 间传递生命与遗物构筑。
4. **100% 原创程序化声景与配乐**
   - `USanctumAudioSubsystem` 与 `UOrbitalAudioSubsystem` 在内存中实时合成 16-bit PCM DSP 战斗、交互与冷气喷射音效；`UERSacredMusicSubsystem` 实时驱动 D Dorian 神性配乐混音，无声或 `-nullrhi` 环境下自动静默。
5. **多层级无头自动化烟测**
   - `Sanctum/Tests/SanctumSmoke.cpp`（10,000 组规划校验 + 100 层碰撞/Recast 导航校验 + 输入闭环）、`Sanctum/Tests/CampaignSmoke.cpp`（山谷到轨道连战回大厅闭环）、`Orbital/` 烟测（[`Scripts/Orbital/orbital_smoke.ps1`](Scripts/Orbital/orbital_smoke.ps1) 与 [`Scripts/Orbital/view_smoke.ps1`](Scripts/Orbital/view_smoke.ps1)）。

### Source 目录布局

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 一律使用模块相对路径（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Sanctum/` | **肉鸽 FPS 主线（第一、二层与通用战斗框架）**：楼层规划（`SanctumPlan`）、建筑管线（`Architecture/`）、数据总表（`SanctumCatalog`）、角色与步枪（`SanctumCharacter`、`SanctumRifle`）、弹幕无人机与对象池弹丸（`SanctumEnemy`）、物理黑白渐变藏品掉落（`SanctumRelicDrop`）、程序化音效（`SanctumAudio`）、过渡加载屏（`SanctumLoadingScreen`）、大厅接驳台（`SanctumDispatchActor`、`SanctumDispatchPanel`）、圣殿/山谷局内循环与 HUD（`SanctumGameMode`、`NatureGameMode`、`ASanctumHUD`）、烟测（`Tests/SanctumSmoke.cpp`、`Tests/CampaignSmoke.cpp`） |
| `Orbital/` | **第三层 · 轨道失重区（`Lvl_Orbital`）**：通用重力场与采样服务（`OrbitalGravityZone`、`OrbitalGravitySubsystem`）、6DOF 零重力移动与四元数第一人称控制（`OrbitalMovementComponent`、`OrbitalPlayerController`、`OrbitalCharacter`）、太空景观/断裂站段/Cube-Sphere 微型星球与信标核心（`OrbitalSceneBuilder`）、程序化喷气音效（`OrbitalAudio`）、HUD 遥测与路标（`OrbitalHUD`）、入口与烟测状态机（`OrbitalGameMode`） |
| `Core/` | 日志分类 `ERLog`、调试开关 `ERDebug`、资产目录 `ERAssetCatalog`、碰撞通道 `ERCollisionChannels` |
| `Audio/` | 程序化神性配乐子系统 `ERSacredMusicSubsystem` |
| `Rendering/` | Painterly 后处理子系统 `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather` |
| `UI/` | 公共基础界面层（`Common/`、`Primitives/`、`Motion/`） |
| `Legacy/` | 早期玩法原型归档（`Battle/`、`Run/`、`WFC/`、`Campaign/`、`Legion/`、`Experimental/`、`DroneSystem/`、`RelicDeck/`、`Stock/`、`Hall/`、`Spine/`、`Atrium/`、`Motorcycle/`、`ThirdPerson/`、`UI/`） |

---

## 空间与美术验收基准（*Blackshard* 方向）

- **严格封闭室内**：走廊、主厅和上层回廊具备完整外壳，门洞、深井和灯室保持明确的内外边界，所有合法站位均不可见天空或虚空漏缝。
- **巨构尺度与回望**：从低拱廊进入挑高主厅时能一眼辨认远方地标，沿楼梯、侧龛与连桥探索后能回望来时入口。
- **黑白材质与克制光效**：清水混凝土、玄武岩/墨黑深槽与金属嵌条建立明度秩序，仅用墙后灯室、反射槽、地板嵌线与少量冷青/暖金微光指引路线与交互。
- **差异化构筑与走法**：多局种子应切实改变分支、捷径、藏室与室内楼梯桥位；每轮遗物叠加能显著改变交战节奏。

---

## 跨设备 Clone 与环境配置

1. **Git LFS 拉取**：项目资产（包含战斗依赖的 Fab 资产：`Content/Fab/Drone_Concept`、`Content/Fab/Sci_Fi_Drone` 与配好 `M_Rifle1_PBR` 4K 材质的 `Content/Fab/FPS_Guns_4K_-_Rifle_1`）由 Git LFS 管理，克隆后执行：
   ```powershell
   git lfs install
   git lfs pull
   ```
   （若后续重新导入覆盖了 `Rifle_1`，可运行 [`Scripts/Sanctum/fix_rifle1_materials.py`](Scripts/Sanctum/fix_rifle1_materials.py) 重连 4K PBR 贴图与法线属性。）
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
