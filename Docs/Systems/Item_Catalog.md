# 《虹不我与》· 道具目录、拾取物与背包系统

> **唯一真相源**：[`Content/Items/Data/DT_Items.csv`](../../Content/Items/Data/DT_Items.csv) 与 C++ 三级加载目录 [`ERItemCatalog`](../../Source/EbbingRainbow/Campaign/Catalogs/ERItemCatalog.h)。
>
> 本文档介绍跨关通用的 **50 格固定背包**、**靠近自动吸附拾取物**、**全物品右键菜单**，以及完整道具表（重点包括类似《泰拉瑞亚》生命水晶效果的 **铀电池**）。

---

## 一、道具总表（`DT_Items.csv`）

所有道具当前单格堆叠上限统一为 **`999`**（运行时钳制于 `[1, 999]`）。

| RowName | 名称 | 分类 | 图标 | 颜色 (RGB) | 堆叠上限 | 可使用 | 效果 / 短标签 | 主要获取来源 |
| :--- | :--- | :--- | :--- | :--- | :---: | :---: | :--- | :--- |
| `FerriteShard` | 铁质碎屑 | `Material` | `Hex` | `(0.72, 0.76, 0.82)` | `999` | — | 材料 | 通用拾取 / 测试命令 |
| `PrismFragment` | 棱镜碎片 | `Shard` | `Crystal` | `(0.48, 0.82, 1.00)` | `999` | — | 晶体 | 通用拾取 / 测试命令 |
| `FluxCell` | 通量电池 | `Tech` | `Cell` | `(0.96, 0.68, 0.22)` | `999` | — | 能源 | 通用拾取 / 测试命令 |
| `TitaniumPlate` | 钛合板材 | `Material` | `Plate` | `(0.88, 0.90, 0.94)` | `999` | — | 合金 | 通用拾取 / 测试命令 |
| `CryoGel` | 冷凝凝胶 | `Material` | `Ring` | `(0.34, 0.88, 0.78)` | `999` | — | 介质 | 通用拾取 / 测试命令 |
| `ReliquaryRemnant` | 圣匣残片 | `Core` | `Diamond` | `(0.96, 0.56, 0.04)` | `999` | — | 核心 | 通用拾取 / 测试命令 |
| **`UraniumCell`** | **铀电池** | `Consumable` | `Cell` | `(0.36, 0.98, 0.28)` | `999` | **✓** | **`上限+20`（最高 `400`）** | **Caldera / Glacier 地表方柱灯（`PlanetMonolith`）顶部发光方块** |

---

## 二、重点道具：铀电池（`UraniumCell`）

对标《泰拉瑞亚》生命水晶的成长型消耗品：

- **外观标识**：荧光黄绿色（`RGB 0.36, 0.98, 0.28`）脉冲发光柱状电池方块，图标为 `Cell`。
- **获取方式**：在核心关卡 `Lvl_Cosmos` 中，**Caldera** 与 **Glacier** 地表共分布 **8 座方柱灯**（`PlanetMonolith`，每颗星球 4 座，高 2.2～3.4 m）。射击方柱顶部的发光方块（[`AOrbitalMonolithCube`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalMonolithCube.h)）即可一击击碎：
  - 顶部发光方块隐藏并熄灭其点光源，防止重复刷取（不计入主线 9 座目标信标计数）。
  - 在原位沿星球局部法向抛出 1 颗 `UraniumCell` 世界拾取物（[`AERItemPickup`](../../Source/EbbingRainbow/Campaign/World/ERItemPickup.h)），受星球自定义引力落回地面并跟随天体公转。
  - 走近至 `3.8 m` 内自动吸附入包。
- **使用效果**：
  - 按 `B` 打开背包，**右键**铀电池所在格子 → 点击 **`使用`**。
  - 每次消耗 `1` 颗铀电池：**生命上限 `+20`**，同时立即回复 `+20` 生命（不超过新上限）。
  - 上限封顶为 **`400`**（例如当前生命上限为 `390` 时，仅补足 `+10` 至 `400`；已达 `400` 时 **`使用`** 按钮置灰且点击不会消耗物品）。
  - 保留原有遗物效果兼容：通过 `UERRunSubsystem::SetHealthAndMax` 生效，不被 `RecalculateStats()` 覆盖。

---

## 三、背包系统规则

由跨关常驻子系统 [`UERInventorySubsystem`](../../Source/EbbingRainbow/Campaign/Progression/ERInventorySubsystem.h)（`UGameInstanceSubsystem`）托管：

- **固定容量**：**`50` 格**（`10 × 5` 网格），跨关卡切换保持内容。
- **堆叠规则**：同类物品单格上限 **`999`**；存入时优先并入已有同类未满格，溢出部分自动填入空格。
- **满包与溢出保护**：
  - 背包已满且无同类未满格时，地面拾取物停止吸附并停留在原地，**不会消失**。
  - 剩余空间不足以容纳整叠时（例如仅剩 `300` 空位而拾取物数量为 `500`），**部分吸收** `300` 入包，其余 `200` 保留在地面并略微弹出。
- **光标安全归还**：关闭背包、整理背包或关卡 `EndPlay` 时，光标上临时持有的堆叠会自动放回原格或其他可用格（极端满包则掉落至玩家前方），不会丢失。
- **实时 HUD 遵守图形化规范**：战斗中仅在左下角血条右侧显示极简 `[B]` 键帽与占格数，并在血条上方浮现纯几何图标 `+N` 的拾取反馈；无长句教学或播报。

### 按键与鼠标交互

| 操作 | 效果 |
| :--- | :--- |
| `B` | 开关背包（`Lvl_Cosmos` 原 `B` 键召回出生点/飞船归位已改绑至 **`K`**） |
| `Esc` | 优先关闭右键菜单；无菜单时关闭背包（在 `Lvl_Cosmos` 中带同帧防重入，不误触暂停菜单） |
| 左键点格子 | 空手拿起整格；手持物品时放入空格 / 合并同类（上限 `999`）/ 交换不同物品 |
| 左键点面板外 | 手持物品时将整叠丢弃到玩家前方（带 `1.25s` 拾取冷却，防立刻吸回） |
| 右键点任意非空格（空手） | 弹出右键操作菜单：可使用物品显示 **`使用` / `拆分` / `丢弃`**；普通物品显示 **`拆分` / `丢弃`** |
| 右键点空格或同类未满格（手持） | 单件放入 `1` 个 |
| 右上角阶梯图标 / `×` | 一键合并未满堆叠并按 `SortOrder` 紧凑排序 / 关闭背包 |

> `拆分` 会将当前格数量对半拆出（奇数时向上取整放到光标上）；菜单会自动钳制在视口内，防止右侧与底部边缘格溢出屏幕。

---

## 四、世界拾取物（`AERItemPickup`）

- 位于 [`Campaign/ERItemPickup.h`](../../Source/EbbingRainbow/Campaign/World/ERItemPickup.h)（`BlueprintType` / `Blueprintable`），可直接拖入关卡在细节面板配置：
  - `ItemId`：物品目录 RowName（如 `FerriteShard`、`UraniumCell`）
  - `Count`：包含数量（入包时自动按每格 `999` 拆分）
  - `MagnetRadius`：自动吸附触发半径（默认 `380 cm`）
  - `CollectRadius`：入包收集半径（默认 `115 cm`）
  - `MagnetSpeed`：吸附飞行速度（默认 `980 cm/s`）
  - `PickupDelay`：初始冷却秒数（丢弃物默认 `1.25s`）
  - `bUseGravity`：是否受重力 / 星体自定义引力影响
- **公转与自定义引力兼容**：复用 `/Game/Orbital/Materials/M_OrbitalGlow`（`LocalPosition` 采样，禁止 `WorldPosition`）与 `OrbitHost` 位移随动逻辑；在 `Lvl_Cosmos` 的星球、生态筒、圣匣与失重太空均可正常悬停、下落与吸附。
- **忽略 Pawn 碰撞**：防止玩家走近时把拾取物踢飞。
- **动态生成 API**：`UERInventorySubsystem::SpawnItemPickup(WorldContext, ItemId, Count, Location, LaunchVelocity, PickupDelay)`。

---

## 五、源码地图、调试命令与验证

### 关键源码

- [`Campaign/ERItemCatalog.h`](../../Source/EbbingRainbow/Campaign/Catalogs/ERItemCatalog.h) / [`.cpp`](../../Source/EbbingRainbow/Campaign/Catalogs/ERItemCatalog.cpp)：`FERItemRow` 与三级加载目录
- [`Campaign/ERInventorySubsystem.h`](../../Source/EbbingRainbow/Campaign/Progression/ERInventorySubsystem.h) / [`.cpp`](../../Source/EbbingRainbow/Campaign/Progression/ERInventorySubsystem.cpp)：50 格背包、堆叠、右键菜单、使用逻辑、布局与命中单一真相源
- [`Campaign/ERItemPickup.h`](../../Source/EbbingRainbow/Campaign/World/ERItemPickup.h) / [`.cpp`](../../Source/EbbingRainbow/Campaign/World/ERItemPickup.cpp)：自动吸附拾取物 Actor
- [`Campaign/ERLayerGameModeBase.cpp`](../../Source/EbbingRainbow/Campaign/Host/ERLayerGameModeBase.cpp) / [`ERLayerPlayerController.cpp`](../../Source/EbbingRainbow/Campaign/Host/ERLayerPlayerController.cpp) / [`ERLayerHUD.cpp`](../../Source/EbbingRainbow/Campaign/Host/ERLayerHUD.cpp)：输入路由、战斗屏蔽与网格/菜单绘制
- [`Orbital/OrbitalMonolithCube.h`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalMonolithCube.h) / [`.cpp`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalMonolithCube.cpp)：方柱灯顶部可射击发光方块（击碎掉落 `UraniumCell`）
- [`Orbital/OrbitalBuilder.cpp`](../../Source/EbbingRainbow/Orbital/World/OrbitalBuilder.cpp) / [`OrbitalSceneBuilder.cpp`](../../Source/EbbingRainbow/Orbital/World/OrbitalSceneBuilder.cpp)：8 座 `PlanetMonolith` 装配与公转参考系击中判定
- [`Sanctum/Tests/InventorySmoke.cpp`](../../Source/EbbingRainbow/Sanctum/Tests/InventorySmoke.cpp)：自动化逻辑烟测

### 调试命令（仅非 Shipping）

```text
ER.GiveItem <ItemId> [Count]    # 直接向背包添加物品（例：ER.GiveItem UraniumCell 20）
ER.SpawnItem <ItemId> [Count]   # 在玩家前方 2.4m 生成拾取物（例：ER.SpawnItem UraniumCell 3）
ER.ClearInventory               # 清空全部 50 个格子
```

### 改表与自动化烟测

1. 直接编辑 [`Content/Items/Data/DT_Items.csv`](../../Content/Items/Data/DT_Items.csv)（保持第 1 列 `---` 不变；文本中避免英文半角逗号）。开发期编辑器与 `-game` 会优先热读 CSV。
2. 如需让 **Shipping 打包版**也同步读取改表结果，请在编辑器中将其导入为 `/Game/Items/Data/DT_Items.uasset` 并在 [`Config/DefaultGame.ini`](../../Config/DefaultGame.ini) 的 `DirectoriesToAlwaysCook` 中追加 `/Game/Items`（未导入前会使用 `ERItemCatalog.cpp` 中的内置默认表兜底）。
3. 烟测验证：
   ```powershell
   & ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InventoryTest
   & ./Scripts/Orbital/orbital_smoke.ps1
   ```
   核对 `[Inventory] Smoke PASS`、`[Inventory] context menu + UraniumCell +20 maxHP cap 400 PASS`、`[Orbital] Monolith top cube shoot -> UraniumCell drop PASS (count=8)` 与 `K recall PASS`。
