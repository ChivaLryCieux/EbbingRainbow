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
│ - 180s 风暴窗口 -> 回信标按 E 激活警报并坚守 10s 安全撤离       │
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
- **打（Fight）**：侦察机探照灯与拦截机激光锁定已开启；玩家可射击击毁敌机，敌机也会袭击玩家与运货无人机并掉落战利品。烟测模式为隔离物流链路才关闭敌机。
- **撤（Extract）**：任务目标是在倒计时结束前尽量把更多物资送进回收区。时间压力 + 运输路径构成主要张力。
- **物理运输（Transport）**：无人机高空接近物资，垂直下放吊钩并起吊；货物使用弹簧-阻尼物理悬挂，会随加速、急停和转弯产生惯性摆动，送达后再垂直下降释放。
- **经营（Management）**：回收成果跨关卡累计并在大厅实体陈列，可转化为出击所需氧气与电量；实际营收与货损已写入股市基本面。收购清单、动态市场价格、违禁品风险和局外升级仍是后续扩展方向。

## 2. 当前操作方式

| 操作 | 效果 |
|---|---|
| 大厅第一人称模式按 `R` | 消耗 `0.8` 天氧气与电量，进入 `Lvl_Recycle`（资源短缺时仅 `2` 架无人机出勤） |
| `WASD / 鼠标 / Shift / 空格` | 第一人称移动、视角、疾跑、跳跃 |
| `F` | 开关战术手电（开灯即进入 `FlashlightExposed` 暴露态，探照灯外也会暴露位置） |
| `C` / 按住 `左 Ctrl` | 切换 / 按住潜行蹲伏（压低身形躲探照灯，松开 `左 Ctrl` 自动起身） |
| `Q` | 发射声波脉冲扫描 `85m` 内物资（`8s` 透视，冷却 `10s`），会惊动 `75m` 内敌机 |
| `右键` | 命令空闲无人机回收准星对准的物资 |
| `左键` | 使用第一人称武器射击击退并击毁敌机（命中带 X 标记与打断锁定反馈） |
| `E` | 靠近折跃门激活撤离程序（触发警报并坚守 `10s` 安全撤离） |
| `Tab` | 随时呼出/关闭银河证券终端（可现场做多/做空/平仓） |
| `M` | 紧急中止并提前撤离结算 |

## 3. 局内规则与默认参数

`ARecycleGameMode` 当前默认生成：

- **三阶段出击**：`Scavenging`（`180s` 风暴窗口）→ `ExtractionHold`（`10s` 撤离坚守）→ `Finished`；
- **友方回收无人机**：`2` 架起步，通过「编队扩容」局外升级至 `3 / 4 / 5` 架（大厅氧/电短缺时缩减 `1` 架且封顶 `2` 架；`-RecycleSmoke` 回归固定 `4` 架）；
- **稀疏分级物资**：`38` 件（散布 `22m ~ 115m`，外围深林区高价值物大幅提升）；
- **敌方掠夺无人机**：开局 `3` 架（`Scout` 探照灯侦察机 + `Interceptor` 高速劫货拦截机），每 `65s` 增援并受 `Q` 扫描或 `E` 撤离警报吸引；
- **回收区半径**：`900cm`（工业信标塔 + 8 根贴地标桩 + 3D 声纳脉冲）。

### 3.1 Day 1：14 种四梯队统一物资目录（2026-12-10 已实装）

`ERecycleJunkCatalog` 是物资唯一真相源，集中提供梯队、区域权重、估值曲线、质量、易碎度、资源转化和实体声光参数。新增物资不再需要修改 GameMode 概率链、HUD 价格阈值或大厅机器表。

| 梯队 | 物资 | 完好估值 | 质量/kg | 主要运输 / 表现特征 |
|---|---|---:|---:|---|
| T1 废料 | 废旧金属罐 | 22 | 1.5 | 轻量常见物 |
| T1 废料 | 受潮物资箱 | 15 | 3 | 中等易碎 |
| T1 废料 | 旧渔具组件 | 28 | 4 | 轻量低值 |
| T2 工业 | 密封化工桶 | 45 | 28 | 微绿指示缝 |
| T2 工业 | 受损散热器 | 55 | 18 | 敌机可掉落的工业管件母件 |
| T2 工业 | 工业蓄电池 | 85 | 72 | 极重 · 微光低鸣 · 高电量 |
| T2 工业 | 失效炮台伺服 | 75 | 46 | 重货 · 完整炮台缩小灰盒母件 |
| T3 禁区精密 | 精密齿轮遗珍 | 120 | 8 | 极脆 · 微弱暖光 |
| T3 禁区精密 | 军用无人机核心 | 180 | 12 | 极脆 · 冷蓝细光缝 |
| T3 禁区精密 | 加密黑匣子 | 240 | 32 | 极脆 · 切角扁盒母件 |
| T3 禁区精密 | 光学棱镜舱 | 210 | 24 | 极脆 · 半透明四面体母件，非真实折射玻璃 |
| T4 异象圣物 | 虹膜校准石碑残片 | 380 | 118 | 极重 · 断柱母件 · 冷青细光缝 |
| T4 异象圣物 | 凝滞折射核心 | 520 | 38 | 极脆 · 约束环母件 · 低频共鸣 |
| T4 异象圣物 | 未知折跃样本 | 600 | 88 | 极重极脆 · 圆盘母件 · 低频共鸣 |

- **价值曲线**：完好回收按 `BaseValue` 估价；损伤后按条目自己的保留底价与完整度指数折损；完全粉碎仍剩 10% 残值。结算与 HUD 共用 `GetValueAtIntegrity`。
- **吊运差异**：真实 Chaos 质量叠加目录的对数负载曲线，驱动巡航、起吊、旋翼音高和负重倾斜；不再在 20kg 后饱和为同一手感。极脆物的撞击阈值与伤害倍率也不同。
- **实体声光**：部分 T2 与全部 T3/T4 有模型上的细光缝和低强度点光；T2 电池及全部 T3/T4 复用原创折跃低鸣形成近场 3D 声源，不增加全图标记。
- **模型状态**：Day 1 是模型接入与目录灰盒。管线、板条箱、炮台、切角方块、四面体、断柱与约束环为**原型替代母件**，不宣称已有七种专用精模。替代路径在烟测中实际加载，缺失会报错而不是静默 Cube 假绿。
- **分区刷货**：近圈（`<0.35`）以 T1/T2 为主；中圈（`0.35–0.68`）进入工业/精密物；远圈（`>=0.68`）才有 T4。区域掩码与梯队权重相乘，T4 不会漏进近圈。
- **存档兼容**：前 7 类显式固定为 `0..6`，新增为 `7..13`；原 `MachinePart=4` 直接显示为“受损散热器”，不改变槽名或库存结构。历史库存按累计均价扣减，未知枚举隔离，缺库存交易不发资源也不销毁实体。

回收无人机在 HUD 上显示为 `待命中 / 运输中`；送达回收区后会自动返航回到玩家身边。`失控` 状态保留给后续敌机干扰：被攻击时会掉落货物并短暂失控。

### 3.2 PCG 烘焙冷杉林（`PCG_RecycleForest`）

`Lvl_Recycle` 的植被通过 **PCG 编辑期烘焙** 生成，而非手刷或运行时生成：

- 规则资产 `/Game/Recycle/PCG/PCG_RecycleForest` + 关卡内的 `RecycleForestPCG` 体积（Generate On Demand）；生成结果约 **1.2 万棵** `SM_Fir_Tree_01~08` HISM/Nanite 实例（含 17 棵 2.4~3.0 倍缩放、互相间隔 ≥60m 的地标巨树）直接序列化进 `Lvl_Recycle.umap`，**进游戏零生成开销**；
- 分布规则：坡度 <30°；林线 = 地形自动材质雪线参数 `MW_SnowWorldPosition` −20m（雪线以下才成林）；低频 Perlin 噪声成簇 + 簇外 3% 孤树；PlayerStart 周围 30m 清空带（不影响回收区与开局视野）；缩放 1.1~1.8、偏航随机、俯仰/横滚 ±3°；
- 树碰撞只挡 `Pawn`（树干自带单个 sphyl 胶囊），**不响应 WorldStatic/Visibility 通道**——物资散布与无人机贴地射线穿过树冠，物资不会落在树顶；
- 实例描述符：投影开、风摆 WPO 60m 外失效、Nanite 不设剔除距离；此机位实测约 GPU +4ms（12.9 → 17.3ms），游戏线程不受影响；
- 重建流水线（编辑器内）：`python -m steeragents py Scripts/Recycle/recycle_make_forest_pcg.py`（建图+异步生成，全图 3~5 分钟）→ `Scripts/Recycle/recycle_forest_finalize.py`（统计、修碰撞、存盘）；`Scripts/Recycle/recycle_shot.ps1` 支持 `-ExtraArgs '-ExecCmds="stat unit"'` 带帧耗时截图。手刷的地标树与 PCG 输出互不覆盖，但直接手删 PCG 实例会在下次重新生成时失效。

### 3.3 暗夜潜行四态、寻门发现与 Dread 强度

回收区同时是**折跃门**：玩家需要在暗夜里先找到它，才能按 `E` 启动撤离。`ARecycleGameMode::UpdatePortalDiscoveryAndDread` 每帧维护下面三件事。

**潜行四态**（`ERecycleStealthState`，优先级从高到低）：

| 状态 | 触发条件 |
|---|---|
| `Locked` | 任一敌机正在锁定或攻击玩家 |
| `SearchlightExposed` | 玩家落在任一侦察机探照灯光锥内 |
| `FlashlightExposed` | 玩家战术手电处于开启状态 |
| `Hidden` | 以上皆不成立（关灯 + 蹲伏 + 不在光锥内） |

**寻门发现**：折跃门本体即 `ARecycleDepositZone`。玩家 2D 距离 ≤ `28m` 时自动发现；≤ `42m` 且视线对准门顶（视线与门方向点积 > `0.78`）也算发现。发现后置 `bPortalDiscovered` 并播放门鸣挽歌，`Q` 脉冲还会在门未被发现时给出一段时间的临时方位提示（`PortalPingRemaining`）。

**Dread 强度**（`0..1`，驱动恐惧层 BGM 与声景）：

- 基线由最近敌机距离决定：`1 - (最近距离 - 900cm) / 3600cm`，上限 `0.68`；
- `42m` 内有敌机处于 `Investigate` 调查态：`+0.25`，上限 `0.85`；
- 被探照灯照到：至少 `0.90`；
- 被锁定，或任务进入 `ExtractionHold` 撤离坚守：直接拉满 `1.0`；
- 实际值以 `InterpSpeed = 2.0` 向目标插值，避免状态跳变。

> 当前手电已按 Day 2 升级树接入冷白/聚光/暗红三档切换，暗红档不触发 `FlashlightExposed`；声波诱饵实体投掷与 HUD 渐隐抛光保留至 Day 6 实装。

### 3.4 Day 2：局外成长底层与 4 条升级树（2026-12-10 已实装）

`URecycleUpgradeSubsystem`（`GameInstanceSubsystem`）与 `ERecycleUpgradeCatalog` 构成局外成长唯一真相源，独立 `-game` 会话将升级等级写入 `ER_RecycleUpgrades.sav`，同时 `UStockMarketSubsystem` 的 `PrivateFunds`、`AuditSuspicion` 与预期财报指标同步持久化至 `ER_StockMarket.sav`（PIE / 烟测 / 自动化保持内存沙盘不写盘）：

| 分支 | 升级/服务项 | 货币轨 | 等级与核心数值曲线 |
|---|---|---|---|
| 单兵暗夜装备 | 战术手电改装 | 公司公账 | Lv0 冷白标配(48m) → Lv1 远射聚光(82m) → Lv2 暗红潜行微光(不触发暴露) |
| 单兵暗夜装备 | 寒夜潜行服 | 公司公账 | 蹲伏移速 `310 → 355 → 400 → 440` · 激光减伤 `0% → 35%` · 暴露半径 `1.0× → 0.65×` |
| 单兵暗夜装备 | 便携声波诱饵 | 私房钱 | Lv0 未解锁 → Lv1 `1` 枚/`10s`/`45m` → Lv2 `2` 枚/`12s`/`55m`（Day 6 接投掷实体） |
| 无人机编队与绞盘 | 编队扩容 | 公司公账 | 出勤上限 `2 → 3 → 4 → 5` 架（短缺时减 1 且封顶 2 架） |
| 无人机编队与绞盘 | 陀螺稳定绞盘 | 公司公账 | 风扰 `1.0× → 0.28×` · 阻尼 `1.0× → 2.20×` · 撞击阈值 `1.0× → 1.60×` · 碎损 `1.0× → 0.55×` |
| 无人机编队与绞盘 | 黑市消音旋翼 | 私房钱 | 敌机对运货无人机索敌半径 `1.0× → 0.74× → 0.52×` |
| 脉冲测向与侦察 | 静默窄波束测向 | 公司公账 | `Q` 冷却 `10s → 8.5s → 7.2s → 6.0s` · 惊敌 `75m → 30m` · 探测 `85m → 110m` |
| 经营与金融特权 | 大厅加工机增效 | 公司公账 | 大厅制氧/发电转化倍率 `1.0× → 1.25× → 1.50× → 1.80×` |
| 经营与金融特权 | 高倍信用仓位 | 私房钱 | 单笔本金上限 `500 → 900 → 1500` · 杠杆 `2.0× → 2.75× → 3.5×` |
| 经营与金融特权 | 公关压审服务 | 私房钱 | 可重复服务：花费 `350` 私房钱立即降低 `35` 点稽查怀疑度 |

- **开发期控制台指令（`#if !UE_BUILD_SHIPPING`）**：在 Day 3 大厅统一「虹膜终端」UI 落地前，可用 `ER.UpgradeList`、`ER.UpgradeBuy <Id>`、`ER.UpgradeSet <Id> <Lv>`、`ER.UpgradeGrant <公账> <私房钱>`、`ER.UpgradeReset` 实机核验双轨扣费与数值手感。

### 3.5 Day 3：大厅统一「虹膜终端」（2026-12-11 已实装）

`UERIrisTerminalPanel` 是沿用 `UERStockMarketPanel` 视觉规范（深墨底幕 + 顶部虹彩条 + 眉标/标题/副标顶栏 + 发丝线 + 白底墨字按钮）的四合一全屏终端：

| 页签 | 内容 | 数据来源 |
|---|---|---|
| 装备改装 | 单兵暗夜装备（手电 / 潜行服 / 声波诱饵）+ 脉冲测向与侦察（静默窄波束）共 4 项 | `ERecycleUpgradeCatalog` + `URecycleUpgradeSubsystem` |
| 无人机编队 | 编队扩容 / 陀螺稳定绞盘 / 黑市消音旋翼共 3 项 | 同上 |
| 回收图鉴 | 14 类物资按 T1–T4 四梯队分组：完好估值、质量、词条、氧/电转化、当前库存与库存估值 | `ERecycleJunkCatalog` + `URecycleStashSubsystem` |
| 虹膜股市 | 顶部「经营与金融特权」条（加工机增效 / 高倍信用仓位 / 公关压审），下方整页托管现有 K 线行情终端 | `UERStockMarketPanel`（被托管模式） |

- **双轨购买**：每张升级卡显示货币轨（公司公账 / 私房钱）、等级刻度、当前与下一级效果、价格；不可购买时按钮置灰并在卡片内给出原因（余额不足 / 已满级 / 当前无稽查风险等）。
- **顶栏常驻资产**：公账 / 私房钱 / 稽查风险、氧气 / 电量天数、库存件数与累计估值；「出击回收」按钮先退出推镜再走标准出击流程（扣 `0.8` 天氧/电 + 加载接驳屏）。
- **入口**：`AHallIrisTerminalActor` 复用 `AHallDiegeticScreenActor` 的机台几何、推镜、屏幕光与鼠标直点交互，只把托管面板换成虹膜终端；`Esc` 先回退股市公司详情，再退出推镜。
- **页签映射（`ERIrisTerminalLayout`）**：升级树按「装备改装 = 单兵 + 脉冲测向」「无人机编队 = 编队与绞盘」「虹膜股市 = 经营与金融特权」归属，由 `EbbingRainbow.Recycle.Day3Terminal` 校验 10 项升级与 14 类物资恰好各出现一次。
- **入口已接入并实机验证**：`AHallIrisTerminalActor` 机台已摆放至 `Lvl_Hall`，走近按 `E` 推镜进入；`Esc` 键与屏幕上「离开终端」按钮均退出推镜且面板常驻屏幕不黑屏（嵌入模式下 `ClosePanel` 只广播退出、不折叠自身）。布局疏密与字号可读性仍以实机观感为准。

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

各物资资源转化值已与 14 类目录统一：

| 类型 | 氧气/天 | 电量/天 | 质量/kg |
|---|---:|---:|---:|
| 废旧金属罐 | 0.2 | 0.5 | 1.5 |
| 受潮物资箱 | 0.8 | 0.2 | 3 |
| 密封化工桶 | 1.5 | 1.0 | 28 |
| 旧渔具组件 | 0.6 | 0.4 | 4 |
| 受损散热器 | 0.3 | 1.5 | 18 |
| 精密齿轮遗珍 | 0.5 | 2.0 | 8 |
| 军用无人机核心 | 1.0 | 4.0 | 12 |
| 工业蓄电池 | 0.0 | 6.0 | 72 |
| 失效炮台伺服 | 0.2 | 2.5 | 46 |
| 加密黑匣子 | 0.2 | 3.0 | 32 |
| 光学棱镜舱 | 0.2 | 3.5 | 24 |
| 虹膜校准石碑残片 | 1.5 | 5.0 | 118 |
| 凝滞折射核心 | 0.5 | 8.0 | 38 |
| 未知折跃样本 | 2.0 | 6.0 | 88 |

自动化：`-HallLoopSmoke` 会为 14 类目录物资各播种 1 件内存库存（共 14 件）、生成缺失的机器/囤积处、自动抓取两件分别投入制氧仪和发电机，再投掷第三件并记录碰撞；该模式不写 `ER_RecycleStash.sav`。

## 7. 代码地图

| 系统 | 主要文件 |
|---|---|
| 任务规则 / 生成 / 结算 | `Source/EbbingRainbow/DroneSystem/RecycleGameMode.*` |
| 暗夜氛围 / 潜行四态 / 寻门与 Dread | `Source/EbbingRainbow/DroneSystem/RecycleGameModeAtmosphere.cpp` |
| 目录与旧布局纯逻辑自动化测试 | `Source/EbbingRainbow/DroneSystem/RecycleCatalogTest.cpp` |
| 局外成长目录 / 子系统 / 双轨测试 | `Source/EbbingRainbow/DroneSystem/RecycleUpgradeTypes.*`, `RecycleUpgradeSubsystem.*`, `RecycleUpgradeTest.cpp` |
| 大厅统一虹膜终端（四合一面板 + 页签映射测试） | `Source/EbbingRainbow/UI/Hall/ERIrisTerminalPanel.*`, `ERIrisTerminalTest.cpp` |
| 大厅终端 3D 机台入口 | `Source/EbbingRainbow/Hall/HallIrisTerminalActor.*`（复用 `HallDiegeticScreenActor.*`） |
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

回收玩法提供了缩小散布范围、自动指挥无人机并强制覆盖 14 类目录物资的烟测参数；它会检查类型/梯队数量、价格区间、模型加载及 T3/T4 声光参数：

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

大厅资源循环的自动化烟测（14 类各生成 1 件内存库存、检查真实模型加载、核对资源/库存增量、自动抓取/投入/投掷并记录碰撞，不写真实存档）：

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

目录与旧布局内存夹具也有纯逻辑自动化测试（支持编辑器/游戏客户端，不写库存档）：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" `
    "$PWD\EbbingRainbow.uproject" `
    "/Game/Battle/Maps/Lvl_Hall" `
    -game -nullrhi -nosound -unattended `
    -ExecCmds="Automation RunTests EbbingRainbow.Recycle.Day1Catalog+EbbingRainbow.Recycle.LegacyLayout+EbbingRainbow.Recycle.Day2Upgrades+EbbingRainbow.Recycle.Day2Persistence+EbbingRainbow.Recycle.Day3Terminal+EbbingRainbow.Recycle.Day3TerminalWidget" `
    -TestExit="Automation Test Queue Empty" -log
```

测试固定枚举 ID、3/4/4/3 梯队数量、价格曲线、区域可达性、全部网格/材质加载、历史累计估值、缺库存拒绝交易与旧布局序列化。内存夹具不代替由旧版本可执行文件实际生成的 `.sav` 验收。

**无头验证踩坑（2026-12-10 实测）**：

- `Automation RunTests` 的过滤器用 **`+`** 分隔多个测试；用逗号会被当成单个测试名，只匹配到第一个（`LegacyLayout` 会被静默跳过）。
- **`-RecycleSmoke` 跑完不会自动退出**：`FPlatformMisc::RequestExit` 只在 `-HallLoopSmoke` 流程末尾调用，回收烟测结算并返回大厅后会一直停在大厅，必须由外部等待日志出现 `mission finished` / `LoadMap Lvl_Hall` 后结束进程。`-HallLoopSmoke` 与 `-TestExit="Automation Test Queue Empty"` 则会自行退出。
- **Zen Storage Server 起不来时 UE 会在启动阶段直接退出**（日志停在 `Failed launch service ... on port 8558`，地图根本没加载，退出码却可能是 0）。本机无管理员权限无法安装 Zen 服务，加 `-NoZenAutoLaunch` 绕过即可。
- 在 **Git Bash** 里跑这些命令要加 `MSYS_NO_PATHCONV=1`，否则 `/Game/Battle/Maps/...` 会被 MSYS 路径转换成 `<Git 安装目录>/Game/...`，UE 加载不到地图、测试静默不执行。
- PowerShell 用 `&` 调 `UnrealEditor.exe`（GUI 子系统）**不会阻塞**，`$LASTEXITCODE` 也可能为空；要真正等待进程退出需显式 `Wait-Process -Name UnrealEditor -Timeout <秒>`。

## 9. 当前边界与下一步优先级

当前版本已经能完成回收闭环，但仍是原型，不应误认为完整经营模式：

1. **库存持久化仍是原型单槽**：独立 `-game` 写 `ER_RecycleStash.sav`，但尚未接入银河战役经济、多存档槽或经营管理界面。旧档测试保持固定枚举 ID 与旧布局内存夹具；正式旧 `.sav` 迁移仍应备一份真实旧档验收。
2. **入口仍是快捷键 + 终端按钮并存**：`R` 仍是原型快捷键，Day 3 终端顶栏已提供「出击回收」按钮（同一套出击流程）；独立的回收合同页面（接取委托、战前简报）仍未实现。
3. **收购清单尚未实现**：定时收购需求、特定垃圾涨价、阵营偏好与黑市风险仍待设计。
4. **Day 1 模型是灰盒母件**：14 类均已完成加载和玩法接入，但七种新增类型还不是专用精模；微光强度、模型尺寸和混音音量需要实机验收后精修。
5. **敌方仍无夺货逃跑行为**：敌机和货损已启用，但尚无真正抢走物资并带离战场的完整行为链。
6. **无人机指挥仍是单目标点选**：群体命令、高价值优先、返航护送与玩家倒地救援仍待扩展。
7. **大厅统一终端已实施，POI 仍未实施**：Day 3 四合一虹膜终端与大厅 `E` 键入口已完成（实机观感待验收）；场景 POI 与诱饵/HUD 抛光仍属 Day 4–6。

### 已知设计问题（2026-12 核对）

旧的"60s / 500 件 / 无敌人"诊断已不适用于当前代码：现在是 180s、38 件、3 架开局敌机加增援，且已有完整度损伤与资源出击消耗。Day 1 补齐了物资层级、搜索可见性与吊运决策，但单局决策密度仍需实机试玩评估；下一轮应优先做局外成长、分区 POI 与经济调平，而不是继续无差别堆物资数量。

Day 1 收尾复审（2026-12-10）另记两条实机验收时需一并处理的细节：

- **细光缝尺寸不随模型缩放**：`ARecycleJunkActor::InitializeSignalEffects` 用绝对尺寸（`18×1.2×0.8 cm` × `GlowScale`）摆放光缝，而 14 类的 `MeshScale` 跨度为 `0.12 ~ 1.35`，小比例母件（光学棱镜舱 `0.12`、虹膜校准石碑残片 `0.12`）上光缝可能超出模型轮廓；建议改为按包围盒比例推导。
- **材质与发光底材缺失只告警不判失败**：模型缺失会让烟测 `FAIL` 并报错（`UsesCatalogMesh`），但 `MaterialPath` 覆盖材质与 `M_WFC_Emissive` 发光底材加载失败时仅输出 `[RecycleCatalog] ... fallback` 警告、不影响 `PASS` 判定，实机看到「有光缝但不发光」时先查这条日志。
