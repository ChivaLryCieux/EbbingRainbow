# 🧪 实验性模块：AI 战术指令代理（毕业设计创新点）

> **定位声明**：本模块**仅为毕业设计阶段的实验性技术探索与创新点展示，并非《虹不我与》正式版的核心玩法流程**。
>
> **归档状态**：旧军团与战棋时代资料，不再迭代，源码已迁入 `Source/EbbingRainbow/Legacy/`。现行项目入口见 [README.md](../../README.md)，通用约束见根目录 `AGENTS.md`。

## 高度独立与一键剥离

- 核心代码当时隔离在 `Source/EbbingRainbow/Legacy/Experimental/AITacticalCommand/`（`UBattleAICommandService`、`UERAICommandPanel`），不改动 `WBP_BattleHUD` 资产与核心战斗结算规则；
- 通过 `Source/EbbingRainbow/EbbingRainbow.Build.cs` 中的 `bEnableExperimentalAI`（控制 `ER_WITH_AI_COMMAND` 编译宏及 `HTTP`/`Json` 模块依赖）统一管理。**正式发布时只需将其设为 `false`**（或删除 `Experimental/AITacticalCommand/` 目录），即可彻底剥离该功能。

## 实现机制（当前挂载：军团战场等高线地图）

- **大兵团战场等高线地图视角 (`Lvl_Legion`)**：进入地图视角后，**左上角挂载「接入 AI」按钮**与左侧停靠式 PRTS 终端（不影响地图视野与右上「返回战场」按钮，且悬停/输入时自动屏蔽地图缩放与快捷键）；玩家可输入如「全部部队优先合力进攻对方第一旅」「第二旅和第四旅往北高地迂回」等中文自然语言指令；服务自动注入全部敌我旅的实时 JSON 态势（番号/编号 `P1..Pn` 与 `E1..En`/兵种/存活人数/坐标/高程/当前命令）并暴露军团 Function Calling 工具（`order_attack`、`order_all_assault`、`order_move`、`order_move_relative`、`order_halt`、`order_follow_commander`、`select_allies`、`get_legion_battle_state`），支持宽松中文旅名模糊解析并在暂停的地图上即时画出所有下达的集火与机动命令线；
- **统一协议与密钥安全**：兼容 OpenAI `/v1/chat/completions` 与 Anthropic `/v1/messages` 格式及多轮上下文管理；API 配置与 Key 仅保存在本地未跟踪目录 `Saved/ER_AIConfig.json`，不会进入 Git 仓库。

## 已知问题

- **信息泄漏**：注入的态势 JSON 包含全部敌军的实时坐标，会绕过 [Design_LegionVFXUpgrade.md](Design_LegionVFXUpgrade.md) 第 4.1 节的情报门控。修复方式已并入该方案第 7 节第 5 步（按情报状态过滤 JSON）。
