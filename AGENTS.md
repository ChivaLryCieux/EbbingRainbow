# AGENTS.md — Ebbing Rainbow（虹不我与）

唯一开发主线：**UE 5.9 太空 FPS + RPG 游戏**，玩法参考《元气骑士》《雨中冒险 2》《星际拓荒》，当前核心关卡是 `Lvl_Cosmos`。`Lvl_Woodland`、`Lvl_Sanctum` 是场景测试关卡，不属于核心关卡流程；其中 `Lvl_Sanctum` 与轨道圣匣共用 `ASanctumEncounter`、生成器和视觉装配。核心代码位于 `Campaign/`、`Sanctum/`、`Orbital/`，画风参考《Blackshard》。

项目早期尝试过多种玩法原型，均已归档；**不得把旧文档或旧原型流程当作当前需求**。`Source/EbbingRainbow/Legacy/`（已通过 `SkipSourceDirectories` 退出编译与 UHT，仅作源码备份）目前仅保留两项等待后续实装的参考模块：**Relic 遗物围棋卡牌解谜**（`Legacy/RelicDeck/`、`Legacy/UI/RelicDeck/`）与**风声音效**（`Legacy/WindAudio/`）。项目入口见 [README.md](README.md)，归档边界见[归档索引](Docs/Deprecated/README.md)。

## 1. 路径与构建

所有命令默认在 `EbbingRainbow.uproject` 所在工程根目录执行，禁止写死盘符或本机路径：

```powershell
$Proj = (Resolve-Path .).Path
$UE   = $env:UE_ROOT
```

- 新脚本必须通过 [`Scripts/Common/_paths.ps1`](Scripts/Common/_paths.ps1)（PowerShell）或 [`Scripts/Common/_project_paths.py`](Scripts/Common/_project_paths.py)（Python）派生工程与引擎路径。
- 新机器初始化：
  ```powershell
  powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
  ```
- **编辑器默认常开，迭代期不得关闭。** C++ 改动优先用 MCP 触发 Live Coding（须返回 `Live coding succeeded`）：
  ```powershell
  python -m steeragents call LiveCodingToolset.LiveCodingToolset CompileLiveCoding
  ```
  `.cpp` 函数体与头文件内联改动最稳；改 `.h` 反射声明 / 类布局、新增源文件可**先尝试**（依赖重实例化，风险较高），失败或表现异常即放弃补丁、不叠补丁，记入「待全量」。改 `Build.cs` / `Target.cs` / `.uproject` / 插件 / 新增模块时**禁用 Live Coding**，只做 `Build.bat ... -SingleFile=<cpp> -NoLink` 编译检查并记入「待全量」。
- Live Coding 只是迭代手段，**不能算交付**，也不能用无头烟测验证它（烟测读磁盘上的旧 DLL）。
- **收尾（全量编译）的触发**：用户下令「收尾 / 全量编译 / 交付」，或出现**必要情形**——改动超出 Live Coding 能力（`Build.cs` / `Target.cs` / `.uproject` / 插件 / 新模块）、Live Coding 失败或表现异常、需要无头烟测验证交付。流程：先查脏资产，**无脏资产则直接** `EditorAppToolset.ExitEditor` 正常退出 → 全量构建 → 跑对应烟测 → **重新打开编辑器**；**有脏资产则不得退出或丢弃，列出清单提示用户保存**，待用户处理后再继续。同一引擎树同时只能运行一个 UBT。标准做法是两条独立调用：先运行 `Scripts/Common/finalize_build.ps1 -NoReopen`（可加 `-Smoke ...`），再以 `IsDaemon=true` 的后台命令 `Start-Process -Wait` 启动 `$EditorExe`（否则会被工具清理），最后确认进程存活且 `IsLiveCodingReady` 为 true，详见 [Development §3.2.1](Docs/Development.md)。
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Common/finalize_build.ps1 -NoReopen
  ```
  脚本之外的手动分步命令与限制见[开发与自动化 §3](Docs/Development.md)。

## 2. 主线验证

代码改动默认完成 **全量 C++ 编译（收尾阶段）+ 与改动相对应的无头逻辑烟测**即可交付；画面、手感、光照和帧率由用户在编辑器或实机验收。NullRHI 结果不代表 GPU 性能。

```powershell
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -Samples 100
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest
& ./Scripts/Orbital/orbital_smoke.ps1
```

核对相应 `PASS` 输出与日志，不得只看进程退出码。**默认不自动截图**；只有用户明确要求画面证据时，才使用 `python -m steeragents shot <名>.png` 或相应截图脚本。完整验证矩阵、UE 5.9 `-AgentMode` 与 MCP 工作流见[开发与自动化](Docs/Development.md)。

## 3. 模块与改动边界

1. `EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`；所有 `#include` 一律使用模块相对路径，如 `"Sanctum/SanctumGameMode.h"`。
2. `Sanctum/` 与 `Orbital/` 严禁 `#include "Legacy/..."`。`EbbingRainbow.Build.cs` 的 `SkipSourceDirectories` 已将 `Legacy/` 排除出编译与 UHT，不得将其加回构建；复用旧案思路时在现行模块实现，不恢复旧玩法依赖。
3. 圣殿房型、藏品和怪物数据以 `Content/Sanctum/Data/DT_Sanctum*.csv` 与 `SanctumCatalog` 为入口；改表和维护流程见[数据总表](Docs/Sanctum_Catalog.md)。
4. 楼层规划流、室内 `DetailSeed`、事件与表现随机流保持解耦；不得因修改装饰改变主路或掉落结果。建筑扩展和公共子系统职责见[架构与源码地图](Docs/Architecture.md)。
5. `Lvl_Sanctum` 初始化脚本只在首次建图时使用 [`Scripts/Sanctum/create_sanctum.py`](Scripts/Sanctum/create_sanctum.py)；复制 `.umap` 必须使用编辑器 `duplicate_asset`。
6. 字符串或软引用目录加入 `DirectoriesToAlwaysCook`，`OpenLevel` 地图加入 `MapsToCook`。调试命令 / CVar 用 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat` 隔离，测试放 `Tests/`。
7. **UI/UX 铁律**：**除非当前任务就是在改 UI 或用户明确要求，禁止自作主张往 HUD 里加东西。** 实时 HUD 禁止长句说明、操作教学框与播报；状态、交互和方向使用几何图元、键帽、刻度、进度条、色彩及世界空间标记表达。
8. **关卡新增内容预览约束**：往关卡里新增视觉或结构内容时，至少要提供仅编辑器可见的瞬态预览组件（`RF_Transient | RF_DuplicateTransient | RF_TextExportTransient` 且 `bIsEditorOnly = true`），与运行时共用同一份几何数据与材质资产，确保编辑器视口预览与 PIE 一致且不弄脏 `.umap`；**只有用户明确要求做成 Actor 以便手动调整时**，才做成关卡中可摆放的持久化 Actor。
9. **公转关卡材质铁律**：随公转移动的可见表面，纹理、噪声、法线和风场必须使用局部 UV 或 `LocalPosition(Primitive)` 采样，禁止 `WorldPosition`；共享材质不改原件，在 `/Game/Orbital/` 建局部化副本并在轨道路径逐槽替换。详见[编码规范](Docs/Coding_Guidelines.md)。
10. 其余 UE 5.9 API、Slate / UMG、动画绑定与 Python 资产脚本避坑项见[编码规范](Docs/Coding_Guidelines.md)。

## 4. 按需查阅

| 任务 | 先读 |
| :--- | :--- |
| 了解玩法、试玩或键位 | [README.md](README.md) → [试玩指南](Docs/Gameplay_Sanctum.md) |
| 修改公共底座或源码布局 | [架构与源码地图](Docs/Architecture.md) |
| 新建或重做建筑外立面 | 遵循[曲线粗野主义](Docs/Design_CurvilinearBrutalism.md)，以 Oasis Hall 为首个标准样本，使用少量可调参数驱动连续曲面、透明玻璃与内凹裂隙 |
| 修改圣殿空间、房型或数值 | [空间设计](Docs/Design_TempleInterior.md) · [数据总表](Docs/Sanctum_Catalog.md) |
| 修改轨道运行或 Oasis | [运行架构](Docs/Orbital_Runtime.md) · [重构设计](Docs/Orbital_Redesign.md) |
| 构建、测试、诊断、MCP / SteerAgents | [开发与自动化](Docs/Development.md) |
| 编写 C++、Slate / UMG 或资产脚本 | [编码规范](Docs/Coding_Guidelines.md) |
| 查全部现行文档 | [文档中心](Docs/README.md) |
