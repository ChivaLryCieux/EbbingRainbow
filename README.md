# Ebbing Rainbow（虹不我与）

> **UE 5.9 第一人称动作肉鸽射击游戏（Roguelike FPS）**：玩法参考《元气骑士》《雨中冒险 2》；视觉参考《Blackshard》的清水混凝土巨构、高反差黑白空间与克制的虹彩点缀。

项目已从早期的战棋、军事指挥、搜打撤、卡牌解谜和股市原型收敛为单一 FPS 主线。旧代码保留在 `Source/EbbingRainbow/Legacy/`，旧文档见[归档索引](Docs/Deprecated/README.md)与[早期原型总档案](Docs/Deprecated/Legacy_Prototypes.md)，均不属于当前玩法或开发待办。

## 快速开始

环境要求：**Windows、UE 5.9、Git LFS**。在工程根目录执行：

```powershell
git lfs install
git lfs pull
powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
```

- 用 UE 5.9 打开 `EbbingRainbow.uproject`，再打开 `/Game/Battle/Maps/Lvl_Sanctum` 点击 Play；也可运行 `& ./Scripts/Sanctum/play_sanctum.ps1`。
- 或打开 `/Game/Battle/Maps/Lvl_Hall`，漫游至接驳台按 `F`，在出击面板点击「出发」。
- 固定种子 `10` 可在同一层体验双渠水钟厅、石碑档案馆与回声剧场：`/Game/Battle/Maps/Lvl_Sanctum?SanctumSeed=10`。
- 完整键位、三层规则和验证方法见[试玩指南](Docs/Gameplay_Sanctum.md)；克隆依赖、可选插件与构建说明见[开发与自动化](Docs/Development.md)。

## 核心循环：三层连战

`Lvl_Hall`（整备）→ `Lvl_Sanctum` → `Lvl_NatureLevel` → `Lvl_Orbital` → `Lvl_Hall`。跨层保留剩余生命、生命上限与本局藏品；失败后可恢复进入当前层时的快照。完整战役没有旧案的经营、部队指挥或回合制阶段。

| 层级 | 当前玩法 |
| :--- | :--- |
| **封闭圣殿箱庭** | 在双路汇合的 7 / 9 / 11 室随机楼层中移动、射击与探索。取钥匙主动开启试炼会提升共鸣压力；完成试炼后拾取物理黑白渐变藏品立方体，进行三选一构筑。两枚印记取一即可挑战终门，另一枚提供可选强化；另有隐藏藏室与银树恢复。 |
| **异星山谷** | 随机白昼或黄昏，迎击分批增援的无人机。第 4 与第 8 次击毁掉落藏品，清完 8 架后为轨道传送门充能。 |
| **轨道失重区** | 探索 Caldera、Oasis、Glacier、Meridian 和第五轨道的 [Reliquary 圣匣](Docs/Orbital_Runtime.md#第五轨道的圣匣)。从圣匣泊位可步行进入本局生成的箱庭。原有 9 个信标核心全部击毁后结算返回大厅，单独打开本关可自由探索。 |

轨道场景采用“星系坐标组织天体、天体局部坐标组织地表与舱内物件”的结构，覆盖球面高度图、任意法向重力、参考系连续切换、离心生态筒和局部内容流送。实现接入见[轨道运行架构](Docs/Orbital_Runtime.md)，地形、建筑、植被与性能方案见[轨道重构设计](Docs/Orbital_Redesign.md)。

## 美术与交互方向

- **空间**：严格封闭的室内边界、可见且可抵达的地标、可回望的多层路线；远行看轮廓，交战读构造，近看有分形粗野主义细节。详见[圣殿空间设计](Docs/Design_TempleInterior.md)与[素材及构件登记](Docs/Sanctum_Art.md)。
- **视听**：原创程序化 DSP 配乐与声景以 D Dorian 统一调性驱动分层混音，见[神性配乐系统](Docs/Audio_SacredMusic.md)；可选的厚涂手绘后处理见[Painterly 风格](Docs/PainterlyStyle.md)。
- **UI/UX**：坚持「自解释的 UI/UX，使用图形而非文字」。实时 HUD 不写长句教学或播报，以几何图元、键帽、数字刻度、进度条、色彩语义和世界标记表达状态；精炼文字仅用于藏品选择、大厅终端等功能面板。

## 工程结构速览

| 模块 | 职责 |
| :--- | :--- |
| `Campaign/` | 跨关状态、公共第一人称角色与生命组件、弹丸池、三层 GameMode / HUD 基类、独立烟测驱动 |
| `Sanctum/` | 圣殿与山谷玩法、数据总表、楼层规划与建筑生成、步枪、无人机、藏品、音效和层内 HUD |
| `Orbital/` | 轨道运动、局部内容流送、重力与 6DOF 移动、星球与站体、Oasis 植被、音效和 HUD |
| `Core/`、`Audio/`、`Rendering/`、`Environment/`、`UI/` | 日志与碰撞等公共设施、程序化音频、后处理、动态气象、公共界面图元与动效 |

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 使用模块相对路径。`Sanctum/` 与 `Orbital/` 不依赖 `Legacy/`。六个公共子系统、完整源码地图与扩展约定见[架构与源码地图](Docs/Architecture.md)。

## 文档导航

| 目的 | 入口 |
| :--- | :--- |
| 查找全部现行文档 | **[文档中心](Docs/README.md)** |
| 试玩、规则与完整键位 | [三层连战试玩指南](Docs/Gameplay_Sanctum.md) |
| 房型、藏品、敌人和 CSV 工作流 | [圣殿数据总表](Docs/Sanctum_Catalog.md) |
| 架构、源码目录与模块边界 | [架构与源码地图](Docs/Architecture.md) |
| 克隆、构建、烟测、MCP / SteerAgents | [开发与自动化](Docs/Development.md) |
| UE 5.9 编码约束与避坑 | [编码规范](Docs/Coding_Guidelines.md) |
| Agent 工作约束 | [AGENTS.md](AGENTS.md) |
| 已停止迭代的历史原型 | **[旧案归档](Docs/Deprecated/README.md)**（仅供复用参考） |

## 版权与合规

配乐与声景为原创程序化 DSP 合成，不使用第三方录音、外部 MIDI 或 AI 音频生成；溯源见[音频 PROVENANCE](Content/Audio/Music/PROVENANCE.md)。第三方素材与插件的入库边界见[环境准备](Docs/Development.md#1-克隆与依赖)。
