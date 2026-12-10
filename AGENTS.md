# AGENTS.md — Ebbing Rainbow (虹不我与)

当前主线为 **UE 5.8 科幻搜打撤模拟经营原型**：玩家带回收无人机进入 `Lvl_Recycle` 搜索、搬运物资并保护货物；结算后写入跨关卡库存，并在大厅 `Lvl_Hall` 实体堆放与转化。并行维护 `RelicDeck/`（大厅 9×9 围棋科技考古解谜）、`Stock/`（虹膜股市终端）与 `Lvl_Legion`（银河军事指挥 / 大兵团即时战术）。早期 3D WFC + 航线图 + 4v4 回合制战棋已归档为废案，详见 `Docs/Deprecated_WFC_Roguelike_Tactics.md`；各玩法规则与代码地图见 `Docs/Gameplay_*.md`（总导航见 `README.md`）。画风目标：绝境北地 / 控制 / Blackshard——静谧、庄严、有神性。

---

## 1. 路径约定与多机环境

所有命令默认在**工程根目录**（`EbbingRainbow.uproject` 所在目录）执行，禁止写死盘符或本机路径：

```powershell
$Proj = (Resolve-Path .).Path
$UE   = $env:UE_ROOT          # 例：D:\UE_5.8 或 C:\Program Files\Epic Games\UE_5.8
```

- **新设备一键初始化**（探测 UE 5.8、写入 `UE_ROOT` / `STEER_EDITOR_CMD` / `STEER_BUILD_BAT` / `STEERAGENTS_HOME`、联接 `Plugins/SteerAgents`、登记 `EditorSettings.ini`、安装 `steeragents`）：
  ```powershell
  powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
  ```
- **公共路径模块**：`Scripts/**/*.ps1` 与 `Scripts/**/*.py` 分别通过 `Scripts/Common/_paths.ps1` 和 `Scripts/Common/_project_paths.py` 自动派生 `$Proj` 与 `$UE`。**新写脚本必须继续沿用这两个模块。**
- 启动器「我的项目」看不到克隆工程属正常（仅扫描 `Documents\Unreal Projects` 与 `EditorSettings.ini` 的 `CreatedProjectPaths`）；手动打开一次或将工程父目录加入 `CreatedProjectPaths` 即可。

---

## 2. 核心工程命令与验证铁律

### 编译 C++（全量构建）
- **编辑器关闭授权**：确认无未保存脏资产/关卡时，Agent **可自行关闭 `UnrealEditor` 进程**后再构建，无需打断用户。
```powershell
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development `
    -Project="$Proj\EbbingRainbow.uproject" -WaitMutex
```

### 画面验证铁律（默认不自动截图）
- **默认原则**：Agent 改完代码后完成 **C++ 编译 + 无头逻辑烟测** 即可交付；画面效果、物理手感由用户亲自在编辑器/实机中验证。
- **仅用户明确要求截图时**，才使用 `Scripts/Recycle/recycle_shot.ps1`、`Scripts/Recycle/hall_loop_shot.ps1`、`Scripts/Legion/legion_shot.ps1`、`Scripts/Legion/legion_deploy_shot.ps1` 或运行中编辑器的 `python -m steeragents shot <名>.png`。

### 无头逻辑烟测（标准写法）
`UnrealEditor.exe` 为 Windows GUI 子系统程序，直接 `&` 调用会立即返回；必须用 **`Start-Process -PassThru`** 精确绑定 `$p.Id`（避免 `Wait-Process -Name` 误等桌面已开编辑器），并对含空格参数显式加引号：

```powershell
$Editor = "$UE\Engine\Binaries\Win64\UnrealEditor.exe"
$LogDir = "$Proj\Saved\Logs"

# 1) 大厅资源循环（自退出）
$p = Start-Process -FilePath $Editor -ArgumentList @(
    "`"$Proj\EbbingRainbow.uproject`"", "`"/Game/Battle/Maps/Lvl_Hall`"",
    "-game", "-nullrhi", "-nosound", "-unattended", "-HallLoopSmoke", "-abslog=`"$LogDir\HallLoopSmoke.log`""
) -Wait -PassThru

# 2) 围棋协议解谜（自退出，日志检索 [RelicDeckSmoke] PASS）
$p = Start-Process -FilePath $Editor -ArgumentList @(
    "`"$Proj\EbbingRainbow.uproject`"", "`"/Game/Battle/Maps/Lvl_Hall`"",
    "-game", "-nullrhi", "-nosound", "-unattended", "-RelicDeckSmoke", "-abslog=`"$LogDir\RelicDeckSmoke.log`""
) -Wait -PassThru

# 3) 回收搜打撤（结算返大厅后常驻，需设超时并按 $p.Id 停止）
$p = Start-Process -FilePath $Editor -ArgumentList @(
    "`"$Proj\EbbingRainbow.uproject`"", "`"/Game/Battle/Maps/Lvl_Recycle`"",
    "-game", "-nullrhi", "-nosound", "-unattended", "-RecycleSmoke", "-abslog=`"$LogDir\RecycleSmoke.log`""
) -PassThru
if (-not $p.WaitForExit(180000)) { Stop-Process -Id $p.Id -Force }
```

### 操作运行中的编辑器（SteerAgents）
独立仓库插件（通过 `Plugins/SteerAgents` junction 挂载，MCP 端口 `127.0.0.1:8000/mcp`），直接使用 CLI（旧 `Scripts/` 转发壳已清理）：
```powershell
python -m steeragents toolsets
python -m steeragents cmd "ER.ArchDump 1"
python -m steeragents exec-py "print(1)"
python -m steeragents doctor
```

---

## 3. Source 目录布局与模块约定

`Build.cs` 只挂模块根 `EbbingRainbow`，**所有 `#include` 一律使用模块相对路径**（如 `"DroneSystem/RecycleGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Core/` | `ERLog` 日志分类、`ERDebug` 开关、`ERAssetCatalog`、`ERCollisionChannels` |
| `Environment/` | `LegionWeather`（军团与回收共用动态气象/光影） |
| `DroneSystem/` | 回收搜打撤：`RecycleGameMode*`、友/敌无人机、`RecycleJunkActor`、`RecycleStashSubsystem`、`RecycleSoundscapeSubsystem` |
| `Hall/` | 大厅：`HallGameMode`、`HallPlayerController`、`HallFirstPersonCharacter`、`HallStockpileActor`、`HallPhysicsPickup`、`HallResourceMachine`、`HallDiegeticScreenActor`、`HallRoster` |
| `Stock/` | 虹膜股市：`StockMarketSubsystem`、`StockMarketTypes` |
| `RelicDeck/` | 9×9 围棋解谜：`RelicGoBoard*`、`RelicDeckMatch`、`RelicPillarActor`、`RelicCardTypes` |
| `Campaign/` | 银河委托战役与存档子系统 |
| `Legion/` | 军团战场主线：`Core/`（GameMode/PC/Types/Forest）、`Units/`（`ALegionUnit` 及其拆分实现/HitScan）、`Terrain/`、`FX/`、`Deployment/`、`Debug/`、`UI/`（HUD/Widget/Deploy/Pause）、`FPS/`（FP 模板移植栈） |
| `Audio/` & `Rendering/` | 程序化神性配乐 `ERSacredMusicSubsystem`、Painterly 后处理子系统 |
| `UI/` | 全域 UMG 控件（`UER*` 内嵌 Slate leaf 绘制），按域子目录：`Common/`、`Hall/`、`Stock/`、`RelicDeck/`、`Campaign/`、`Recycle/`、`Battle/`、`Route/`、`Primitives/`、`Motion/` |
| `Experimental/AITacticalCommand/` | 可通过 `Build.cs` 中 `bEnableExperimentalAI` 一键剥离的 AI 战术指令代理 |
| `Battle/`、`Run/`、`WFC/`、`Spine/`、`Legacy/` | 归档废案（仅维护或技术复用；`Legacy/` 含 `Atrium/`、`Motorcycle/`、`ThirdPerson/`） |

---

## 4. 当前玩法与管线要点

- **回收原型（`Lvl_Recycle` / `Lvl_Hall`）**：大厅第一人称按 `R` 进回收图，右键指派无人机，`M` 提前撤离；走近棋盘按 `E` 入座（`L` 键纯 2D 面板）。
  - **PCG 林地编辑期烘焙**：`PCG_RecycleForest` 生成约 1.2 万棵 Fir ISM 直接存进 `Lvl_Recycle.umap`（树碰撞仅挡 Pawn，不挡 `WorldStatic`/`Visibility`）。重建两步：`python -m steeragents py Scripts/Recycle/recycle_make_forest_pcg.py` → 异步生成完后跑 `Scripts/Recycle/recycle_forest_finalize.py`。
  - **PCG Python 坑**：勿缩放 `PCGVolume`（扭曲噪声空间）；用 `PERLIN2D` 替代 `FRACTIONAL_BROWNIAN2D`；`mesh_selector_parameters` 只读需取出修改；逐个 `remove_node`。
  - **复制关卡铁律**：`.umap` 不可用系统文件复制，必须用编辑器 `duplicate_asset`。
- **军团战场（`Lvl_Legion` / `Legion/`）**：
  - **动画与挂枪**：`MM_*` 为 additive 叠加层，`AnimationSingleNode` **不可播放**（会变 bind-pose），交战用 `MF_Pistol_Idle_ADS`；`SM_Pistol` 恒等变换挂 `hand_r`。
  - **纯数学命中与射界**：物理命中代理胶囊已废除（`FLegionSoldier::HitProxy` 恒为空）。命中统一走 `LegionHitScan::SegmentVsSoldierCapsule` + `GetAliveSoldierBounds()` 粗剔除；遮挡统一 `TraceBulletOcclusion`（ObjectType WorldStatic+Pawn，**勿用 `ECC_WorldStatic`**）；开火必过 `ALegionUnit::HasFireLine`；士兵贴地**禁止 XY 瞬移式 tether 夹取**（会带出 Z 跳变）。
  - **部署加载与性能**：Landscape 草皮全图无界，`ULegionDeployScreen` 仅统计相机 ~80m 可见泡稳定性，战斗门控在 `ALegionGameMode::bBattleStarted`。性能标尺 `-LegionPerf` / `-LegionForceSkeletal` 见 `Docs/LegionSourceArchitecture.md`。

---

## 5. 代码约定与已知避坑清单

1. **PIE WorldContext 陷阱**：`GEngine->GetCurrentPlayWorld()` 在 `FTSTicker` 等非 PIE 栈中会返回 `nullptr`。凡 PIE 可触达调用一律显式传 `WorldContext`（如 `OpenLevel` 无需再套 ticker 延迟）。
2. **打包烹饪 (`DefaultGame.ini`)**：运行时字符串/软引用加载的目录必须加入 `DirectoriesToAlwaysCook`（如 `/Game/Style/Painterly`、`/Game/Run`、`/Game/UI`、`/Game/Input`、`/Game/Variant_Shooter`、`/Game/Audio/Music`、`/Game/Audio/Recycle` 等）；`OpenLevel` 跳转地图必须加入 `MapsToCook`（当前 `Hall / Route / ConcreteArena / NatureArena / Legion / Recycle`）。
3. **Slate `SLATE_ARGUMENT` POD 必须初始化**：`FArguments` 不清零，指针/数值/bool/枚举必须在 `SLATE_BEGIN_ARGS` 初始化列表赋默认值，否则未传参时读栈垃圾会在 `SImage::OnPaint` 崩溃。
4. **UMG 蓝图套件（`Content/UI/` + `ERUISettings`）**：
   - 全套字体、主题 `DA_ERUITheme`、占位立绘（[IMG.PNG](file:///c:/Users/bb287/UnrealGames/EbbingRainbow/Content/UI/Textures/Source/IMG.PNG)）与 19 个 WBP/`BP_BattleFloatingText` 由 [Scripts/UI/upgrade_ui_arknights.py](file:///c:/Users/bb287/UnrealGames/EbbingRainbow/Scripts/UI/upgrade_ui_arknights.py) 一键幂等构建（注意会重置树结构，手调后勿盲跑）。
   - 死坑：C++ 兜底建树放 `RebuildWidget()`；构建期图片尺寸写 `FSlateBrush::ImageSize`；运行时勿覆盖 Designer 手调的 `ChipBox` 尺寸与 `RenderTransform`；字体统一用 `F_ERUI_Composite` 或 `UERUITheme::GetFont()`（禁止裸绑 `UFontFace`）。
5. **Python 材质图 & 只读 `.uasset`**：`MaterialExpressionComponentMask` 的 r/g/b/a 属性在 Python 中设置无效，提取 UV 分量改用 `DotProduct(uv, (1,0)/(0,1))`（参考 [Scripts/Legion/legion_make_bolt_material.py](file:///c:/Users/bb287/UnrealGames/EbbingRainbow/Scripts/Legion/legion_make_bolt_material.py)）；脚本保存 `.uasset` 前先清只读位。
6. **调试开关**：调试命令/CVar 加 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat`；自动化调试逻辑放 `UBattleDebugSubsystem` 或 `Legion/Debug/`，勿塞进核心主流程。
7. **废案维护参考（`Battle/` / `Run/` / `WFC/`）**：
   - 航线图（`Lvl_Route`）：布局唯一来源 `Run/RouteLayout.h`，3D 对齐读 `ARouteHUD::GetMapLayout`；**铁律：仅当前所在节点发光，不放零星粒子，连线只用细实线**。
   - 回合战棋（`Lvl_ConcreteArena` / `Lvl_NatureArena`）：一场景一关卡（`BattleArena.cpp`）；查 `UBattleContext`（禁 `TActorIterator<ABattleUnit>`），LOS 走 `ER_TRACE_BATTLELOS`；技能走 `UBattleSkillData` + `UBattleResolver` + `FBattleRandomStream`（禁 `FMath::Rand`）；`WFCKitTileTable.h` 由 `Scripts/Archive/gen_tile_table.py` 生成。
