# AGENTS.md — Ebbing Rainbow (虹不我与)

唯一开发主线：**《虹不我与》（`Sanctum/` + `Orbital/`，核心关卡 `Lvl_Sanctum` → `Lvl_NatureLevel` → `Lvl_Orbital`）** —— 基于 **UE 5.9** 的第一人称动作肉鸽射击游戏（Roguelike FPS），玩法参考《元气骑士》《雨中冒险 2》，画风参考《Blackshard》。
早期玩法原型（战棋、军事指挥、搜打撤、卡牌解谜、股价系统）已归档至 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) 与 `Source/EbbingRainbow/Legacy/`，仅供复用参考。主线详参 [`README.md`](README.md)、[`Docs/Design_TempleInterior.md`](Docs/Design_TempleInterior.md) 与 [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md)。

---

## 1. 路径约定与多机环境

所有命令默认在**工程根目录**（`EbbingRainbow.uproject` 所在目录）执行，禁止写死盘符或本机路径：

```powershell
$Proj = (Resolve-Path .).Path
$UE   = $env:UE_ROOT          # 例：D:\UE_5.9 或 C:\Program Files\Epic Games\UE_5.9
```

- **一键初始化 / 环境体检**：
  ```powershell
  powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
  ```
- **公共路径模块**：`Scripts/**/*.ps1` 与 `Scripts/**/*.py` 分别通过 [`Scripts/Common/_paths.ps1`](Scripts/Common/_paths.ps1) 和 [`Scripts/Common/_project_paths.py`](Scripts/Common/_project_paths.py) 自动派生 `$Proj` 与 `$UE`；新脚本必须沿用（若启动器看不到工程，手动打开一次或运行上方脚本登记 `EditorSettings.ini`）。

---

## 2. 构建、无头运行与 UE 5.9 诊断工具

### 编译 C++（按改动最小层级验证）
- **编辑器关闭授权**：确认无未保存脏资产/关卡时，Agent **可自行关闭 `UnrealEditor` 进程**后再重编链接，无需打断用户。同一引擎树同时只能跑一个 UBT。
```powershell
# 全量构建（最终交付前必跑）
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development `
    -Project="$Proj\EbbingRainbow.uproject" -WaitMutex

# 快速增量检查（UE 5.9 RunUBT.bat）
& "$UE\Engine\Build\BatchFiles\RunUBT.bat" EbbingRainbowEditor Win64 Development -Project="$Proj\EbbingRainbow.uproject" -SingleFile="<绝对路径.cpp>"
& "$UE\Engine\Build\BatchFiles\RunUBT.bat" EbbingRainbowEditor Win64 Development -Project="$Proj\EbbingRainbow.uproject" -Module=EbbingRainbow -NoLink
& "$UE\Engine\Build\BatchFiles\RunUBT.bat" EbbingRainbowEditor Win64 Development -Project="$Proj\EbbingRainbow.uproject" -Mode=JsonExport -OutputFile="$Proj\Saved\ubt.json"
```

### 画面验证铁律（默认不自动截图）
- **默认原则**：改完代码后完成 **C++ 编译 + 无头逻辑烟测** 即可交付；画面、手感与光照由用户在编辑器/实机验证。
- **仅用户明确要求截图时**，使用 `python -m steeragents shot <名>.png` 或 [`Scripts/Sanctum/play_sanctum.ps1`](Scripts/Sanctum/play_sanctum.ps1)。

### 无头逻辑烟测（主线标准入口）
`UnrealEditor.exe` 为 GUI 子系统程序，直接 `&` 调用会立即返回；规范脚本已用 **`Start-Process -PassThru`** 绑定进程与固定帧步进：
```powershell
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -Samples 100   # 10000 组规划 + 100 层实景碰撞/Recast/藏室校验
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest     # 圣殿输入闭环（移动、钥匙、瞄准、掉落藏品按 E 选三选一、终门）
& ./Scripts/Sanctum/campaign_smoke.ps1 -Seed 8 -NatureOnly   # 山谷 → 轨道 → 回大厅连战闭环
& ./Scripts/Orbital/orbital_smoke.ps1                        # 轨道重力场、6DOF 零重力与核心射击烟测
```
- 检查输出 `[Sanctum] plans 10000 PASS`、`[Sanctum] PASS ... real floors=<Samples>`、`[Sanctum] Input PASS`、`[Nature] PASS`、`[Campaign] PASS`；圣殿日志在 `Saved/Logs/SanctumSmoke_<Seed>.log` 与 `Saved/Logs/SanctumInputSmoke_<Seed>.log`。

### UE 5.9 新增无头代理模式与诊断工具（`$UE\Engine\Extras\AgentTools\`）
编写新的无头测试、Commandlet 或自动化脚本时优先利用 UE 5.9 原生基础设施：
- **`-AgentMode`（`Misc/AgentMode.h`）**：一键开启代理模式（自动隐含 `-unattended -nosplash -nopause`、非 `-nullrhi` 时 `-RenderOffScreen`、禁用错误弹窗并自动应答对话框、支持 `-AgentSeed=<n>` 固定随机流）。
- **看门狗与结构化结果（`Misc/RunResult.h` / `Misc/AgentInstanceFile.h`）**：
  - 加 `-ExitTimeout=<s>`（退出码 `124`）、`-NoProgressTimeout=<s>`（`125`）、`-HangTimeout=<s>`（`126` 附全线程栈）；`-JsonLog=<path>` 输出 JSON-lines。
  - 进程退出时写入 `Saved/Logs/<exe>-<pid>.result.json`（含 `exit_code`、`reason`、`suppressed_dialogs` 与 `UE::RunResult::Marker` / `NoteFallback` 记录）；运行中实例登记于 `%LOCALAPPDATA%/UnrealEngine/Instances/<pid>.json`。
  - 并发实例须各自指定 `-abslog=`、`-ZenDataPath=` 与 `-ModelContextProtocolPort=`（参考 `Misc/PortFromPath.h`，MCP 建议端口区间 `8100–8499`）。
- **异步等待屏障（`AgentAsyncBarrier.h`）**：截图或读取加载结果前调用 `UE::AgentMode::WaitForAsyncWork(Timeout)` 或控制台命令 `Agent.WaitForAsyncWork [s]`，等待资产/Shader 编译与流送完成。
- **官方日志/崩溃/实例 CLI**：
  ```powershell
  python "$UE\Engine\Extras\AgentTools\ue_log_digest.py" Saved/Logs/EbbingRainbow.log [--baseline good.log]
  python "$UE\Engine\Extras\AgentTools\ue_crash_triage.py" "$Proj"
  python "$UE\Engine\Extras\AgentTools\ue_instances.py"
  python "$UE\Engine\Extras\AgentTools\mcp\mcp_smoke.py" live --port 8000 --min-tools 1 --out Saved/Logs/mcp_smoke
  ```

---

## 3. MCP 工作流：UE 5.9 Toolsets + SteerAgents

工程同时启用了引擎自带 `ModelContextProtocol` + `AllToolsets`（端口 `127.0.0.1:8000/mcp`）与外部插件 `Plugins/SteerAgents`：

1. **UE 5.9 `bEnableToolSearch = true` 按需检索模式**（配置节名在 5.9 已改为 `[/Script/ModelContextProtocol.ModelContextProtocolSettings]`）：
   - MCP 默认只暴露 4 个元工具，避免数百工具占满上下文：
     - `list_toolsets` → 列出可用 Toolset
     - `describe_toolsets`（参数 `{"toolset_names": [...], "include_schemas": false}`）→ 查看某 Toolset 工具清单
     - `describe_tools`（参数 `{"tool_names": ["Toolset.Tool"]}`）→ 获取精确入参 Schema
     - `call_tool`（参数 `{"toolset_name": "...", "tool_name": "...", "arguments": {...}}`）→ 调度执行
   - **`AllToolsets` 常用工具集**：`EditorToolset`（`ActorToolset`/`LevelToolset`/`DataTableToolset`/`MaterialToolset`/`EditorAppToolset`）、`BlueprintToolsets`、`AnimBlueprintToolset`、`SlateInspectorToolset`、`WidgetStaticAnalysisToolset`、`CommonUIToolset`、`NavMeshToolset`、`PerfToolset`、`LiveCodingToolset`、`AutomationTestToolset`、`CheatsToolset`、`ConfigSettingsToolset`。
   - **Markdown Skill 加载器（`AgentSkillToolset`）**：UE 5.9 支持 `ListSkills` / `GetSkills` 自动发现 `<Plugin>/Skills/`、`<Project>/Skills/` 与 `Engine/Extras/AgentTools/Skills/` 下的 `SKILL.md`。
2. **SteerAgents CLI（高频控制台 / Python / 截图 / 日志闭环）**：
   ```powershell
   python -m steeragents doctor
   python -m steeragents toolsets
   python -m steeragents cmd "ER.ArchDump 1"
   python -m steeragents exec-py "print(1)"
   python -m steeragents call <Toolset> <Tool> k=v
   python -m steeragents shot <名>.png          # 仅用户要求截图时使用
   ```
   > 说明：`SteerAgents` 已兼容 UE 5.9 的 `describe_toolsets`（`list`/`desc`/`toolsets`/`call`/`cmd`/`exec-py`/`shot` 均可直接用）；若通过原生 MCP 精确检索单个工具 Schema，可直接调 `describe_tools`。

---

## 4. Source 布局与主线约定

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，**所有 `#include` 一律使用模块相对路径**（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Sanctum/` | **主线第一、二层与通用战斗框架**：`SanctumCatalog`、`SanctumPlan`、`Architecture/`（`FSanctumBuilder` + `FSanctumRoomRegistry` + 装饰 Pass）、`SanctumCharacter` / `SanctumRifle`、`SanctumEnemy`、`SanctumRelicDrop`、`SanctumAudio`、`SanctumLoadingScreen`、`SanctumDispatchActor` / `Panel`、`SanctumGameMode` / `NatureGameMode` / `ASanctumHUD`、`Tests/SanctumSmoke.cpp` / `Tests/CampaignSmoke.cpp` |
| `Orbital/` | **主线第三层（`Lvl_Orbital`）**：通用重力场（`OrbitalGravityZone`、`OrbitalGravitySubsystem`）、6DOF 零重力控制（`OrbitalMovementComponent`、`OrbitalPlayerController`、`OrbitalCharacter`）、太空景观与星球（`OrbitalSceneBuilder`）、`OrbitalAudio`、`OrbitalHUD`、`OrbitalGameMode` |
| `Core/` | `ERLog`、`ERDebug`、`ERAssetCatalog`、`ERCollisionChannels` |
| `Audio/` / `Rendering/` / `Environment/` | 神性配乐 `ERSacredMusicSubsystem`、Painterly 后处理、动态气象 `LegionWeather` |
| `UI/` | 公共基础界面层：`Common/`、`Primitives/`（`ERTechPrimitives`）、`Motion/`（`ERUIMotion`） |
| `Legacy/` | 早期原型归档（见 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md)），**`Sanctum/` 与 `Orbital/` 严禁 `#include "Legacy/..."`** |

- **数据总表**：房型/遗物/怪物池由 `Content/Sanctum/Data/DT_Sanctum*.csv` 与 `SanctumCatalog` 驱动（[`Docs/Sanctum_Catalog.md`](Docs/Sanctum_Catalog.md)）；开发期热读 CSV（`Sanctum.ReloadCatalog`），提交打包前跑 [`Scripts/Sanctum/import_sanctum_tables.py`](Scripts/Sanctum/import_sanctum_tables.py) 同步 `UDataTable`。
- **双随机流与封闭箱庭**：支持 `?SanctumSeed=<N>` / `-SanctumSeed=<N>`；规划流与 `DetailSeed` 解耦。已实现 10 类箱庭与 2×7 侧廊 WFC；未用门洞以同厚实体墙封闭，圆孔/顶槽接背室或挡板，行走面/掩体与装饰网格碰撞分离。
- **可扩展建筑与对象池**：新增房型只需向 `FSanctumRoomRegistry` 注册 `FSanctumRoomGenerator`；`ASanctumGameMode` 维护 `ASanctumProjectile` 复用池与共享 MID 缓存，敌弹沿 `ER_TRACE_BATTLELOS` 扫掠。
- **关卡/神殿脚本**：神殿与银树脚本见 `Scripts/WFC/*_temple_*.py`（[`Docs/Gameplay_WFC_Temple.md`](Docs/Gameplay_WFC_Temple.md)）；`Lvl_Sanctum` 初始化仅首次用 [`Scripts/Sanctum/create_sanctum.py`](Scripts/Sanctum/create_sanctum.py)。复制 `.umap` 必须用编辑器 `duplicate_asset`。

---

## 5. UE 5.9 编码规范与避坑清单

1. **UE 5.9 编译与 API 约束**：Target 启用 `BuildSettingsVersion.V8`（`IncludeTestsFolder = false`）与 `EngineIncludeOrderVersion.Unreal5_9`；`FormatStringSan` 严格要求 `%d` 传 32 位整型（`UE_ARRAY_COUNT` 等 `size_t` 须 `static_cast<int32>`）；`TIsArray` 已弃用改用 `UE::CArray`；PIE 新委托在 `Editor/EditorEngineDelegates.h`（`UE::Editor::PIE`）。
2. **PIE WorldContext 陷阱**：`GEngine->GetCurrentPlayWorld()` 在 `FTSTicker` 等非 PIE 栈返回 `nullptr`，凡 PIE 可触达调用显式传 `WorldContext`。
3. **打包烹饪 (`DefaultGame.ini`)**：字符串/软引用目录必须列入 `DirectoriesToAlwaysCook`，`OpenLevel` 地图必须列入 `MapsToCook`。
4. **Slate `SLATE_ARGUMENT` POD 初始化**：指针/数值/bool/枚举必须在 `SLATE_BEGIN_ARGS` 初始化列表赋默认值；`MakeCustomVerts` 统一经 `ERUI::GetWhiteTexture()` 取纹理句柄。
5. **UMG 复合字体与控件树**：字体统一用 `/Game/UI/Fonts/F_ERUI_Composite` 或 `UERUITheme::GetFont()`；C++ 兜底建树放 `RebuildWidget()`；运行时勿覆盖 Designer 手调布局。
6. **第一人称 AnimBP 绑定**：`/Game/Variant_Shooter/Anims/ABP_FP_Weapon` 内部尝试 Cast 旧类，已由 `ASanctumCharacter::BindFirstPersonAnimRefs()` 配合 `SetAnimInstanceClass` 时临时 `bUseRefPoseOnInitAnim = 1` 直接注入 `First Person Camera` 与 `First Person Mesh`，保持零 `Legacy/` 依赖。
7. **Python 材质图 & 只读位**：提取 UV 分量用 `DotProduct(uv, (1,0)/(0,1))` 替代无效的 `ComponentMask`；保存 `.uasset` 前清只读位。
8. **调试隔离 & 旧案坑**：调试命令/CVar 加 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat`，测试放 `Tests/`；旧案专属坑均在 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md)。
9. **UI/UX 美学铁律**：「自解释的 UI/UX，使用图形而非文字」——**禁止将文字解释说明、操作教学框或长句播报提示写在实时 HUD 上**；战斗状态、交互与方向引导统一使用极简几何图元、键帽图标、数字刻度、进度条与色彩语义表达。
