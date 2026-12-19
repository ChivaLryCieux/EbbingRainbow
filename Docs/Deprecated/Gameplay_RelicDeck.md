# 🃏 大厅密室 9×9 卡牌驱动围棋科技考古解谜（`Lvl_Hall` + `RelicDeck/`）

> **状态：早期玩法原型归档（源码已迁入 `Source/EbbingRainbow/Legacy/`）**。《虹不我与》现已正式定位为**UE 5.9 太空 FPS + RPG 游戏**（玩法参考《元气骑士》《雨中冒险 2》《星际拓荒》，当前核心关卡 `Lvl_Cosmos`），详见根目录 [`README.md`](../../README.md) 与早期原型总档案 [`Legacy_Prototypes.md`](Legacy_Prototypes.md)。

## 一句话钩子

**坐在空间站大厅的纯木棋盘校验台前，面对毫无官方译名的 12 种确定性失落协议，借 9×9 围棋规则、实物爆裂命柱与出牌前全息虚影复盘反推底层机理，亲手分类、命名并击穿 3 具黑匣校验体。**

## 入口与桌面化交互

- **3D 实木棋盘 + 可摆 Cube 命柱 + 极简 HUD 融合（`ARelicGoBoardActor` + `ARelicPillarActor` + `UERRelicDeckPanel`）**：在 `Lvl_Hall` 中可自由摆放纯棕色 9×9 实木棋盘与最多 `3+3` 根外围 3D Cube 命柱（未手摆时分别在地面兜底与棋盘左右自动补齐）。走近按 **`E`** 切换正对对称俯视镜头入座（不歪斜），新落子触发竖直降落光束、扩散能量环与瞬时点光；按 **`Esc`** 先退出复盘虚影再起身返回漫游。
- **纯 2D 备选面板**：大厅漫游下按 **`L`** 随时呼出/合上纯 2D「9×9 棋盘校验台」（打开后输入框内打字不会误关）。
- **底部与左右栏无赘字布局**：顶部仅留关卡进度、校验体名称与敌方下一张意图卡；**底部从左到右依次为大字能量、大字抽/弃牌堆、点击即触发的极简手牌（未标注前仅见代号、纯数字能耗与分类色条）及结束回合按钮**；**右侧**为宽敞的 **`3×4` 代号索引网格 + `2×2` 分类按钮 + 名称/多行备注框**，分类颜色（落子亮蔚蓝 / 围杀朱红 / 干涉琥珀金）实时同步为手牌、已用牌、意图卡与芯片的实线描边。
- **左栏本回合复盘 + 半透明虚影对比**：本回合双方打出的牌暂留棋盘**左侧栏**（点击**结束回合**后己方已用牌才入弃牌堆并清除左栏）；点击左栏任意一张牌即可在 3D（玻璃材质 `M_Voxel_Glass`）/ 2D 棋盘上切换出**使用该牌之前的半透明棋盘虚影**并用青框标出变更格位，再点、点棋盘或按 `Esc` 退出。

## 核心棋盘与解谜机制（`FRelicGoBoard` + `FRelicDeckMatch`）

- **9×9 棋盘与 4 个 4×4 象限**：坐标 `A–I / 1–9`，中轴线 `E / 5` 独立于四象限外并标有天元与星位；严格执行「先提非行动方 0 气连通块，重算后再判行动方自提」铁律。悬停任意棋子/盘内柱高亮连通块与气眼，`1` 气濒危块与气眼脉冲预警；每次出牌与敌方回合生成分步演播队列（点棋盘或按 `空格` 可快进）。
- **1 根命柱 = 1 条命（1 HP）+ 3D 破碎爆裂**：取消 HUD 命柱数字，完全以 3D 实物表达——我方 `3` 根外围柱（各 `1/1 HP`），第 `1–3` 关校验体分别持有 `3` 根外围、`3` 外围+`1` 盘内（`E5`）、`3` 外围+`2` 盘内（`C5/G5`）。提走 `1–2 / 3–4 / 5+` 子分别直接击碎 `1 / 2 / 3` 根命柱（外围先碎再顺延盘内；盘内柱 0 气同样整根碎裂）；命柱碎裂瞬间爆出 3D 飞片、扩散冲击环与底座残骸。
- **12 种中性代号协议（100% 确定性 + 命柱联动，禁止随机）**：统一代号 `R-01 ~ R-12`（16 张牌库），所有卡牌点击即触发且**零随机效果**，全部与当前敌我存活命柱数量（`OwnP` / `OppP`）、总柱数（`OwnP + OppP`）及柱数差（`OwnP - OppP`）确定性联动；敌人严格复用完全同一套协议与回响规则。
- **猜想标注与单步实验回溯**：分类支持 **未归类 / 落子 / 围杀 / 干涉**，自定义名称与多行备注跨小局保留；每场提供 `1` 次「实验回溯」（完整还原棋盘、命柱、牌堆、已用复盘栏与 `Rng` 抽牌流，保留笔记），全破 3 具校验体后可自主「揭晓官方档案」。

## 代码地图与自动化验证

| 模块 | 主要文件 |
|---|---|
| 卡牌类型与协议定义 | `Source/EbbingRainbow/RelicDeck/RelicCardTypes.h` |
| 围棋规则与连通块/提子 | `Source/EbbingRainbow/RelicDeck/RelicGoBoard.*` |
| 对局流程、牌堆、命柱结算 | `Source/EbbingRainbow/RelicDeck/RelicDeckMatch.*` |
| 3D 棋盘 Actor | `Source/EbbingRainbow/RelicDeck/RelicGoBoardActor.*` |
| 3D 命柱 Actor 与碎裂特效 | `Source/EbbingRainbow/RelicDeck/RelicPillarActor.*` |
| 2D 棋盘控件 | `Source/EbbingRainbow/UI/RelicDeck/ERRelicGoBoardWidget.*` |
| 面板与输入接入 | `Source/EbbingRainbow/UI/RelicDeck/ERRelicDeckPanel.*`, `Hall/HallHUD.*`, `Hall/HallPlayerController.*`, `Hall/HallGameMode.cpp` |

无头逻辑烟测（验证 `[RelicDeckSmoke] PASS ... uiOpen=1 uiClose=1 board3D=1 hudLink=1 stones=4 pillars=6 ghost=1 shatterShards=14`）：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor.exe" `
    "$PWD\EbbingRainbow.uproject" `
    "/Game/Battle/Maps/Lvl_Hall" `
    -game -nullrhi -nosound -unattended -RelicDeckSmoke -log
```

## 已知边界（2026-12 核对）

- **无跨局经济写入**：`RelicDeck/` 不写股价、战役或回收库存，笔记仅在进程内保留。破译结果目前与主线经济完全脱钩。
- **内容量偏少**：仅 3 具校验体、12 张协议。协议是纯数据（`RelicCardTypes.h`），扩充成本低。
- **待办方向**（尚未实施）：把破译结果接入主线作为"技术护城河"因子，解锁新业务线或无人机能力。

> 备注：本原型是三个玩法中**唯一具备真正决策密度**的一环（12 张确定性协议需要玩家反推分类），建议优先考虑如何把它的成果接入主循环，而非单独扩充关卡数。
