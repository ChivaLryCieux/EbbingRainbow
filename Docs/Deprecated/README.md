# 历史归档与待实装参考

> **本目录不属于当前开发主线。** 当前《虹不我与》是基于 UE 5.9 的**太空 FPS + RPG 游戏**（核心关卡为 `Lvl_Cosmos`），现行入口见[项目 README](../../README.md)与[文档中心](../README.md)。项目早期尝试过多种玩法原型，相关历史资料均归档于此，不代表现行功能或待办。

`Source/EbbingRainbow/Legacy/` 已大幅清理并通过 `EbbingRainbow.Build.cs` 的 `SkipSourceDirectories` 退出编译与 UHT，当前仅保留两项等待后续实装的参考模块：
- **Relic 遗物围棋卡牌解谜**：`Legacy/RelicDeck/` 与 `Legacy/UI/RelicDeck/`（设计文档见 [Relic 围棋卡牌解谜](Gameplay_RelicDeck.md)）
- **风声音效与动态风场声景**：`Legacy/WindAudio/WindSoundscapeSubsystem.{h,cpp}`（配套风声音频资产暂存于 `Content/Audio/Recycle/`）

其余旧玩法源码与旧关卡 `.umap` 均已删除。后续实装时在现行 `Campaign/`、`Sanctum/`、`Orbital/`、`Audio/` 中重构接入，不直接 `#include "Legacy/..."`。

## 总览与历史规划

| 文档 | 内容 |
| :--- | :--- |
| [早期原型总档案](Legacy_Prototypes.md) | 4 个局内玩法、1 个局外系统、共用大厅、旧 UI 规范与旧案烟测索引 |
| [历史 Roadmap](Roadmap.md) | 军事指挥与多玩法时期的规划记录，不是当前排期 |

## 3D WFC 与回合制战棋

| 文档 | 内容 |
| :--- | :--- |
| [WFC + 肉鸽回合制战棋](Deprecated_WFC_Roguelike_Tactics.md) | DAG 航线图、4v4 卡牌 / AP 战棋和早期竞技场 |
| [清水混凝土神殿 WFC 实验](Gameplay_WFC_Temple.md) | 旧战棋关卡中的神殿生成、桥体与银树；当前圣殿建筑以 `Sanctum/Architecture/` 为准 |

## 银河军团军事指挥

| 文档 | 内容 |
| :--- | :--- |
| [军团玩法](Gameplay_Legion.md) | 银河委托、兵团指挥、弹道与战场操作 |
| [Legion 源码架构](LegionSourceArchitecture.md) | 旧军团源码分层、性能采样与骨骼路径实验 |
| [军团 VFX / UI 升级设计](Design_LegionVFXUpgrade.md) | 未实施的旧设计稿与历史调研 |
| [实验性 AI 战术指挥](Experimental_AITacticalCommand.md) | 毕业设计阶段的 AI Function Calling 实验 |

## 无人机搜打撤

| 文档 | 内容 |
| :--- | :--- |
| [回收玩法](Gameplay_Recycle.md) | 物理吊运、潜行撤离、库存、升级与旧山谷地编 |
| [07 号黑匣子设计](Design_Recycle_BlackBox07.md) | 未实施的回收与股市联合试玩提案 |

## 其他旧系统

| 文档 | 内容 |
| :--- | :--- |
| [9×9 围棋卡牌解谜](Gameplay_RelicDeck.md) | 确定性协议、3D 棋盘与解谜原型 |
| [银河股市终端](Gameplay_StockMarket.md) | K 线、盘口、双轨钱包与旧经济循环 |

## 使用约定

- 本目录内的相互链接保留同级结构；跨回现行文档的链接使用 `../`，回工程根使用 `../../`。
- 不在本目录新增现行功能待办。若重新启用某项技术，应先在现行文档中定义新边界，再引用本目录作为史料。
- 历史命令只供针对性考古，不作为日常回归矩阵；当前构建与烟测入口统一见[开发与自动化](../Engineering/Development.md)。
