# 《虹不我与》· 圣殿数据总表与工作流

> **唯一真相源**：[`Content/Sanctum/Data/`](../../Content/Sanctum/Data) 下的三份 CSV 源表与 C++ 目录 [`SanctumCatalog`](../../Source/EbbingRainbow/Sanctum/Encounter/SanctumCatalog.h)。
>
> 本文档为策划阅读与日常维护总览，数值、名称、尺度、遗物效果与遭遇基础参数均由源表直接驱动游戏逻辑与 HUD。

---

## 一、10 类箱庭房间总表（`DT_SanctumRooms.csv`）

| RowName | 名称 | 净高 (cm) | 半宽范围 (cm) | 侧廊 WFC | 藏室 | 侧龛 | 可承担角色 | 核心建筑地标与随机变体 | 美术资产 | 遗物池 | 怪物/遭遇池 | 基础预算 |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: | :--- | :--- | :--- | :--- | :--- | :---: |
| `Arrival` | 降临室 | 950 | 3000 | — | — | ✓ | `Start` | 4m 低拱廊入口序列与两侧壁龛 | `SM_SanctumArch`, `SM_TempleVotive` | — | — | 0 |
| `Hollow` | 中空圣殿 | 6400 | 4000 | — | — | ✓ | `Fork` | 64m 挑高巨构、36m 圆孔背室灯槽、深井阶梯与 1~2 座横桥、角落银树 | `SM_TempleOculus`, `SM_TempleVault`, `SM_SanctumArch`, `SM_Fir_Tree_01/03/05/07`, `SM_Flower_02` | — | — | 0 |
| `Abbey` | 悬空修院 | 4000 | 3400–4000 | ✓ | — | ✓ | `Seal`, `Trial` | 双层回廊、可加内侧廊桥、2×7 侧廊 WFC、悬垂钟塔与拱廊立面、中央银树 | `SM_TempleArcade`, `SM_TempleBelfry`, `SM_Fir_Tree_01/03/05/07`, `SM_Flower_02` | 棱镜 / 急拍 / 白枝 | 浮印 / 共鸣环 | 3 |
| `Towers` | 倒塔厅 | 7200 | 3400–4000 | ✓ | ✓ | ✓ | `Trial`, `Merge` | 72m 顶板悬垂 6 座钟塔、中央灯塔螺旋梯、3 类高空悬廊变体、折返楼梯或隐藏藏室 | `SM_TempleBelfry`, `SM_TempleLantern`, `SM_TempleVault`, `SM_TempleVotive` | 棱镜 / 急拍 / 白枝 | 浮印 / 共鸣环 | 3 |
| `Crypt` | 地下回廊 | 2800 | 3400–4000 | ✓ | — | ✓ | `Seal`, `Trial` | 下沉 4.8m 拱廊通道、双端阶梯、2×7 侧廊 WFC 与低位蓄水暗槽 | `SM_SanctumArch`, `SM_TempleVotive` | 棱镜 / 急拍 / 白枝 | 浮印 / 共鸣环 | 3 |
| `Garden` | 银树花园 | 2800 | 3200 | — | — | ✓ | `Rest` | 中央巨型银树与花丛、可攀登一侧二层观景游廊与双层拱廊立面 | `SM_Fir_Tree_01/03/05/07`, `SM_Flower_02`, `SM_TempleArcade` | — | — | 0 |
| `Gate` | 终门 | 4800 | 3400–4000 | — | — | ✓ | `Exit` | 36m 圆孔巨墙与封闭灯室、可解锁终门屏障（持有 ≥1 枚印记开启） | `SM_TempleOculus`, `SM_TempleVotive` | — | 浮印 / 共鸣环 | 5 |
| `Reservoir` | 双渠水钟厅 | 3900 | 3400–4000 | — | — | ✓ | `Seal`, `Trial` | 双并行下沉水渠、坝下穿行横道、1~2 对渠口短桥与中央水钟巨构 | `SM_TempleClepsydra`, `SM_TempleVotive` | 棱镜 / 急拍 / 白枝 | 浮印 / 共鸣环 | 3 |
| `Archive` | 石碑档案馆 | 4600 | 3400–4000 | — | — | ✓ | `Seal`, `Trial` | 底层碑柜检索廊、两端阶梯、二层双列纵廊与 1~2 座横跨悬桥 | `SM_TempleArcade`, `SM_TempleVault`, `SM_TempleVotive` | 棱镜 / 急拍 / 白枝 | 浮印 / 共鸣环 | 3 |
| `Theatre` | 回声剧场 | 4200 | 3400–4000 | — | — | ✓ | `Seal`, `Trial` | 南北四级对称观众台阶、连续坡道、顶部平台与 1~2 侧舞台后方通道 | `SM_SanctumArch`, `SM_TempleVotive` | 棱镜 / 急拍 / 白枝 | 浮印 / 共鸣环 | 3 |

---

## 二、遗物与道具总表（`DT_SanctumRelics.csv`）

> 试炼、林地与轨道遭遇完成后，将在击败位置掉落物理黑白渐变立方体（`ASanctumRelicDrop`），玩家靠近按 `F` 打开下列三选一藏品 HUD；倒塔厅隐藏藏室则直接在近处按 `F` 拾取对应槽位遗物。

| RowName | 槽位 | 名称 | HUD 短效 | 详细效果 | 图标 | 强度 | 速率 | 活力 | 生命上限 | 回复 | 来源标签 |
| :--- | :---: | :--- | :--- | :--- | :--- | :---: | :---: | :---: | :---: | :---: | :--- |
| `Prism` | `1` | 棱镜 | `伤害 +9` | 步枪单发伤害 +9 | `Diamond` | +1 | 0 | 0 | 0 | 0 | `TrialReward;Reliquary` |
| `Haste` | `2` | 急拍 | `射速换弹 +18%` | 射速与换弹速率 +18% | `Bars` | 0 | +1 | 0 | 0 | 0 | `TrialReward;Reliquary` |
| `WhiteBranch` | `3` | 白枝 | `生命 +30` | 生命上限 +30，恢复 55 | `Cross` | 0 | 0 | +1 | +30 | +55 | `TrialReward;Reliquary` |

---

## 三、遭遇体与怪物池总表（`DT_SanctumEnemies.csv`）

| RowName | 名称 | 原型定位 | 威胁预算 | 基础耐久 | 基础伤害 | 节拍 (秒) | 允许房型 | 实现状态 | 行为说明 |
| :--- | :--- | :--- | :---: | :---: | :---: | :---: | :--- | :---: | :--- |
| `FloatingSeal` | 浮印 | `TargetCore` | 1 | 3 | 0 | 0.27 | `Abbey;Towers;Crypt;Reservoir;Archive;Theatre;Gate` | `Implemented` | 绕房间中心环轨漂浮，主动发射金色弹幕并配合步枪射击摧毁 |
| `ResonanceRing` | 共鸣环 | `AreaHazard` | 1 | 0 | 12 | 1.30 | `Abbey;Towers;Crypt;Reservoir;Archive;Theatre;Gate` | `Implemented` | 锁定出现瞬间的玩家脚下位置，延时警示后引爆范围伤害，移出圆环即可躲避 |
| `DroneConcept` | 游隼机兵 | `RoamSkirmisher` | 2 | 90 | 4 | 2.30 | `Hollow;Abbey;Towers;Crypt;Reservoir;Archive;Theatre;Gate` | `Implemented` | 棍状机以五束红光扫描并汇聚定点，熄灭后向原区域扫射1秒共12发散布弹 |
| `SciFiDrone` | 重型哨卫 | `HeavySentinel` | 3 | 165 | 11 | 3.00 | `Hollow;Abbey;Towers;Crypt;Reservoir;Archive;Theatre;Gate` | `Implemented` | 球状机悬停蓄力，白底黑边电磁球成形并短暂停留，发射后8秒内遇墙反弹 |

---

## 四、策划长期工作流（改表 → 热生效 → 打包导入）

### 1. 日常调数 / 改中文文案（无需重新编译 C++）
1. 用 Excel 或任意编辑器直接修改 [`Content/Sanctum/Data/`](../../Content/Sanctum/Data) 下的三份 UTF-8 BOM CSV 文件（保持第 1 列列名 `---` 不变，建议文本中勿用英文半角逗号，改用顿号 `、` 或分号 `;`）。
2. 在开发期编辑器或 `-game` 模式下，`FSanctumCatalog` **自动优先热读这 3 份 CSV**；若编辑器正在 Play 中，打开控制台运行：
   ```text
   Sanctum.ReloadCatalog
   Sanctum.DumpCatalog
   ```
   即可实时重载并打印校验结果。

### 2. 同步导入 UE `.uasset`（供编辑器浏览与打包烹饪）
`Config/DefaultGame.ini` 已将 `/Game/Sanctum/Data` 加入 `DirectoriesToAlwaysCook`。修改 CSV 后（需先关闭运行中的 `UnrealEditor`），执行一次无头导入脚本更新 3 个 `UDataTable` 资产：

```powershell
. ./Scripts/Common/_paths.ps1
& $EditorCmd "$UProject" -ExecutePythonScript="$Proj\Scripts\Sanctum\import_sanctum_tables.py" -unattended -nosplash -nullrhi -stdout
```

### 3. 新增房型 / 遗物 / 怪物的扩展 Checklist
- **新增怪物（Planner + Runtime）**：
  1. 在 `DT_SanctumEnemies.csv` 追加一行（定义 `Archetype`、`ThreatCost`、`BaseIntegrity`、`BaseDamage`、`CadenceSeconds`、`AllowedHalls`）；
  2. 在 `DT_SanctumRooms.csv` 对应房型的 `EnemyPool` 加入该怪物 ID；
  3. 在 `ASanctumGameMode` 中接入对应 `Archetype` 的生成与 AI 行为，并将 `ImplementationState` 改为 `Implemented`。
- **新增箱庭房型**：
  1. 在 `SanctumPlan.h` 的 `EHall` 枚举及 `SanctumCatalog.cpp` 的 `GRoomRowNames[]` 中按顺序登记；
  2. 在 `DT_SanctumRooms.csv` 追加对应行，在 `Architecture/SanctumRooms_Core.cpp` 或 `SanctumRooms_Extended.cpp` 实现房型生成器并向 `FSanctumRoomRegistry` 注册，并在 `SanctumSmoke.cpp` 补充通路与碰撞校验。
- **扩展遗物池**：
  1. 在 `DT_SanctumRelics.csv` 追加或修改条目（三选一以外的池化扩展时同步放宽 `FSanctumCatalog` 的槽位数量与抽选逻辑）。
