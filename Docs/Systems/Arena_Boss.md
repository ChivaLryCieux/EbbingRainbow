# Arena 试验场与「女王」蛛形机械 Boss

`Lvl_Arena` 是独立于核心关卡流程的专用战斗试验场：在同一张地图里测试全部已注册武器、可重复召唤的无人机敌人，以及原创的蛛形机械 Boss「女王」。核心关卡 `Lvl_Cosmos`、圣匣与既有游戏模式均未被改写。

## 进入与操作

在编辑器中打开 `/Game/Battle/Maps/Lvl_Arena` 并点击 Play 即可。地图本身只保存 `PlayerStart` 与编辑器预览容器；战斗厅、灯光、武器终端、测试无人机与女王均由 `AArenaGameMode` 在运行时生成。

| 位置 / 输入 | 作用 |
| :--- | :--- |
| 出生点右侧（+Y）发光终端前按 `F` | 召唤 / 重置一轮 3 架测试无人机（`F` 不用打开菜单，靠近后按键） |
| 出生点左侧（-Y）旋转方块前按 `F` | 10 把武器全部解锁。用鼠标或数字键选枪，`8` 夕祷、`9` 晷针、`0` 香炉。 |
| 越过场地南侧中央的琥珀色刻度线（`X = -1750`） | 女王苏醒并进入战斗；在刻度线以南可安全测试无人机与武器，对女王开火也会提前唤醒她 |
| 战斗胜利或阵亡后按 `R` / `Enter` / `N` | 重置试炼（重载 `Lvl_Arena`） |
| 战斗胜利或阵亡后按 `H` / `Esc` | 返回大厅 |

HUD 延续共享的凹面面罩式界面与「图形而非文字」原则：底部生命 / 护盾与右下弹药由公共 HUD 绘制；Arena 叠加层只增加女王分段血条、阶段菱形、弱点命中金色刻度、落点预警框与激光跳跃提示。终局统计面板允许显示少量数字与标签。

## 战斗规则

女王初始 9000 生命，分三个阶段：

| 阶段 | 生命阈值 | 行为变化 |
| :--- | :--- | :--- |
| 1 | 100% – 65% | 交替使用踩踏与导弹；移动 175 cm/s，攻击间隔 2.35 s |
| 2 | 65% – 32% | 解锁激光扫射；移动 235 cm/s，攻击间隔 1.92 s，所有前摇 ×0.90，导弹 10 发 |
| 3 | ≤ 32% | 移动 305 cm/s，攻击间隔 1.42 s，所有前摇 ×0.80，导弹 12 发，激光与导弹节奏加快 |

阶段切换会立即打断当前动作并进入 1.55 s 的「过载」硬直；HUD 血条在 65% / 32% 处以菱刻标出阶段阈值。

### 三种攻击

| 攻击 | 预警与动作 | 命中与躲避 |
| :--- | :--- | :--- |
| **践踏** | 玩家进入 1060 cm 内优先触发；前腿抬起、身体后仰 1.20 s（随阶段缩短），地面出现橙色脉冲圆环（半径 820 cm，前移 360 cm） | 落地时对圈内玩家造成 42 / 48 / 54 伤害并向外上方击飞；走出圆环即可躲避。圈内即使跳起也会被冲击波命中 |
| **对空导弹** | 腹部舱盖外翻至约 62°，8 / 10 / 12 枚导弹从背部 8 个发射井成对升空；抛物线真实上升至约 19 m 高空后回落，每次齐射的落点在这一组发射开始时锁定 | 每个落点显示红色地面环与 HUD 预警框，2.65 / 2.50 / 2.35 s 后落地；单发爆炸半径 350 cm，中心伤害 22 / 25 / 28 并带边缘衰减。持续移动即可脱离落点 |
| **激光扫射** | 第二阶段起使用；头部下压，红色细束锁定起始角 1.25 s（随阶段缩短）；随后以 68° 半角从左向右扫过 136°，持续 2.65 s（第三阶段 2.25 s） | 贴地光刃在扫过时持续造成约 27 / 29 伤害/秒。光刃离地较低，**在扫到前起跳**使脚部高于地面 52 cm 即可跳过；跳起或绕到光束背后也能规避 |

攻击由最近一次动作驱动轮换，避免同一招连续重复：贴身时优先踩踏，第二阶段起在导弹与激光间交替。激光的基线与扫向在预警开始时锁定，因此横向移动与起跳的时机都能稳定读出来。

### 弱点

头部的独眼是暴露的弱点碰撞球（半径 88 cm，位于模型前部）。命中该球体的一切步枪 / 器械弹丸造成 **2 倍伤害**；HUD 准星外圈会出现短暂的金色四角刻度。女王躯干另有半径 258 cm 的独立命中球，不影响头部弱点判定。

### 测试无人机

每轮 3 架，在出生点与刻度线之间的三个圆形停机垫上方环绕待命，始终留在南侧测试区：

- 两架轻型机：140 HP，单发 6 伤害，间隔约 2.0 s / 1.85 s，橙色弹丸；
- 一架重型机：220 HP，单发 9 伤害，间隔 1.65 s，青色弹丸，机体更大、盘旋更慢。

测试无人机与女王共用既有 `ASanctumProjectile` 弹丸池和 `IERCombatEnemy` 接口；被击中后短暂显示公共 HUD 的小血条，坠毁计入手动召唤轮次。女王被击败时剩余测试无人机会一并清除。

## 运行时架构

| 文件 | 职责 |
| :--- | :--- |
| `Source/EbbingRainbow/Arena/ArenaGameMode.*` | `Lvl_Arena` 的 GameMode：重置本局生命 / 解锁全部武器、运行时生成试验厅与女王、管理测试无人机、终局统计、`R` 重试 |
| `Arena/ArenaChamber.*` · `ArenaLayout.*` | `ArenaLayout::BuildParts()` 产出 180 个共享几何构件；运行时按材质 / 图元合并为 40 个组件（碰撞件独立、装饰件 InstancedMesh），并生成天空大气、实时天光、方向光、雾、后处理与 4 盏可移动聚光灯 |
| `Arena/QueenBoss.*` | 女王状态机 `Dormant → Intro → Chase → Stomp/Missile/Laser → Recover → … → Dead`；程序化腿 / 舱盖 / 头部姿态、碰撞、阶段硬直、弱点倍率、HUD 查询接口 |
| `Arena/ArenaEffects.*` | `AArenaMarkerRing` 地面预警环、`AArenaShockRing` 冲击波、`AArenaMissile` 对空弹道导弹与落点爆炸；共享 `M_Arena_Additive` 动态材质 |
| `Arena/ArenaTestDrone.*` | 试验场专用简化无人机（悬浮盘旋、视线检测、共享弹丸池开火、受击 / 坠毁） |
| `Arena/ArenaHUD.*` | 继承公共 `AERLayerHUD`，叠加女王血条 / 阶段 / 前摇指示 / 落点预警框 / 跳跃图形提示 / 终局统计 |
| `Arena/ArenaPreviewRig.*` | 仅为编辑器预览的容器：`OnConstruction` 用 `RF_Transient | RF_DuplicateTransient | RF_TextExportTransient` 且 `bIsEditorOnly = true` 的组件重放同一份 `ArenaLayout::BuildParts()` 与女王网格，不写入 `.umap` |
| `Arena/Tests/ArenaSmokeSubsystem.*` | 仅 `-ArenaSmoke` 非 Shipping 创建的自动烟测驱动 |

依赖保持单向：`Arena/` 可以引用 `Campaign/` 与 `Sanctum/` 的角色底座；`Campaign/`、`Sanctum/`、`Orbital/` 不反向引用 `Arena/`，也不涉及 `Legacy/`。`Config/DefaultGame.ini` 已把 `/Game/Arena` 加入 `DirectoriesToAlwaysCook`，把 `/Game/Battle/Maps/Lvl_Arena` 加入 `MapsToCook`。

## 原创女王模型与材质管线

模型、轮廓、姿态与材质均为本工程原创，灵感仅来自「大型蛛形机械首领」这一类型概念，不使用任何第三方游戏资产、名称徽标或贴图。

- **建模**：`Scripts/Arena/model_queen.py`（Blender 5.3.1，后台模式）用 `bm` 装配体搭建流形分件，含 8 条带髋 / 膝 / 刃足的分段步行腿、层叠陶瓷甲壳、独眼头舱、腹部 8 联导弹井与可外翻舱盖；总计 **18,968 三角面、16 个 FBX**（14 个可动 / 主体分件 + 导弹 + 落点环网格）。
- **尺寸与锚点**：整体约 **8.54 × 9.90 × 5.32 m**；`Saved/Arena/Queen/report.json` 给出 Blender→UE 的坐标映射（UE = `(x×100, -y×100, z×100)` cm）、每件包围盒与枢轴。UE 侧在 `AQueenBoss` 中以 `SceneComponent` 作为髋 / 舱盖枢轴，网格反向偏移，不依赖骨骼资产。
- **源文件与预览**：[`Art/Arena/Queen/Queen_Source.blend`](../../Art/Arena/Queen/Queen_Source.blend) · [`queen_preview.png`](../../Art/Arena/Queen/queen_preview.png) · 色板 [`queen_palette.json`](../../Art/Arena/Queen/queen_palette.json)（Blender 与 UE 共用）。
- **导入**：`Scripts/Arena/import_arena_assets.py` 生成 `/Game/Arena/Materials/{M_Arena_PBR,M_Arena_Additive,MI_Arena_*,MI_Queen_*}`（14 个场景实例 + 11 个女王实例），以槽名绑定全部静态网格，逐个校验包围盒（实测漂移 0.00 cm）与材质槽后保存到 `/Game/Arena/Queen/`。
- **场景色板**：`Art/Arena/arena_palette.json` 统一生成深色抛光地面、暖色 Boss 停机坪、黄铜收边、骨白墙顶与克制的琥珀光缝；无随公转移动的可见表面，因此不受局部 UV 铁律影响。

复现（工程根目录）：

```powershell
powershell -ExecutionPolicy Bypass -File Scripts/Arena/build_arena.ps1                 # 仅重建 Blender 模型 + 预览
powershell -ExecutionPolicy Bypass -File Scripts/Arena/build_arena.ps1 -ImportUE        # 重建并在编辑器关闭时导入 UE
# 已构建模块后单独重建地图（仅首次；已有地图不会被覆盖）：
UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript -script=Scripts/Arena/create_arena.py -AllowCommandletRendering -unattended -nosplash -nop4
```

## 构建与验证

```powershell
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" EbbingRainbowEditor Win64 Development `
    -Project="$((Resolve-Path .).Path)\EbbingRainbow.uproject" -WaitMutex
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Arena/arena_smoke.ps1
```

`arena_smoke.ps1` 启动 `Lvl_Arena -game -nullrhi -ArenaSmoke -UseFixedTimeStep -FPS=60`，按状态机实际经过游戏时间并核对以下节点（日志位于 `Saved/Logs/ArenaSmoke.log`）：

1. `[Arena] Smoke boot PASS`：180 个场景构件、40 个运行时组件、5 个环境 Actor、女王 14 个已装配分件、16 张网格与关键材质可加载、注册武器全部解锁、女王处于 Dormant 满血；
2. `[Arena] Smoke drones+weapons PASS`：召唤 3 架测试无人机、承伤 50、击毁计数同步、借用公共武器子系统切换「错层」并切回「无天穹」；
3. `[Arena] Smoke auto-wake + stomp windup PASS` 与 `[Arena] Smoke stomp PASS`：玩家越过唤醒线自动进入 Intro，随后贴身触发践踏，站定承受伤害（本次 100→58 HP）；
4. `[Arena] Smoke missile rack PASS` / `[Arena] Smoke missiles PASS`：腹部舱盖打开至 1.00、齐射 8 枚弹道导弹并全部落地消失；
5. `[Arena] Smoke phase2 PASS` / `[Arena] Smoke laser windup PASS` / `[Arena] Smoke laser sweep` / `[Arena] Smoke laser damage PASS` / `[Arena] Smoke laser PASS`：将女王压入第二阶段过载，退远后触发激光，静止落地玩家在扫掠中段约 50% 进度从 100 降到 97 HP（伤害按 ≥3 点分块结算，避免每帧重复触发受击音画），扫掠结束后恢复；
6. `[Arena] Smoke phase3 PASS` → `[Arena] Smoke PASS`：第三阶段过载、致死、2.25 s 后胜利并停止战斗、无人机清场。

本次验证为 **全量 C++ 编译（Result: Succeeded）+ NullRHI 逻辑烟测**。画面、光照、材质观感、模型动画手感与真实帧率仍应由用户在编辑器中实际 PIE 验收；NullRHI 结果不能代表 GPU 性能。

## 已知边界

- 女王使用手工定位的分件式程序动画（腿、舱盖、头部与机体的刚体枢轴），不是骨骼蒙皮资产；行走时腿足没有 IK 落地约束，极限俯仰下足尖可能离地数厘米。
- 没有引入 NavMesh / 寻路；女王在固定活动矩形内追踪玩家，靠脚步、距离与转向速度读动作。
- 未新增独立音频波形，Boss 与场景音效复用 `USanctumAudioSubsystem` 的程序化音色并调整音量 / 音高；后续若要更有辨识度的女王主题音层，可在 `Audio/ERCombatAudio` 中扩展枚举与合成函数。
- 本次未跑核心关卡全量回归矩阵（`sanctum_smoke.ps1` / `orbital_smoke.ps1`）；改动只新增 `Arena/`、脚本、配置列表与资产，不触碰核心关卡流程。回归仍建议在交付前按 `Docs/Engineering/Development.md` 完整执行。
