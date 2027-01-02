# 《虹不我与》文档中心

本目录仅存放**当前太空 FPS + RPG 主线**的工程、设计与视听文档。历史原型资料均已归档至 [`Deprecated/`](Deprecated/README.md)，不属于当前主线待办。

```text
Docs/
├── README.md            # 本页（总索引）
├── Engineering/         # 工程架构、构建自动化与 UE 5.9 编码规范
├── Design/              # 世界观设定、美学总纲与中长期演进方向
├── Orbital/             # 核心太空关卡 Lvl_Cosmos 运行架构、地形生态与行星方案
├── Sanctum/             # 圣匣与箱庭试玩、空间设计、数据总表与素材登记
├── Systems/             # 跨关玩法系统：星系武器、背包道具与 Arena Boss 试验场
├── AudioVisual/         # 凹面面罩 HUD、Niagara VFX、厚涂风格与程序化音景/配乐
└── Deprecated/          # 历史原型归档（非当前主线）
```

## 工程与规范（`Engineering/`）

| 文档 | 范围 |
| :--- | :--- |
| [架构与源码地图](Engineering/Architecture.md) | 六大顶层架构支柱、单向依赖边界、完整 `Source/` 布局与扩展约定 |
| [开发与自动化](Engineering/Development.md) | 克隆与依赖、路径规范、Live Coding / 收尾全量构建、无头烟测、UE 5.9 AgentMode 与 MCP / SteerAgents |
| [UE 5.9 编码规范](Engineering/Coding_Guidelines.md) | UE 5.9 API、PIE WorldContext、打包烹饪、Slate/UMG、关卡预览组件、公转材质与资产脚本避坑 |

*(根目录入口：[README.md](../README.md) · [AGENTS.md](../AGENTS.md))*

## 世界观、美学与规划（`Design/`）

| 文档 | 范围 |
| :--- | :--- |
| [设定集](Design/World_Lore.md) | 核心主旨、母恒星「阑宿五（Languen V）」视觉物理基线与现行天体索引 |
| [曲线粗野主义](Design/Curvilinear_Brutalism.md) | 全游戏《沙丘》/《Blackshard》巨构美学总纲、Geometry Script 参数化生成与 Nanite/Lumen/Chaos 一键烘焙建筑体系（`AERMonumentActor`）及验收清单 |
| [未来开发方向](Design/Future_Direction.md) | 参考《泰拉瑞亚》的随机化太空开放世界演进蓝图（模块化建造、永久成长、NPC、地表与 Skiff 太空 Boss） |

## 轨道关专题（`Orbital/`）

| 文档 | 范围 |
| :--- | :--- |
| [轨道运行与内容接入](Orbital/Orbital_Runtime.md) | 双精度公转与参考系、持久化光照、月蚀教堂、Oasis 大厅/滑索/卫星、子午环站、第五轨道圣匣与局部流送 |
| [轨道重构与美术方案](Orbital/Orbital_Redesign.md) | 球面高度图、任意法向建筑、Oasis 四层生态管线、局部风场与重建验证命令 |
| [赤砾星与冰川星开发方案](Orbital/Orbital_Planets.md) | 赤砾星破碎地壳、星核与地层错位，冰川星穿云、沉城、双面星环与[冰林、球形海洋和航母解谜计划](Orbital/Orbital_Planets.md#35-永昼之海--从冰林到废弃航母) |
| [Oasis 支线提案 · 归航林](Orbital/Oasis_Gameplay.md) | 筒内、外壁与伴飞卫星的解谜、战斗、收集与栽培构想（尚未实装） |

## 圣匣与箱庭（`Sanctum/`）

| 文档 | 范围 |
| :--- | :--- |
| [试玩与键位指南](Sanctum/Sanctum_Gameplay.md) | 核心关与场景测试关入口、跨层完整键位、圣匣与轨道关试玩流程、无人机行为与空间生成 |
| [圣匣封闭箱庭设计](Sanctum/Temple_Interior.md) | Blackshard 空间目标、分形粗野主义、箱庭尺度、双路规划与局部 WFC 算法 |
| [圣殿数据总表](Sanctum/Sanctum_Catalog.md) | 10 类房型、藏品、敌人 CSV 真相源与策划改表热重载工作流 |
| [圣殿美术与素材登记](Sanctum/Sanctum_Art.md) | Blackshard 素材来源、曲面构件生成、取景与资产复核 |
| [交互式平面推演](Sanctum/TempleInteriorStudy.html) | 早期楼层连通与局部 WFC 概念推演工具（种子不与 UE 一一对应） |

## 武器、道具与试验场（`Systems/`）

| 文档 | 范围 |
| :--- | :--- |
| [星系武器开发指南](Systems/Weapon_Pipeline.md) | 参考《遗迹2》的原创枪械制作规划、参数化建模导入、`ASanctumProjectileWeapon` 接入与验收清单 |
| [道具目录与背包系统](Systems/Item_Catalog.md) | 50 格背包、999 堆叠、自动吸附拾取物、右键菜单与铀电池 |
| [Arena 试验场与女王 Boss](Systems/Arena_Boss.md) | 独立试验场 `Lvl_Arena`、武器与无人机测试、蛛形机械「女王」模型与三阶段机制 |

## 视听、特效与界面（`AudioVisual/`）

| 文档 | 范围 |
| :--- | :--- |
| [凹面面罩式 HUD 与彩虹干涉](AudioVisual/Visor_HUD.md) | C² 凹面投影、雷达正透视、帧合批抗锯齿与 2× 曲面文字、薄膜彩虹干涉与高清 HUD 工作流 |
| [VFX 特效图鉴与制作指南](AudioVisual/VFX.md) | 5 大核心主名册（体积熔焰球、流场折射涡柱、周期闪烁光束、对流恒星光球、漩涡云壳）、`UERVFXLibrary`/`UERVFXSubsystem` 参数化组件化 VFX 架构（8 原子 × 色板 × 9 几何构造 × 配方/爆发）、6 展位 Arena 展厅与全工程资产盘点 |
| [战斗与环境特效](AudioVisual/Combat_VFX.md) | Niagara 枪口与命中火花、公转随动、滑索接口速查、圣匣流光、Oasis 浮尘、日珥、无人机排烟/飞船擦地火花与离屏渲染测试 |
| [程序化 DSP 音效底座](AudioVisual/Audio_ProceduralSFX.md) | 零采样实时 DSP 引擎（RBJ 滤波/软饱和/混凝土混响）、6 类武器声学映射与 MetaSounds 混合演进方案 |
| [程序化神性配乐与主题曲](AudioVisual/Audio_SacredMusic.md) | 主题曲《第五轨道的回信》、D Dorian 10 条圣殿配乐层、情景混音与重渲染命令 |
| [Painterly 厚涂手绘风格](AudioVisual/Painterly_Style.md) | 屏幕空间厚涂后处理、参数表、材质生成与量化验证 |

## 历史归档与待实装参考

- **[归档索引](Deprecated/README.md)**：早期原型文档归档与待实装参考说明。
- `Source/EbbingRainbow/Legacy/` 已退出编译与 UHT，仅保留 **Relic 遗物围棋卡牌解谜** 与 **风声音效** 源码备份；活跃模块严禁直接 `#include "Legacy/..."`。

## 文档维护约定

1. `README.md` 与 `AGENTS.md` 只保留全局定位、高频入口与必须立即生效的红线；子系统细节统一落入对应专题文档，避免多处重复维护数值与状态。
2. 新建文档归入对应的主题子目录并采用英文 `Title_Case.md` 命名，同时更新本索引。
3. 实现以代码、资产与 CSV 源表为准；性能实测须注明场景，不把 NullRHI 结果写成实机帧率。
4. 停止迭代的设计移入 `Deprecated/`；移动文档后须同步修正相对链接并校验无死链。
