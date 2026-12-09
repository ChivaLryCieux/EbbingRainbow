# 🛰️ 无人机搜打撤模拟经营（`Lvl_Recycle` + `DroneSystem/`）

> 归属《虹不我与》主循环。通用规范（UI 美学、路径约定、构建命令）见根目录 `README.md` 与 `AGENTS.md`。

## 一句话钩子

**带一队不太可靠的虹膜回收无人机，去异星山谷里把值钱、沉重、可能还很危险的东西搬回家。**

这不是传统"进图捡装备撤离"的 extraction shooter 复刻，而是利用项目现有的第一人称射击栈、自然大地形、无人机资产与大厅空间，搭出的一个更轻量、更适合短视频传播和长时间游玩的循环：

```
┌────────────────────────────────────────────────────────────────┐
│ 空间站大厅 (Lvl_Hall)                                          │
│ - 按 Tab 建仓做多 / 秘密做空虹膜基金会（双轨私房钱系统）       │
│ - 回收物在大厅实体堆放，可投入制氧仪 / 发电机补充每日出击消耗   │
└───────────────────────────────┬────────────────────────────────┘
                                │ 按 R 消耗 0.8 天氧/电出击
                                ▼
┌────────────────────────────────────────────────────────────────┐
│ 异星回收山谷 (Lvl_Recycle)                                     │
│ - 动态气象光照 + 16 条程序化风声/机械声景 + 工业撤离信标塔      │
│ - 38 件稀疏分级物资 + Chaos 定长绞盘绳索吊运 + 碰撞完整度折损   │
│ - Q 声波脉冲透视扫描（惊动敌机）；探照灯/激光锁定双兵种敌机     │
│ - 180s 风暴窗口 -> 回信标按 E 激活警报并坚守 25s 安全撤离       │
└───────────────────────────────┬────────────────────────────────┘
                                │ 坚守完成 / M 紧急撤离 / 倒地脱离
                                ▼
┌────────────────────────────────────────────────────────────────┐
│ 财报驱动股价 & 返回大厅                                         │
│ - 实际估值 vs 市场预期差 + 货损事故直接注入 K 线并平仓结算       │
│ - 写入跨关卡库存与公账，回到 Lvl_Hall 实体倾倒                  │
└────────────────────────────────────────────────────────────────┘
```

## 1. 核心体验支柱

- **搜（Search）**：玩家以第一人称进入开阔山地、坡谷与林地边缘，搜索散落的实体废料；物资不是抽象背包格子，而是场景里可看见、可瞄准、可被搬运的具体物件。
- **打（Fight）**：当前版本先关闭敌方掠夺无人机，专注验证指挥、搬运、入库循环；敌机袭击与掉落战利品代码保留，后续作为风险层重新开启。
- **撤（Extract）**：任务目标是在倒计时结束前尽量把更多物资送进回收区。时间压力 + 运输路径构成主要张力。
- **物理运输（Transport）**：无人机高空接近物资，垂直下放吊钩并起吊；货物使用弹簧-阻尼物理悬挂，会随加速、急停和转弯产生惯性摆动，送达后再垂直下降释放。
- **经营（Management）**：回收成果跨关卡累计并在大厅实体陈列。当前已经完成"库存与收藏陈列"的最小骨架；收购清单、动态价格、赃物/违禁品风险和经费闭环是下一步扩展方向。

## 2. 当前操作方式

| 操作 | 效果 |
|---|---|
| 大厅第一人称模式按 `R` | 消耗 `0.8` 天氧气与电量，进入 `Lvl_Recycle`（资源短缺时仅 `2` 架无人机出勤） |
| `WASD / 鼠标 / Shift / 空格` | 第一人称移动、视角、疾跑、跳跃 |
| `Q` | 发射声波脉冲扫描 `85m` 内物资（`8s` 透视，冷却 `10s`），会惊动 `75m` 内敌机 |
| `右键` | 命令空闲无人机回收准星对准的物资 |
| `左键` | 使用第一人称武器射击击退并击毁敌机（命中带 X 标记与打断锁定反馈） |
| `E` | 靠近撤离信标激活撤离程序（触发警报并坚守 `25s` 安全撤离） |
| `Tab` | 随时呼出/关闭银河证券终端（可现场做多/做空/平仓） |
| `M` | 紧急中止并提前撤离结算 |

## 3. 局内规则与默认参数

`ARecycleGameMode` 当前默认生成：

- **三阶段出击**：`Scavenging`（`180s` 风暴窗口）→ `ExtractionHold`（`25s` 撤离坚守）→ `Finished`；
- **友方回收无人机**：`4` 架（大厅氧/电短缺时缩减为 `2` 架）；
- **稀疏分级物资**：`38` 件（散布 `22m ~ 115m`，外围深林区高价值物大幅提升）；
- **敌方掠夺无人机**：开局 `3` 架（`Scout` 探照灯侦察机 + `Interceptor` 高速劫货拦截机），每 `65s` 增援并受 `Q` 扫描或 `E` 撤离警报吸引；
- **回收区半径**：`900cm`（工业信标塔 + 8 根贴地标桩 + 3D 声纳脉冲）。

可回收物目前按类型、名称与基础价值区分：

| 类型 | 示例价值 | 说明 |
|---|---:|---|
| 废旧金属罐 | 12 | 常见低价值废料 |
| 受潮纸箱 | 10 | 常见低价值废料 |
| 密封废料桶 | 24 | 中低价值容器 |
| 旧渔具组件 | 18 | Fisherman's Cabin 资产复用 |
| 损坏机械件 | 35 | 中价值机械废料，也可由敌方无人机掉落 |
| 齿轮遗珍 | 80 | 稀有高价值收藏品 |
| 无人机核心 | 120 | 击落敌方无人机后的高价值战利品 |

回收无人机在 HUD 上显示为 `待命中 / 运输中`；送达回收区后会自动返航回到玩家身边。`失控` 状态保留给后续敌机干扰：被攻击时会掉落货物并短暂失控。

### 3.1 PCG 烘焙冷杉林（`PCG_RecycleForest`）

`Lvl_Recycle` 的植被通过 **PCG 编辑期烘焙** 生成，而非手刷或运行时生成：

- 规则资产 `/Game/Recycle/PCG/PCG_RecycleForest` + 关卡内的 `RecycleForestPCG` 体积（Generate On Demand）；生成结果约 **1.2 万棵** `SM_Fir_Tree_01~08` HISM/Nanite 实例（含 17 棵 2.4~3.0 倍缩放、互相间隔 ≥60m 的地标巨树）直接序列化进 `Lvl_Recycle.umap`，**进游戏零生成开销**；
- 分布规则：坡度 <30°；林线 = 地形自动材质雪线参数 `MW_SnowWorldPosition` −20m（雪线以下才成林）；低频 Perlin 噪声成簇 + 簇外 3% 孤树；PlayerStart 周围 30m 清空带（不影响回收区与开局视野）；缩放 1.1~1.8、偏航随机、俯仰/横滚 ±3°；
- 树碰撞只挡 `Pawn`（树干自带单个 sphyl 胶囊），**不响应 WorldStatic/Visibility 通道**——物资散布与无人机贴地射线穿过树冠，物资不会落在树顶；
- 实例描述符：投影开、风摆 WPO 60m 外失效、Nanite 不设剔除距离；此机位实测约 GPU +4ms（12.9 → 17.3ms），游戏线程不受影响；
- 重建流水线（编辑器内）：`python -m steeragents py Scripts/Recycle/recycle_make_forest_pcg.py`（建图+异步生成，全图 3~5 分钟）→ `Scripts/Recycle/recycle_forest_finalize.py`（统计、修碰撞、存盘）；`Scripts/Recycle/recycle_shot.ps1` 支持 `-ExtraArgs '-ExecCmds="stat unit"'` 带帧耗时截图。手刷的地标树与 PCG 输出互不覆盖，但直接手删 PCG 实例会在下次重新生成时失效。

## 4. 回收区与物资状态

- 回收区使用无光效的中性 Cube 占位，不再使用光束、光圈或动态光源；
- 大厅进入时先显示加载屏，附近草皮实例连续稳定后显示「接入虹膜」；点击后加载屏淡出，任务倒计时才开始并解锁第一人称输入；
- 无人机把物资投放到回收区后立即标记为入库；
- 散落物资不使用世界标记或光点指示，只在玩家靠近（650cm 内）且大致对准时显示 HUD 交互提示；
- GameMode 周期性扫描物资是否进入范围；
- 入库物资会在 HUD 中累计数量与估价；
- 倒计时结束后，范围内的物资写入跨关卡库存，范围外物资记为遗失；
- 若所有物资提前入库，任务会提前结算，不必强迫玩家干等倒计时。

## 5. 大厅库存与实体"垃圾山"

- `URecycleStashSubsystem` 是 `GameInstanceSubsystem`，负责跨关卡保存本次进程内的回收库存；
- 库存按物资类型聚合：数量、总估价、最近一次任务结果；
- `HallGameMode::StartPlay` 检测库存后，在大厅玩家出生点附近 fallback 生成 `AHallStockpileActor`；用户也可以自己在 `Lvl_Hall` 摆放该 Actor；
- `AHallStockpileActor` 把库存逐项重新生成为可抓取的物理回收物；物品在大厅里被扔动后的摆放位置不会持久化，下次进大厅仍会按库存重新倒出来；
- 独立 `-game` 会话会写入 `Saved/SaveGames/ER_RecycleStash.sav`；PIE、`-RecycleSmoke` 与 `-HallLoopSmoke` 自动化保持内存沙盘，不写本地存档。

## 6. 大厅资源循环与物理拾取

大厅新增三个可摆放 Actor：

| Actor | 用途 |
|---|---|
| `AHallPhysicsPickup` | 可回收物的物理实体，可抓取、扔出、碰撞弹跳；质量来自类型表 |
| `AHallStockpileActor`（物资囤积处） | 按库存把回收物逐件倒出；`DemoItemCount` 可在空库存时生成测试物 |
| `AHallOxygenGenerator` / `AHallPowerGenerator` | 制氧仪 / 发电机，把回收物转化为氧气或电量天数 |

第一人称 `E` 的优先级：手持物且对准机器时投入机器；否则手持物时扔出；否则对准拾取物时拿起；最后才触发控制台交互。资源 HUD 只在第一人称模式显示。氧气与电量当前**不随时间消耗**；银河币独立于银河战役 Credits，当前仅显示与预留。

各物资资源值：

| 类型 | 氧气/天 | 电量/天 | 质量/kg |
|---|---:|---:|---:|
| 废旧金属罐 | 0.3 | 0.5 | 1.5 |
| 受潮纸箱 | 0.8 | 0.2 | 3 |
| 密封废料桶 | 1.5 | 1.0 | 20 |
| 旧渔具组件 | 0.6 | 0.4 | 4 |
| 损坏机械件 | 0.3 | 1.5 | 8 |
| 齿轮遗珍 | 0.5 | 2.0 | 5 |
| 无人机核心 | 1.0 | 4.0 | 6 |

自动化：`-HallLoopSmoke` 会播种 12 件内存库存、生成缺失的机器/囤积处、自动抓取两件分别投入制氧仪和发电机，再投掷第三件并记录碰撞；该模式不写 `ER_RecycleStash.sav`。

## 7. 代码地图

| 系统 | 主要文件 |
|---|---|
| 任务规则 / 生成 / 结算 | `Source/EbbingRainbow/DroneSystem/RecycleGameMode.*` |
| 友方回收无人机 | `Source/EbbingRainbow/DroneSystem/RecycleDrone.*` |
| 敌方掠夺无人机 | `Source/EbbingRainbow/DroneSystem/RecycleEnemyDrone.*` |
| 可回收物资 Actor | `Source/EbbingRainbow/DroneSystem/RecycleJunkActor.*` |
| 回收物类型与价值 | `Source/EbbingRainbow/DroneSystem/RecycleTypes.*` |
| 回收区视觉与范围判定 | `Source/EbbingRainbow/DroneSystem/RecycleDepositZone.*` |
| 任务内输入 | `Source/EbbingRainbow/DroneSystem/RecyclePlayerController.*` |
| 任务 HUD | `Source/EbbingRainbow/DroneSystem/RecycleHUD.*` |
| 跨关卡库存 | `Source/EbbingRainbow/DroneSystem/RecycleStashSubsystem.*` |
| 统一风场与 16 条 3D 声景 | `Source/EbbingRainbow/DroneSystem/RecycleSoundscapeSubsystem.*` |
| 自解释机能 HUD 控件 | `Source/EbbingRainbow/UI/Recycle/ERRecycleHUDWidget*` |
| 大厅物资囤积 / 物理回收物 / 资源机器 | `Source/EbbingRainbow/Hall/HallStockpileActor.*`, `HallPhysicsPickup.*`, `HallResourceMachine.*` |
| 大厅入口 / 库存生成接入 | `Source/EbbingRainbow/Hall/HallPlayerController.cpp`, `HallGameMode.cpp` |

## 8. 自动化验证

普通编译仍使用项目标准命令：

```powershell
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development `
    -Project="$PWD\EbbingRainbow.uproject" -WaitMutex
```

回收玩法提供了一个减少物资数量、缩小散布范围、自动指挥无人机的烟测参数：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" `
    "$PWD\EbbingRainbow.uproject" `
    "/Game/Battle/Maps/Lvl_Recycle" `
    -game -nullrhi -nosound -unattended -RecycleSmoke -log
```

已验证的日志链路包括：任务初始化、无人机接单、送货入库、结算写库存、返回大厅、生成大厅实体库存堆。画面截图可用：

```powershell
powershell -ExecutionPolicy Bypass -File Scripts/Recycle/recycle_shot.ps1
```

大厅资源循环的自动化烟测（播种 12 件内存库存、自动抓取/投入/投掷并记录碰撞，不写真实存档）：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" `
    "$PWD\EbbingRainbow.uproject" `
    "/Game/Battle/Maps/Lvl_Hall" `
    -game -nullrhi -nosound -unattended -HallLoopSmoke -log
```

画面截图可用（按烟测日志事件抓三幕：倒出/手持投入提示/投入后 HUD 变化）：

```powershell
powershell -ExecutionPolicy Bypass -File Scripts/Recycle/hall_loop_shot.ps1
```

## 9. 当前边界与下一步优先级

当前版本已经能完成最小闭环，但仍是原型，不应误认为完整经营模式：

1. **库存持久化仍是原型单槽**：独立 `-game` 已写 `ER_RecycleStash.sav`，但尚未接入银河战役经济、多存档槽或经营管理界面；
2. **入口是临时快捷键**：`R` 仅用于原型验证，后续应并入大厅终端的"回收合同/废品悬赏"页面；
3. **收购清单尚未实现**：定时收购需求、特定垃圾涨价、阵营偏好与黑市风险是经营层的下一步核心；
4. **货物物理反馈已有骨架**：物资已具备物理悬挂、惯性摆动、释放后碰撞与落地；仍缺滚落损伤、完整度估价和运输保护决策；
5. **敌方行为仍简单且默认关闭**：敌机代码保留，已经会袭击运货无人机和玩家，但还没有真正"抢走货物逃跑"的完整行为链；
6. **无人机指挥仍是单目标点选**：后续可以增加群体命令、优先搬运高价值目标、返航护送与玩家倒地救援。

### 已知设计问题（2026-12 诊断）

**当前参数组合使单局没有决策密度。** `60s` 时长 + `500` 件物资 + 全自动搬运 + `0` 敌机，意味着玩家不需要搜索（密度过高）、不需要取舍（时间过短）、不需要承担风险（敌机关闭），唯一操作是右键点物资后看无人机搬完。

推荐的下一步不是扩大地图或堆更多杂物，而是优先完成这三件事：

- **资源消耗与补给闭环**：氧气/电量目前只增不减，需要消耗规则与短缺后果，三资源才能成为真正的经营压力；
- **定时收购清单 / 涨价需求 / 低风险合法渠道与高风险黑市渠道**（银河币的赚取与花费入口）；
- **货物完整度与运输事故**：在现有物理悬挂基础上加入摔坏、滚落、被抢走、被敌机截获；
- **物资数量与标记机制**：降低物资数量并分价值层级，改为玩家必须先标记才可搬运，把"搜索"变回玩家责任；开启已有敌机代码作为风险层。
