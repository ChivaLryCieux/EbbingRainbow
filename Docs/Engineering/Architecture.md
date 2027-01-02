# 架构与源码地图

本文记录当前太空 FPS + RPG 主线的公共子系统与模块边界。当前核心关卡是 `Lvl_Cosmos`（含其圣匣）；`Lvl_Woodland`、`Lvl_Sanctum` 是场景测试关卡，其中 `Lvl_Sanctum` 与轨道圣匣共用 `ASanctumEncounter`、生成器和视觉装配。实际玩法见[试玩指南](../Sanctum/Sanctum_Gameplay.md)，空间实现见[圣殿空间设计](../Sanctum/Temple_Interior.md)与[轨道运行架构](../Orbital/Orbital_Runtime.md)。

## 顶层六大架构支柱

随着背包、NPC 对话、多武器库、圣匣箱庭、地表/轨道双 Boss 与大尺度星系公转的陆续接入，工程按**单向分层、领域与世界代理分离、热点零每帧扫描 / 零高频 GC** 的原则收敛为六大核心架构支柱：

```mermaid
flowchart TB
    Data["1. O(1) 数据目录与持久化底座\nER*Catalog (TMap + ER.ReloadCatalogs) · UERSaveSubsystem"]
    Domain["2. 跨关领域子系统 (GameInstance)\nERRun · ERInventory(50格) · ERWeapon · ERDialogue"]
    Runtime["3. 世界运行时底座 (World)\nERModalInput(统一模态/Esc/Token锁) · ERWorldRegistry(O(1)自注册)\nERProjectilePool · UArenaEffectsPool · IERCombatEnemy / IERBossHUDProvider"]
    Host["4. 无缝星系与遭遇宿主\nLvl_Cosmos(天体局部坐标系/公转显著性/Meadow流送) · ASanctumEncounter · Boss 遭遇"]
    Present["5. 视听表现层\nERVisor::FBatch(凹面矢量帧合批) · 进程级 PCM 音频池 · ERSacredMusic"]

    Present --> Runtime
    Present --> Domain
    Host --> Runtime
    Host --> Domain
    Runtime --> Domain
    Runtime --> Data
    Domain --> Data
```

| 架构支柱 | 核心模块 / 入口 | 解决的关键问题与设计约定 |
| :--- | :--- | :--- |
| **1. 数据驱动与持久化底座** | `ERItemCatalog` · `ERWeaponCatalog` · `ERRelicCatalog` · `ERDialogueCatalog` · `UERSaveSubsystem` | 4 张业务表统一三级加载（CSV → DataTable → C++ 兜底）+ `TMap` O(1) 查找 + 开发期 `ER.ReloadCatalogs` 热重载；`UERCharacterSaveGame` / `UERWorldSaveGame` 协调存档与新局重置。 |
| **2. 统一模态栈与输入锁** | `UERModalInputSubsystem` · `AERLayerPlayerController` · `AERLayerHUD` | 背包（50 格 + 右键菜单）、NPC 对话、武器库、藏品三选一与结算共享 `ResolveActiveModal` 优先级与 `HandleEscape` 链路；移动/视角锁定使用具名 Token 边沿计数，杜绝嵌套暂停泄漏与 Esc 竞态。 |
| **3. O(1) 实体注册与对象池战斗** | `UERWorldRegistrySubsystem` · `UERProjectilePoolSubsystem` · `UArenaEffectsPoolSubsystem` | 拾取物、NPC、武器站自注册并按 `ItemId` 共享材质（零每帧全图 `TActorIterator`）；弹丸、Boss 导弹、预警环与冲击波全池化复用，消除高频 `SpawnActor` / 同步 `LoadObject` / MID GC 抖动。 |
| **4. 通用 Boss 与多舞台战斗** | `IERCombatEnemy` · `IERBossHUDProvider` · `AQueenBoss` · `AOrbitalSpiderBoss` · `ASanctumEncounter` | 统一地表 FPS Boss、轨道巨构 Boss 与未来 Skiff 太空巨型 Boss 的血条/阶段刻度/音乐威胁度协议；轨道静系弱点命中强制 `ER_TRACE_BATTLELOS` 遮挡校验；圣殿守卫采用分帧交错避障与一次性贴地预警环。 |
| **5. 大尺度公转与显著性流送** | `AOrbitalStageActor` · `UOrbitalLocalISM` · `UOrbitalMeadowStreamer` · `FOrbitalReliquary` · `UOrbitalDetailGrid` | 天体局部坐标系 + 局部材质采样铁律；PCG 植被启用保守包围盒；Oasis 草花流送带滞回与整筒完成态锁存；远距天体大气/岩板/圣匣/信标按距离显著性与脏标记门禁更新。 |
| **6. 批处理凹面 HUD 与零 GC 程序化音频** | `ERVisor::FBatch` · `AOrbitalHUD` · `UERProceduralAudioSubsystemBase` · `UERSacredMusicSubsystem` | 凹面面罩矢量图元帧级合批并复用 Scratch 缓冲，缓存静态轨道与折行、节流血条与光源 LOS；程序化 DSP 音效底座支持进程级 PCM 缓存与 64 槽池化复用（详见[程序化 DSP 音效底座](../AudioVisual/Audio_ProceduralSFX.md)）。 |

## 共享底座与单向依赖边界

轨道关、圣匣与场景测试关卡共享以下六组设施。宿主只提供场景接入与生命周期，不另建状态、输入、藏品或结算真相源。依赖关系严格遵守单向原则（由 [`Scripts/Common/check_include_boundaries.py`](../../Scripts/Common/check_include_boundaries.py) 静态校验）：**`Orbital/Framework/` 为零游戏层依赖的可复用公转+自定义重力底座，只允许 `#include` UE 引擎头文件与自身目录；非 `Tests/` 的 `Campaign/` 文件不 `#include "Sanctum/..."` 或 `"Orbital/..."`；非 `Tests/` 的 `Sanctum/` 文件不 `#include "Orbital/..."`；所有活跃模块不 `#include "Legacy/..."`。**

1. **跨关状态、持久化与事件闭环（`Campaign/ERRunSubsystem` + `Campaign/ERSaveGame`）**  
   `UERRunSubsystem`（`UGameInstanceSubsystem`）集中管理生命、生命上限、藏品叠层、`FERComputedStats` 动态属性（含 `WeaponDamage`、`FireRateMult`、`ReloadSpeedMult`、`MagazineBonus`、`MoveSpeedMult`、`JetpackFuelMult`）、重试快照和 Travel 参数解析；`UERSaveSubsystem` 提供 `UERCharacterSaveGame` / `UERWorldSaveGame` 持久化读写、`ResetAllForNewCampaign` 跨子系统协调重置与开发期统一热重载命令 `ER.ReloadCatalogs`。受击/死亡通过 `OnPlayerDamaged` / `OnPlayerDied` 委托广播，由 `AERLayerGameModeBase` 响应受击反馈与死亡停控；遗物目录热重载通过 `FERRelicCatalog::OnCatalogReloaded` 自动重算属性。

2. **O(1) 数据驱动目录与属性管线（`Campaign/ER*Catalog` + `Sanctum/SanctumCatalog`）**  
   `ER::Campaign` 下的四大目录（`FERRelicCatalog`、`FERItemCatalog`、`FERWeaponCatalog`、`FERDialogueCatalog`）统一采用「非 Shipping 热读 CSV → 打包回退 `UDataTable` → C++ 默认表兜底」三级加载，并内置 `TMap` O(1) 索引；`FSanctumCatalog` 聚焦圣殿房型与怪物表并转发遗物查询。数据维护见[圣殿数据总表](../Sanctum/Sanctum_Catalog.md)。

3. **统一 FPS 角色、Boss 协议与战斗组件栈（`Campaign/ERFirstPersonCharacter` + `ERHealthComponent` + `ERCombatInterfaces`）**  
   `AERFirstPersonCharacter` 提供第一人称骨架、视角、移动及武器/生命虚钩子，不依赖 `Sanctum/` 或 `Legacy/`；`UERHealthComponent` 承接伤害并同步到 `UERRunSubsystem` 与 `OnDamaged` 事件；`IERCombatEnemy` 与 `IERBossHUDProvider` 为 HUD/音乐/底座提供统一普通敌人与多阶段 Boss 只读协议（`AQueenBoss`、`AOrbitalSpiderBoss`、`AOrbitalOasisBoss` 及后续太空巨型 Boss 共用）。  
   在 `Lvl_Cosmos` 中，`AOrbitalCharacter` 已拆分为四个职责正交的组件：`UOrbitalReferenceFrameComponent`（星体参考系随动、速度守恒、引力采样与姿态对齐）、`UOrbitalJetpackComponent`（6DOF 推力、燃料、Caldera 引力井与阑宿五热危害）、`UOrbitalTargetingComponent`（天体目标锁定与相对速度遥测）与 `UOrbitalZiplineRiderComponent`（激光滑索挂载、三类模式滑行、换边与脱离惯性衰减）。

4. **O(1) 实体注册表、交互查询缓存、对象池与零 GC 程序化声景（`ERWorldRegistrySubsystem` + `ERInteractionSubsystem` + `ERProjectilePoolSubsystem` + `ERCombatVFX` + `ArenaEffects` + `Audio/`）**  
   - `UERWorldRegistrySubsystem`（`UWorldSubsystem`）承接 `AERItemPickup`、`AERNPCActor`、`AERWeaponStation` 自注册与按 `ItemId` 共享的拾取物 MID 缓存，消除每帧全图 `TActorIterator` 扫描。  
   - `UERInteractionSubsystem`（`UWorldSubsystem`）作为藏品掉落/武器台/NPC 交互与 LOS 判定的单一真相源，按 60ms 窗口复用 `ECC_Visibility` 射线快照（`QueryInteractables`、`IsNPCVisibleCached`），消除 HUD 绘制与 `[F]` 交互的重复探测。  
   - `UERProjectilePoolSubsystem`（`UWorldSubsystem`）以 `TSet` O(1) 托管 192 槽弹丸池与共享发光/脉冲材质缓存；`UERCombatVFX`（`UTickableWorldSubsystem`）池化并帧合批枪口/命中火花（零空载 Tick）；`UArenaEffectsPoolSubsystem` 池化 Boss 导弹、地面预警环与冲击波。  
   - `Core/ERAssetCatalog`（`UGameInstanceSubsystem`）提供静态泛型 `UERAssetCatalog::Load<T>` 与失败路径负缓存（`FailedPaths`），集中消除热路径重复 `LoadObject` 与缺资产反复磁盘回退。  
   - `Audio/ERCombatAudio`（`USanctumAudioSubsystem`）与 `UOrbitalAudioSubsystem` 共用 `UERProceduralAudioSubsystemBase`：内置 2 阶 RBJ Biquad 滤波、非对称软饱和与粗野主义混凝土混响原语，进程级共享不可变 `TSharedPtr<const TArray<TArray<int16>>>` 16-bit PCM 合成波形（跨 PIE 零拷贝）并池化 64 槽带回收宽限期的 `USoundWaveProcedural`，支撑 6 类武器轮循开火与全战斗/轨道声景（零外部采样、零战斗期 GC 抖动，详见[程序化 DSP 音效底座](../AudioVisual/Audio_ProceduralSFX.md)）；`UERSacredMusicSubsystem` 实时驱动跨层配乐（脏检查音量写入）。

5. **统一模态栈、输入路由与职责归位的宿主与轨道子系统层（`ERModalInputSubsystem` + `ERLayerPlayerController` + `ERLayerGameModeBase` + `Orbital/*Subsystem`）**  
   - `UERModalInputSubsystem`（`UWorldSubsystem`）作为全屏模态优先级（`ResolveActiveModal`）、`Escape` 统一关闭链路（右键菜单 → 背包/对话/武器库/星图 → 宿主暂停）与具名 Token 输入锁（`SetInputLockToken`，支持保留失重/飞船速度的 `bStopMovement` 控制与延迟 PC 重放）的唯一真相源，确保绘制与输入一致且杜绝 `IgnoreMove/LookInput` 计数泄漏。  
   - `AERLayerPlayerController`（`Campaign/ERLayerPlayerController`）承接 `EnhancedInput` 映射注册、输入模式/光标切换与每帧按键/模态命中路由；`AOrbitalPlayerController` 继承该基类并放开 6DOF 俯仰/滚转限制。  
   - `UERRewardSubsystem`（`Campaign/ERRewardSubsystem`）托管掉落物生命周期、拾取检测与确定性种子驱动的三选一弹窗状态。  
   - `AERLayerGameModeBase` 收敛为关卡生命周期、加载屏（`Campaign/ERLoadingScreen`）、态势查询与事件响应基类，通过虚钩子协调 `ASanctumGameMode`、`ANatureGameMode`、`AOrbitalGameMode`。  
   - `Lvl_Cosmos` 轨道专属横切能力已抽离为三个 `UWorldSubsystem`：  
     - `UOrbitalZiplineSubsystem`（`Orbital/OrbitalZiplineSubsystem`）：托管所有 `UOrbitalPillarLinks` 自注册与单帧缓存瞄准查询（`FindAimedZipline`），供 `AOrbitalHUD` 与 `AOrbitalGameMode` 共享；  
     - `UOrbitalSolarLightingSubsystem`（`Orbital/OrbitalSolarLightingSubsystem`）：接管恒星/绿洲局部平行光（`CanopySun` / `LocalSolarSun`）与 3 组光函数 MID，在 `TG_PostUpdateWork` 单次帧守卫同步；  
     - `UOrbitalFrontEndSubsystem`（`Orbital/OrbitalFrontEndSubsystem`）：接管标题/Esc 暂停前端流程与弱引用安全调试动作，使用 `"FrontEnd"` Token 暂停且不清空失重/飞船速度。  
   - `AOrbitalStageActor`（`Orbital/OrbitalSceneBuilder`）聚焦双精度轨道时钟、远距天体显著性调度、`OrbitalTargetCore` 静系命中、根化材质表与局部流送；所有天体特化机制按 `FindBodyForActor` / `FindBodyByKind` 解析而非硬编码索引。  
   - `UERSmokeDriverSubsystem`（`Campaign/Tests/ERSmokeDriverSubsystem`）隔离非 Shipping 烟测；[`ASanctumEncounter`](../../Source/EbbingRainbow/Sanctum/Encounter/SanctumEncounter.h) 承载 `Lvl_Sanctum` 与第五轨道圣匣共用的箱庭规划、守卫、试炼、门禁、掉落与场景构件。

6. **帧级合批分层 HUD（`Campaign/ERLayerHUD` + `UI/Visor/ERVisor`）**  
   `AERLayerHUD` 通过 `ERVisor::FBatch` 将单帧白色抗锯齿矢量图元合批提交并复用 Scratch 缓冲，缓存对话折行并节流世界空间敌人血条遮挡射线；`AOrbitalHUD` 缓存静态开普勒轨道与共享彩虹干涉网格并节流轴灯 LOS。轨道面罩投影、高清抗锯齿矢量/2× 曲面文字与薄膜彩虹干涉见[凹面面罩式 HUD](../AudioVisual/Visor_HUD.md)。

## Source 目录布局

所有路径下表均相对 `Source/EbbingRainbow/`。`EbbingRainbow.Build.cs` 只挂模块根，所有 `#include` 使用模块相对路径（如 `"Orbital/Framework/OrbitalGravityZone.h"`、`"Campaign/Host/ERLayerGameModeBase.h"`）。

| 目录 | 子目录与职责 |
| :--- | :--- |
| `Core/` | 最底层公共原语：`ERLog`、`ERDebug`、`ERAssetCatalog`、`ERCollisionChannels` |
| `Audio/` | 程序化 DSP 音效底座（`ERProceduralAudioBase`）、`ERCombatAudio`（`USanctumAudioSubsystem`）与 `ERSacredMusicSubsystem` |
| `Rendering/` | `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather`、`ERLightFilaments`，跨关统一参数化/组合化 VFX 底座（`ERPrismVFX`、`ERVFXTypes`、`ERVFXLibrary`、`ERVFXSubsystem`），以及基于 UE 5.9 `GeometryScripting` 的曲线粗野主义巨构建筑系统 `Architecture/`（`ERMonumentTypes`、`ERMonumentGeometryOps`、`ERMonumentBaker`、`AERMonumentActor`） |
| `UI/` | `Common/`（含 `ERMuralPool`）、`Primitives/`、`Motion/`、`Visor/`（凹面面罩投影与高清抗锯齿绘制器）、`FrontEnd/`（`ERHallHUD`、`ERHallButton`） |
| `Campaign/` | 跨关公共底座，按职责拆分为 6 个子目录：<br>• `Catalogs/`：`ERRelicCatalog`、`ERItemCatalog`、`ERWeaponCatalog`、`ERDialogueCatalog`<br>• `Combat/`：`ERCombatInterfaces`、`ERHealthComponent`、`ERCombatVFX`、`ERProjectile`、`ERProjectilePoolSubsystem`、`ERWeaponSubsystem`、`ERWeaponStation`<br>• `Host/`：`ERFirstPersonCharacter`、`ERLayerGameModeBase`、`ERLayerPlayerController`、`ERLayerHUD`、`ERLoadingScreen`、`ERModalInputSubsystem`<br>• `Progression/`：`ERRunSubsystem`、`ERSaveGame`、`ERInventorySubsystem`、`ERRewardSubsystem`、`ERRelicDrop`<br>• `World/`：`ERWorldRegistrySubsystem`、`ERInteractionSubsystem`、`ERItemPickup`、`ERNPCActor`、`ERDialogueSubsystem`<br>• `Tests/`：`ERSmokeDriverSubsystem`、`NPCDialogueSmoke` |
| `Sanctum/` | 圣匣遭遇与共享圣殿内容，拆分为 5 个子目录：<br>• `Architecture/`：`SanctumPlan`、`SanctumBuilder`、`SanctumPaneling`、`SanctumRoomDecorators`、`SanctumRoomRegistry`、`SanctumRooms_Core`、`SanctumRooms_Extended`、`SanctumStageBuilder`、`SanctumStructure`<br>• `Combat/`：`SanctumCharacter`、`SanctumProjectileWeapon`、`SanctumRifle`、`SanctumEnemy`、`SanctumDroneExhaust` / `Flight` / `Weapons` / `Wreck`<br>• `Encounter/`：`SanctumCatalog`、`SanctumEncounter`<br>• `Mode/`：`SanctumGameMode`、`SanctumHUD`、`NatureGameMode`、`NatureHUD`<br>• `Tests/`：`CampaignSmoke`、`InventorySmoke`、`SanctumDroneSmoke`、`SanctumSmoke`、`WeaponSmoke` |
| `Orbital/` | 轨道关，按「通用底座 + 玩法/天体」拆分为 10 个子目录：<br>• `Framework/`（**零游戏层依赖、可随时迁出为独立插件**）：`OrbitalFrameTypes`（`IOrbitalFrameProvider`）、`OrbitalKinematics`（双精度开普勒轨道/Pivot/运行时星体）、`OrbitalGravityZone`、`OrbitalGravitySubsystem`、`OrbitalReferenceFrameComponent`、`OrbitalMovementComponent`（通用 6DOF + 任意重力移动基类）、`OrbitalDetailGrid`、`OrbitalLocalISM`<br>• `Player/`：`OrbitalCharacter`、`OrbitalPlayerController`、`OrbitalPlayerMovementComponent`（Skiff/滑索扩展子类）、`OrbitalJetpackComponent`、`OrbitalTargetingComponent`、`OrbitalZiplineRiderComponent`、`OrbitalSkiff`、`OrbitalSkiffTrail`、`OrbitalSeismicBomb`<br>• `World/`：`OrbitalSolarSystem`（恒星/曝光标定）、`OrbitalSceneBuilder`（`AOrbitalStageActor` 实现 `IOrbitalFrameProvider`）、`OrbitalBuilder`、`OrbitalSkyBuilder`、`OrbitalSolarLightingSubsystem`、`OrbitalEditableActors`、`OrbitalTerrain`、`OrbitalTerrainMesh`、`OrbitalProjectileTargets`<br>• `Oasis/`：`OrbitalHabitat`、`OrbitalOasisHall`、`OrbitalOasisAtmosphere`、`OrbitalOasisGameplay`、`OrbitalOasisRuins`、`OrbitalOasisSunlight`、`OrbitalMeadowStreamer`<br>• `Caldera/`：`OrbitalCalderaChapel`、`OrbitalCalderaCrust`、`OrbitalCalderaFracture`、`OrbitalCalderaRift`、`OrbitalCalderaShifter`<br>• `Glacier/`：`OrbitalGlacierAtmosphere`、`OrbitalGlacierSite`、`OrbitalDustRing`<br>• `Structures/`：`OrbitalStation`、`OrbitalReliquary`、`OrbitalSatellite`、`OrbitalMonolithCube`、`OrbitalPillarLinks`、`OrbitalZiplineSubsystem`<br>• `Combat/`：`OrbitalSpiderBoss`、`OrbitalTargetCore`<br>• `Mode/`：`OrbitalGameMode`、`OrbitalHUD`、`OrbitalFrontEndSubsystem`、`OrbitalAudio`<br>• `Tests/`：`OrbitalSmoke*`、`OrbitalViewSmoke`、`OrbitalShadowBench` |
| `Arena/` | 独立 Boss 试验场：`ArenaGameMode` / `ArenaChamber` / `ArenaLayout`、`AQueenBoss`、`UArenaEffectsPoolSubsystem`、测试无人机、`ArenaHUD`、编辑器预览容器与 `Tests/ArenaSmokeSubsystem`；单向依赖 `Campaign/` 与公共战斗底座，不反向被任何关卡引用 |
| `Legacy/` | 等待后续实装的源码备份，通过 `EbbingRainbow.Build.cs` 的 `SkipSourceDirectories` 排除出编译与 UHT。活跃模块禁止 `#include "Legacy/..."`，详见[归档索引](../Deprecated/README.md) |

关键入口：

- 公共角色：[`ERFirstPersonCharacter`](../../Source/EbbingRainbow/Campaign/Host/ERFirstPersonCharacter.h)
- 跨关状态：[`ERRunSubsystem`](../../Source/EbbingRainbow/Campaign/Progression/ERRunSubsystem.h)
- 遗物目录：[`ERRelicCatalog`](../../Source/EbbingRainbow/Campaign/Catalogs/ERRelicCatalog.h)
- 奖励子系统：[`ERRewardSubsystem`](../../Source/EbbingRainbow/Campaign/Progression/ERRewardSubsystem.h)
- 公共控制器：[`ERLayerPlayerController`](../../Source/EbbingRainbow/Campaign/Host/ERLayerPlayerController.h)
- 玩家枪械共用[发射基类](../../Source/EbbingRainbow/Sanctum/Combat/SanctumProjectileWeapon.h)和[持枪表现](../../Source/EbbingRainbow/Sanctum/Combat/SanctumRifle.h)。新枪按[武器开发指南](../Systems/Weapon_Pipeline.md#新增玩家枪械)接入。
- 弹丸与复用池：[`ERProjectile`](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.h) · [`ERProjectilePoolSubsystem`](../../Source/EbbingRainbow/Campaign/Combat/ERProjectilePoolSubsystem.h)
- 可复用公转+重力底座：[`OrbitalFrameTypes`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalFrameTypes.h) · [`OrbitalKinematics`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalKinematics.h) · [`OrbitalGravityZone`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalGravityZone.h) · [`OrbitalGravitySubsystem`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalGravitySubsystem.h) · [`OrbitalReferenceFrameComponent`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalReferenceFrameComponent.h) · [`OrbitalMovementComponent`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalMovementComponent.h) · [`OrbitalDetailGrid`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalDetailGrid.h) · [`OrbitalLocalISM`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalLocalISM.h)
- 轨道角色与玩家组件：[`OrbitalCharacter`](../../Source/EbbingRainbow/Orbital/Player/OrbitalCharacter.h) · [`OrbitalPlayerMovementComponent`](../../Source/EbbingRainbow/Orbital/Player/OrbitalPlayerMovementComponent.h) · [`OrbitalJetpackComponent`](../../Source/EbbingRainbow/Orbital/Player/OrbitalJetpackComponent.h) · [`OrbitalTargetingComponent`](../../Source/EbbingRainbow/Orbital/Player/OrbitalTargetingComponent.h) · [`OrbitalZiplineRiderComponent`](../../Source/EbbingRainbow/Orbital/Player/OrbitalZiplineRiderComponent.h)
- 轨道世界子系统：[`OrbitalZiplineSubsystem`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalZiplineSubsystem.h) · [`OrbitalSolarLightingSubsystem`](../../Source/EbbingRainbow/Orbital/World/OrbitalSolarLightingSubsystem.h) · [`OrbitalFrontEndSubsystem`](../../Source/EbbingRainbow/Orbital/Mode/OrbitalFrontEndSubsystem.h)
- 公共交互与资产缓存：[`ERInteractionSubsystem`](../../Source/EbbingRainbow/Campaign/World/ERInteractionSubsystem.h) · [`ERAssetCatalog`](../../Source/EbbingRainbow/Core/ERAssetCatalog.h)
- 轨道场景：[`OrbitalSceneBuilder`](../../Source/EbbingRainbow/Orbital/World/OrbitalSceneBuilder.h) · [`OrbitalTargetCore`](../../Source/EbbingRainbow/Orbital/Combat/OrbitalTargetCore.h)

## 主线扩展约定

### 参数化巨构建筑（Geometry Script + Nanite/Lumen/Chaos 一键烘焙）

所有新建曲线粗野主义建筑（教堂、圣所、观星站、机库、前哨与巨构遗迹）统一遵循[曲线粗野主义](../Design/Curvilinear_Brutalism.md)并继承 [`AERMonumentActor`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentActor.h)（`Environment/Architecture/`，基于 `GeometryScripting` 插件）：

- **参数化生成源**：子类暴露精炼的外形 `UPROPERTY`，在 `BuildMonumentParts` 中通过 [`UERMonumentGeometryOps`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentGeometryOps.h) 执行变截面放样、实体加厚、布尔切缝、模板凹槽、棱边倒角与局部空间 Box UV / 锐边法线 / MikkT 切线收尾；编辑期以全瞬态 `UDynamicMeshComponent` 实时预览（不污染 `.umap`）。
- **一键烘焙 StaticMesh 与可复用蓝图 Actor**：定版后经 [`UERMonumentBakeLibrary`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentBaker.h)（或 Details 面板按钮）按 2–6 个逻辑子部件烘焙为 `UStaticMesh`（开启 Nanite、Lumen `2.0x` MDF、HWRT 与 Chaos 碰撞；透明玻璃单独分件关闭 Nanite），支持原地更新与导出可复用 `BP_<AssetPrefix>` Actor。运行时 0 ms 建网开销，天然以 `Movable` 挂载于 `Lvl_Cosmos` 公转天体。
- 历史样本 [Oasis Hall](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisHall.cpp) 与 [Caldera Chapel](../../Source/EbbingRainbow/Orbital/Caldera/OrbitalCalderaChapel.cpp) 保留旧 `UProceduralMeshComponent` 稳定运行；新建筑不再手写顶点 `Patch` 拼接。

### 圣殿规划与建筑

- `SanctumPlan` 通过双随机流确定性规划双路汇合的 7 / 9 / 11 室图并验证可达性，楼层拓扑与单室 `DetailSeed` 解耦。
- `FSanctumRoomRegistry` 把 10 类箱庭拆为可注册的 `FSanctumRoomGenerator` 与有序装饰 Pass。新增房型同时登记枚举、CSV 行与生成器，并补充碰撞 / Recast 烟测。
- 未用门洞用同厚实体墙封闭，圆孔和顶槽接背室或挡板；行走面 / 掩体与装饰网格的碰撞分离。外观使用实例化合批，细节变化不得消费主规划或掉落随机流。
- `Lvl_Sanctum` 是圣匣的场景测试关卡，初始化仅首次使用 [`create_sanctum.py`](../../Scripts/Sanctum/create_sanctum.py)。复制 `.umap` 必须使用编辑器 `duplicate_asset`。
- `Scripts/WFC/*_temple_*.py` 属于被复用的旧神殿素材与原型管线，详案已归档到[旧 WFC 神殿实验](../Deprecated/Gameplay_WFC_Temple.md)，不要把旧战棋关卡当作当前入口。

### 战斗与对象生命周期

- 主战斗弹丸统一由 `UERProjectilePoolSubsystem` 复用。调用方通过 `AcquireProjectile` 取弹并立即调用 `InitProjectile`，停用时只调用 `Deactivate`。弹丸完成寿命内最后一次扫掠后解除挂接、停用 Tick 并归还，池内弹丸清空 `Owner`，下次取用时设置新所有者。敌弹沿 `ER_TRACE_BATTLELOS` 扫掠。
- 关卡负责 Actor 生命周期。弹池用弱引用分别记录最多 192 个可复用槽位、空闲栈和在用集合。在用集合也覆盖溢出弹，按战斗区域清场时一起处理。溢出弹停用后销毁，`EndPlay` 注销槽位，外部销毁也经此路径。用 `Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -DroneTest` 检查 `Projectile lifetime PASS` 和 `Projectile pool PASS`。
- `Campaign` 负责弹道和通用碰撞，关卡通过 GameMode 钩子接入特殊命中判定。轨道关的固定目标由 [FOrbitalProjectileTargets](../../Source/EbbingRainbow/Orbital/World/OrbitalProjectileTargets.cpp) 按公转根分组，索引随 Stage 重建，无独立 Tick。伤害、掉落与击碎状态仍由目标 Actor 维护。
- 生命、藏品、任务核心和结算状态由常驻系统管理。可流送卸载的 Actor 不得成为唯一状态载体，轨道的局部生成边界见[内容接入](../Orbital/Orbital_Runtime.md#为天体增加内容)。
- 新烟测接入 `ERSmokeDriverSubsystem` 或对应模块 `Tests/`，不污染 GameMode 的正常 PIE 流程。

## 文档分工

| 主题 | 权威文档 |
| :--- | :--- |
| 玩家规则与操作 | [圣匣试玩与场景测试关卡指南](../Sanctum/Sanctum_Gameplay.md) |
| 房型、藏品、敌人数值 | [圣殿数据总表](../Sanctum/Sanctum_Catalog.md) |
| 建筑与素材 | [圣殿空间设计](../Sanctum/Temple_Interior.md) · [素材登记](../Sanctum/Sanctum_Art.md) |
| 轨道坐标、流送、光照 | [轨道运行与内容接入](../Orbital/Orbital_Runtime.md) |
| 轨道美术、地形和生态 | [轨道重构设计](../Orbital/Orbital_Redesign.md) |
| 自动化入口与诊断 | [开发与自动化](Development.md) |
