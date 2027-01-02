# Ebbing Rainbow（虹不我与）

> **UE 5.9 太空开放世界 FPS + RPG 游戏**。核心关卡为无缝公转星系 `Lvl_Cosmos`，建筑与空间视觉参考《Blackshard》的曲线粗野主义清水混凝土与高反差黑白光影，辅以克制的薄膜虹彩点缀。中长期演进方向参考《泰拉瑞亚》——向随机化、永久成长的太空开放世界扩展（模块化吸附建造、地表/太空巨型 Boss、多流派武器与 NPC 居住网络），详见[未来开发方向](Docs/Design/Future_Direction.md)。

早期原型均已归档，不属于当前主线（见[归档索引](Docs/Deprecated/README.md)）。`Source/EbbingRainbow/Legacy/` 已通过 `SkipSourceDirectories` 退出编译，仅保留等待后续实装的 **Relic 遗物围棋卡牌解谜** 与 **风声音效** 源码参考。

## 快速开始

环境要求：**Windows、UE 5.9、Git LFS**。在工程根目录执行：

```powershell
git lfs install
git lfs pull
powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
```

用 UE 5.9 打开 `EbbingRainbow.uproject` 即可按需进入以下关卡（克隆依赖、构建与无头烟测见[开发与自动化](Docs/Engineering/Development.md)，完整操作与键位见[试玩与键位指南](Docs/Sanctum/Sanctum_Gameplay.md)）：

| 关卡 | 路径与定位 | 快捷入口 |
| :--- | :--- | :--- |
| **`Lvl_Cosmos`**（核心关卡） | 无缝公转星系主舞台：从 Oasis 大厅出发，驾驶 Skiff 探索各轨道天体并直入第五轨道圣匣。按 `B` 开 50 格背包、`K` 召回并归位飞船、`Esc` 打开暂停与非 Shipping 无敌/无限体力调试开关。 | 直接 Play |
| `Lvl_Sanctum`（场景测试） | 独立运行与轨道圣匣共用 `ASanctumEncounter` 的随机圣殿箱庭，相同 `SanctumSeed` 结果一致（如 `?SanctumSeed=10` 体验 11 室新房型）。 | `& ./Scripts/Sanctum/play_sanctum.ps1 -Seed 1` |
| `Lvl_Woodland`（场景测试） | 单独测试林地场景，不属于核心关卡流程。 | 直接 Play |
| `Lvl_Arena`（战斗试验场） | 独立测试武器库、可重复召唤无人机、原创 Boss「女王」，以及出生点后墙 6 展位统一 VFX 展厅，详见[Arena 与女王 Boss](Docs/Systems/Arena_Boss.md)与[VFX 特效图鉴](Docs/AudioVisual/VFX.md#arena-预览)。 | 直接 Play |

## 核心星系与视听亮点

`Lvl_Cosmos` 采用“星系坐标组织天体、天体局部坐标组织地表与舱内物件”的无缝公转架构（详规见[轨道运行架构](Docs/Orbital/Orbital_Runtime.md)与[轨道重构方案](Docs/Orbital/Orbital_Redesign.md)）：

| 轨道 | 天体 / 巨构 | 核心特色与专题入口 |
| :---: | :--- | :--- |
| 0 | **阑宿五（Languen V）** | 黑红母恒星、日珥拱起与近距 `LocalSolarSun` VSM 阴影切分 · [设定集](Docs/Design/World_Lore.md) |
| 1 | **赤砾星（Caldera）** | 破碎地壳、地层错位、北极[月蚀教堂](Docs/Orbital/Orbital_Runtime.md#赤砾星的月蚀教堂和地表颜色)与可调自转 · [双星开发方案](Docs/Orbital/Orbital_Planets.md) |
| 2 | **Oasis（奥尼尔生态筒）** | 玩家出发基地、[Oasis Hall 曲线粗野主义首件样本](Docs/Design/Curvilinear_Brutalism.md#标准样本-01-oasis-hall)、Skiff 停机坪、12 柱激光滑索与伴飞卫星 · [轨道运行](Docs/Orbital/Orbital_Runtime.md#oasis-大厅基地) |
| 3 | **冰川星（Glacier）** | 可双面着陆的低重力星环、180s 大气潮汐与退潮显露的沉城 · [双星开发方案](Docs/Orbital/Orbital_Planets.md#3-冰川星--永昼之海) |
| 4 | **子午环站（Meridian）** | 四相周期玻璃/实墙交替围护，大小轮间 3 条对称径向激光滑索穿梭 · [轨道运行](Docs/Orbital/Orbital_Runtime.md#第四轨道的子午环站) |
| 5 | **圣匣（Reliquary）** | 边长 800m 玄武岩分形立方体、外壁 24 柱 / 46 边跨面滑索，无缝入港挑战 7/9/11 室随机箱庭 · [圣匣机制](Docs/Orbital/Orbital_Runtime.md#第五轨道的圣匣) |

- **建筑与空间美学**：外立面统一遵循[曲线粗野主义](Docs/Design/Curvilinear_Brutalism.md)，圣匣室内遵循严格封闭边界与分形粗野主义细节（[圣殿空间设计](Docs/Sanctum/Temple_Interior.md)）。
- **武器与道具**：规划参考《遗迹2》的星系原创枪械与参数化管线（[星系武器开发指南](Docs/Systems/Weapon_Pipeline.md)），配套 50 格背包与拾取物体系（[道具目录](Docs/Systems/Item_Catalog.md)）。
- **参数化组件化 VFX 体系**：基于 **「8 原子内核 × 语义色板 × 9 类几何构造器 × 多层配方与爆发周期」** 四维正交架构，在 `Environment/` 提供统一入口 [`UERVFXLibrary`](Source/EbbingRainbow/Environment/ERVFXLibrary.h) 与零空载爆发调度子系统 [`UERVFXSubsystem`](Source/EbbingRainbow/Environment/ERVFXSubsystem.h)（`UERVFXRecipe` 资产化配置）；通过组合复用体积熔焰球、流场折射涡柱、周期闪烁光束（支持零 MID 按实例染色）等原子模块覆盖场景、敌人与武器特效，并在 `Lvl_Arena` 展厅集中验收（[VFX 特效图鉴与制作指南](Docs/AudioVisual/VFX.md#统一参数化--组合化-vfx-架构已实装)），配套支持公转惯性随动的 Niagara 战斗与环境管线（[战斗与环境特效](Docs/AudioVisual/Combat_VFX.md)）。
- **原创视听与面罩 HUD**：主题曲[《第五轨道的回信》](Art/Audio/FifthOrbit/README.md)与圣匣 10 轨 D Dorian 配乐均为零采样原创 DSP 合成（[神性配乐系统](Docs/AudioVisual/Audio_SacredMusic.md)），实时战斗/轨道音效由程序化 DSP 底座驱动并规划向 MetaSounds 演进（[音效底座](Docs/AudioVisual/Audio_ProceduralSFX.md)）；实时 HUD 坚持“图形优先、零长句播报”，采用 C² 凹面面罩投影与薄膜彩虹干涉（[凹面面罩式 HUD](Docs/AudioVisual/Visor_HUD.md)）。

## 工程结构速览

完整六大架构支柱图、子目录映射与单向依赖边界见[架构与源码地图](Docs/Engineering/Architecture.md)。

| 模块（`Source/EbbingRainbow/`） | 核心职责 |
| :--- | :--- |
| `Campaign/` | 跨关底座：存档与状态（`ERRun` / `ERSave`）、O(1) 四大目录、背包/对话/武器/奖励子系统、统一模态栈与输入锁、世界注册表、弹丸池与通用 FPS/Boss 接口 |
| `Sanctum/` | 圣匣遭遇与共享圣殿：`ASanctumEncounter`、楼层规划与箱庭建筑生成、步枪与无人机、藏品及测试关 Mode/HUD |
| `Orbital/` | 核心太空关 `Lvl_Cosmos`：零依赖公转+重力底座 `Framework/`、6DOF 角色与 Skiff、各天体与 Oasis 生态流送、圣匣外壳/滑索与面罩 HUD |
| `Arena/` | 独立试验场 `Lvl_Arena`、蛛形机械 Boss「女王」`AQueenBoss` 与池化特效子系统 |
| `Core/` `Audio/` `Rendering/` `Environment/` `UI/` | 底层日志与资产目录、程序化 DSP 音效与神性配乐、厚涂后处理、动态气象/光丝与统一参数化组件化 VFX 底座（`ERVFX*` / `ERPrismVFX`）、帧合批面罩绘制器与公共 UI |

## 文档导航

全部现行文档按主题归类在 **[Docs/README.md](Docs/README.md)**，常用直达入口：

| 方向 | 入口 |
| :--- | :--- |
| 架构、构建与编码规范 | [架构与源码地图](Docs/Engineering/Architecture.md) · [开发与自动化](Docs/Engineering/Development.md) · [UE 5.9 编码规范](Docs/Engineering/Coding_Guidelines.md) · [AGENTS.md](AGENTS.md) |
| 世界观、建筑与演进规划 | [设定集](Docs/Design/World_Lore.md) · [曲线粗野主义](Docs/Design/Curvilinear_Brutalism.md) · [未来开发方向](Docs/Design/Future_Direction.md) |
| 轨道关 `Lvl_Cosmos` | [轨道运行架构](Docs/Orbital/Orbital_Runtime.md) · [轨道重构方案](Docs/Orbital/Orbital_Redesign.md) · [赤砾星与冰川星](Docs/Orbital/Orbital_Planets.md) · [Oasis 支线提案](Docs/Orbital/Oasis_Gameplay.md) |
| 圣匣与试玩 | [试玩与键位指南](Docs/Sanctum/Sanctum_Gameplay.md) · [圣殿空间设计](Docs/Sanctum/Temple_Interior.md) · [圣殿数据总表](Docs/Sanctum/Sanctum_Catalog.md) · [美术登记](Docs/Sanctum/Sanctum_Art.md) |
| 武器、道具与 Boss | [星系武器开发指南](Docs/Systems/Weapon_Pipeline.md) · [道具与背包](Docs/Systems/Item_Catalog.md) · [Arena 与女王 Boss](Docs/Systems/Arena_Boss.md) |
| 视听、特效与 HUD | [凹面面罩 HUD](Docs/AudioVisual/Visor_HUD.md) · [VFX 特效图鉴与制作指南](Docs/AudioVisual/VFX.md) · [战斗与环境特效](Docs/AudioVisual/Combat_VFX.md) · [音效底座](Docs/AudioVisual/Audio_ProceduralSFX.md) · [神性配乐](Docs/AudioVisual/Audio_SacredMusic.md) · [厚涂风格](Docs/AudioVisual/Painterly_Style.md) |
| 历史原型归档 | [归档索引](Docs/Deprecated/README.md) |

## 版权与合规

配乐与声景为原创程序化 DSP 合成，记录见[主题曲说明](Art/Audio/FifthOrbit/README.md)与[神性配乐溯源](Content/Audio/Music/PROVENANCE.md)。第三方素材与插件入库边界见[克隆与依赖](Docs/Engineering/Development.md#1-克隆与依赖)。
