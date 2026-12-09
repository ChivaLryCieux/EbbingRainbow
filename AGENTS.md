# AGENTS.md — Ebbing Rainbow (虹不我与)

当前重点是**科幻搜打撤模拟经营原型（UE 5.8）**：玩家带领多架回收无人机进入
`Lvl_Recycle`，在限定时间内搜索、搬运并保护散落物资；倒计时结束或提前撤离后，
回收区范围内的物资写入跨关卡库存，并在大厅 `Lvl_Hall` 中实体堆放。并行保留
`Lvl_Legion` 银河军事指挥 / 大兵团即时战术实验。早期 3D WFC + 种子化 DAG 航线图 +
4v4 卡牌/AP 回合制战棋已作为废案归档，详见
`Docs/Deprecated_WFC_Roguelike_Tactics.md`；各玩法的规则、参数与代码地图已从 `README.md`
拆分到 `Docs/Gameplay_*.md`（`README.md` 只保留世界观、UI 美学规范、技术栈等不变元信息，
文档导航见其「📚 文档导航」一节）；本文后续涉及 `Lvl_Route`、
`Lvl_ConcreteArena`、回合制战斗与 WFC 竞技场的内容主要用于维护旧代码或复用技术，
不代表当前主线玩法。画风目标仍是绝境北地/控制/Blackshard：静谧、庄严、有神性。

## 路径约定（多机开发，别写死盘符）

- 本文所有命令都在**工程根目录**（`EbbingRainbow.uproject` 所在目录）执行；工程放哪个磁盘、
  哪个目录都行，路径带空格也可以（记得加引号）。
- 命令统一用两个变量代替绝对路径，各机按本机情况填一次即可：

```powershell
cd <工程根目录>              # 后续命令都从这里跑
$Proj = (Resolve-Path .).Path
$UE   = $env:UE_ROOT        # UE 5.8 引擎根目录；没设过就按本机改，
                            #   例：D:\UE_5.8 或 C:\Program Files\Epic Games\UE_5.8
```

- 新设备克隆后可先跑一键检查与配置脚本（自动探测 UE 5.8、写入用户级环境变量 `UE_ROOT` / `STEER_EDITOR_CMD` / `STEER_BUILD_BAT` / `STEERAGENTS_HOME`、联接 `Plugins/SteerAgents`、登记 `EditorSettings.ini`，并安装 `steeragents` 客户端）：

```powershell
powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
```

- `steeragents.toml` 已去除本机引擎绝对路径，改为由 `STEER_EDITOR_CMD` / `STEER_BUILD_BAT` 环境变量注入（由 `setup_machine.ps1 -Apply` 写入用户环境变量），避免多机开发产生 diff 冲突。**`Plugins/SteerAgents` 的 junction 仍属于本机配置**。
- `Scripts/**/*.ps1` 与 `Scripts/**/*.py` 均已通过 `Scripts/Common/_paths.ps1` 和 `Scripts/Common/_project_paths.py` 自动从脚本位置派生工程根、从 `UE_ROOT` / 启动器清单 / 注册表解析引擎根，不再写死盘符。**新写脚本请继续沿用这两个公共模块。**
- 换机克隆后启动器/编辑器「我的项目」里看不到本工程是正常现象：那个列表只来自
  `Documents\Unreal Projects` ＋ 引擎 `EditorSettings.ini` 的 `CreatedProjectPaths`（每项只向下扫一层）
  ＋ 最近打开记录，而克隆不会带任何本机注册信息。手动打开一次就会留下记录；
  想长期稳定，把工程**父目录**加进 `CreatedProjectPaths` 即可（与盘符无关）。

## 当前回收原型入口与验证

- 大厅第一人称模式按 `R` 进入 `Lvl_Recycle`（临时原型入口）；任务内右键
  命令空闲无人机回收准星对准的物资，`M` 提前撤离结算。
- **大厅 9×9 卡牌驱动围棋科技考古解谜原型（`Lvl_Hall` + `RelicDeck/` + `ARelicGoBoardActor` + `ARelicPillarActor` + `ERRelicGoBoardWidget` + `ERRelicDeckPanel`，2026-12）**：已实现正对对称俯视的 3D 纯棕色实木棋盘（新落子光束+扩散光环、盘内柱碎裂飞片特效）与棋盘左右可随意摆放的 3D Cube 命柱（1 柱 = 1 条命 / 1 HP，1-2 子提子碎 1 柱 / 3-4 子碎 2 柱 / 5+ 子碎 3 柱；碎裂时爆出 14 块飞片+冲击环+残骸，HUD 无命柱数字）。全部 12 张协议改为 **100% 确定性且与敌我存活命柱数量/总数/差值联动（禁止随机）**，点击即触发；卡牌外框描边随玩家分类实时联动（落子蓝/围杀红/干涉金），左栏展示本回合已用己/敌方牌并支持点击切换出牌前半透明 3D/2D 棋盘虚影复盘（点击结束回合后统一进弃牌堆并清除）。底部自左向右为大字能量、抽/弃牌堆、手牌与结束回合，右侧 3×4 代号与 2×2 分类记录面板。走近按 `E` 入座（`Esc` 先退虚影再起身）；保留 `L` 键纯 2D 面板模式。无头烟测参数 `-RelicDeckSmoke`（运行于 `/Game/Battle/Maps/Lvl_Hall`）。
- `DroneSystem/` 是回收玩法的 C++ 代码边界：GameMode 负责任务生成/倒计时/结算，
  友方无人机负责取货与送货，敌方无人机负责袭击玩家和运输中的无人机，
  `RecycleStashSubsystem` 负责跨关卡库存，`HallStockpileActor` 负责大厅实体倾倒，`HallPhysicsPickup`/`HallResourceMachine` 负责大厅抓取与资源转化。
- 逻辑烟测（`$UE` / `$Proj` 见上方「路径约定」，下同）：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" `
    "$Proj\EbbingRainbow.uproject" `
    "/Game/Battle/Maps/Lvl_Recycle" `
    -game -nullrhi -nosound -unattended -RecycleSmoke -log
```

- 画面验证：`powershell -ExecutionPolicy Bypass -File Scripts/Recycle/recycle_shot.ps1`，
  输出 `Saved/Screenshots/RecycleMissionA.png` / `RecycleMissionB.png`。
- 大厅资源循环烟测：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" `
    "$Proj\EbbingRainbow.uproject" `
    "/Game/Battle/Maps/Lvl_Hall" `
    -game -nullrhi -nosound -unattended -HallLoopSmoke -log
```

- 大厅资源循环画面验证：`powershell -ExecutionPolicy Bypass -File Scripts/Recycle/hall_loop_shot.ps1`，
  输出 `Saved/Screenshots/HallLoopA.png` / `HallLoopB.png` / `HallLoopC.png`。

- **回收图林地 = PCG 编辑期烘焙**（2026-12）：`PCG_RecycleForest`（`/Game/Recycle/PCG`）+ 关卡里的
  `RecycleForestPCG` 体积，Generate On Demand，生成结果（约 1.2 万棵 Fir ISM）直接存进 `Lvl_Recycle.umap`，运行时零生成开销。
  重建两步（编辑器开着，地图须先清只读位）：`python -m steeragents py Scripts/Recycle/recycle_make_forest_pcg.py`
  （建图+触发异步生成，全图 3–5 分钟）→ 生成完再跑 `Scripts/Recycle/recycle_forest_finalize.py`（统计、修正碰撞、存盘）。
  规则：坡度 <30°、林线 = `MW_SnowWorldPosition`−20m、Perlin 成簇 + 3% 孤树、出生点 30m 清空、缩放 1.1–1.8，
  另有 12–20 棵 2.4–3.0 倍地标巨树。树碰撞只挡 Pawn（树干单个 sphyl 胶囊），**不挡 WorldStatic/Visibility 通道**——
  物资散布与无人机贴地射线穿过树冠。`recycle_shot.ps1 -ExtraArgs '-ExecCmds="stat unit"'` 可带帧耗时截图。
  PCG Python 坑：不要缩放 PCGVolume（会扭曲噪声空间）；`FRACTIONAL_BROWNIAN2D` 输出集中在 0.25–0.35，用 `PERLIN2D`；
  `mesh_selector_parameters` 只读需取出对象再改；`remove_nodes` 不可用，逐个 `remove_node`。

- `.umap` 不能用普通文件复制创造新地图；`Lvl_Recycle` 这类复制关卡必须用编辑器资产系统
  `duplicate_asset`，否则包内部对象仍是旧地图名，资产注册表不会识别新路径。

## 工程命令

- **编辑器关闭约定（2026-12 用户明确授权）**：当确认编辑器内所有改动均已保存、不存在未保存的脏资产/关卡时（例如通过 SteerAgents 或窗口确认无未保存内容，或处于常规闲置状态），Agent **可自行关闭 `UnrealEditor` 进程**后再执行 C++ 全量构建，无需每次打断用户手动关闭。

```powershell
# 编译 C++（编辑器需关闭；本工程习惯全量构建而非 Live Coding）
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development `
    -Project="$Proj\EbbingRainbow.uproject" -WaitMutex

# 开编辑器（前置：WFC 材质脚本如需重跑先跑脚本再开编辑器）
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" "$Proj\EbbingRainbow.uproject"
```

## 操作运行中的编辑器（SteerAgents）

SteerAgents 已拆出为**独立仓库**（UE 插件 + Python 客户端，见该仓库的 `Docs/DESIGN.md`；MIT）。
仓库位置随机器不同（本机曾放在 `D:\SteerAgents`，也可以与工程同级），推荐用环境变量
`STEERAGENTS_HOME` 指向它，路径就不用写进文档。本工程通过 junction
`Plugins/SteerAgents → <SteerAgents 仓库>` 挂入插件（已在
`.uproject` 启用），客户端经 `Scripts/` shim 的探测链解析
（`STEERAGENTS_HOME` env → 兄弟目录 `client/src` → 已安装包）。
工程配置在 `steeragents.toml`（本机引擎路径通过 `STEER_EDITOR_CMD` / `STEER_BUILD_BAT` 用户环境变量注入，见 `Scripts/Common/setup_machine.ps1`）。

用之前确认编辑器开着（MCP server 在 `127.0.0.1:8000/mcp`）：

```powershell
python -m steeragents toolsets            # 可用 toolset
python -m steeragents cmd "ER.ArchDump 1" # 控制台命令（走插件 ExecConsoleCommand）
python -m steeragents shot arena.png      # 截图到 Saved/Screenshots
python -m steeragents exec-py "print(1)"  # 编辑器内跑 Python，拿回输出
python -m steeragents doctor              # MCP/插件/Pillow 体检
```

没装包就 `uv pip install -e "$env:STEERAGENTS_HOME\client"` 或设
`$env:PYTHONPATH = "$env:STEERAGENTS_HOME\client\src"`（未设该环境变量时，换成仓库实际路径）。

> 编辑器自动化直接使用 `python -m steeragents`（旧 `mcp_call.py` / `ue_*.py` 转发壳已清理）。

## 画面验证约定（默认不自动截图，由用户亲自验证）

- **默认铁律（2026-12 用户明确要求）**：**以后默认不需要运行自动截图或看图验证**；画面效果、物理手感与关卡观感均由用户亲自在编辑器/实机中验证。Agent 改完代码后完成 **C++ 编译** 与必要的 **无头逻辑烟测（如 `-RecycleSmoke` / `-HallLoopSmoke` / `-RelicDeckSmoke`）** 即可交付。
- **仅在用户明确要求截图/查图时**，才使用下述既有工具或脚本（保留按需调用）：
  - 回收原型：`Scripts/Recycle/recycle_shot.ps1`；大厅：`Scripts/Recycle/hall_loop_shot.ps1`；
  - 运行中编辑器：`python -m steeragents shot <名>.png`（配合 `sa.stats()` 亮度分带）；旧战棋场景：`Lvl_ConcreteArena` / `Lvl_NatureArena` 或 `ER.AutoShot 1`。

控制台调试命令：`ER.ArchLayout -1|0..6`（-1=种子自动选原型）、
`ER.ArchDump 1`（ASCII 平面图进日志）、`ER.AutoShot 1`（竞技场就绪后
自动切俯瞰相机截图；`-AutoShotTop` 正俯机位）、`RouteDump`、
`RouteSelect N`（模拟节点点击，走与鼠标同一条路径）、
`ER.AutoWin/AutoPlay`、`ER.StatusSelfTest`（技能系统状态生命周期自检）、
`Paint.Style`。

命令行参数：`-ArenaSeed=N`（固定竞技场种子）、
`-ArenaGenerator=-1|0|2`（强制指定生成器，压过关卡场景档案；
平时**不传**——开哪张关卡就用哪种地貌）、`-AutoShotTop`、
`-RouteShot`（航线图 3D 场景搭好后自动截图）、`-ShowNav`（截图时显示导航）、
`-ArenaForceReady`（跳过 nav 校验仅截图）、`-NatureNavBox/-NatureCube`
（自然岛 nav 诊断）、`-Atmo`（显式开启程序氛围：种子化三点光+虚空雾；
默认关——生成器不生成灯也不调雾，关卡自摆光照归用户手调）。

军团战场（Lvl_Legion）：`-DeployShot`（出击接驳屏三态连拍：加载中/就绪/进入战场，
脚本 `Scripts/Legion/legion_deploy_shot.ps1`）、`-NoDeployScreen`（跳过接驳屏直接开战；
`-LegionShot/-SkyShot/-MapShot` 自动化隐含跳过）。
**PIE 世界上下文陷阱（2026-11 踩过）**：`GEngine->GetCurrentPlayWorld()` 依赖线程上下文
`GPlayInEditorID`，只在 PIE 世界的 tick/输入处理栈内才返回 PIE 世界；在核心 ticker
（FTSTicker）回调、编辑器循环其他阶段调用会返回 nullptr——依赖它的逻辑（如
`AcceptAndDeployContract` 不传 WorldContext）在 PIE 里静默失败且无任何日志。
规矩：PIE 可能触达的调用一律显式传 WorldContext（PC/面板/任意世界内对象），
或留在世界上下文内（输入处理器、Actor tick）直接调用；OpenLevel 的 SetClientTravel
本来就延迟到下一帧引擎 tick，无需再用 ticker 手动延迟。接驳屏 `ULegionDeployScreen` 的关键认知：
**Landscape 草皮生成本质是全图无界的**（本图几十万亩 instances 线性增长永不收敛，
暂停世界还会冻结生成），就绪判定只能统计玩家相机 ~80m「可见泡」内的植被稳定性
（草种 EndCull 最远 70m，泡外反正不可见，进场后随移动增量流送），并用
`ULandscapeSubsystem::PrioritizeGrassCreation` 近处优先+4 倍配额把就绪压到 ~1.5s；
战斗门控在 `ALegionGameMode::bBattleStarted/BeginBattle`（加载期不计时、不索敌、不空降）。

## 旧战棋场景架构（废案参考 / 技术复用）

- `Lvl_Route`（空关卡，全部程序生成）：`ARouteSceneBuilder` 在
  `RouteGameMode::StartPlay` 生成，纯自发光、不依赖关卡灯光。
  布局常数/节点坐标/贝塞尔采样唯一来源 `Run/RouteLayout.h`（Slate 与 3D 共用）；
  3D 对齐**读 Slate 实际布局**（`ARouteHUD::GetMapLayout`），不要自己用公式推
  （Overlay 非对称 padding 会差十几像素），视口/布局变化自动重建；节点状态变化
  （安全节点前进）HUD 里再调 `BuildScene` 刷新。
  材质是程序化资产：`Scripts/Archive/route_make_materials.py`(Glow) + `Scripts/Archive/route_make_materials2.py`(Nebula/Rainbow/Rays/Halo/Monolith，Python 搭材质图，`Power` 节点引脚叫 `Exp`、Noise 第一引脚叫 `World Position`，Power 底数为负会被钳 0) → `/Game/Run/Materials`（已在 `DirectoriesToAlwaysCook`）。**设计铁律（用户明确要求）：全场只有玩家当前所在节点发光，其余节点/连线一律不发光；不放零星粒子（试过 Niagara 星尘/火星，观感廉价，已删）；连线只用细实线；同层节点最小纵向间距见 `RouteLayout.h::MinLayerGap`。**BasicShapes/Plane 的 UV：u 沿局部 X、v 沿局部 Y。
  Slate 层（节点印记 `SRouteNodeSigil`、连线辉光+流光、层级标尺、图例）全是自绘，
  大范围辉光交给 3D 的 `M_Route_Halo`（Slate 叠圆会出台阶边）。
  截图迭代：`powershell -ExecutionPolicy Bypass -File Scripts/Archive/route_shot.ps1 [-Seed N]`
  （起 `-game` 进 Lvl_Route，等 `-RouteShot` 截图后关进程）。
  关卡没有自带无界 PostProcessVolume 时，builder 才会生成固定曝光+bloom+暗角的体积。
- **一场景一关卡**（战斗场景）：`Lvl_ConcreteArena` = 混凝土浮岛
  （默认体素生成器 `WFC3DArenaGenerator_Voxel`，6 种几何建筑母题
  `SteppedZiggurat / TwinCitadel / AxialTerrace / CourtyardHollow / FracturedArchipelago / SpiralAscent` +
  D4 对称群与度量变换 + 细网格切角 + 量化台阶起伏 + 倒金字塔沉箱底座 +
  对齐悬浮门框/巨柱外壳，混凝土/大理石/玻璃/克制光缝；支持 `ER.VoxelMotif -1|0..5`
  与 `-VoxelMotif=N` 调试覆盖，单测 `EbbingRainbow.WFC.Voxel.GeometricPlan`）；
  `Lvl_NatureArena` = 自然岛（`WFC3DArenaGenerator_Nature`，Gaea 高度图
  随机截取+Perlin 岛形，可玩区=宏观骨架（主坡/洼地）+150cm 梯田台地+细节，
  起伏调参见该生成器头文件 `Relief*` 常量，PMC 地形+HISM nav 代理层）。
  场景种类由**关卡名**
  声明（`BattleArena.cpp` 地图场景档案），航线 `Battle` 节点开前者、
  `BattleNature` 开后者；`-ArenaGenerator=N` 命令行可强制覆盖（调试），
  `?gen=N` URL 覆盖仅限调试。光照/雾/后处理各关卡各自手调，规则代码
  不按场景复制。
- 旧 `WFC3DArenaGenerator_Atrium`（语法+socket 铺瓦）保留不用。
- 航线节点 `Battle`→体素场，`BattleNature`→自然岛，遭遇种子来自节点。

## 军团战场真实弹道（2026-12 改造）关键认知

- **FP 模板 Mannequin 的 `MM_*` 动作动画是 additive 叠加层**（MM_Pistol_Fire/
  Reload/Equip 等），`EAnimationMode::AnimationSingleNode` 单节点实例**不能播放**
  ——日志告警 "Setting an additive animation ... is not allowed"，渲染出来是
  bind-pose 僵尸直立。交战姿态用 `MF_Pistol_Idle_ADS`（瞄准站姿）代替，开火
  反馈由弹道曳光/击杀承担。`MF_*` 前缀（Idle/Jog/Walk 系列）才是全身姿态动画。
- 手枪 `SM_Pistol` 以**恒等相对变换 attach 到 `hand_r` 骨骼**即正确入握
  （Epic 网格原点就在握把），无需手工偏移。
- **`-LegionCloseup` 自动化**：进 Lvl_Legion 后全军突击 + 把玩家传送到第一旅
  侧翼 5m，8/15/24s 连拍三张近景（LegionCloseupA/B/C），验证持枪/交战姿态/
  曳光/死亡。传送截图必须**先 `r.MotionBlurQuality 0` 且传送后隔 0.3s 再截**，
  否则相机瞬移整帧拉花。
- 弹道模拟在 `ALegionGameMode::SimulateBullets`（子弹数组+扫描命中+地形遮挡），
  士兵逐兵冷却 (`FLegionSoldier::FireTimer`) 自动开火，命中走
  `ALegionUnit::ApplyBulletHitToSoldier` 逐兵扣血+沿弹道击飞。**所有命中都是纯数学胶囊扫描**：
  逐兵物理命中代理胶囊已永久废除（2026-12，375 兵空烧 ~3.5ms/帧），玩家投射物每帧沿飞行线段走
  `LegionGameMode::ScanProjectileSoldierHit`（地形遮挡截断+步进点测），爆炸走
  `ApplyExplosionToEnemySoldiers`，与士兵子弹同一套胶囊参数 (R40, 轴段+15..+165) 与位置源。
  `FLegionSoldier::HitProxy` 保留字段但恒为空。
- **骨骼兵性能标尺（2026-12）**：`-LegionPerf`（全军突击+俯瞰最坏机位采样 10s 帧耗时，
  输出 `[LegionPerf]` 均值/分位 + 手工计时归因）+ `-LegionForceSkeletal`（无视 160 阈值强制骨骼），
  配 `-ExecCmds="stat unit"` 可得 game/render/gpu 三线；方法与基准数据见
  `Docs/LegionSourceArchitecture.md` 末尾。诊断开关：`-nullrhi` / `-LegionNoHitProxy` /
  `-LegionGunCullDist=cm` / `-LegionNoURO`。**结论：单兵骨骼组件的引擎逐帧固定税是规模天花板主因，
  游戏逻辑只占小头；URO 对开销几乎无影响（求值本就被跳过/并行化）。**
- 静等资源加载用 `UERAssetCatalog::LoadAsset`（同步 TryLoad + 弱引用缓存），
  但静态网格渲染数据仍会流送延迟（"Waiting on static mesh being ready"），
  开局几秒内枪形可能不可见属正常。
- **碰撞稳健性规则（2026-11 修复子弹被吞/上下坡穿模后）**：
  - 士兵命中唯一入口 `LegionHitScan::SegmentVsSoldierCapsule`（`Legion/Units/LegionSoldierHitScan.h`，解析式线段-胶囊，
    单测 `EbbingRainbow.Legion.Units.SoldierHitScan`）+ `ALegionGameMode::FindFirstSoldierHit`（按
    `ALegionUnit::GetAliveSoldierBounds()` 实时包围盒粗剔除，**禁止再用 FormationHalfExtent 剔除**——掉队/角落士兵会漏检）。
  - 弹道遮挡统一 `TraceBulletOcclusion`（ObjectType WorldStatic+Pawn）；**不要用 ECC_WorldStatic 追踪通道**
    （布娃娃尸体 Ragdoll 档案与投射物自身 BlockAll 球都会挡它）。
  - 玩家投射物物理球忽略所有军团 Actor（只走数学扫描）；`NotifyHit` 先补扫本段飞行线再处理物理命中；
    瞄准线 `GetWeaponTargetLocation` 忽略军团 PickBox（我方 PickBox 挡 Visibility，曾把准星钉在隐形盒上）。
    士兵 HISM 已 NoCollision。
  - 士兵贴地：每兵移动 >20cm 触发短窗射线刷新网格残差（每团每帧预算 64，>60cm 强制），垂直速率随水平速度放大，
    硬包络 `Target-3..Target+25cm`；**禁止 XY 瞬移式 tether 夹取**（会带出几米 Z 跳变），掉队用追队速度+滑步，
    仅长时受阻 >25m 才 `[LegionRejoin]` 归队。
  - 单兵射界：开火必须过 `ALegionUnit::HasFireLine`（与开火同一枪口/瞄点公式的 WorldStatic 视线，逐兵缓存 0.35–0.55s，
    每团每帧 12 次预算）；无视线时 `PickFireLineStep` 找高处/前出射击位，连续失败则持枪待机；团级 `VisibleFireFraction`
    过低时军团继续推进而不是停在坡后；单兵受阻 >0.35s 走 `FindPath(...,MaxIters=2500)` 绕行。探针 `-LegionLOSProbe`（盲射计数）。
  - 回归探针：`-LegionGroundProbe`（入地深度统计）、`-LegionHitProbe`（扫描 vs 暴力参照漏检/错兵 + 瞄准探针），
    配 `-LegionPerf`；`-LegionAIShot` 的 `[LegionStabilityTest]` 已改为坡度感知（maxJumpZExcess/maxXYStep/rejoins）。

## 代码约定与已知坑

- 技能/状态/战斗数值的顶层架构见 `Docs/SkillSystem-2.0.md`（技能系统 2.0）：
  统一 `UBattleSkillData` + `FBattleSkillSpec`（旧 `FBattleSkillDef` 已废除）、
  状态效果带持续回合（派生属性变化必须走状态，禁止瞬间改）、结算走
  `UBattleResolver` 管线（事件总线 `UBattleEventHub`）、战斗随机数种子化
  （`FBattleRandomStream`，禁止战斗代码用 `FMath::Rand`）、地形耦合查
  `UBattleTerrainQuery`（视线/掩体/高低差/侧翼）。新技能 = 数据/内置工厂
  （`UBattleSkillLibrary`）加条目，不写新类；学派×状态互动 = 反应表加行。
- 战斗/WFC 纯 C++，UI 是 UMG `UER*` 控件（内嵌 Slate leaf 自绘，旧 `S*Overlay`/`SRouteNodeWidget` 已删）；`AGENTS.md` 不存在的规矩
  看相邻文件即可。新增 WFC 风格 = 新 `WFC3DArenaGenerator_*` + StyleTable
  记录，不动 Host/Solver。
- **Source 目录布局**（2026-11 重组后）：`Core/`（ERLog 日志分类、
  ERDebug 统一开关、ERAssetCatalog 资产目录、ERCollisionChannels）、
  `Battle/`（Core=GameMode/Manager/UBattleContext/UBattleDebugSubsystem、
  Units、Skills、Terrain、AI=UBattleAIDirector、Player、Arena、UI、FX=飘字池）、
  `Run/`（航线图+RunSubsystem）、`Hall/`、`Environment/`（LegionWeather）、`WFC/`（Host/Solver/StyleTable/
  Shared=ERArenaAtmosphere/Voxel/Nature）、`Rendering/`、`Legacy/`（Atrium+语法、
  Motorcycle、ThirdPerson 模板）、
  `Legion/`（军团战场主线：`Core/`、`Units/`、`Terrain/`、`FX/`、`Deployment/`、`Debug/`、`UI/`；`FPS/`=UE FP 模板移植的
  第一人称射击栈：LegionCommanderCharacter 合并 FPCharacter+ShooterCharacter，
  武器/子弹/拾取物保留模板类名，BP 资产经 DefaultEngine.ini 的
  TP_FirstPerson→EbbingRainbow 重定向挂载）、
  `Experimental/AITacticalCommand/`（可一键剥离的 AI 战术指令代理）、
  `UI/`（按域分目录：`Common/`、`Hall/`、`Stock/`、`RelicDeck/`、`Campaign/`、`Recycle/`、`Battle/`、`Route/`、`Primitives/`、`Motion/`）。
  include 一律模块相对路径（`"Battle/Core/BattleManager.h"`），
  Build.cs 只挂模块根。旧实现的平铺文件名不再可用，引用前先看新位置。
- 战斗世界状态查 `UBattleContext`（单位注册表+Rng+Manager），**禁止再用
  `TActorIterator<ABattleUnit>`**；LOS 走 `ER_TRACE_BATTLELOS`
  （ECC_GameTraceChannel1，DefaultEngine.ini 注册名 BattleLOS），
  单位胶囊对该通道 Ignore、地形默认 Block，不要手写忽略列表。
- 调试自动化（AutoShot/AutoWin）在 `UBattleDebugSubsystem`，
  别往 GameMode 塞；调试命令/CVar 加 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat`。
- **Python 搭材质图时 `MaterialExpressionComponentMask` 的 r/g/b/a 位域属性在 python 下设置不生效**（输出仍是 float2，编译报 "Arithmetic between types float3 and float2"）；提取 UV 分量用 DotProduct(uv, (1,0)/(0,1)) 替代，参考 `Scripts/Legion/legion_make_bolt_material.py`。`MaterialExpressionBreakOutFloat2Components` 未导出到 python。
- `.uasset` 可能是**只读**（WFCKit/Materials、Content/Input 等均踩过），保存会静默失败；
  脚本先清只读位（参考 `Scripts/Archive/wfc_apply_futuristic_materials.py`）。
- `WFCKitTileTable.h` 由 `Scripts/Archive/gen_tile_table.py` 生成，勿手改。
- 瓦片 SM 材质槽固定指向 `MI_WFC_*`；换皮只改 MI，别动生成器/碰撞。
- Painterly 后处理材质靠字符串引用，目录已在
  `DirectoriesToAlwaysCook`；挪目录要同步 `DefaultGame.ini`。
- 运行时软引用/字符串加载的必需资产（Enhanced Input IMC、Variant_Shooter
  第一人称武器栈、军团弹道材质等）不会被 cooker 自动纳入；新增这类资产必须
  要么改硬引用，要么把目录加入 `DirectoriesToAlwaysCook`，否则 PIE 正常、Shipping 静默失效。
  `.umap` 地图例外：`DirectoriesToAlwaysCook` 只枚举 `.uasset`，`OpenLevel`
  字符串跳转到的地图必须加入 `MapsToCook`（当前 Hall/Route/ConcreteArena/NatureArena/Legion 已列）。
- 楼梯碰撞用轴对齐台阶盒（旋转斜坡 navmesh 烘不出）；上层楼板 +4 m，
  台阶顶 416 cm 与回廊楼板齐平。
- 生成必须**种子可复现**：同 seed 同图，派生子 seed 用 `Seed + N*k`
  不要用全局 `FMath::Rand()` 污染。
- **Slate `SLATE_ARGUMENT` 的 POD 类型（指针/int/float/bool/枚举）必须在
  `SLATE_BEGIN_ARGS(...)` 的初始化列表里给默认值**：`FArguments` 不会
  清零，漏写 + 调用点没传 = 读到栈垃圾（曾因 `_IconTexture` 未初始化，
  移动卡拿到野指针，在 `FSlateImageBrush`/`SImage::OnPaint` 里崩成
  "Array index out of bounds"）。崩溃栈指向 Slate 绘制时，先查这类问题，
  别先怀疑 GC/纹理资源。
- **全场景 UMG 蓝图套件在 `Content/UI/`（C++ 基类在 `Source/EbbingRainbow/UI/`，`UER*` 前缀）**：
  所有界面均已落地为可直接在 UMG Designer 手调的可视化蓝图，全局入口统一在
  `Project Settings -> Game -> ER UI`（`UERUISettings` / `DefaultGame.ini`）：
  - 大厅 `Content/UI/Hall/`：`WBP_HallHUD` + `WBP_HallButton`（`AHallHUD` 挂载）；人员管理面板
    `WBP_PersonnelPanel` / `WBP_PersonnelMemberRow` / `WBP_PersonnelStatCell`（`AHallHUD::OpenPersonnelPanel`
    按需创建，入口在 `Project Settings -> Game -> ER UI -> PersonnelPanelWidgetClass`）。四人档案数值唯一真相源仍是
    `ABattleGameMode::GetDefaultPlayerRoster()`，表现层在 `Hall/HallRoster.h`。立绘占位统一用
    `Content/UI/Textures/Source/IMG.PNG` → `/Game/UI/Textures/T_UI_HeroPortrait_Placeholder`，`UERPersonnelPanel::PlaceholderPortrait`
    是兜底软引用，专属立绘按 `FHallHeroProfile::Portrait` 覆盖）；
  - 航线图 `Content/UI/Route/`：`WBP_RouteHUD` + `WBP_RouteNode` + `WBP_RouteLegendItem`
    （矢量印记/贝塞尔连线/层级标尺封装为 Palette `"ER UI|Route"` 下的 `UWidget` 原子控件
    `UERRouteNodeSigil / UERRouteEdgeLayer / UERRouteLayerRuler / UERRouteTypeIcon`；
    `UERRouteHUD::GetMapLayout` 读 `NodeCanvas` 的真实几何与 3D `ARouteSceneBuilder` 对齐）；
  - 战斗 `Content/UI/Battle/`：`WBP_BattleHUD`、`WBP_UnitToken`（编队）、`WBP_InitiativeToken`（先攻）、
    `WBP_SkillCard`、`WBP_SkillTooltip`、`WBP_HeroPlate`、`WBP_PipBar`、`WBP_ActionButton`、
    `WBP_BattleResult`、`WBP_BattleResultRow`、`WBP_FloatingText` + `BP_BattleFloatingText`（跳字池）；
  - 主题与公共资产：`Content/UI/DA_ERUITheme`、`F_ERUI_Composite`、`T_UI_{White,Scrim,Ring}`；
  - 自动化构建/修复脚本：`Scripts/UI/upgrade_ui_arknights.py`（注意会重置新建子蓝图的默认树，手调后勿盲跑覆盖）。
  - UMG 已知死坑：C++ 兜底建树放 `RebuildWidget()`；构建期图片定尺寸写 `FSlateBrush::ImageSize`
    （UE5.8 Python 侧为 `unreal.DeprecateSlateVector2D`）；运行时不覆盖 Designer 手调的
    `ChipBox` 宽高与 `RenderTransform` 基准偏移；裸 `UFontFace` 不能直接赋给 `FontObject`，统一用
    `F_ERUI_Composite` 或 `UERUITheme::GetFont()`。

## 美术方向验收（当前画面问题清单）

- 不要盒子感：外圈向界外的墙正在改成低女儿墙/破碎边，做"漂浮沙盘"。
- 细节要有主次：地面瓦片按空间成区而不是逐格随机；发光条/道具密度
  受控（当前的 22% floor_light、34% prop 太吵）。
- 光照要有单一主光 + 体积雾 + 留白（深渊/云海），拒绝均匀粉紫环境光。
- 相关设计意图随时更新本节。
