# AGENTS.md — Ebbing Rainbow (虹不我与)

当前**唯一开发主线**为 **「无天穹」（`Sanctum/` + `/Game/Battle/Maps/Lvl_Sanctum`）** —— 基于 UE 5.8 的第一人称封闭箱庭动作肉鸽。玩家在看不到天空的清水混凝土巨构中探索随机拼接的房间与走廊、完成实时试炼、获取印记与遗物并开启终门。

历史原型（**战棋、军事指挥、搜打撤、卡牌解谜** 4 个局内玩法旧案，以及 **股价系统** 1 个局外资源旧案）已统一归档至 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) 与 `Source/EbbingRainbow/Legacy/`，仅供技术复用参考，不再作为主线迭代目标。主线玩法与设计详情见 [`README.md`](README.md)、[`Docs/Design_TempleInterior.md`](Docs/Design_TempleInterior.md) 与 [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md)。画风目标：绝境北地 / 控制 / Blackshard——静谧、庄严、有神性。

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
- **默认原则**：Agent 改完代码后完成 **C++ 编译 + 无头逻辑烟测** 即可交付；画面效果、物理手感与光照尺幅由用户亲自在编辑器/实机中验证。
- **仅用户明确要求截图时**，才使用运行中编辑器的 `python -m steeragents shot <名>.png` 或独立试玩脚本 `Scripts/Sanctum/play_sanctum.ps1`；旧案截图脚本仅供查旧案时使用。

### 无头逻辑烟测（无天穹标准写法）
`UnrealEditor.exe` 为 Windows GUI 子系统程序，直接 `&` 调用会立即返回；规范脚本已封装 **`Start-Process -PassThru`** 精确绑定 `$p.Id` 与固定帧步进：

```powershell
# 1) 规划校验（10000 组纯数据规划）+ 真实世界碰撞 / Recast 跨层导航与藏室遗物校验
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -Samples 100

# 2) 无头游戏进程输入闭环验证（移动、开试炼、瞄准消解、三选一遗物、终门通关）
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest
```

- 预期输出：分别检查 `[Sanctum] plans 10000 PASS`、`[Sanctum] PASS ... real floors=<Samples>` 与 `[Sanctum] Input PASS`；日志位于 `Saved/Logs/SanctumSmoke_<Seed>.log` 与 `Saved/Logs/SanctumInputSmoke_<Seed>.log`。
- 旧案（`HallLoopSmoke`、`RelicDeckSmoke`、`RecycleSmoke`）烟测命令已归档至 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md)。

### 操作运行中的编辑器（SteerAgents）
独立仓库插件（通过 `Plugins/SteerAgents` junction 挂载，MCP 端口 `127.0.0.1:8000/mcp`），直接使用 CLI：
```powershell
python -m steeragents toolsets
python -m steeragents cmd "ER.ArchDump 1"
python -m steeragents exec-py "print(1)"
python -m steeragents doctor
```

---

## 3. Source 目录布局与模块约定

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，**所有 `#include` 一律使用模块相对路径**（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Sanctum/` | **当前唯一主线（无天穹）**：`SanctumCatalog`（CSV/DataTable 唯一真相源目录）、`SanctumPlan`（房间图、双随机流与试炼钥匙选点）、`Architecture/`（`FSanctumBuilder` + `FSanctumRoomRegistry` 可扩展房型注册表 + 装饰管线 + 关卡拼装）、`SanctumCharacter` / `SanctumRifle`（独立第一人称角色与自动步枪）、`SanctumEnemy`（弹幕无人机与对象池弹丸）、`SanctumAudio`（程序化 DSP 音效）、`SanctumLoadingScreen`（独立过渡/加载确认屏）、`SanctumDispatchActor` / `SanctumDispatchPanel`（大厅出击面板）、`SanctumGameMode` / `ASanctumHUD`（钥匙试炼、弹幕与地图 HUD）、`Sanctum/Tests/SanctumSmoke.cpp`（无头烟测） |
| `Core/` | `ERLog` 日志分类、`ERDebug` 开关、`ERAssetCatalog`、`ERCollisionChannels` |
| `Audio/` | 程序化神性配乐 `ERSacredMusicSubsystem` |
| `Rendering/` | Painterly 后处理子系统 `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象/光影 `LegionWeather` |
| `UI/` | 公共基础界面层：仅保留 `Common/`（`ERUITheme`、`ERUIStatics`、`ERActionButton` 等）、`Primitives/`（Slate GPU 矢量图元 `ERTechPrimitives`）、`Motion/`（零分配弹簧动效 `ERUIMotion`） |
| `Legacy/` | 历史旧案统一归档：`Battle/`、`Run/`、`WFC/`、`Campaign/`、`Legion/`、`Experimental/`、`DroneSystem/`、`RelicDeck/`、`Stock/`、`Hall/`、`Spine/`、`Atrium/`、`Motorcycle/`、`ThirdPerson/`、`UI/` |

---

## 4. 「无天穹」玩法与开发管线要点

- **数据化元信息总表**：房型、遗物与遭遇/怪物池由 `Content/Sanctum/Data/DT_Sanctum*.csv` 与 `SanctumCatalog` 统一驱动（详参 [`Docs/Sanctum_Catalog.md`](Docs/Sanctum_Catalog.md)）；修改 CSV 后开发期自动热读（或控制台 `Sanctum.ReloadCatalog`），提交打包前运行 `Scripts/Sanctum/import_sanctum_tables.py` 同步 `/Game/Sanctum/Data/` 下的 `UDataTable` 资产。
- **独立入口与随机流**：`/Game/Battle/Maps/Lvl_Sanctum` 使用独立 `ASanctumGameMode`，支持 `?SanctumSeed=<N>` 或命令行 `-SanctumSeed=<N>`。楼层规划流（`SanctumPlan`）与室内细节流（`SanctumArchitecture`）相互独立，保证同一种子确定性复现。
- **箱庭与局部 WFC**：已实现 10 类封闭箱庭（中空圣殿、悬空修院、倒塔厅、地下回廊、双渠水钟厅、石碑档案馆、回声剧场、银树花园、降临室、终门）与 2×7 格侧廊局部 WFC。未用门洞必须以同厚实体墙封闭，圆孔与顶槽接背室或折光挡板，禁止靠黑雾或单面材质遮漏缝。
- **碰撞与外观分离**：主要行走面、阶梯、桥梁与藏室墙体由独立实体碰撞承载；装饰性神殿网格（如拱肋、灯笼、壁龛屏）保持外观实例化而不做逐面复杂碰撞。
- **独立角色与零旧案依赖**：`Sanctum/` 已彻底解除对 `Legacy/` 的全部 `#include` 依赖——拥有独立的 `ASanctumCharacter`（挂接 `/Game/Input/IMC_Default`、`IMC_MouseLook` 与 `IMC_Weapons`）、`ASanctumRifle`、`USanctumLoadingScreen`、`USanctumAudioSubsystem` 与通过委托解耦的 `ASanctumDispatchActor`。
- **可扩展箱庭生成管线**：`Sanctum/Architecture/` 采用 `FSanctumBuilder` + `FSanctumRoomRegistry`（房型生成器注册表 + 有序装饰 Pass 管线）。新增房型只需注册一条 `FSanctumRoomGenerator`，即可自动复用外壳、侧廊 WFC、壁龛、光井、斜插锥塔、废墟掩体、巨构与海报装饰。
- **弹丸对象池与碰撞通道**：`ASanctumGameMode` 维护 `ASanctumProjectile` 复用池与共享材质缓存；敌方弹幕沿 `ER_TRACE_BATTLELOS` 扫掠（天然绕开无人机群，无需每帧重建忽略列表）。
- **神殿外观与关卡脚本**：
  - 建筑模块与银树重建入口为 `Scripts/WFC/model_temple_*.py`、`Scripts/WFC/import_temple_*.py`、`Scripts/WFC/build_temple_*.py`（详参 [`Docs/Gameplay_WFC_Temple.md`](Docs/Gameplay_WFC_Temple.md)）；
  - `Lvl_Sanctum` 宿主地图初始化脚本为 `Scripts/Sanctum/create_sanctum.py`（仅首次创建，已有关卡不可覆盖）。
- **复制关卡铁律**：`.umap` 不可用系统文件复制，必须用编辑器 `duplicate_asset`。

---

## 5. 通用代码约定与已知避坑清单

1. **PIE WorldContext 陷阱**：`GEngine->GetCurrentPlayWorld()` 在 `FTSTicker` 等非 PIE 栈中会返回 `nullptr`。凡 PIE 可触达调用一律显式传 `WorldContext`（如 `OpenLevel` 无需再套 ticker 延迟）。
2. **打包烹饪 (`DefaultGame.ini`)**：运行时字符串/软引用加载的目录必须加入 `DirectoriesToAlwaysCook`（如 `/Game/Style/Painterly`、`/Game/Input`、`/Game/WFC/Temple`、`/Game/UI`、`/Game/Audio/Music` 等）；`OpenLevel` 跳转地图必须加入 `MapsToCook`（`/Game/Battle/Maps/Lvl_Sanctum` 已在列表内）。
3. **Slate `SLATE_ARGUMENT` POD 必须初始化**：`FArguments` 不清零，指针/数值/bool/枚举必须在 `SLATE_BEGIN_ARGS` 初始化列表赋默认值，否则未传参时读栈垃圾会在 `SImage::OnPaint` 崩溃。`FSlateDrawElement::MakeCustomVerts` 禁止传入无底层纹理的 `FCoreStyle::WhiteBrush`，统一经 `ERUI::GetWhiteTexture()` 获取有效资源句柄。
4. **UMG 复合字体与控件树约定**：字体统一用 `/Game/UI/Fonts/F_ERUI_Composite` 或 `UERUITheme::GetFont()`（禁止裸绑 `UFontFace`）；C++ 兜底建树放 `RebuildWidget()`；构建期图片尺寸写 `FSlateBrush::ImageSize`，运行时勿覆盖 Designer 手调布局。
5. **Python 材质图 & 只读 `.uasset`**：`MaterialExpressionComponentMask` 的 r/g/b/a 属性在 Python 中设置无效，提取 UV 分量改用 `DotProduct(uv, (1,0)/(0,1))`（参考 [Scripts/Legion/legion_make_bolt_material.py](Scripts/Legion/legion_make_bolt_material.py)）；脚本保存 `.uasset` 前先清只读位。
6. **调试开关**：调试命令/CVar 加 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat`，自动化测试放独立 `Tests/` 子目录，勿污染核心运行流程。
7. **旧案专属避坑**：PCG 林地构建、军团动画与纯数学命中、早期航线图与战棋调试规则等旧案经验，均已收纳至 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md)。
