# AGENTS.md — Ebbing Rainbow（虹不我与）

唯一开发主线：**UE 5.9 太空 FPS + RPG 游戏**（核心关卡 `Lvl_Cosmos`，核心源码 `Campaign/`、`Sanctum/`、`Orbital/`、`Arena/`，画风参考《Blackshard》）。`Lvl_Woodland`、`Lvl_Sanctum` 为场景测试关卡（其中 `Lvl_Sanctum` 与第五轨道圣匣共用 `ASanctumEncounter`）。

历史原型均已归档，**不得把旧文档或旧原型流程当作当前需求**（见[归档索引](Docs/Deprecated/README.md)）。`Source/EbbingRainbow/Legacy/` 已通过 `SkipSourceDirectories` 退出编译与 UHT，严禁 `#include "Legacy/..."` 或将其加回构建。项目总览见 [README.md](README.md)。

## 1. 路径与构建流程

- **相对路径**：所有命令在工程根目录执行，禁止写死盘符或本机路径；新脚本必须复用 [`Scripts/Common/_paths.ps1`](Scripts/Common/_paths.ps1) 或 [`Scripts/Common/_project_paths.py`](Scripts/Common/_project_paths.py) 派生 `$Proj` / `$UE`。
- **迭代期不关编辑器（Live Coding）**：编辑器默认常开。C++ 改动优先触发 MCP Live Coding（须返回 `Live coding succeeded`）：
  ```powershell
  python -m steeragents call LiveCodingToolset.LiveCodingToolset CompileLiveCoding
  ```
  `.cpp` 与内联函数改动最稳；改 `.h` 反射声明 / 类布局或新增源文件可先试，失败或异常即停、不叠补丁，记入「待全量」。改 `Build.cs` / `Target.cs` / `.uproject` / 插件 / 新增模块**禁用 Live Coding**，只做 `-SingleFile=<cpp> -NoLink` 检查并记入「待全量」。Live Coding 不算交付，且不可用无头烟测验证（烟测读磁盘旧 DLL）。
- **收尾（全量编译）**：仅在用户下令（收尾 / 全量编译 / 交付）或必要情形（超出 Live Coding 能力、补丁异常、需无头烟测验证）时执行。**先查脏资产**：有脏资产则不得退出或丢弃，列清单请用户保存；无脏资产则按两步独立调用执行（同一引擎树同时仅允许一个 UBT，细则见 [Development §3.2](Docs/Engineering/Development.md#32-收尾用户下令或必要时)）：
  1. 普通命令运行 `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Common/finalize_build.ps1 -NoReopen`（可加 `-Smoke ...`）。
  2. 以 `IsDaemon=true` 后台命令运行 `Start-Process -Wait` 启动 `$EditorExe`，最后确认进程存活且 `IsLiveCodingReady` 为 `true`。

## 2. 验证与交付门槛

- **默认交付**：全量 C++ 编译（收尾阶段）+ 与改动对应的无头逻辑烟测。核对日志中的 `PASS` 标记，不得只看退出码；画面、手感、光照与真实帧率由用户实机验收，NullRHI 不代表 GPU 性能。
- **截图约束**：**默认不自动截图**；仅在用户明确要求画面证据时，才使用 `python -m steeragents shot <名>.png` 或对应截图脚本。
- **主线烟测入口**（完整矩阵与 MCP / AgentMode 见[开发与自动化](Docs/Engineering/Development.md)）：
  ```powershell
  & ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -Samples 100
  & ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest
  & ./Scripts/Orbital/orbital_smoke.ps1
  ```

## 3. 全局红线

1. **模块与依赖边界**：`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 用模块相对路径；遵守单向分层（`Orbital/Framework/` 零游戏依赖，`Campaign/` 不引 `Sanctum/` 或 `Orbital/`，`Sanctum/` 不引 `Orbital/`，全线不引 `Legacy/`）。
2. **烹饪与调试隔离**：字符串/软引用目录加 `DirectoriesToAlwaysCook`，`OpenLevel` 地图加 `MapsToCook`；调试命令与 CVar 用 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat` 隔离，测试放 `Tests/`。
3. **UI/UX 铁律**：**除非当前任务就是在改 UI 或用户明确要求，禁止自作主张往 HUD 里加东西。** 实时 HUD 禁止长句说明、教学框与播报，统一用几何图元、键帽、刻度、进度条、色彩与世界空间标记表达。
4. **关卡预览约束**：往关卡新增视觉或结构内容时，须提供仅编辑器可见的瞬态预览组件（与运行时共用几何与材质，不弄脏 `.umap`）；仅当用户明确要求做成可手动摆放的 Actor 时才持久化进关卡。
5. **公转材质铁律**：`Lvl_Cosmos` 随公转移动的可见表面禁止使用 `WorldPosition`，须用局部 UV 或 `LocalPosition(Primitive)`（共享材质不改原件，在 `/Game/Orbital/` 建副本逐槽替换）。
6. **曲线粗野主义建筑强制管线（`GeometryScripting`）**：凡要求使用**曲线粗野主义**或新建粗野主义/《沙丘》风巨构建筑时，**必须**按 `GeometryScripting` 插件底座实施，禁止手写 `UProceduralMeshComponent` 顶点拼接：先查阅[曲线粗野主义](Docs/Design/Curvilinear_Brutalism.md)，继承 `AERMonumentActor`（`Environment/Architecture/`）并复用 `UERMonumentGeometryOps` / `UERMonumentBakeLibrary`，走「参数化可调瞬态 `UDynamicMesh` 预览 → 按 2–6 个逻辑子件（玻璃单独分件关闭 Nanite）一键烘焙 Nanite + Lumen MDF + HWRT + Chaos `UStaticMesh` 与可复用 Actor（含 `BP_<Prefix>`）→ 局部空间 Box UV 满足公转不滑动」流程。
7. 其余 UE 5.9 API、Slate/UMG、随机流解耦、地图复制及资产脚本细则见[编码规范](Docs/Engineering/Coding_Guidelines.md)。

## 4. 按需查阅

| 任务领域 | 权威文档 |
| :--- | :--- |
| 玩法、键位与试玩流程 | [试玩与键位指南](Docs/Sanctum/Sanctum_Gameplay.md) |
| 架构、源码布局与模块扩展 | [架构与源码地图](Docs/Engineering/Architecture.md) |
| 环境初始化、构建、烟测与 MCP | [开发与自动化](Docs/Engineering/Development.md) |
| C++、Slate/UMG 与资产脚本规范 | [UE 5.9 编码规范](Docs/Engineering/Coding_Guidelines.md) |
| 建筑外立面与美学规范 | [曲线粗野主义](Docs/Design/Curvilinear_Brutalism.md) · [设定集](Docs/Design/World_Lore.md) |
| 轨道运行、Oasis 与双星方案 | [轨道运行架构](Docs/Orbital/Orbital_Runtime.md) · [轨道重构方案](Docs/Orbital/Orbital_Redesign.md) · [双星开发方案](Docs/Orbital/Orbital_Planets.md) |
| 圣匣空间、房型与数据表 | [圣殿空间设计](Docs/Sanctum/Temple_Interior.md) · [圣殿数据总表](Docs/Sanctum/Sanctum_Catalog.md) |
| 武器管线、道具与 Boss 试验场 | [武器开发指南](Docs/Systems/Weapon_Pipeline.md) · [道具目录](Docs/Systems/Item_Catalog.md) · [Arena 与女王 Boss](Docs/Systems/Arena_Boss.md) |
| 视听、VFX 与面罩 HUD | [凹面面罩 HUD](Docs/AudioVisual/Visor_HUD.md) · [VFX 特效图鉴](Docs/AudioVisual/VFX.md) · [战斗与环境特效](Docs/AudioVisual/Combat_VFX.md) · [音效底座](Docs/AudioVisual/Audio_ProceduralSFX.md) · [神性配乐](Docs/AudioVisual/Audio_SacredMusic.md) |
| 查全部现行文档 | [文档中心](Docs/README.md) |
