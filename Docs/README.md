# 《虹不我与》文档中心

本目录只存放**当前太空 FPS + RPG 主线**的设计、实现与运维资料。项目早期尝试过多种玩法原型，历史文档归档在 [Deprecated/](Deprecated/README.md)，均不属于当前主线待办。

## 从这里开始

| 文档 | 用途 |
| :--- | :--- |
| [项目 README](../README.md) | 项目定位、快速试玩、当前开发重点与工程速览 |
| [未来开发方向](Design_FutureDirection.md) | 参考《泰拉瑞亚》的随机化太空开放世界演进蓝图（模块化建造、永久成长、NPC、地表与 Skiff 太空 Boss 及路线图） |
| [设定集](设定集.md) | 核心主旨、母恒星「阑宿五（Languen V）」及后续世界观设定 |
| [曲线粗野主义](Design_CurvilinearBrutalism.md) | 全游戏建筑外立面规范、参数化设计、标准样本 Oasis Hall 的调形方法与验收 |
| [AGENTS.md](../AGENTS.md) | Agent 必须遵守的路径、构建、验证和模块边界 |
| [开发与自动化](Development.md) | 多机环境、依赖、完整构建、无头烟测、UE 5.9 诊断和 MCP / SteerAgents |
| [编码规范](Coding_Guidelines.md) | UE 5.9 API、C++、Slate / UMG、动画和资产脚本避坑 |
| [架构与源码地图](Architecture.md) | 六个公共子系统、完整 Source 布局与扩展约定 |
| [星系武器开发指南](Design_WeaponPipeline.md) | 参考《遗迹2》的原创枪械制作规划、单枪开发模板、首批样枪与验收清单 |
| [战斗与环境特效](Combat_VFX.md) | Niagara 枪口与命中、[滑索光束调参](Orbital_Runtime.md#滑索光束调参)、圣匣流光、Oasis 天窗浮尘、日珥和离屏测试 |

## 圣匣、场景测试关卡与圣殿内容

| 文档 | 范围 |
| :--- | :--- |
| [圣匣试玩与场景测试关卡指南](Gameplay_Sanctum.md) | 入口、完整键位、圣匣规则、`Lvl_Woodland` / `Lvl_Sanctum` 场景测试关卡、无人机行为与验证 |
| [Arena 试验场与女王 Boss](Arena_Boss.md) | 独立试验场 `Lvl_Arena`：武器 / 无人机 / Boss 测试、女王模型管线、三阶段与踩踏 / 对空导弹 / 激光机制、烟测节点 |
| [圣匣封闭箱庭设计](Design_TempleInterior.md) | Blackshard 空间目标、分形粗野主义、箱庭尺度、生成算法与验收 |
| [圣殿数据总表](Sanctum_Catalog.md) | 10 类房型、藏品、敌人 CSV 真相源与改表工作流 |
| [道具目录与背包系统](Item_Catalog.md) | 50 格背包、999 堆叠、自动吸附拾取物、右键菜单与铀电池（生命上限 +20 至 400） |
| [圣殿美术与素材登记](Sanctum_Art.md) | 素材来源、构件生成、取景与资产复核 |
| [交互式平面推演](TempleInteriorStudy.html) | 早期楼层连通与局部 WFC 概念工具；种子不与 UE 一一对应 |

## 轨道关专题

| 文档 | 范围 |
| :--- | :--- |
| [轨道运行与内容接入](Orbital_Runtime.md) | 持久化光照、轨道与参考系、局部内容流送、扩容验证和已知待办 |
| [轨道重构与美术方案](Orbital_Redesign.md) | 球面高度图、任意法向建筑、Oasis 四层生态管线、局部风场与性能数据 |
| [Oasis 支线提案 · 归航林](Design_OasisGameplay.md) | 筒内、外壁与伴飞卫星的解谜、战斗、收集和栽培构想，尚未实装 |
| [赤砾星与冰川星开发方案](Design_OrbitalPlanets.md) | 赤砾星破碎地壳、星核栈道、三层支路与回程光井，后续地层错位、冰晶云海与大气潮汐规划 |

## 视听与渲染

| 文档 | 范围 |
| :--- | :--- |
| [程序化 DSP 音效底座](Audio_ProceduralSFX.md) | 零采样实时 DSP 合成引擎（RBJ 滤波/软饱和/混凝土混响）、6 类武器开火、**商业采样 + MetaSounds 混合演进方案与素材清单** |
| [程序化神性配乐](Audio_SacredMusic.md) | 原创 DSP 合成、D Dorian 音轨、动态混音与调试命令 |
| [Painterly 厚涂手绘风格](PainterlyStyle.md) | 屏幕空间后处理、参数、材质生成与量化验证 |
| [凹面面罩式 HUD 与彩虹干涉](Visor_HUD.md) | C² 凹面投影、雷达正透视、解析抗锯齿与 2× 曲面文字、薄膜干涉特效与高清 HUD 工作流 |

## 历史归档与待实装参考

- **[归档索引](Deprecated/README.md)**：历史原型归档说明与待实装参考入口。
- `Source/EbbingRainbow/Legacy/` 已通过 `SkipSourceDirectories` 退出编译与 UHT，目前仅保留两项等待后续实装的参考模块：**Relic 遗物围棋卡牌解谜**（`Legacy/RelicDeck/`、`Legacy/UI/RelicDeck/`）与**风声音效**（`Legacy/WindAudio/`）；活跃模块禁止直接 `#include "Legacy/..."`。

## 文档维护约定

1. README 和 AGENTS 只保留入口、高频命令与必须立即知道的约束；子系统细节放入对应专题页，避免多处复制数值和实现状态。
2. 当前实现以代码、资产和源表为准；文档中的历史实测数字注明场景，不把 NullRHI 结果写成实机帧率。
3. 停止迭代的设计与操作文档移入 `Deprecated/`，不删除史料，也不与现行待办混排。
4. 移动文档后同步修正相对链接；命令统一从工程根执行，并使用公共路径模块，不写死本机目录。
