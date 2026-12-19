# 🗺️ 历史规划归档（Roadmap）

> **状态：历史早期原型资料（已归档）。** 当前《虹不我与》已正式定位为**UE 5.9 太空 FPS + RPG 游戏**（玩法参考《元气骑士》《雨中冒险 2》《星际拓荒》，核心模块为 `Campaign/` + `Sanctum/` + `Orbital/`，当前核心关卡为 `Lvl_Cosmos`），详见 [`README.md`](../../README.md) 与早期原型总档案 [`Legacy_Prototypes.md`](Legacy_Prototypes.md)。
>
> 以下保留大兵团银河战役与多玩法时期的进展记录供参考。军团特效升级方案见 [Design_LegionVFXUpgrade.md](Design_LegionVFXUpgrade.md)。

## 大兵团银河战役（历史原型 · 当时进展与规划）

- [x] **首颗行星局部随机战区出生与局势条件抽选**：已在 `Lvl_Legion` 落地 8 个空间分离候选战区、任意交战轴向旋转（`FLegionOrientedBand` + `GetBattleBasis`），并接入委托 `TacticalProfile` + 星区 `ConflictIntensity` + `DangerRating` 评分筛选。
- [x] **动态天气与气象光照系统（首版）**：已落地 `FLegionWeatherSystem` 6 套预设、星区/烈度加权抽选、侧光太阳动态调谐、`ExponentialHeightFog` 雾效及 `ALegionHUD` 雨丝/余烬层。
- [ ] **局部战区边界视觉提示**：沿 `DeployCenter ± 160m` 四周补充克制的地面边界标识或 HUD 越界警示（目前角色与兵团坐标钳制已生效）。
- [ ] **战场视觉特效与 UI 动效升级**：子弹改为由模拟数据驱动的光弹（Shader 绘制，命中与枪口接 Niagara）；敌军标记改为「只标我方已知的敌军、只在指挥态显示」；战术标记由 Canvas 线条改为贴花、贴地带状网格与轴向面片；主线界面补齐动效。完整方案与交接须知见 [Design_LegionVFXUpgrade.md](Design_LegionVFXUpgrade.md)。
- [ ] **三星球开放世界扩容与编辑器离线扫描器 (`ULegionArenaZoneCatalog`)**：制作另外两颗 `2km~4km`（`2017×2017` ~ `4033×4033`）Gaea 开放世界母图并将扫描打标固化为 `#if WITH_EDITOR` 资产生成工具。
- [ ] **复用 3D WFC 生成战区战术建筑 & 气象 Niagara 升级**：在平缓节点接入小尺度 `AWFC3DArenaHost` 掩体工事，并将 HUD 降水/余烬升级为世界空间 Niagara 粒子。

### 军团 C++ 优化路线

以不改变战斗行为为前提。当前已完成地形寻路、部署与调试代码拆分；以下为后续计划，架构边界和采样方法见 [LegionSourceArchitecture.md](LegionSourceArchitecture.md)。

> **2026-12 方向修正**：按「士兵表现层技术选型铁律」（见 [Gameplay_Legion.md](Gameplay_Legion.md) 第 2 节），HISM 已禁用于战斗士兵表现，原第 1 条（HISM 变换更新优化）随之废止——骨骼路径成为唯一优化对象。已完成的 HISM 不变量 hoisting 保留在代码中不再演进，后续视骨骼路径实测决定是否删除整条实例化路径。

1. ~~优先优化实例化士兵（HISM）的变换更新~~（已废止，见上方方向修正）。
2. **拆分单兵模拟与表现写入**（已完成）：骨骼组件写入与 `DriveSoldierAnimation` 已移入 `WriteSkeletalSoldierRepresentation` 统一表现阶段。
3. **骨骼兵性能标尺已建成**（`-LegionPerf` + `-LegionForceSkeletal`，方法与基准见 [LegionSourceArchitecture.md](LegionSourceArchitecture.md)）：固定种子、全军突击、俯瞰最坏机位采样 10s 帧耗时并输出手工计时归因。
4. **游戏代码层优化已完成**（2026-12 二轮，行为经自检+近景截图回归验证）：
   - 命中模型纯数学化——逐兵物理命中胶囊永久废除（375 兵空烧 ~3.5ms/帧物理场景同步），玩家投射物/爆炸与士兵子弹统一走数学胶囊扫描（`ScanProjectileSoldierHit` / `ApplyExplosionToEnemySoldiers`），命中精度经 `[BulletHitSelfTest]` 验证不变；
   - 贴地静止收敛跳过（`ConformToTerrain`，~1.1ms）、士兵骨骼组件 `OnlyTickPoseWhenRendered`（视野外骨骼机器归零，第一人称实战收益大）、移动士兵变换写入按相机距离降频（50m+/120m+ 分带）、驻立士兵写入跳过、远距手枪隐藏。
   - **实测结论（192 兵/方俯瞰最坏）**：帧 35.8→29.1ms，game 线程 30.9→27.9ms，其中军团游戏代码仅 ~1.8ms（microAI 0.21 + skelRep 0.50 + bullets 0.22 + 团务）——**剩余 game 成本 ~93% 是引擎逐骨骼组件机器（骨骼矩阵收尾/上传/组件 tick 分发），游戏代码侧已无油水**。
5. **后续方向按此数据决策**：①再扩规模只有 ISKM 原型一条路（每兵一组件的引擎固定税不可逾越）；②GPU/渲染已上升为平行瓶颈（GPU ~26ms、空场景植被基线 ~17ms）——士兵阴影距离剔除、骨骼 LOD 减骨、植被/地形渲染预算属资产与设置层课题；③若既不扩规模也不做 ISKM，~150 总兵编制在第一人称实战可保 60fps（俯瞰最坏机位不代表真实游玩视角）。
6. **更大规模交火证明有收益后，再考虑空间索引**：原 384 兵样本中友军射界检查与弹道模拟分别约 **0.09** 和 **0.08 ms/帧**，优先级低；若引入索引，保留原有候选和命中顺序。
7. **单独测量进场耗时**：评估延后部署期的 `3072×3072` 战略图细节纹理烘焙，生成前用现有低一档纹理兜底。冷启动的资产注册表扫描与地图烘焙分别计时，不把启动等待计入战斗帧耗时。

**验收**：用相同种子、兵力和交战场景做前后对照，再开渲染检查移动、交火和死亡表现。无渲染数据只用于定位 CPU 开销，不代表实际渲染帧率或已取得的提速。

### 🌍 场景技术路径：开放世界随机局部战区出生（3 星球 / 3 开放世界）

> **核心设计原则**：不在运行时强行程序化重塑 `ALandscape`（UE 5.8 原生 `Landscape` 高度图与碰撞在打包后只读，运行时自建网格又难以媲美 `MWLandscapeAutoMaterial` 与原生草丛质感），而是打造 **「少量高完成度开放世界母图 × 参数化局部战区切片 × 银河局势条件抽选」** —— 既保住远景群山、自动植被混合与 `ULegionDeployScreen::PrioritizeGrassCreation` 的流送性能，又让每次接取委托都像降落在全新战场。

1. **三星球 / 三开放世界母图规划（1 关卡 = 1 星球地貌生态）**
   - 用 Gaea 制作 3 张大尺度原生 `ALandscape` 世界（实测现有 `1km×1km` 约可容纳 8 个半重叠战区，后续星球建议直接采用 `2017×2017` ~ `4033×4033` 即 `2km~4km`，单场截取 `320m × 320m` 局部战区，四周天然环绕连绵远景群山）：
     - **星球一 · 温带高山草甸/针叶林**（当前 `Lvl_Legion` / `IslandExample` 风格，已跑通 8 点位局部随机）；
     - **星球二 · 寒带雪峰/苍白裂隙**（复用 `MTL_MWAM_Landscape_MountainRangeExample`）；
     - **星球三 · 荒漠矿带/戈壁台地**（复用 `MTL_MWAM_Landscape_DesertExample`）。
   - `UGalacticCampaignSubsystem::AcceptAndDeployContract` 按合同的 `TargetSectorId` / 星球生态路由 `OpenLevel` 至对应开放世界，6 大星区可共享并按各自氛围配置区分昼夜与雾效。

2. **战区生成点预生成（编辑器离线扫描与战术打标）**
   - 避免运行时盲随机坐标把部队刷在悬崖或死路中，通过离线扫描遍历开放世界，对所有候选 `(DeployCenter, BattleAxisYaw)`（8 方位）按与 `FLegionTerrainGrid` 一致的规则采样评估，后续固化为 `#if WITH_EDITOR` 工具生成 `ULegionArenaZoneCatalog` 资产：
     - **硬性准入校验**：我方/敌方部署带与延迟空降带的坡度合乎可通行阈值，且三条纵向战线车道经坡度/连通校验，自动淘汰绝壁/孤岛死点；
     - **量化战术特征标签**：自动计算每个候选战区的 `WalkableRatio`（开阔度）、`ReliefSpanCm`（垂直高差）、`PlayerHighGroundDeltaCm`（攻防单向高地差）等指标。

3. **银河局势与委托参数条件抽选（已实现首版）**
   - `ALegionGameMode::StartPlay()` 依据当前 `FGalacticContract` 与星区 `FGalacticSector` 动态评分筛选：
     - **委托战术倾向 (`ELegionTacticalProfile`)**：高地固守 / 仰攻夺高 / 峡谷伏击 / 开阔机动 / 均衡野战分别加权对应高差与开阔度区间；
     - **星区冲突烈度 (`ConflictIntensity`) / 危险星级 (`DangerRating`)**：高烈度/高星级优先拉高崎岖高差战区权重；
     - **确定性抽选**：取评分 **Top-3 候选池** 后由 `FRandomStream(Contract.TerrainSeed)` 抽取最终 `(DeployCenter, BattleAxisYawDeg)`，兼顾战术意图与种子可复现。

4. **战线轴向参数化与局部边界兼容（已实现首版）**
   - 已解除 `ALegionGameMode` 中 `DeployCenter` 取整张地形中心、战线固定 `-Y/+Y` 与相机固定 `InitialYawDeg = 90°` 的限制：用 `BattleAxisYawDeg` 构造局部 `(Forward, Right)` 基底布置我方/敌方战线、延迟空降点、指挥官朝向、`ALegionForest` 的 `FLegionOrientedBand` 清空区及三车道连通性校验。
   - **战略图映射零改造**：`FLegionTerrainGrid`、`WorldToMinimapUV`、`BuildMinimapPixels` 及 AI 战术终端保持"正北（+Y）朝上"不变，只随 `DeployCenter` 移动采样窗口；后续沿战区边缘补充可视化战术边界指示。

5. **动态天气与气象光照系统（已实现首版，待补全 Niagara 粒子）**
   - 按星球生态、星区 `ConflictIntensity`、`DangerRating` 与 `TerrainSeed` 加权抽取 6 套气象预设（`清冽晨曦`、`烈阳正午`、`残阳暮色`、`山岚浓雾`、`阴云骤雨`、`战火硝烟`）：
     - **光照与雾效**：程序化调节 `DirectionalLight`（围绕战线侧光旋转以雕琢山脊阴影）、`SkyLight`（`RecaptureSky`）、`ExponentialHeightFog`（雾密度、高度衰减与散射色）与 `PostProcessVolume`；
     - **降水与地表响应**：当前通过 `ALegionHUD` 绘制轻量雨丝/余烬与 `ALandscapeProxy::SetLandscapeMaterialScalarParameterValue` 联动（后续升级为相机跟随 Niagara 粒子并接入射程/视野规则）。

6. **复用 3D WFC 生成战区战术建筑与林地掩体（天然物理遮挡与寻路融合）**
   - **WFC 建筑模块复用**：复用项目既有的 3D WFC 框架（`AWFC3DArenaHost` / `WFC3DSolver` / `WFCKit` 与 `Futuristic` 材质套件），在非部署区的平缓高台或交通节点处以小规模 `Scale`（如 `3×3`~`6×6` 格）按 `TerrainSeed` 随机坍缩生成**前哨碉堡、矿区精炼塔、中继站遗迹、残垣工事**（底部加设贴合地形坡度的基座裙边防浮空），风格与规模受星区类型和工业化程度控制；
   - **自然植被与掩体**：同步叠加 **`ALegionForest` 种子化林地**（已实现）与 **巨石掩体群（`SM_MWAM_StoneA~D` HISM）**；
   - **玩法管线零割裂**：只要在 `FLegionTerrainGrid::Build()` 之前生成 `ECC_WorldStatic` 的 WFC 建筑碰撞，2D 坡度/障碍寻路网格、等高线战略图以及 `ALegionGameMode::SimulateBullets` 的弹道射线遮挡都会**自动识别这些建筑墙体作为真实掩体与绕行障碍**。

## 历史主循环待办（2026-12 核对）

以下只保留当前仍成立的跨玩法缺口；回收、股市和资源保养的已完成链路不再作为待办重复列出。

### 1. 军团与棋盘尚未接入股市后果链

- [x] 回收已把实际营收、市场预期差、货损、撤离方式和击毁敌机数写入 `UStockMarketSubsystem`。
- [x] 财报事件已压缩日常随机噪声、生成实体 K 线；总裁私房钱、2 倍杠杆多空和稽查风险已接入回收结算。
- [ ] 将军团声望/战果和棋盘破译/技术成果转成统一的基本面因子。当前它们不写股价。

### 2. 单局决策密度仍需实机调平

- [ ] **回收**：Day 1 已完成 14 类四梯队、区域权重、完整度价格和差异化吊运，Day 4 已落地三处 POI 灰盒锚点；下一步依靠 POI 分区刷货（Day 5）和试玩调平，而不是重复“降数量/开敌机/加完整度”。
- [ ] **军团**：用已有真实弹道参数重建四兵种差异，恢复战术决策空间。详见 [Gameplay_Legion.md](Gameplay_Legion.md) 第 4 节。
- [ ] **棋盘**：把破译结果接入主线经济，作为技术护城河解锁新业务线。详见 [Gameplay_RelicDeck.md](Gameplay_RelicDeck.md)。

### 3. 局外成长与补给压力待形成长期节奏

- [x] 出击已各消耗 0.8 天氧气/电量，短缺会减少出勤无人机，机器投入会真实扣库存。
- [x] Day 2 局外成长底层（`URecycleUpgradeSubsystem`）、双轨扣费/存盘（公账 + 私房钱 `ER_StockMarket.sav`）及 4 条升级树全链路接入已完成。
- [x] Day 3 大厅统一「虹膜终端」四合一界面与 `E` 键 3D 机台入口已完成（`UERIrisTerminalPanel` + `AHallIrisTerminalActor`，实机观感待验收）；继续调平长期消耗、加工效率和风险收益。

> **原则**：可持续的流程长度唯一来源是「每一局的结果改变下一局的输入」，不追求单局更长。
