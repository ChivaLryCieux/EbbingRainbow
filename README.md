# Ebbing Rainbow（虹不我与）

> **UE 5.9 太空 FPS + RPG 游戏**：《虹不我与》是以太空为舞台的第一人称射击与角色扮演游戏，玩法参考《元气骑士》《雨中冒险 2》《星际拓荒》，当前核心关卡为 `Lvl_Cosmos`。视觉参考《Blackshard》的清水混凝土巨构、高反差黑白空间与克制的虹彩点缀。

项目已从早期的战棋、军事指挥、搜打撤、卡牌解谜和股市原型收敛为单一的太空 FPS + RPG 主线。旧代码保留在 `Source/EbbingRainbow/Legacy/`，旧文档见[归档索引](Docs/Deprecated/README.md)与[早期原型总档案](Docs/Deprecated/Legacy_Prototypes.md)，均不属于当前玩法或开发待办。

## 快速开始

环境要求：**Windows、UE 5.9、Git LFS**。在工程根目录执行：

```powershell
git lfs install
git lfs pull
powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
```

- 用 UE 5.9 打开 `EbbingRainbow.uproject`，进入核心关卡 `/Game/Battle/Maps/Lvl_Cosmos`。Play 后默认从 [Oasis 大厅基地](Docs/Gameplay_Sanctum.md#轨道关) 出发，沿金边门廊下坡到达飞船，可前往第五轨道的[圣匣](#第五轨道的圣匣)。按 `B` 回到出生点，飞船归位到停机坪。
- `Lvl_Hall`、`Lvl_Woodland`、`Lvl_Sanctum` 是**场景测试关卡**，用于单独测试大厅、林地与圣匣场景，不属于当前核心关卡流程。其中 `Lvl_Sanctum` 可直接点击 Play，或用 `& ./Scripts/Sanctum/play_sanctum.ps1 -Seed 1`，在原点生成与轨道圣匣同一套代码、同一套房间陈设与交互构件的圣匣场景。试炼打完不会跳关或触发事件。
- 固定种子 `10` 可在 `Lvl_Sanctum` 场景测试关卡体验双渠水钟厅、石碑档案馆与回声剧场：`/Game/Battle/Maps/Lvl_Sanctum?SanctumSeed=10`。
- 完整键位与规则见[试玩指南](Docs/Gameplay_Sanctum.md)；克隆依赖、可选插件与构建说明见[开发与自动化](Docs/Development.md)。

## 当前开发重点：轨道关与圣匣

当前开发与验收以 **`Lvl_Cosmos` 及其圣匣**为主。`Lvl_Hall`、`Lvl_Woodland`、`Lvl_Sanctum` 是场景测试关卡，可单独打开测试对应场景，不属于核心关卡流程。

| 入口 | 当前用途 |
| :--- | :--- |
| **`Lvl_Cosmos`** | 核心关卡。探索 Caldera、Oasis、Glacier、Meridian，也可前往[第五轨道的圣匣](#第五轨道的圣匣)挑战随机箱庭。终试炼完成后目前没有额外事件或跳关。 |
| `Lvl_Hall` | 场景测试关卡。单独测试大厅场景。 |
| `Lvl_Woodland` | 场景测试关卡。单独测试林地场景。 |
| **`Lvl_Sanctum`** | 场景测试关卡。使用同一个 `ASanctumEncounter`、楼层规划和场景装配，无需先进入轨道；相同 `SanctumSeed` 会得到相同的圣匣楼层与房间陈设。 |

轨道场景采用“星系坐标组织天体、天体局部坐标组织地表与舱内物件”的结构，覆盖球面高度图、任意法向重力、参考系连续切换、离心生态筒和局部内容流送。实现接入见[轨道运行架构](Docs/Orbital_Runtime.md)，地形、建筑、植被与性能方案见[轨道重构设计](Docs/Orbital_Redesign.md)。

### 第五轨道的圣匣

**圣匣（Reliquary）** 是一座边长 800 米的立方体巨构，沿星系最外圈公转，始终保持同一朝向。六面玄武岩外壳上，方形凹槽层层嵌套，形成分形浮雕。外壳与泊位固定，内部则按本局种子生成一座有 7、9 或 11 个房间的圣殿。

1. **从太空入港**　在 `Lvl_Cosmos` 点击 Play，按住 `Tab` 在星图最外圈找到双层方框。驾驶 Skiff 飞向两道竖向亮边之间的方形入口，沿灯线驶入泊位。停稳后按 `F` 离船，穿过人工重力区的低廊即可步行进入降临室，全程无需传送或切换地图。
2. **沿支路取印**　穿过内门后，`Tab` 显示圣殿地图。避开或击落轻重无人机，靠近金色钥匙按 `F` 开启试炼。躲开共鸣环和弹幕，击碎全部浮印，拾取黑白立方体选择藏品。两条支路任选其一取得印记，即可开启终门。
3. **打完仍留在圣匣**　终试炼完成后目前不会触发事件，也不会自动跳关；圣匣保持可活动，可原路返回飞船。生命和藏品强化随角色带回太空，圣匣内的击杀与共鸣压力单独计算。中途离开再折返，已击败的守卫不会重生，试炼进度和未拾取的藏品也会保留。

开发时可退到泊位内门外至少 10 米，在控制台输入 `Orbital.ReliquarySeed 10` 单独刷新箱庭。请使用与当前布局不同的正整数。换种会重置守卫、试炼、门禁和未拾取的掉落，保留已选强化与信标进度。详见[圣匣试玩指南](Docs/Gameplay_Sanctum.md#第五轨道的圣匣)和[生成与流送机制](Docs/Orbital_Runtime.md#第五轨道的圣匣)。

## 美术与交互方向

- **空间**：严格封闭的室内边界、可见且可抵达的地标、可回望的多层路线；远行看轮廓，交战读构造，近看有分形粗野主义细节。详见[圣殿空间设计](Docs/Design_TempleInterior.md)与[素材及构件登记](Docs/Sanctum_Art.md)。
- **视听**：原创程序化 DSP 配乐与声景以 D Dorian 统一调性驱动分层混音，见[神性配乐系统](Docs/Audio_SacredMusic.md)；可选的厚涂手绘后处理见[Painterly 风格](Docs/PainterlyStyle.md)。
- **UI/UX**：坚持「自解释的 UI/UX，使用图形而非文字」。实时 HUD 不写长句教学或播报，以几何图元、键帽、数字刻度、进度条、色彩语义和世界标记表达状态；精炼文字仅用于藏品选择、大厅终端等功能面板。

## 工程结构速览

| 模块 | 职责 |
| :--- | :--- |
| `Campaign/` | 共享状态、公共第一人称角色与生命组件、弹丸池、GameMode / HUD 基类、独立烟测驱动 |
| `Sanctum/` | 圣匣遭遇、共享圣殿玩法、数据总表、楼层规划与建筑生成、步枪、无人机、藏品、音效和 HUD |
| `Orbital/` | 轨道关：轨道运动、局部内容流送、重力与 6DOF 移动、星球与站体、圣匣外壳/泊位、Oasis 植被、音效和 HUD |
| `Core/`、`Audio/`、`Rendering/`、`Environment/`、`UI/` | 日志与碰撞等公共设施、程序化音频、后处理、动态气象、公共界面图元与动效 |

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 使用模块相对路径。`Sanctum/` 与 `Orbital/` 不依赖 `Legacy/`。六个公共子系统、完整源码地图与扩展约定见[架构与源码地图](Docs/Architecture.md)。

## 文档导航

| 目的 | 入口 |
| :--- | :--- |
| 查找全部现行文档 | **[文档中心](Docs/README.md)** |
| 试玩、规则与完整键位 | [圣匣试玩与场景测试关卡指南](Docs/Gameplay_Sanctum.md) |
| 房型、藏品、敌人和 CSV 工作流 | [圣殿数据总表](Docs/Sanctum_Catalog.md) |
| 架构、源码目录与模块边界 | [架构与源码地图](Docs/Architecture.md) |
| 克隆、构建、烟测、MCP / SteerAgents | [开发与自动化](Docs/Development.md) |
| UE 5.9 编码约束与避坑 | [编码规范](Docs/Coding_Guidelines.md) |
| Agent 工作约束 | [AGENTS.md](AGENTS.md) |
| 已停止迭代的历史原型 | **[旧案归档](Docs/Deprecated/README.md)**（仅供复用参考） |

## 版权与合规

配乐与声景为原创程序化 DSP 合成，不使用第三方录音、外部 MIDI 或 AI 音频生成；溯源见[音频 PROVENANCE](Content/Audio/Music/PROVENANCE.md)。第三方素材与插件的入库边界见[环境准备](Docs/Development.md#1-克隆与依赖)。
