# Ebbing Rainbow (虹不我与)

> **《虹不我与：股价挽救计划》 · UE 5.8 科幻多业务经营 / 金融黑色幽默原型**
>
> 玩家扮演市值仅剩 **1 亿**的**虹膜基金会 (Iris Foundation)** 总裁，在以《控制》式庄严神性美学包装的宇宙中，自由选择多种业务（垃圾回收、军事指挥、战棋比赛等，类似《深空当铺》的多职业自由经营）来挽救——或做空——自家公司的股价。

**本文只记录不随玩法迭代而改变的元信息**：项目定位、世界观、技术栈、UI 美学规范、跨设备环境补齐、文档导航。各玩法的规则、参数、代码地图与待办事项均已拆分到 [`Docs/`](Docs/)。

---

## 📚 文档导航

| 文档 | 内容 |
|---|---|
| [`AGENTS.md`](AGENTS.md) | **Agent 必读**：路径约定、构建命令、SteerAgents 用法、代码约定与已知坑、画面验证约定 |
| [`Docs/Gameplay_StockMarket.md`](Docs/Gameplay_StockMarket.md) | 股价终端与统一主循环（`Tab` 行情终端、局内外循环设计） |
| [`Docs/Gameplay_Recycle.md`](Docs/Gameplay_Recycle.md) | 无人机搜打撤模拟经营（`Lvl_Recycle` + `DroneSystem/`） |
| [`Docs/Gameplay_Legion.md`](Docs/Gameplay_Legion.md) | 银河军事指挥（`Campaign/` + `Lvl_Legion` + `Legion/`） |
| [`Docs/Gameplay_RelicDeck.md`](Docs/Gameplay_RelicDeck.md) | 大厅 9×9 卡牌驱动围棋科技考古解谜（`RelicDeck/`） |
| [`Docs/Audio_SacredMusic.md`](Docs/Audio_SacredMusic.md) | 程序化神性配乐系统（`Audio/ERSacredMusicSubsystem`） |
| [`Docs/Design_LegionVFXUpgrade.md`](Docs/Design_LegionVFXUpgrade.md) | 战场视觉特效与 UI 动效升级方案（**设计稿 · 待实施**） |
| [`Docs/Roadmap.md`](Docs/Roadmap.md) | 未来规划：军团战役路线、C++ 优化路线、三星球扩容、跨玩法待办 |
| [`Docs/Experimental_AITacticalCommand.md`](Docs/Experimental_AITacticalCommand.md) | AI 战术指令代理（毕业设计创新点，可一键剥离） |
| [`Docs/LegionSourceArchitecture.md`](Docs/LegionSourceArchitecture.md) | 军团 C++ 架构说明与性能基准数据 |
| [`Docs/PainterlyStyle.md`](Docs/PainterlyStyle.md) | Painterly 后处理风格说明 |
| [`Docs/Deprecated_WFC_Roguelike_Tactics.md`](Docs/Deprecated_WFC_Roguelike_Tactics.md) | 已废案：3D WFC + 种子化 DAG 航线图 + 4v4 卡牌/AP 回合制战棋 |

### 当前可玩原型一览

| 原型 | 入口 | 状态 |
|---|---|---|
| 股价终端 | 大厅 / 回收图内按 `Tab`（支持 2× 做多/做空、私房钱双轨与局内业绩驱动 K 线） | 可玩 |
| 虹膜终端 | 大厅走近终端机台按 `E`（装备改装 / 无人机编队 / 回收图鉴 / 虹膜股市四合一） | 可玩 |
| 无人机回收 | 大厅第一人称按 `R`（暗夜潜行搜打撤 / `F` 开关手电 / `C` 潜行躲探照灯 / 寻觅折跃传送门） | 主线可玩 |
| 围棋解谜 | 大厅走近棋盘按 `E`（或按 `L` 呼出 2D 面板） | 可玩 |
| 银河军事指挥 | 大厅走近控制台按 `E` | 可玩 |

早期 3D WFC + 肉鸽回合制战棋原型已作为废案归档，详见 [Docs/Deprecated_WFC_Roguelike_Tactics.md](Docs/Deprecated_WFC_Roguelike_Tactics.md)。

---

## 🗓️ 未来七日更新计划（暗夜搜打撤主线）

在已验证可玩的**「黑夜孤林搜打撤 × 关灯躲探照灯 × 寻觅巨构传送门 × 虹膜股市双轨元循环」**基础上，未来一周重点转向**内容堆料、局外成长闭环与冷峻沉浸抛光**，四大板块策划与每日排期如下：

### 四大核心策划支柱

1. **物资体系扩充（14 种 × 4 梯队，估值 `15–600`）**（`✅ Day 1 已完成`）：
   - 已将 [RecycleTypes.cpp](Source/EbbingRainbow/DroneSystem/RecycleTypes.cpp) 建为唯一真相源数据目录（`ERecycleJunkCatalog`），接入 **极重 / 极脆 / 微光与低频辐射** 词条、完整度指数折损与分区刷货权重；当前 7 种新增物资使用既有资产包灰盒母件，专用精模待后续替换。
   - **T1 废料 (`15–28`)**：锈蚀金属罐、受潮物资箱、旧渔具组件（沿用 `Fishermans_Cabin`）。
   - **T2 工业 (`45–85`)**：密封化工桶、受损散热器、工业蓄电池（微弱绿/蓝指示灯，可补大厅电力）、失效炮台伺服（`SciFiturretasset` 拆件）。
   - **T3 禁区精密 (`120–240`)**：精密齿轮遗珍、军用无人机核心、加密黑匣子、光学棱镜舱（`Fab/Sci-fi_Interior_20` 模块 + `AdvancedRealisticGlass` 玻璃罩，极脆高爆财报加成）。
   - **T4 异象圣物 (`380–600`)**：虹膜校准石碑残片、凝滞折射核心、未知折跃样本（`WFCKit` 黑曜石体块 + `M_WFC_Emissive` 细光缝拼装，带微弱冷青光与低频共鸣，无需扫描亦可肉眼摸黑辨识）。
2. **玩家局外成长系统（公款 × 私房钱双轨驱动）**（`✅ Day 2 底层与数值接入已完成`）：
   - 已新增 [RecycleUpgradeSubsystem.cpp](Source/EbbingRainbow/DroneSystem/RecycleUpgradeSubsystem.cpp)（`ER_RecycleUpgrades.sav` 存盘）与 `UStockMarketSubsystem` 持久化（`ER_StockMarket.sav`）：公司公账（`Coins`）升级正规军备，董事长做多/做空赚取的 `PrivateFunds` 解锁黑市潜行改装与内幕特权（开发期仍可用 `ER.UpgradeList / Buy / Set / Grant / Reset` 控制台指令核验；Day 3 起可在大厅「虹膜终端」内直接购买）。
   - **单兵暗夜装备**：战术手电改装（3 级：冷白标配 → 远射聚光 → 暗红潜行微光档，已接入且暗红档不触发暴露）、寒夜潜行服（蹲伏移速 `310 → 440` + 护甲/降噪，已接入）、便携声波诱饵（已完成解锁项与 `1/2` 枚、`10/12s`、`45/55m` 数值接口；投掷实体表现留待 Day 6）。
   - **无人机编队与绞盘**：编队扩容（`2 → 3 → 4 → 5` 架，受大厅维生短缺影响）、陀螺稳定绞盘（降低风摆碎货率与提升抗摔阈值）、黑市消音旋翼（降低拦截机对运货无人机索敌半径），均已接入。
   - **脉冲测向与金融杠杆**：静默窄波束测向（缩短 `Q` 冷却 `10s → 6s`、扩大探测并缩小惊敌半径）、大厅加工机效率倍率（`1.0× → 1.8×`）、高倍信用仓位（本金 `500 → 1500` / 杠杆 `2.0× → 3.5×`）与「公关压审（降 `AuditSuspicion`）」，均已接入。
3. **场景关卡与废弃建筑 POI（无 UI 环境叙事）**（`🟡 Day 4 灰盒已完成，碑林/遗迹待 Day 5`）：
   - **旧林区观测木屋 / 气象站（2–3 处，近中圈）**：残破木屋 + 倾斜天线塔 + 间歇闪烁的冷白应急灯，天然屋檐遮挡便于卡断探照灯视线。
   - **虹膜 07 号混凝土掩体（1–2 处，中圈高危区）**：`WFCKit` 粗野主义混凝土墙体 + `Fab/Sci-fi_Interior_20` 室内隔间 + 外围废弃炮台残骸（`SM_scifiturret`），高密度刷 T3 物资。
   - **坠毁运输机 / 无人机残骸带（1 处，中远圈）**：岩石焦土沟壑 + 倾斜黑曜金属舱体 + 电火花点光，开阔无遮挡的高风险核心区。
   - **黑曜石异象碑林（1 处，远圈禁区）**：5–7 根倾倒黑石巨柱环绕微光祭坛，每局稳定刷新 1 件 T4 异象圣物。
   - **5 处折跃传送门候补石环遗迹 + 旧电缆木杆引导线**：每局随机激活 1 处传送门（其余 4 处为熄灭的死门遗迹），并以断裂旧电线杆串联地标，构成天然暗夜导向。
   - **Day 4 灰盒已实装（2026-12-11）**：新增 [RecyclePoiActor.cpp](Source/EbbingRainbow/DroneSystem/RecyclePoiActor.cpp) 由 GameMode 在传送门落位后确定性生成 2 座观测木屋（38/46m 环带）、1 座 07 号混凝土掩体（64m）与 1 处坠毁残骸带（86m），贴地 + 坡度筛选并避让传送门；每处配无阴影冷白点光与同步闪烁发光件（应急灯间歇掉电 / 残骸电火花爆闪），墙/顶阻挡敌机 `WorldStatic` LOS 实现掩体卡视线脱战。黑石碑林、5 处石环遗迹与电线杆引导线按 Day 5 排期。
4. **UI 与沉浸体验优化**：
   - 局内探索期**动态渐隐 HUD**（静默巡航时按键提示与无人机坞降至 `35–45%` 透明）；准星聚焦物资拉出极细**微型档案浮标**（如 `04 // 加密黑匣子 · 极脆 · 估价 210`）。
   - **心跳边缘呼吸暗角**（`DreadIntensity > 0.7` 或探照灯边缘扫描时触发，替代冗余文字弹窗）。
   - **大厅统一「虹膜终端」**（`✅ Day 3 已完成`）：新增 [ERIrisTerminalPanel.cpp](Source/EbbingRainbow/UI/Hall/ERIrisTerminalPanel.cpp) 四合一全屏终端（装备改装 / 无人机编队 / 回收图鉴 / 虹膜股市），股市页托管现有 `UERStockMarketPanel`（被托管模式隐藏其顶栏），大厅入口为复用 3D 机台的 [HallIrisTerminalActor.cpp](Source/EbbingRainbow/Hall/HallIrisTerminalActor.cpp)（走近按 `E` 推镜进入，机台已摆放至 `Lvl_Hall`）。

### 七日执行排期

| 日期 | 状态 | 每日主题 | 核心交付物 | 验收标准 |
| :--- | :---: | :--- | :--- | :--- |
| **Day 1** | **✅ 已完成** | **物资数据化与 14 种物资扩充** | 可扩展物资目录（4 梯队 / 微光 / 辐射声 / 区域标签）、14 种模型接入与价格曲线（`15–600`） | 已提交基线 `506e26a9`；全量构建、`Day1Catalog`/`LegacyLayout` 与双烟测通过（新 7 类当前为灰盒母件） |
| **Day 2** | **✅ 已完成** | **局外成长底层 + 4 条升级树** | `URecycleUpgradeSubsystem` 存盘与公款/私房钱（`ER_StockMarket.sav`）双轨扣费，4 条树数值全链路接入 | 已完成实现与全量构建；`Day2Upgrades`/`Day2Persistence`（4/4）与双烟测通过（声波诱饵留待 Day 6 接实体） |
| **Day 3** | **✅ 已完成** | **大厅统一「虹膜终端」UI** | `UERIrisTerminalPanel` 四合一全屏终端 + `AHallIrisTerminalActor` 大厅 `E` 键 3D 机台入口；顶栏常驻双轨资产与「出击回收」 | 全量构建通过；`Day3Terminal`（页签覆盖 10 项升级 / 14 类物资）与 `Day3TerminalWidget`（真实建树 + 逐页切换）连同 Day 1/Day 2 回归 6/6 通过；机台已摆放至 `Lvl_Hall` 并实机验证入口/退出（含「离开终端」按钮退出修复） |
| **Day 4** | **✅ 已完成** | **场景 POI 灰盒与废弃建筑（上）** | `ARecyclePoiActor` 代码生成 2 座观测木屋、07 号混凝土掩体与坠毁残骸带，配微弱闪烁冷灯；GameMode 贴地/坡度筛选落位并登记物资排除区 | 全量构建通过；`Day4Poi` 连同 Day 1–3 回归 7/7 与双烟测通过（POI 4/4 落位，实测坡度 73–176cm），掩体墙/顶经 `WorldStatic` LOS 卡断探照灯与锁定；夜游剪影与灯光观感待实机验收 |
| **Day 5** | **⬜ 待实施** | **黑石碑林、5 处传送门遗迹与分区刷货** | 远圈黑曜石碑林 + 5 处石环遗迹（1 活 4 死）+ 旧电线杆引导线；`ScatterJunk` 按 POI 分区权重刷货 | 掩体与碑林稳定产出高阶货与 T4 圣物，每局寻门有明确路线节奏 |
| **Day 6** | **⬜ 待实施** | **局内 UI 极简抛光 + 潜行小工具** | 动态渐隐 HUD、准星微档案标签、心跳边缘暗角、手电暗红潜行档与声波诱饵 | 全程少文字自解释，靠光影、声音和标尺即可完成潜行搜刮撤离 |
| **Day 7** | **⬜ 待实施** | **经济数值调平、混音微调与回归测试** | 调平 3–5 局经济与股价波动曲线、微调 BGM/3D 嗡鸣混音、补充 `-RecycleSmoke` / `-HallLoopSmoke` 回归 | 连打多局体验节奏顺滑，全量构建与自动化烟测零报错通过 |

---

## 🛠️ 跨设备 Clone 与环境补齐说明

1. **Git LFS 拉取**：本项目资产均由 Git LFS 管理，克隆前请先安装 `git-lfs`，拉取后执行：
   ```powershell
   git lfs install
   git lfs pull
   ```
2. **大厅 `Sci-fi Interior 20` 8K 贴图未入库（需从 Fab 补齐）**：
   - `Lvl_Hall` 使用的房间壳体模型 `Content/Fab/Sci-fi_Interior_20/Sci_fi_interior_20.uasset` 及 12 个材质球已随仓库提交；
   - 其配套的 45 张 8K 贴图（`*_BaseColor / *_Normal / *_Roughness / *_Metallic / *_Emissive.uasset`，总计约 **1.64 GB**，含 3 张 >100 MB 单文件）已通过 `.gitignore` 排除。
   - 在新设备上请从 **Fab** 下载 **`Sci-fi Interior 20`**，将贴图放回 `Content/Fab/Sci-fi_Interior_20/` 即可恢复大厅完整质感（缺贴图不影响房间结构、碰撞与所有玩法运行）。
3. **外部插件 `SteerAgents`**：
   - `EbbingRainbow.uproject` 启用了独立仓库插件 `SteerAgents`（通过目录联接 `Plugins/SteerAgents -> <SteerAgents 仓库>` 挂载，未随本仓提交）。
   - 新设备克隆后，可先克隆 `SteerAgents`（到工程根目录 `SteerAgents/` 或父目录同级），再运行一键交接脚本自动检查并完成环境变量、`Plugins/SteerAgents` 联接、`EditorSettings.ini` 与 Python 客户端配置：
     ```powershell
     powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
     ```
   - 不需要编辑器自动化工具时，也可在 `EbbingRainbow.uproject` 中临时将其设为 `"Enabled": false`。
4. **第三方插件 `SpinePlugin`**：源码与所需资产已随仓库提交于 `Plugins/SpinePlugin/`，新设备直接用 UE 5.8 编译即可。

> 路径约定、构建命令、SteerAgents 操作方式与全部已知坑见 [`AGENTS.md`](AGENTS.md)。

---

## 🌌 世界观与核心设计

**一句话钩子**：**用最庄严神圣的冷峻神殿和圣咏，一本正经地救市、做空自家公司、故意把活儿演砸，甚至卷款跳槽改写游戏标题。**

```
┌─────────────────────────────────────────────────────────────────────────┐
│ 虹膜基金会总署大厅 (Lvl_Hall) · 随时按 TAB 接入银河证券实时竞价终端     │
│ - 顶层目标：挽救（或操盘）仅剩 1 亿市值的虹膜基金会                     │
│ - 自由选择业务路线（类《深空当铺》多职业）：垃圾回收 / 军事指挥 / 战棋  │
└───────────────────────────────┬─────────────────────────────────────────┘
                                │ 建仓做多 / 秘密做空 / 接取业务合同
                                ▼
┌─────────────────────────────────────────────────────────────────────────┐
│ 局内多业务实机执行                                                      │
│ - 做多局：认真搬运高价废料、赢下战术委托，推高营收与市场信心            │
│ - 做空局：秘密做空自家股票，进图演一场"合情合理的意外惨败"砸盘套现      │
└───────────────────────────────┬─────────────────────────────────────────┘
                                │ 结算写入财报、股价与个人资金
                                ▼
┌─────────────────────────────────────────────────────────────────────────┐
│ 资本运作与 Meta 转折                                                    │
│ - 个人私房钱用于加杠杆、博彩外围、低位抄底或携带巨款跳槽到竞争对手      │
│ - 跳槽 Meta：离开虹膜基金会后，主菜单游戏标题、徽标与阵营身份直接切换   │
└─────────────────────────────────────────────────────────────────────────┘
```

- **自由兼容多业务玩法**：玩家以基金会总裁身份按偏好自由挑选工作——既可带无人机进异星山谷清道夫式打捞（`Lvl_Recycle`），也可接取三方阵营军事外包（`Lvl_Legion`），或后续切入抽象棋子战棋赛事；所有业务最终统一汇入**公司营收、市场舆论与实时股价**。
- **做多与做空的反向玩法张力**：除了传统的"认真打赢拉升股价"，还支持**做空自家公司后故意打输**（如刻意让无人机吊运贵重核心坠毁、在战场上合理溃败）来收割下跌收益；未来配套双轨钱包（公司市值 vs 个人私房钱）、退市红线与稽查风险控制。
- **跨阵营跳槽与 Meta 演出**：积累巨额个人资金后可直接携带资产跳槽至竞争企业，主标题与阵营身份同步变更，老东家则变成可被反手做空或打捞清算的对手。

### 阵营与市场

| 实体 | 初始市值 | 说明 |
|---|---:|---|
| 银河共享单车集团 | 2.00 万亿 | 自由领 |
| 帝国核武器美容公司 | 1.80 万亿 | 泰拉帝国 |
| **虹膜基金会** | **1.00 亿** | 玩家所属 |

三大阵营：泰拉帝国（`Empire`）、边缘自治领（`Dominion`）、自由叛军（`Rebels`），共同瓜分 6 个星区。基金会的口号是**「我们面向全银河提供军事指挥服务」**。

> ✅ **当前实现状态**：`Lvl_Recycle` 无人机搜打撤的**暗夜潜行寻门循环**、**虹膜股市双轨驱动**、**Day 1 的 14 种四梯队物资目录与声光体系**、**Day 2 局外成长双轨底层（`URecycleUpgradeSubsystem`、`ER_StockMarket.sav` 持久化与 4 条升级树数值接入）**，**Day 3 大厅统一「虹膜终端」四合一界面（装备改装 / 无人机编队 / 回收图鉴 / 虹膜股市 + 大厅 `E` 键 3D 机台入口）**，以及 **Day 4 场景 POI 灰盒（2 座观测木屋 + 07 号混凝土掩体 + 坠毁残骸带，代码生成并配闪烁冷灯）**均已实装并完成自动化回归（虹膜终端机台已摆放至大厅并完成实机入口/退出验证；POI 夜游观感待验收）；军团战场等其他业务接入与 Day 5–7 的碑林遗迹、分区刷货、声波诱饵实体抛光按排期顺次推进。详见 [Docs/Gameplay_StockMarket.md](Docs/Gameplay_StockMarket.md) 与 [Docs/Gameplay_Recycle.md](Docs/Gameplay_Recycle.md)。

---

## 🎨 UI 美学与动效规范（Arknights × Control: Resonant）

《虹不我与》全场景 UI 采用 **明日方舟式机能未来主义平面设计** 融合 **《控制：共振》式粗细巨幅排印对比**，整体气质服务于 **静谧、庄严、有神性** 的视觉目标，并以纯 C++ Slate GPU 矢量绘制 + 零分配物理弹簧动效追求性能与平面精度的上限。

### 0. 分层设计铁律：3D 环境直挂纯白阴影排印 × 全屏终端「白底墨字彩条」× 禁止中英文并存

界面按**空间层级**严格区分两套视觉载体，使真实 3D 建筑/战场与全屏指挥终端各得其所：

**① 3D 环境直挂 HUD — 《控制：共振》式「高对比纯白文字 + 黑色错位立体阴影」**：
凡直接悬浮于真实 3D 场景之上的常驻 HUD（大厅标题与第一人称交互 HUD `UERHallHUD` / `UERHallButton`、军团战场 3D HUD `ULegionHUDWidget` / `ALegionHUD` / 右上「接入 AI」按钮、战终「胜利 / 失联」覆盖层），**一律取消白底卡片与暗色矩形盒**，将建筑空间与自然战场完整让渡给画面主体：
- **纯白排印 + 错位黑影立体感**：主体采用高纯度石膏白粗体汉字（`#FCFCFA`），底层叠加同字形黑色错位立体阴影（向右下偏移 `1.5×2` 至 `5×7 px`，阴影透明度 `0.80–0.90`），在强光石材、晴空云层、深色地面与草地阴影上均能形成锐利可读的浮雕对比；
- **巨细对比与垂直排印网格**：大厅左上 **`124 pt`** 巨型粗体「虹不我与」（`(5, 7)` 立体阴影）与左下 **`21 pt`** 紧凑菜单文字（「继续游戏 / 开始新游戏 / 读取存档 / 设置」）形成约 **6:1** 的巨幅尺度反差，上下文字左缘精准对齐同一垂直基线；悬停时左侧淡入带黑影的 `3×18 px` 纯白竖标并配合弹簧轻微右移，按压时阴影收紧至 `(1, 1.5)` 形成物理按陷反馈，禁用态以 `0.42` 透明度保持清晰；
- **工程统一入口**：UMG 文本调用 `ERUI::ApplyResonantText`（按字号自动匹配阴影偏移量），轻量按钮调用 `UERActionButton::SetResonantHudStyle(true, bLeftAlign)`，Canvas 世界标牌调用 `ALegionHUD::DrawResonantText`。

**② 全屏功能终端与面板 — 「白底墨字彩条」与暗曜石底幕**：
进入全屏/模态功能界面（虹膜指挥终端 `UERGalaCommandPanel`、全屏人员档案 `UERPersonnelPanel`、旧战斗面板）时，按钮与信息栏目保留高反差**「白底墨字彩条」**：反白石膏底 + 极墨黑粗体字 + 左侧 3–4px 《虹不我与》光谱条（或阵营/状态单色点睛条）+ 45° 切角 + 四角对准刻度（对应 `ERUI::MakeBoneCard` / `ERUI::StyleBoneFrame` / 默认 `UERActionButton`）；黑白等高线战略地图上的部队标牌采用极简暗曜石半透底板 + 纯白阴影字以适配高对比等高线底图。骨白底上的状态墨色须加深（危险 `(0.62, 0.04, 0.02)`、琥珀 `(0.58, 0.31, 0.0)`、冷蓝 `(0.02, 0.30, 0.62)`)。

**③ 禁止中英文同时出现**：同一控件（按钮、栏目、标题、副标、提示、番号牌）内**只允许中文**，不得再配英文副标、英文遥测码或「中文 // ENGLISH」式双语；大厅及战场直挂 HUD 已全部清理四角英文标尺与副标，仅允许保留阿拉伯数字、键盘键位标识（`E`、`M`、`Alt`、`Shift`、`WASD` 等）与第三方产品专名（如 `DEEPSEEK`）。
- 兵种/势力代号一律用中文简称（`ERGalacticMeta::GetClassCode` → 重盾/长戟/刃兵/射手），番号用旅级中文序数（`第一旅`、`第二旅`、`敌第一旅`、`自治领第一旅`）；货币单位写「银河币」。

### 1. 色彩铁律：黑 — 白 — 点睛彩（`DA_ERUITheme`）

严格控制画面色相面积：**90%+ 面积为哑光黑曜石、纯正石膏白与中性灰阶，高饱和彩色仅作为焦点标尺、虹彩窄条、阵营/学派色点与危险态点睛**；拒绝廉价的均匀霓虹发光与软萌圆角渐变。

| 语义角色 | `DA_ERUITheme` 属性 | 线性空间参考值 (Linear RGBA) | 使用场景 |
| :--- | :--- | :--- | :--- |
| **哑光黑曜石底板** | `InkPanel` / `ObsidianElevated` | `(0.008, 0.009, 0.012, 0.92)` / `(0.018, 0.020, 0.026, 0.94)` | 切角面板、主碑、手牌、铭牌、AI 终端底板 |
| **极深纯墨 / 全屏底幕** | `PureInk` / `InkScrim` | `(0.006, 0.007, 0.009, 1.00)` / `(0.004, 0.005, 0.007, 1.00)` | 反白按钮文字、全屏人员档案与结算底幕 |
| **石膏白四阶层次** | `Bone` / `Secondary` / `Tertiary` / `Ghost` | `(0.92, 0.92, 0.90)` @ `1.00 / 0.62 / 0.36 / 0.16` | 主标题、反白主 CTA、正文、微标、1px 发丝线 |
| **折射暖金（主点睛）** | `Accent` | `(0.96, 0.56, 0.04, 1.00)` | 当前焦点、分割线锚块、状态高亮 |
| **冷青 / 控制朱红** | `AllyMark` / `EnemyMark` (`DangerColor`) | `(0.05, 0.56, 0.94)` / `(0.84, 0.05, 0.03)` | 我方/敌方 3px 阵营色条、扣血尾迹、中止/警报 |
| **三段虹彩窄光谱** | `PrismStart` → `PrismMid` → `PrismEnd` | 冷青 → 折射暖金 → 控制朱红 | 3–4px 极细主碑/终端/全屏顶边虹彩标线（呼应片名《虹不我与》） |

### 2. 双字体排印与《控制：共振》巨细对比

通过复合字体资产 `/Game/UI/Fonts/F_ERUI_Composite` 自动分流，**禁止在蓝图中裸绑单一 `UFontFace`**：
- **英文与全部数字**：统一使用 **Linux Biolinum Bold**（`FF_LinBiolinum_Bold`，源文件 `Content/UI/Fonts/Source/LinBiolinum_RB.ttf`），赋予古典人文碑铭与精密仪器并存的锐利气质；
- **中文正文与标题**：统一使用 **Noto Sans SC** 双字重（`FF_NotoSC_Regular` / `FF_NotoSC_Bold`）；
- **夸张字阶对比规范**：在所有文字主导的场面，将 **巨幅粗体主标题/关键数值** 与 **较小的中文粗体微标** 成组配对（英文微标已按 §0 禁用，下表英文示例为历史写法）：

| 字阶 | 典型字号 | 字重与字距 (Tracking) | 典型落点 |
| :--- | :--- | :--- | :--- |
| **Micro 微标** | `8–9 pt` | Regular，`+200 ~ +360` | 英文遥测码（`OPERATOR DOSSIER // SQUAD MANIFEST`、`PRTS // NEURAL TACTICAL LINK`）、属性小标、四角坐标 |
| **Caption / Body** | `10–13 pt` | Regular / Bold，`+20 ~ +160` | 技能说明、战报日志流、图例、按钮副标 |
| **Title / Metric** | `18–32 pt` | Bold，`+10 ~ +140` | 大厅菜单项（`21 pt` 纯白阴影）、面板标题、人员档案属性数字（`30 pt`）、终端按钮主字 |
| **Display 碑文** | `38–54 pt` | Bold，`+40 ~ +140` | 战场 `端点星`（`44 pt` 阴影碑文）、航线图 `航线图`（`42 pt`）与 `01 / 10`（`38 pt`）、战斗 `HP` 巨字（`52 pt`） |
| **Hero / Watermark** | `92–180 pt` | Bold，`+20 ~ +320` | 大厅 `虹不我与` 主标题碑（`124 pt` 纯白 + `(5, 7)` 错位黑影）、军团结算 `胜 利 / 失 联`（`180 pt`）、人员档案姓名（`92 pt`）与背景水印（`148 pt` @ 4.5%） |

### 3. 纯 C++ Slate GPU 矢量图元库（`Source/EbbingRainbow/UI/Primitives/ERTechPrimitives.*`）

所有硬朗几何与机能装饰均由 `SLeafWidget::OnPaint` 直接提交 GPU 顶点，**零贴图拉伸模糊、零额外材质开销**，并在 UMG Palette `"ER UI|Tech"` 中暴露为可拖拽控件：
- **`UERTechFrame`**：支持四角独立 45° 切角（`FSlateDrawElement::MakeCustomVerts` 三角扇填充）、1px 锐利轮廓、顶部微高光发丝线、四角精密 L 形对准刻度（自动避让切角处改为 45° 加强斜杠）、单色或三段虹彩边条，以及悬停/入场斜向扫光；
- **`UERTechDivider`**：左侧实体锚块 + 1px 发丝延伸线 + 末端微型菱形，带 `0→1` 动态展开进度；
- **`UERPrismBar`**：3 段 6 顶点 GPU 线性光谱渐变条（水平/垂直通用）；
- **`UERCornerReticle`**：全屏四角精密光学刻度标尺与追踪英文编解码。

> **工程铁律**：`FSlateDrawElement::MakeCustomVerts` **禁止**传入无底层纹理的 `FCoreStyle::WhiteBrush`（`GetResourceHandle` 会返回无效句柄并静默跳过渲染），统一经 `ERUI::GetWhiteTexture()`（进程级纯白 `UTexture2D`）获取有效资源句柄。

### 4. 纯 C++ 零分配 UI 动效引擎（`Source/EbbingRainbow/UI/Motion/ERUIMotion.h`）

不依赖第三方插件，全套动效以零 `UObject`、零堆分配的值类型结构实现，确保高帧率与 UE 5.8 原生稳定：
- **非线性缓动 (`ERMotion::Ease`)**：`ExpoOut`（快出慢落，机能面板/入场主曲线）、`QuintOut`、`CubicOut`、`QuartInOut`、`CrispSettle`、`SolemnPulse`（克制庄严呼吸）；
- **子步进二阶阻尼弹簧 (`FERFloatSpring` / `FERVec2Spring`)**：120Hz 内部子步进防帧率抖动，内置 `Snappy`（按键反馈）、`Tactile`（卡牌悬停上浮 `-14px` & `1.06x` 缩放）、`Monumental`（庄严落位）、`Silky`（血条缓冲与扣血红尾迹）四套调校预设；
- **错峰序贯入场 (`FERRevealTrack`)**：按 `(Delay, Duration)` 编排顶栏、主体、按钮坞与分割线的建筑式逐级显影；
- **遥测译码 (`FERCipherReveal`)**：英文大写编号/代号专用，从左向右高速收敛并在 90% 进度处全部锁定（杜绝尾字停留乱码），收敛后零计算开销。

### 5. 现行场景界面布局规范

1. **空间站大厅 (`WBP_HallHUD` / `WBP_HallButton`)**：全面采用《控制：共振》式无底卡纯白阴影排印——左上 `124 pt` 巨型粗体「虹不我与」（配 `(5, 7)` 黑色错位阴影）与 `13 pt` / `15 pt` 基金会标语形成 6:1 尺度反差；左下同垂直基线对齐的四枚 `21 pt` 无框按钮（「继续游戏 / 开始新游戏 / 读取存档 / 设置」），悬停仅亮起左侧 `3×18 px` 带阴影竖标并轻微右移；读取存档抽屉以 `1 px` 建筑竖线隔开，观景提示、存档提示与第一人称终端提示（`E · 接入虹膜指挥终端`）均去除了底盒与旧四角英文标尺，将大片日光建筑圣殿完整留白。
2. **军团战场 3D HUD (`ULegionHUDWidget` / `ALegionHUD` / `UERAICommandPanel`)**：左上 `44 pt`「端点星」配虹彩竖条；左侧兵团列表与左下敌我兵力以 `3 px` 阵营色竖标 + 纯白错位阴影文字呈现，选中兵团亮起暖金竖标并右移；右上势力 Logo 下方常驻无底卡「接入 AI · 就绪」切换钮；战场内我方头顶旗标、敌方高空通天标牌、准星集火提示均改用 `ALegionHUD::DrawResonantText` 绘制纯白阴影文字与贴底细血条，战终定格为 `180 pt` 极简纯白「胜利 / 失联」。
3. **全屏人员档案 (`WBP_PersonnelPanel` / `WBP_PersonnelMemberRow` / `WBP_PersonnelStatCell`)**：100% 全屏黑曜石底幕 + 顶部通栏 3px 虹彩窄条；**左半屏（0%–56%）全高立绘舞台**采用 `TC_EDITOR_ICON` 无压缩 2K 透明底原画（`Content/UI/Textures/Source/IMG.PNG`），通过微负边距吃掉透明留白使人物与机甲顶天立地铺满左半屏且与背景零接缝；左下悬浮横向 4 干员切页坞（选中项反白高对比）；右半屏为 `92 pt` 姓名 + `148 pt` 淡水印 + `30 pt` 属性数字 + 四学派抗性色标与技能芯片。

### 6. UI 资产自动化重建脚本

全套字体、主题资产、2K 原画与 19 个 WBP 蓝图（含 `BP_BattleFloatingText`）均由幂等脚本 [Scripts/UI/upgrade_ui_arknights.py](Scripts/UI/upgrade_ui_arknights.py) 一键生成与校验（自动清除 `Content/UI/` 只读位并对 `EAL.save_asset` 返回值做强断言，防止静默保存失败）：

```powershell
# 确保已编译最新 C++ 且 UnrealEditor 处于运行状态（SteerAgents MCP 就绪）
python Scripts/UI/upgrade_ui_arknights.py
```

### 7. 战场标记的补充硬规则

以下四条由 [Docs/Design_LegionVFXUpgrade.md](Docs/Design_LegionVFXUpgrade.md) 第 2 节确立，适用于所有世界空间标记：

- **同屏只允许一个呼吸元素**（航线图「只有当前节点发光」铁律的推广）：其余标记静止，只在状态变化的瞬间动一次。
- **标记只有三档线宽**：细线 1.5 px、标准 2.5 px、强调 4 px，均为屏幕空间恒定宽度，由 `fwidth()` 保证，远近一致。
- **颜色语义固定**：冷青 = 我方，朱红 = 敌方，暖金 = 当前选中或焦点，骨白 = 中性命令（机动路线）。不为好看新增颜色。
- **标记表示「我方知道什么」，不表示「敌人在哪」**：敌军标记必须有情报来源（我方接敌、玩家目视、对方开火暴露），没有来源就不画。

---

## 🛠️ 技术选型与技术栈

| 模块 | 技术方案 | 优势说明 |
|---|---|---|
| **游戏引擎** | Unreal Engine 5.8 | 现代渲染管线、Lumen 动态全局光照、Substrate 材质系统 |
| **回收玩法** | Actor 状态机 + GameInstanceSubsystem | 无人机拾取/运输/交付状态清晰，回收库存可跨关卡携带 |
| **军团地形** | Landscape 局部战区切片 + 2D 坡度网格 | 兼顾自然地形表现、可通行性分析与战术寻路 |
| **UI 系统** | **UMG 蓝图套件 + C++ Slate 图元** | `WBP_*` 可视化蓝图承载布局，`UER*` C++ 控件内嵌 Slate leaf 矢量绘制与零分配弹簧动效 |
| **物理与动画** | Chaos Physics + Motion Warping | 真实死亡布娃娃物理模拟、平滑移动轨迹与动画打击同步 |
| **寻路与 AI** | Navigation System (RecastNavMesh) | 战术网格多线程寻路，动态障碍物规避 |

### Source 目录布局

`Core/`（ERLog 日志分类、ERDebug 统一开关、ERAssetCatalog 资产目录、ERCollisionChannels）、`Environment/`（LegionWeather）、`Battle/`、`Campaign/`、`DroneSystem/`、`Hall/`、`Legion/`（`Core/`、`Units/`、`Terrain/`、`FX/`、`Deployment/`、`Debug/`、`UI/`、`FPS/`）、`RelicDeck/`、`Stock/`、`Audio/`、`UI/`（按域分目录：`Common/`、`Hall/`、`Stock/`、`RelicDeck/`、`Campaign/`、`Recycle/`、`Battle/`、`Route/`、`Primitives/`、`Motion/`）、`Rendering/`、`Run/`、`WFC/`、`Spine/`、`Legacy/`、`Experimental/AITacticalCommand/`。

`#include` 一律用模块相对路径（如 `"Battle/Core/BattleManager.h"`），Build.cs 只挂模块根。详见 [`AGENTS.md`](AGENTS.md)「代码约定与已知坑」。

---

## 🎨 美术方向验收（当前画面问题清单）

- 不要盒子感：外圈向界外的墙正在改成低女儿墙/破碎边，做"漂浮沙盘"。
- 细节要有主次：地面瓦片按空间成区而不是逐格随机；发光条/道具密度受控（当前的 22% floor_light、34% prop 太吵）。
- 光照要有单一主光 + 体积雾 + 留白（深渊/云海），拒绝均匀粉紫环境光。
- 相关设计意图随时更新本节。

---

## 📄 许可与合规

- 配乐与声景为 100% 原创程序化 DSP 合成（包含 `/Game/Audio/Music/` 神性配乐与 `/Game/Audio/Recycle/` 22 条暗夜潜行 BGM 及 3D 工业/自然声景），零第三方版权、零 AI 生成，无需 Steam AI 内容披露，溯源见 [Content/Audio/Music/PROVENANCE.md](Content/Audio/Music/PROVENANCE.md)。
- 大厅房间壳体 `Sci-fi Interior 20` 来自 Fab，8K 贴图未入库，需自行下载。
