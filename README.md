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

赤砾星 Caldera、奥尼尔生态筒 Oasis、冰川星 Glacier 和子午环站 Meridian 沿四条椭圆轨道绕恒星 Sol 公转。玩家可以在旋转的筒壁上行走，驾驶小艇穿过零重力轴心，进入深空后锁定另一颗天体并匹配速度。单独打开 `/Game/Battle/Maps/Lvl_Orbital` 即可探索。

第三层采用**天体局部坐标**组织场景。扩大轨道间距时，地表建筑的相对位置和近景加载网格保持不变。详见[太空开放世界底层架构](#太空开放世界底层架构)和[内容接入指南](Docs/Orbital_Runtime.md)。

- **多向人工重力与 6DOF 零重力移动**：
  - `UOrbitalGravitySubsystem` + `AOrbitalGravityZone` 统一支持 `DirectionalBox`（任意 3D 朝向舱段重力，含 `1.25G ↓`、`90° 侧壁 →`、`180° 倒悬 ↑`）、`SphericalPoint`（Cube-Sphere 可降落巨构星球重力井，带高度衰减）及 `CentrifugalRing`（径向离心重力）。
  - 离舱进入 0G 太空后切换为自定义 `MOVE_Custom (ZeroG)` 全四元数无万向节锁控制，支持三轴喷气推进、360° 滚转、惯性阻尼开关、反向制动与开火牛顿反冲。
- **两颗非随机巨构星球（冰川星 `Planet_Glacier` ＋ 赤砾星 `Planet_Caldera`）**：
  - 采用[预烘焙的 16-bit 等距圆柱高度图](Content/Orbital/Heights/)（`glacier.u16`、`caldera.u16`）与 Cube-Sphere 焊接网格（`UOrbitalTerrainMesh` 通过 Blake3 `GetMeshId()` 隔离 Chaos 碰撞体缓存），配合双尺度世界坐标三平面材质 `M_OrbitalStrata`（冰川星配备冰盆高光与倾斜尘环，赤砾星配备多层撞击坑与低洼地热脉络，无大气球壳），地表布置极地观测站与斜向粗野主义勘测方尖碑。
- **分形粗野主义空间站、巨型离心回廊与随机卫星**：
  - 沿用第一层箱庭材质（`M_TemplePrecast`、`M_SanctumAshlar`、`M_TempleInlay`）与构件（`SM_SanctumArch`、`SM_SanctumTetra`、`frac_03`），引入面向 3D 任意法向面的 `FOrbitalPanelField` 递归 BSP 浮雕与写实透明玻璃材质 `MI_GlassClean_NoCaustic`。Meridian 内外两层环形甲板各有独立的径向引力区。四个公转主体各带一座由关卡种子驱动的卫星。
- **轨道与尺度配置**由 [`OrbitalStation.cpp`](Source/EbbingRainbow/Orbital/OrbitalStation.cpp) 读取。两颗行星和 Oasis 可在主体 Actor 上启用并编辑轨道，Meridian 通过 `UOrbitalOrbitComponent` 配置。运行时以轨道参数计算初始位姿。

- **Oasis 生态筒 · 大尺度地编技术路径（四层远景融合 + 实时流式）**：
  - 针对封闭旋转圆柱内壁（`2.49M m²`、对角线 `1.98 km`）无法使用平面 `ALandscape`、且静态 5% 烘焙“又稀又卡”的限制，采用**四层开放世界生态管线**（详参 [`Docs/Orbital_Redesign.md`](Docs/Orbital_Redesign.md)）：
    1. **三层圆柱面实时流式草花（`UOrbitalMeadowStreamer`）**：与 `oasis_surface.py` 同源的预缓存三角面插值与道路 SDF，经 UE 5.9 `AddInstancesById` / `RemoveInstancesById` 挂载站体根节点分帧流式生成——近景 `0–72 m`（直接读取第二关 `LGT_MWAM_Grass` 100% 满密度 + 生态野花漂移与 `SM_MWAM_GrassA..D` 细草）、中景 `56–145 m` 与远景放大簇 `122–260 m`（中远景关闭 WPO 与阴影，筒外自动清零至 `0`）；出生点约 `129,281` 实例（较原 `475,920` 静态烘焙下降 `3.7×`，脚下密度提升约 `20×`）。
    2. **持久林地与灌木（`PCG_Oasis`，`41.88 MB → 1.46 MB`）**：扩充为 **全部 8 种冷杉**（`8,430` 株）+ **5 种 Megaplant 乔木 / 21 变体**（`2,346` 株：雪松 / 扁柏 / 黑桤木 / 银杏 / 吉野樱）+ **4 种 `SM_Bush` 灌木**（`2,057` 株）+ 开花虎杖 `Shrub_Japanese_Knotweed`（`531` 株）；树木裁剪拉满至 `2200–2600 m`（灌木 `500–750 m`），保证整筒树木全程不消失。
    3. **UE 5.9 Nanite 形态保留**：`SM_Fir_Tree_01..08` 与 `SM_Bush_*` 启用 **`VOXELIZE`**（解决 900 m 对面筒壁冷杉抽稀“消失”问题），全部草花启用 **`PRESERVE_AREA`**；全部植被切用站体局部风材质（`/Game/Orbital/Foliage`）。
    4. **远景地表宏观着色器（`M_OasisMeadow`）**：三尺度草地贴图 + 草浪与林荫色调 + 有机草肩土径 + 动态粗糙度，并按公转不变的相机距离在 `65–260 m` 平滑淡入远景野花漂移与微噪点（自发光 `0.24 → 0.045`）。
  - **公转与引力性能治理**：默认关闭 `Sol` 恒星 25 km 全向六面 VSM 阴影（`bCastSolarShadows = false`），为引力场采样添加平方距离早退，强制关闭 `SM_Oasis` / `Meridian` 壳体及全部植被的动态 NavMesh、Lumen SDF 与光追 TLAS 更新，并按距离滞回控制 `AxialLight0..4` 显隐；`Lvl_Orbital.umap` 由 `62.30 MB` 降至 `1.61 MB`，真实 D3D12 烟测总耗时由 `118.6 s` 降至 **`18.8 s`（提速 `6.3×`）** 且材质/Nanite/NavMesh 告警清零。
- **零重力敌机、藏品与终局目标**：外太空与碎裂环脊巡逻着零重力弹幕无人机（`ASanctumDrone`），击毁无人机与部分信标核心后会掉落 0G 悬停的黑白渐变藏品立方体（按 `F` 打开三选一构筑）。沿琥珀色太空路标追击并摧毁全部 **9 个信标核心**（`AOrbitalTargetCore`），连战模式下自动结算并返回大厅 `Lvl_Hall`。

> **已知问题（待办）**
> - **Oasis 植被局部风场的可见摆动**：`/Game/Orbital/Foliage/`（由 [`Scripts/Orbital/build_orbital_foliage_wind.py`](Scripts/Orbital/build_orbital_foliage_wind.py) 生成，运行时代码在 `Source/EbbingRainbow/Orbital/OrbitalHabitat.cpp`）已把 `SimpleGrassWind` 的风场采样从世界坐标换成 `LocalPosition(Primitive)`，消除了公转导致的世界坐标风场抖动。局部化后摆动只由 `Time` 项驱动，现已在**轨道专用实例**上调大：`MI_OrbitalTreeLeaves` / `MI_OrbitalGroundCover`（`WindWeight (S) 0.1→0.4`、`Leaf Wind Speed 0.25→0.8`）、`MI_OrbitalBushLeaves`（`0.35 / 0.75`）、`MI_OrbitalGrass`（`MW_WindIntensity 0.2→0.7`、`MW_WindSpeed 0.5→1.2`），其它关卡原版材质未动。如需再调强弱/快慢，改脚本中 `set_scalar(...)` 即可。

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
| [`Docs/Orbital_Runtime.md`](Docs/Orbital_Runtime.md) | **太空开放世界运行与内容接入** · 轨道尺度、参考系切换、局部实例批次、按需生成 Actor 与扩容测试 |
| [`Docs/Orbital_Redesign.md`](Docs/Orbital_Redesign.md) | **第三关重构与大尺度地编方案**：球面高度图、双尺度三平面材质、Oasis 四层远景生态（三层圆柱面实时流式草花 + Nanite `VOXELIZE`/`PRESERVE_AREA` + `M_OasisMeadow` 远景着色器）、公转/引力性能优化与实测对比 |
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

### 太空开放世界底层架构

**星系坐标描述天体在哪里，天体局部坐标描述物件在地表或舱内的哪里。** 例如，Oasis 停机坪只需记录相对生态筒的位置。空间站绕恒星运行时，停机坪、舱壁和引力区共用同一个运动根节点 `AOrbitalOrbitPivot`。玩家按 `B` 召回时，系统用当前根节点的位姿计算出生点。

#### 每帧如何更新轨道与角色

1. **求解所有天体的运动。** [`AOrbitalStageActor`](Source/EbbingRainbow/Orbital/OrbitalSceneBuilder.cpp) 在物理模拟前推进双精度时钟。[`FOrbitalKeplerOrbit`](Source/EbbingRainbow/Orbital/OrbitalSolarSystem.cpp) 根据同一时刻的轨道参数解析求出位置、姿态、线速度和角速度。顺行空间站的角速度包含轨道切线转向和轴向自转。全部状态写入 `FOrbitalBodyRuntime` 后，才移动各天体根节点。
2. **确定角色由谁携带。** [`AOrbitalCharacter`](Source/EbbingRainbow/Orbital/OrbitalCharacter.cpp) 先按上一参考系随动，再由[引力子系统](Source/EbbingRainbow/Orbital/OrbitalGravitySubsystem.cpp) 一次采样选出主引力场。进入天体引力区时，角色随天体平移和旋转。离开引力区但仍在捕获范围内时，只跟随平移。当前天体有 45 m 的额外退出余量，减少边界附近的反复切换。
3. **切换参考系时保持世界速度连续。** 参考系在角色位置的速度等于天体质心速度加上 `ω × r`，其中 `r` 从天体中心指向角色，仅共转时计入旋转项。切换时按 `新相对速度 = 旧相对速度 + 旧参考系点速度 − 新参考系点速度` 换算。[移动组件](Source/EbbingRainbow/Orbital/OrbitalMovementComponent.cpp) 在手动随动时抑制引擎重复施加基座运动，避免跳跃时再次叠加公转速度。

#### 增加天体上的物件

| 内容 | 运行方式 | 接入位置 |
| :--- | :--- | :--- |
| 地表、主体轮廓、碰撞、引力区、任务核心 | 常驻并随根节点移动，保留远距离射击和着陆所需的几何与目标 | [`FOrbitalBuilder`](Source/EbbingRainbow/Orbital/OrbitalBuilder.cpp) |
| 大量重复的刚性构件 | 缓存局部包围盒。仅发生公转或自转时，直接变换整批包围盒 | [`UOrbitalLocalISM`](Source/EbbingRainbow/Orbital/OrbitalLocalISM.h) |
| 可反复生成的灯具和近景装饰 | 按玩家在天体局部空间的位置生成与回收 Actor，内置灯具见 `FOrbitalBuilder::Lamp` | [`UOrbitalDetailSource` 与 `UOrbitalDetailGrid`](Source/EbbingRainbow/Orbital/OrbitalDetailGrid.h) |
| Oasis 草花 | 按筒壁分块从近到远构建，细草独立维护覆盖范围，同一帧按品种合并提交实例 | [`UOrbitalMeadowStreamer`](Source/EbbingRainbow/Orbital/OrbitalMeadowStreamer.cpp) |

[局部网格](Source/EbbingRainbow/Orbital/OrbitalDetailGrid.cpp)以当前单人玩家的 Pawn 为加载中心。每格边长 **200 m**，跨格时查询周围 **3 × 3 × 3** 个格，已加载物件额外保留一圈。所有天体合计每帧最多处理 **24 次**创建或销毁操作，按帧轮换优先处理的天体。远处仍保留放置记录和类引用，类资产继续驻留内存。需要保留的血量、拾取记录和任务进度应由常驻系统管理。

#### 扩容与验证

从工程根目录运行[轨道烟测](Scripts/Orbital/orbital_smoke.ps1)。`-ScaleTest` 只在本次测试进程中将四条轨道的半长轴和周期同时放大 **100 倍**，保持公转线速度量级。关卡根据轨道远点和捕获范围下调 `KillZ`，避免倾斜轨道穿过默认销毁平面。

```powershell
& ./Scripts/Orbital/orbital_smoke.ps1 -ScaleTest
& ./Scripts/Orbital/orbital_smoke.ps1 -Fps 60 -Profile
```

[扩容烟测](Source/EbbingRainbow/Orbital/Tests/OrbitalSmoke.cpp)已在约 **708 km** 的系统范围内通过随动、飞行、着陆和射击检查。独立网格测试注册 **10,012 条放置记录**，验证附近 12 个 Actor 分批生成、折返时恢复、远离后全部回收。`-Profile` 采集前 18 秒的 CSV 数据，`-Fps` 指定固定模拟步长。测试使用 NullRHI，不测量 GPU 渲染帧率。

### 特色管线：可扩展箱庭生成与无头烟测

- **可扩展箱庭生成管线（`SanctumPlan` ＋ `Sanctum/Architecture/`）**：`SanctumPlan` 通过双随机流确定性规划双路汇合的 7/9/11 室房间图并做图论可达性校验（楼层拓扑与单室 `DetailSeed` 解耦）；`FSanctumRoomRegistry` 将 10 类箱庭拆分为可注册生成器与有序装饰 Pass，外观由 `UInstancedStaticMeshComponent` 合批，行走面/掩体与装饰细节碰撞分离。
- **多层级无头自动化烟测**：覆盖 [`Scripts/Sanctum/sanctum_smoke.ps1`](Scripts/Sanctum/sanctum_smoke.ps1)（10,000 组规划 + 实景碰撞/Recast 导航 + 输入闭环）、[`Scripts/Sanctum/campaign_smoke.ps1`](Scripts/Sanctum/campaign_smoke.ps1)（山谷到轨道连战回大厅闭环）与 [`Scripts/Orbital/orbital_smoke.ps1`](Scripts/Orbital/orbital_smoke.ps1)（支持 `-ScaleTest`、`-Fps` 和 `-Profile`）。

### Source 目录布局

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 一律使用模块相对路径（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Campaign/` | **跨关六大核心公共底座**：跨关状态与战役流（`ERRunSubsystem`）、192 槽弹丸对象池（`ERProjectilePoolSubsystem`）、统一生命组件（`ERHealthComponent`）、通用第一人称角色底座（`ERFirstPersonCharacter`）、平级三层模式与分层 HUD 基类（`ERLayerGameModeBase`、`ERLayerHUD`）、独立无头烟测驱动（`Tests/ERSmokeDriverSubsystem`） |
| `Sanctum/` | **肉鸽 FPS 主线（第一、二层与通用战斗实体）**：楼层规划（`SanctumPlan`）、建筑管线（`Architecture/`）、数据总表（`SanctumCatalog`）、角色与步枪（`SanctumCharacter`、`SanctumRifle`）、弹幕无人机与共用池弹丸（`SanctumEnemy`）、物理黑白渐变藏品掉落（`SanctumRelicDrop`）、程序化音效（`SanctumAudio`）、过渡加载屏（`SanctumLoadingScreen`）、大厅接驳台（`SanctumDispatchActor`、`SanctumDispatchPanel`）、圣殿/山谷局内循环与 HUD（`SanctumGameMode`、`NatureGameMode`、`ASanctumHUD`、`ANatureHUD`）、烟测实现（`Tests/SanctumSmoke.cpp`、`Tests/CampaignSmoke.cpp`） |
| `Orbital/` | **第三层 · 轨道失重区（`Lvl_Orbital`）**：轨道运动与局部内容加载（`OrbitalSolarSystem`、`OrbitalDetailGrid`、`OrbitalLocalISM`）、通用重力场与采样服务（`OrbitalGravityZone`、`OrbitalGravitySubsystem`）、6DOF 零重力移动与四元数第一人称控制（`OrbitalMovementComponent`、`OrbitalPlayerController`、`OrbitalCharacter`）、分形粗野主义空间站/离心回廊/星球建造（`OrbitalBuilder`、`OrbitalStation`、`OrbitalTerrain` / `OrbitalTerrainMesh`、`OrbitalEditableActors`、`OrbitalSceneBuilder`）、奥尼尔生态筒与圆柱面三层实时流式草花（`OrbitalHabitat`、`OrbitalMeadowStreamer`）、程序化喷气音效（`OrbitalAudio`）、HUD 遥测与路标（`OrbitalHUD`）、轨道模式入口（`OrbitalGameMode`）及轨道烟测实现（`Tests/OrbitalSmoke.cpp`、`Tests/OrbitalViewSmoke.cpp`） |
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
