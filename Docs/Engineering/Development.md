# 开发与自动化

本文是环境准备、构建、无头验证与编辑器自动化的操作手册。Agent 的强制约束摘要见根目录 [AGENTS.md](../../AGENTS.md)，源码职责见[架构与源码地图](Architecture.md)。

## 1. 克隆与依赖

1. 项目资产由 Git LFS 管理，包括默认角色 `Content/Characters/Meridian/SK_C3_Paradox/` 和战斗依赖的 Fab 无人机、步枪资产：
   ```powershell
   git lfs install
   git lfs pull
   ```
   若重新导入覆盖了 `Rifle_1`，运行 [`fix_rifle1_materials.py`](../../Scripts/Sanctum/fix_rifle1_materials.py) 重连 4K PBR 材质。角色 FBX 的导出与导入见 `Scripts/Characters/export_meridian_fbx.py`、`Scripts/Characters/import_meridian.py`。
2. `EbbingRainbow.uproject` 启用了外部插件 `SteerAgents`，通过目录联接挂载到 `Plugins/SteerAgents`，插件本体未随仓提交。新机器可先把它克隆到工程根目录或同级父目录，再运行初始化脚本。不使用编辑器自动化时，可在 `.uproject` 中临时将其设为 `"Enabled": false`。
3. 第三方 `SpinePlugin` 源码与资产已随仓提交于 `Plugins/SpinePlugin/`，随 UE 5.9 编译。
4. `Sci-fi Interior 20` 的 45 张 8K 贴图未入库；需要重建 `/Game/Orbital/Oasis/SM_OasisHall` 的材质外观时再补齐，不影响直接启动核心关卡 `Lvl_Cosmos` 和 `Lvl_Sanctum` 圣匣场景测试关卡。
5. `Content/Megaplant_Library/`（约 2.03 GB，含 6 套 Fab Megaplant 资产：`Tree_Himalayan_Cedar`、`Tree_Japanese_Cypress`、`Tree_Black_Alder`、`Tree_Ginkgo`、`Tree_Yoshino_Cherry`、`Shrub_Japanese_Knotweed`）已排除在 Git 外，新机器/协作者请从 Fab 或团队共享盘补齐该目录；避免在缺少该目录的机器上保存 `Lvl_Cosmos.umap`，若不慎清空树木引用，在完整目录机器上重跑 [`Scripts/Orbital/place_oasis.py`](../../Scripts/Orbital/place_oasis.py) 即可一键恢复。为防止 16 GB 内存机器首次加载 `Lvl_Cosmos` 时并发编译 Megaplant `DynamicWind` 骨骼数据导致 OOM，`Config/DefaultEngine.ini` 已默认限制 `Editor.AsyncDynamicWindMeshBoneDataCompilationMaxConcurrency=1` 与 `Memory.MemoryForDynamicWindMeshBoneDataCompile=1024`。

## 2. 路径与新机器初始化

所有命令默认在**工程根目录**执行，禁止写死盘符或本机路径：

```powershell
$Proj = (Resolve-Path .).Path
$UE   = $env:UE_ROOT          # 例：D:\UE_5.9 或 C:\Program Files\Epic Games\UE_5.9

powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
```

初始化脚本用于环境体检、引擎路径登记、插件联接和 Python 客户端配置。若启动器看不到工程，手动打开一次或运行上述脚本登记 `EditorSettings.ini`。

新脚本必须复用公共路径模块：PowerShell 使用 [`_paths.ps1`](../../Scripts/Common/_paths.ps1)，Python 使用 [`_project_paths.py`](../../Scripts/Common/_project_paths.py)。前者派生 `$Proj`、`$UProject`、`$UE`、`$EditorExe`、`$EditorCmdExe`、`$BuildBat`、`$UEPythonExe`、`$LogDir` 等变量。

## 3. 编译工作流：编辑器常开 + Live Coding，收尾再全量

用户通常**一直开着编辑器**。迭代期不关编辑器，由 Agent 通过 MCP 触发 Live Coding 热补丁；用户下令或出现必要情形（见 3.2）时，才进入收尾：关编辑器 → 全量构建 → 烟测 → 重开编辑器。同一引擎树同时只能跑一个 UBT。

> 5.9 的 `Engine/Build/BatchFiles/` 没有 `RunUBT.bat`，增量检查一律用 `Build.bat` 加参数。

### 3.1 迭代期（编辑器开着）

| 改动类型 | 做法 |
| :--- | :--- |
| `.cpp` 函数体、头文件内联函数体、非反射成员 | 直接 **Live Coding**（下文命令），最稳 |
| 改 `.h` 反射声明（增删改 `UPROPERTY` / `UFUNCTION` / `UCLASS` / `USTRUCT`）、类布局、虚函数，或新增源文件 / 新类 | **可先尝试 Live Coding**（本机 5.9 默认 `bEnableReinstancing=True`、`bAutomaticallyCompileNewClasses=True`，靠重实例化生效）。风险较高：已存在对象会被重建、蓝图子类的默认值可能不刷新、偶发崩溃。补丁失败或表现异常即放弃，记入「待全量」，不得叠补丁 |
| 改 `*.Build.cs` / `*.Target.cs` / `.uproject` / 插件 / 新增模块 | **不支持 Live Coding**；只做 `-NoLink` 查编译，记入「待全量」 |
| 想先低成本查语法 / 类型错误 | `Build.bat ... -SingleFile="<绝对路径.cpp>" -NoLink`，只编译不链接，不写 DLL，编辑器开着可跑 |

```powershell
# 1) 先确认 Live Coding 可用；返回 {"returnValue":true}
python -m steeragents call LiveCodingToolset.LiveCodingToolset IsLiveCodingReady
# 若为 false，先 EnableLiveCoding 再重查
python -m steeragents call LiveCodingToolset.LiveCodingToolset EnableLiveCoding

# 2) 触发补丁编译；同步阻塞，通常 10–60 秒，完整输出在返回值里
python -m steeragents call LiveCodingToolset.LiveCodingToolset CompileLiveCoding
```

- **判定**：返回值以 `Result: Success` 开头且输出含 `Live coding succeeded` 才算通过；其他结果（含 `error C`）都要读完整输出并修复后重试。编译失败时补丁不会应用，编辑器内仍是旧代码。
- **PIE**：补丁前先 `EditorToolset.EditorAppToolset.IsPIERunning`，运行中则 `StopPIE`，补丁成功后再让用户或 Agent 重新 `StartPIE`，避免在 PIE 中热补丁导致状态错乱。
- **超时**：`CompileLiveCoding` 会阻塞调用方，Agent 应以后台任务运行并等待通知，不要轮询或叠加调用。
- **补丁只存在于内存与 `*.patch_N.dll`**，磁盘上的正式 `UnrealEditor-EbbingRainbow.dll` 不更新。因此：
  1. Live Coding 通过**不等于**可交付，更不能替代收尾全量构建。
  2. 无头烟测（第 4 节）会另起一个 `UnrealEditor.exe`，读取的是磁盘旧 DLL，**不得在只做过 Live Coding 时用烟测当作新代码的验证**。
- 若补丁后编辑器行为异常（崩溃、对象布局错乱、改动不生效），不要继续叠补丁：登记并走收尾流程。

### 3.2 收尾（用户下令或必要时）

**触发条件**（满足其一）：
- 用户下令：「收尾」「全量编译」「交付」「关编辑器编译」等。
- 必要情形：改动超出 Live Coding 能力（`Build.cs` / `Target.cs` / `.uproject` / 插件 / 新模块）；Live Coding 失败或编辑器表现异常；需要跑无头烟测来验证交付。

**脏资产规则**：无脏资产则直接退出编辑器并继续；有脏资产则**不得退出、不得丢弃**，列出清单并提示用户保存，用户处理后再继续。未触发上述条件时，迭代期不关编辑器。

### 3.2.1 标准流程（Agent 照此执行，已端到端实测）

三步，缺一不可。第 1、2 步必须是**两条独立的工具调用**：

```powershell
# 步骤 1（普通命令）：查脏资产 → 正常退出编辑器 → 全量构建 →（可选）烟测。不重开。
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\Common\finalize_build.ps1 -NoReopen
#   需要烟测时追加：-Smoke Plans,Input,Nature,Campaign,Orbital
#   读退出码与输出：0 成功；1 构建失败；2 有脏资产（编辑器未关，列清单请用户保存）；
#   3 MCP 不通（编辑器未关）；4 编辑器未退出（未强杀）；5 烟测未过。
#   退出码为 0、1、5 时编辑器已关闭，都要执行步骤 2；退出码 2、3、4 时编辑器仍开着，不执行步骤 2。

# 步骤 2（IsDaemon=true 的后台命令）：重开编辑器。-Wait 让该命令与编辑器同寿，否则会被工具清理收掉。
Start-Process -Wait -FilePath "$UE\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$Proj\EbbingRainbow.uproject`""

# 步骤 3（普通命令）：确认编辑器存活且 MCP 可用，约 60–90 秒；返回 {"returnValue":true} 即就绪。
Get-Process UnrealEditor | Select-Object Id, MainWindowTitle
python -m steeragents call LiveCodingToolset.LiveCodingToolset IsLiveCodingReady
```

要点：
- 脚本内的 `Start-Process` 重开同样会被工具清理收掉，所以 Agent 一律加 `-NoReopen`，由步骤 2 负责重开。用户在自己的终端里直接运行脚本（不加 `-NoReopen`）则脚本会自己重开。
- 构建失败（1）或烟测未过（5）也要先重开编辑器，再向用户汇报。
- 脏资产（2）只提示，不得丢弃；仅当用户明确同意才可用 `bDiscardUnsavedChanges`。
- 步骤 2 启动的守护任务在用户关闭编辑器 / 下次收尾时才会结束，属正常。

### 3.2.2 手动分步（仅在脚本不可用时）

```powershell
$Proj = (Resolve-Path .).Path
$UE   = $env:UE_ROOT

# 1) 查脏资产；非空必须先告知用户
python -m steeragents exec-py "import unreal; print('DIRTY', [str(p) for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()], [str(p) for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()])"
# 2) 干净后正常退出，并确认 UnrealEditor / LiveCodingConsole 进程消失
python -m steeragents call EditorToolset.EditorAppToolset ExitEditor
Get-Process UnrealEditor,LiveCodingConsole -ErrorAction SilentlyContinue
# 3) 全量构建
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development -Project="$Proj\EbbingRainbow.uproject" -WaitMutex
# 4) 烟测（第 4 节）→ 5) 按 3.2.1 步骤 2、3 重开并确认
```

脚本 [`Scripts/Common/finalize_build.ps1`](../../Scripts/Common/finalize_build.ps1) 的参数：`-Smoke`、`-NoReopen`、`-ExitTimeoutSec`（默认 180）。

### 3.3 其他构建命令

```powershell
# 编译检查，不链接（编辑器开着可跑）
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development -Project="$Proj\EbbingRainbow.uproject" -SingleFile="<绝对路径.cpp>" -NoLink
# 导出 UBT 模块信息
& "$UE\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development -Project="$Proj\EbbingRainbow.uproject" -Mode=JsonExport -OutputFile="$Proj\Saved\ubt.json"
```

默认交付门槛是 **全量 C++ 编译 + 与改动对应的无头逻辑烟测**。画面、手感、光照与真实渲染性能由用户在编辑器或实机验证；只有用户明确要求截图时，才使用 `python -m steeragents shot <名>.png` 或 [`play_sanctum.ps1`](../../Scripts/Sanctum/play_sanctum.ps1)。

## 4. 主线无头逻辑烟测

`UnrealEditor.exe` 是 GUI 子系统程序，直接 `&` 调用会立即返回。规范脚本使用 `Start-Process -PassThru` 绑定进程与固定帧步进，应优先使用脚本而不是临时拼接启动参数。

```powershell
# 10,000 组规划 + 100 层实景碰撞、Recast 与藏室校验
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -Samples 100

# 圣殿输入闭环：移动、钥匙、瞄准、藏品三选一与终门
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest

# 圣匣场景测试关卡：规划、完整房间、输入、奖励、终门与无后续事件
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest

# 轨道重力场、6DOF 零重力、圣匣流送与核心射击
& ./Scripts/Orbital/orbital_smoke.ps1

# 三种重力舱段内的第一人称动画、换弹和射击
& ./Scripts/Orbital/view_smoke.ps1
```

检查对应 `PASS` 输出，包括 `[Sanctum] plans 10000 PASS`、`[Sanctum] PASS ... real floors=<Samples>`、`[Sanctum] Input PASS`、`[Orbital] Reliquary ... PASS` 和 `[Orbital] Smoke PASS`。圣匣场景测试关卡日志位于 `Saved/Logs/SanctumSmoke_<Seed>.log` 与 `Saved/Logs/SanctumInputSmoke_<Seed>.log`。旧 `campaign_smoke.ps1` 的连战验证已停用，不再属于当前验收。

轨道扩容和性能采样使用：

```powershell
& ./Scripts/Orbital/orbital_smoke.ps1 -ScaleTest
& ./Scripts/Orbital/orbital_smoke.ps1 -Fps 60 -Profile
```

这些默认使用 NullRHI，不代表 GPU 帧率；轨道专项范围见[运行架构](../Orbital/Orbital_Runtime.md#验证)，美术重建矩阵见[轨道重构设计](../Orbital/Orbital_Redesign.md#4-重建与验证命令)。

## 5. UE 5.9 AgentMode 与诊断工具

编写新的无头测试、Commandlet 或自动化脚本时，优先使用 `$UE\Engine\Extras\AgentTools\` 和引擎原生基础设施：

- **`-AgentMode`（`Misc/AgentMode.h`）**：自动隐含 `-unattended -nosplash -nopause`，非 NullRHI 时使用 `-RenderOffScreen`，禁用错误弹窗并自动应答对话框；`-AgentSeed=<n>` 固定随机流。
- **看门狗与结构化结果（`Misc/RunResult.h` / `Misc/AgentInstanceFile.h`）**：
  - `-ExitTimeout=<s>` 退出码 `124`，`-NoProgressTimeout=<s>` 为 `125`，`-HangTimeout=<s>` 为 `126` 并附全线程栈；`-JsonLog=<path>` 输出 JSON Lines。
  - 退出时写入 `Saved/Logs/<exe>-<pid>.result.json`，包含退出码、原因、被抑制的对话框及 `UE::RunResult::Marker` / `NoteFallback`；运行实例登记于 `%LOCALAPPDATA%/UnrealEngine/Instances/<pid>.json`。
  - 并发实例须分别指定 `-abslog=`、`-ZenDataPath=` 与 `-ModelContextProtocolPort=`；参考 `Misc/PortFromPath.h`，MCP 建议端口区间 `8100–8499`。
- **异步等待屏障（`AgentAsyncBarrier.h`）**：读取加载结果或用户要求的截图前，调用 `UE::AgentMode::WaitForAsyncWork(Timeout)` 或控制台 `Agent.WaitForAsyncWork [s]`，等待资产、Shader 编译和流送完成。
- **官方日志、崩溃和实例 CLI**：
  ```powershell
  python "$UE\Engine\Extras\AgentTools\ue_log_digest.py" Saved/Logs/EbbingRainbow.log [--baseline good.log]
  python "$UE\Engine\Extras\AgentTools\ue_crash_triage.py" "$Proj"
  python "$UE\Engine\Extras\AgentTools\ue_instances.py"
  python "$UE\Engine\Extras\AgentTools\mcp\mcp_smoke.py" live --port 8000 --min-tools 1 --out Saved/Logs/mcp_smoke
  ```

## 6. MCP：UE 5.9 Toolsets + SteerAgents

工程同时启用引擎自带 `ModelContextProtocol + AllToolsets`（`127.0.0.1:8000/mcp`）与外部 `Plugins/SteerAgents`。

### 原生 MCP 按需检索

`bEnableToolSearch = true` 时默认只暴露 4 个元工具，避免把数百个工具 Schema 全放进上下文。5.9 的配置节为 `[/Script/ModelContextProtocol.ModelContextProtocolSettings]`：

| 元工具 | 用途 |
| :--- | :--- |
| `list_toolsets` | 列出可用 Toolset |
| `describe_toolsets` | 查看工具清单；参数 `{"toolset_names": [...], "include_schemas": false}` |
| `describe_tools` | 获取精确 Schema；参数 `{"tool_names": ["Toolset.Tool"]}` |
| `call_tool` | 调度执行；参数 `{"toolset_name": "...", "tool_name": "...", "arguments": {...}}` |

常用 `AllToolsets`：`EditorToolset`（Actor / Level / DataTable / Material / EditorApp）、`BlueprintToolsets`、`AnimBlueprintToolset`、`SlateInspectorToolset`、`WidgetStaticAnalysisToolset`、`CommonUIToolset`、`NavMeshToolset`、`PerfToolset`、`LiveCodingToolset`、`AutomationTestToolset`、`CheatsToolset`、`ConfigSettingsToolset`。

`AgentSkillToolset` 支持 `ListSkills` / `GetSkills`，自动发现 `<Plugin>/Skills/`、`<Project>/Skills/` 与 `Engine/Extras/AgentTools/Skills/` 下的 `SKILL.md`。

### SteerAgents CLI

```powershell
python -m steeragents doctor
python -m steeragents toolsets
python -m steeragents cmd "ER.ArchDump 1"
python -m steeragents exec-py "print(1)"
python -m steeragents call <Toolset> <Tool> k=v
python -m steeragents shot <名>.png          # 仅用户明确要求截图时使用
```

`SteerAgents` 已兼容 5.9 的 `describe_toolsets`；`list` / `desc` / `toolsets` / `call` / `cmd` / `exec-py` / `shot` 均可直接使用。需要原生 MCP 的精确单工具 Schema 时调用 `describe_tools`。
