# 旧案归档：历史玩法原型、局外系统与参考规范

> **状态说明**：本项目早期围绕多类玩法做过原型探索，现已正式确立为**UE 5.9 太空 FPS + RPG 游戏《虹不我与》**（玩法参考《元气骑士》《雨中冒险 2》《星际拓荒》，核心模块为 `Campaign/` + `Sanctum/` + `Orbital/`，当前核心关卡为 `Lvl_Cosmos`，`Lvl_Hall`、`Lvl_Woodland`、`Lvl_Sanctum` 为场景测试关卡），详见根目录 [`README.md`](../../README.md) 与第一层设计案 [`Design_TempleInterior.md`](../Sanctum/Temple_Interior.md)。
>
> 本文统一归档 **4 个局内玩法旧案**、**1 个局外资源旧案** 及其共用大厅、UI 美学规范与工程运维备忘。全部旧案 C++ 源码已迁入 `Source/EbbingRainbow/Legacy/`，仅作技术复用与历史对照参考，**不再继续迭代**。

---

## 一、四个局内玩法旧案

### 1. 战棋旧案（3D WFC 程序化战场 + 10 层 DAG 航线图 + 4v4 回合制卡牌战棋）

- **入口与关卡**：`Lvl_Route`、`Lvl_ConcreteArena`、`Lvl_NatureArena`
- **废案成果与现状**：
  - 已跑通 10 层种子化 DAG 航线图（经过 1000 种子结构校验，每条通路至少 5 场战斗）、4v4 先攻队列 + AP 手牌构筑 + 物理布娃娃回合制战棋完整闭环（`Lvl_Hall` → `Lvl_Route` → 战斗 → 结算回流）。
  - 完成了三类程序化竞技场布局：体素几何母题、Blackshard 挑空中庭与环形回廊、自然岛，以及后期的**「清水混凝土神殿」WFC 场景实验**（`TemplePlan` / `TempleGenerator` / `TempleVista` 与桥体/银树资产——为后续圣殿箱庭积累了核心建筑语言、混凝土/金属嵌条材质与空间验证经验）。
  - 原回合制战棋与航线图已整体归档，仅保留 WFC 求解器与神殿建筑实验作为技术参考。
- **归档源码**：`Source/EbbingRainbow/Legacy/Battle/`、`Legacy/Run/`、`Legacy/WFC/`、`Legacy/Atrium/`、`Legacy/UI/Battle/`、`Legacy/UI/Route/`
- **详案文档**：[`Deprecated_WFC_Roguelike_Tactics.md`](Deprecated_WFC_Roguelike_Tactics.md) · [`Gameplay_WFC_Temple.md`](Gameplay_WFC_Temple.md)

### 2. 军事指挥旧案（银河委托战役 + 开放世界局部随机战区 + 大兵团即时战术）

- **入口与关卡**：`Lvl_Hall` 靠近指挥控制台按 `E` 接入「虹膜指挥终端」 → 出击进入 `Lvl_Legion`
- **废案成果与现状**：
  - 已实现跨关卡战役子系统 `UGalacticCampaignSubsystem`（泰拉帝国 / 边缘自治领 / 自由叛军三大阵营、6 星区归属、双槽轮换 `.sav` 原生存档 `ER_GalacticCampaign_{A,B}.sav`）。
  - 在 `Lvl_Legion` 落地了 8 个候选局部随机战区、任意交战轴向旋转（`FLegionOrientedBand` + `GetBattleBasis`）、基于委托倾向与星区烈度的评分抽选，以及 6 套动态气象光照预设（`Environment/LegionWeather`）。
  - 完成了 2D 坡度寻路、黄金角散阵、等高线战略地图，并完成核心性能优化：废除逐兵物理命中胶囊，统一走 `LegionHitScan::SegmentVsSoldierCapsule` 纯数学弹道命中与 `TraceBulletOcclusion` 遮挡检测，192 兵/方俯瞰最坏样本下游戏逻辑耗时压至 ~1.8 ms。
  - 包含可由 `EbbingRainbow.Build.cs` 中 `bEnableExperimentalAI`（`ER_WITH_AI_COMMAND`）一键剥离的实验性 AI 战术指挥代理（Function Calling 驱动军团指令）。
- **归档源码**：`Source/EbbingRainbow/Legacy/Campaign/`、`Legacy/Legion/`、`Legacy/Experimental/`、`Legacy/UI/Campaign/`
- **详案文档**：[`Gameplay_Legion.md`](Gameplay_Legion.md) · [`LegionSourceArchitecture.md`](LegionSourceArchitecture.md) · [`Design_LegionVFXUpgrade.md`](Design_LegionVFXUpgrade.md) · [`Experimental_AITacticalCommand.md`](Experimental_AITacticalCommand.md)

### 3. 搜打撤旧案（无人机物理吊运回收 + 暗夜潜行寻门 + 局外双轨成长）

- **入口与关卡**：`Lvl_Hall` 第一人称漫游按 `R` 出击进入 `Lvl_Recycle`（大厅靠近终端机台按 `E` 打开四合一「虹膜终端」）
- **废案成果与现状**：
  - **物资体系（14 种 × 4 梯队，估值 `15–600`）**：以 `RecycleTypes.cpp`（`ERecycleJunkCatalog`）作为统一目录，接入极重 / 极脆 / 微光与低频辐射词条、碰撞完整度指数折损与分区权重（后 7 类暂用既有资产包灰盒母件）。
  - **物理吊运与暗夜潜行**：Chaos 绞盘定长绳索物理摆动、声波脉冲扫描 `Q`（惊动敌机）、战术手电 `F` 暴露机制（含暗红潜行微光档不触发暴露）、蹲伏压低身形躲避侦察机探照灯与拦截机激光锁定、击毁敌机反馈、回撤离门按 `E` 触发 10 秒坚守撤离，并配套 22 条原创程序化暗夜声景与工业嗡鸣。
  - **局外双轨成长与大厅闭环**：落地 `URecycleUpgradeSubsystem`（`ER_RecycleUpgrades.sav`）与公款/私房钱双轨扣费（4 条升级树数值与机制全链路接入，含单兵夜战装备、无人机编队扩容与稳态绞盘、脉冲测向与信用杠杆）；大厅实装 `UERIrisTerminalPanel` 四合一全屏终端（装备改装 / 无人机编队 / 回收图鉴 / 虹膜股市）、`AHallIrisTerminalActor` 3D 机台入口，以及跨关卡实体物资堆放与制氧/发电消耗闭环（每次出击消耗 0.8 天氧/电）。
  - **场景地编与 POI 灰盒**：PCG 编辑期烘焙约 1.2 万棵冷杉林地；落地 `ARecyclePoiActor` 确定性生成 4 处 POI 灰盒（2 座旧林区观测木屋、1 座 07 号混凝土掩体、1 处坠毁残骸带），配间歇闪烁应急灯/电火花点光，并用墙体/屋顶接入 `WorldStatic` 视线遮挡卡断敌机锁定。
  - **封存未实施项**：远圈黑曜石碑林与 5 处传送门石环遗迹/旧电线杆引导线、POI 分区刷货权重、动态渐隐 HUD 与准星档案浮标、心跳暗角、便携声波诱饵实体投掷、`07 号黑匣子` 精调与长期经济平衡。
- **归档源码**：`Source/EbbingRainbow/Legacy/DroneSystem/`、`Legacy/UI/Recycle/`
- **详案文档**：[`Gameplay_Recycle.md`](Gameplay_Recycle.md) · [`Design_Recycle_BlackBox07.md`](Design_Recycle_BlackBox07.md)

### 4. 卡牌解谜旧案（大厅密室 9×9 围棋科技考古解谜）

- **入口与交互**：`Lvl_Hall` 靠近实木棋盘按 `E` 推镜入座（或大厅漫游按 `L` 呼出纯 2D「9×9 棋盘校验台」）
- **废案成果与现状**：
  - 落地 3D 纯木 9×9 棋盘（`ARelicGoBoardActor`）+ 外围与盘内实体爆裂命柱（`ARelicPillarActor`，1 根命柱 = 1 HP，提子击碎时触发飞片与冲击环）。
  - 实装 12 种 100% 确定性失落协议（`R-01 ~ R-12`，16 张牌库，零随机效果，全部与双方存活命柱数确定性联动），共 3 具黑匣校验体。
  - 支持未归类/落子/围杀/干涉猜想标注、自定义命名与多行备注、本回合左栏复盘与出牌前全息虚影对比（`M_Voxel_Glass`），以及每场 1 次单步实验回溯。
  - **封存边界**：未接入跨局经济（股价、战役或回收库存）且笔记仅在进程内保留。
- **归档源码**：`Source/EbbingRainbow/Legacy/RelicDeck/`、`Legacy/UI/RelicDeck/`
- **详案文档**：[`Gameplay_RelicDeck.md`](Gameplay_RelicDeck.md)

---

## 二、一个局外资源旧案

### 5. 股价系统旧案（虹膜基金会挽救/做空计划与银河证券实时终端）

- **入口与交互**：在 `Lvl_Hall` 或 `Lvl_Recycle` 按 `Tab` 随时呼出/关闭，或在大厅通过「虹膜终端」股市页签托管打开。
- **废案世界观设定**：
  - **一句话钩子**：用最庄严神圣的冷峻神殿和圣咏，一本正经地救市、做空自家公司、故意把活儿演砸，甚至卷款跳槽改写游戏标题。
  - 玩家以仅剩 **1.00 亿** 市值的「虹膜基金会」总裁身份承接回收/军事外包业务，并与三大星区巨头同台竞价：
    - 银河共享单车集团（初始市值 **2.00 万亿** · 自由领）
    - 帝国核武器美容公司（初始市值 **1.80 万亿** · 泰拉帝国）
    - **虹膜基金会**（初始市值 **1.00 亿** · 玩家所属，口号：「我们面向全银河提供军事指挥服务」）
- **废案成果与现状**：
  - 已实现 `UStockMarketSubsystem` 与 `ER_StockMarket.sav` 持久化，支持公账（`Coins`）与个人私房钱（`PrivateFunds`）双轨钱包。
  - 实装三家企业实时竞价排行总览、行内迷你走势图（`UERStockSparklineWidget`）、交互式多周期个股 K 线详情（`1分` / `15分` / `日线`、`5/10/20 日`均线、可视极值、十字光标联动与滚轮缩放、五档实时盘口与逐笔成交明细），K 线完全由纯 C++ Slate GPU 矢量绘制（`UERStockChartWidget`）。
  - 回收业务已完整接入股市：实际营收 vs 市场预期差、货损事故、撤离方式与击毁敌机数直接写入财报事件与 K 线，支持 2 倍以上信用杠杆做多/做空与稽查风险（`AuditSuspicion`）。
  - **封存边界**：军事指挥（`Legion/`）与围棋解谜（`RelicDeck/`）未接入股价基本面；跨阵营跳槽改写主菜单标题与徽标的 Meta 演出未实施。
- **归档源码**：`Source/EbbingRainbow/Legacy/Stock/`、`Legacy/UI/Stock/`
- **详案文档**：[`Gameplay_StockMarket.md`](Gameplay_StockMarket.md)

---

## 三、共用基础设施、UI 规范与旧案运维备忘

### 共用大厅与早期归档目录

| 目录 | 说明 |
| :--- | :--- |
| `Source/EbbingRainbow/Legacy/Hall/` & `Legacy/UI/Hall/` | 第一人称备战大厅 `Lvl_Hall`（`HallGameMode`、`HallFirstPersonCharacter`、实体堆放、加工机与各类 3D 终端入口）。注：FPS 主线已由独立的 `ASanctumCharacter` / `ASanctumGameMode` 承接，保持零 `Legacy/` 代码依赖。 |
| `Source/EbbingRainbow/Legacy/Motorcycle/`、`ThirdPerson/`、`Spine/` | 更早期的第三人称模板、摩托载具与 Spine 角色试验代码。 |
| [`Roadmap.md`](Roadmap.md) | 军事指挥/多玩法时期留存的历史规划文档。 |

> **大厅 `Sci-fi Interior 20` 8K 贴图说明**：`Lvl_Hall` 使用的壳体模型 `Content/Fab/Sci-fi_Interior_20/Sci_fi_interior_20.uasset` 及 12 个材质球在仓库内，其配套 45 张 8K 贴图（约 1.64 GB）未入库；如需恢复大厅完整贴图质感，可从 Fab 下载 `Sci-fi Interior 20` 放回 `Content/Fab/Sci-fi_Interior_20/`（不影响主线战斗关卡运行）。

---

### 旧案 UI 美学与动效规范（Arknights × Control: Resonant）

以下规范沉淀自大厅、航线图、军团与回收终端时期，供后续界面复用或参考：

1. **分层设计铁律**：
   - **3D 环境直挂 HUD**：高对比石膏白粗体汉字（`#FCFCFA`）+ 黑色错位立体阴影（`1.5×2` 至 `5×7 px`，透明度 `0.80–0.90`），取消白底卡片与暗色矩形盒（`ERUI::ApplyResonantText`、`UERActionButton::SetResonantHudStyle`、`ALegionHUD::DrawResonantText`）。
   - **全屏功能终端与面板**：「白底墨字彩条」+ 哑光黑曜石底幕 + 左侧 3–4px 三段虹彩光谱条 + 45° 切角 + 四角对准刻度（`ERUI::MakeBoneCard` / `ERUI::StyleBoneFrame`）。
   - **禁止中英文同时出现**：同一控件内只允许中文，不配英文副标或 `中文 // ENGLISH` 双语，仅保留阿拉伯数字、键位标识与第三方专名。
2. **色彩体系（`DA_ERUITheme`）**：90%+ 为哑光黑曜石（`InkPanel` / `ObsidianElevated`）、纯墨（`PureInk`）与四阶石膏白（`Bone` / `Secondary` / `Tertiary` / `Ghost`），仅以折射暖金（`Accent`）、冷青（`AllyMark`）、控制朱红（`EnemyMark`）及三段虹彩窄条点睛。
3. **复合双字体**：`/Game/UI/Fonts/F_ERUI_Composite` 自动分流 **Linux Biolinum Bold**（英文/数字）与 **Noto Sans SC**（中文），禁止裸绑单一 `UFontFace`。
4. **C++ Slate 图元与动效引擎**：公共层位于 `Source/EbbingRainbow/UI/Primitives/ERTechPrimitives.*`（`UERTechFrame`、`UERTechDivider`、`UERPrismBar`、`UERCornerReticle`）与 `Source/EbbingRainbow/UI/Motion/ERUIMotion.h`（非线性缓动、120Hz 阻尼弹簧、`FERRevealTrack`、`FERCipherReveal`）。
5. **UI 资产重建脚本**：[`Scripts/UI/upgrade_ui_arknights.py`](../../Scripts/UI/upgrade_ui_arknights.py) 可幂等重建字体、`DA_ERUITheme` 与 19 个旧案 WBP 蓝图（运行会重置树结构，手调后勿盲跑）。
6. **世界空间战场标记规则**（见 [`Design_LegionVFXUpgrade.md`](Design_LegionVFXUpgrade.md)）：同屏只允许一个呼吸元素；线宽固定 `1.5 / 2.5 / 4 px`（屏幕空间 `fwidth()`）；颜色语义固定（冷青我方 / 朱红敌方 / 暖金焦点 / 骨白命令）；敌军标记须有情报来源才绘制。

---

### 旧案玩法管线与无头烟测备忘

以下为旧案开发期沉淀的专属管线与烟测命令（已不作为主线日常回归要求）：

- **回收原型（`Lvl_Recycle` / `Lvl_Hall`）**：
  - PCG 林地编辑期烘焙（`PCG_RecycleForest` 约 1.2 万棵 Fir ISM，仅挡 Pawn）：`python -m steeragents py Scripts/Recycle/recycle_make_forest_pcg.py` → 异步生成后跑 `Scripts/Recycle/recycle_forest_finalize.py`。勿缩放 `PCGVolume`、用 `PERLIN2D` 替代 `FRACTIONAL_BROWNIAN2D`、`mesh_selector_parameters` 需取出修改、逐个 `remove_node`。
- **军团战场（`Lvl_Legion`）**：
  - 动画与挂枪：`MM_*` 为 additive 叠加层不可直接用 `AnimationSingleNode` 播放；交战用 `MF_Pistol_Idle_ADS`，`SM_Pistol` 恒等变换挂 `hand_r`。
  - 纯数学命中：`FLegionSoldier::HitProxy` 恒空，统一走 `LegionHitScan::SegmentVsSoldierCapsule` + `GetAliveSoldierBounds()`；遮挡走 `TraceBulletOcclusion`（勿用 `ECC_WorldStatic`）；禁止 XY 瞬移式 tether 夹取贴地。
  - 部署与性能：`ULegionDeployScreen` 仅统计相机 ~80m 可见泡稳定性，门控在 `ALegionGameMode::bBattleStarted`；性能标尺 `-LegionPerf` / `-LegionForceSkeletal` 见 [`LegionSourceArchitecture.md`](LegionSourceArchitecture.md)。
- **早期航线图与战棋（`Lvl_Route` / `Lvl_ConcreteArena`）**：
  - 航线图布局唯一来源 `Legacy/Run/RouteLayout.h`，3D 对齐读 `ARouteHUD::GetMapLayout`；仅当前所在节点发光，连线只用细实线，不放零星粒子。
  - 战棋查 `UBattleContext`（禁 `TActorIterator<ABattleUnit>`），LOS 走 `ER_TRACE_BATTLELOS`，随机走 `FBattleRandomStream`（禁 `FMath::Rand`）；`WFCKitTileTable.h` 由 [`Scripts/Archive/gen_tile_table.py`](../../Scripts/Archive/gen_tile_table.py) 生成。
- **旧案无头逻辑烟测命令**（在工程根目录执行，`$UE = $env:UE_ROOT`）：

```powershell
$Editor = "$UE\Engine\Binaries\Win64\UnrealEditor.exe"
$Proj   = (Resolve-Path .).Path
$LogDir = "$Proj\Saved\Logs"

# 1) 大厅资源循环（自退出）
Start-Process -FilePath $Editor -ArgumentList @(
    "`"$Proj\EbbingRainbow.uproject`"", "`"/Game/Battle/Maps/Lvl_Hall`"",
    "-game", "-nullrhi", "-nosound", "-unattended", "-HallLoopSmoke", "-abslog=`"$LogDir\HallLoopSmoke.log`""
) -Wait -PassThru

# 2) 围棋协议解谜（自退出，检索 [RelicDeckSmoke] PASS）
Start-Process -FilePath $Editor -ArgumentList @(
    "`"$Proj\EbbingRainbow.uproject`"", "`"/Game/Battle/Maps/Lvl_Hall`"",
    "-game", "-nullrhi", "-nosound", "-unattended", "-RelicDeckSmoke", "-abslog=`"$LogDir\RelicDeckSmoke.log`""
) -Wait -PassThru

# 3) 回收搜打撤（结算返大厅后常驻，需设超时按 Id 停止）
$p = Start-Process -FilePath $Editor -ArgumentList @(
    "`"$Proj\EbbingRainbow.uproject`"", "`"/Game/Battle/Maps/Lvl_Recycle`"",
    "-game", "-nullrhi", "-nosound", "-unattended", "-RecycleSmoke", "-abslog=`"$LogDir\RecycleSmoke.log`""
) -PassThru
if (-not $p.WaitForExit(180000)) { Stop-Process -Id $p.Id -Force }
```
