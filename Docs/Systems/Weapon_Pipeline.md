# 星系武器开发指南

**目标**　参考《遗迹2》中探索与独特武器相结合的体验，在 `Lvl_Cosmos` 让玩家发现几十把原创枪械。按约 30 把估算制作量，先用 3 把验证工作流。参数化生成发生在开发期，每把成品有稳定的身份、造型和获取方式。玩家在不同地点找到它们，再通过本局藏品改变战斗表现。

## 当前进度与开发顺序

| 阶段 | 当前状态 | 下一项工作 |
|---|---|---|
| 01 · 步枪数据化 | 已落地：[武器注册表](../../Source/EbbingRainbow/Campaign/Catalogs/ERWeaponCatalog.h)（`DT_Weapons.csv` + 内置默认）统一 Rifle_1 的模型/数值，[ASanctumRifle](../../Source/EbbingRainbow/Sanctum/Combat/SanctumRifle.h) 按注册行装配，保留现有射击与换弹表现 | 每把枪的握姿 `PoseProfile` 与锻造数值复核 |
| 02 · 手枪与切换 | 已落地基础版：注册表含 `SM_Pistol` 与 `Oasis_Sluice` 两把手枪，[装备库子系统](../../Source/EbbingRainbow/Campaign/Combat/ERWeaponSubsystem.h) + [方块 Actor](../../Source/EbbingRainbow/Campaign/Combat/ERWeaponStation.h) 经 F 交互切换模型与数值（半自动已生效） | 核实手枪骨架/动画槽、切枪保留余弹、发现点解锁与存档 |
| 03 · 原创样枪 | 武器专用工具已落地（`Scripts/Weapons/`，见下「首批五把模型」）：以「错层」为首件验证可重复生成、分件导出与导入回读，模型已进 `/Game/Weapons/Generated/` | 接入持枪 Actor（`PoseProfile` + 活动件驱动），再做弹束与赤砾星拾取 |
| 04 · 批量制作 | `DT_Weapons.csv` 与同名 UE 数据表共 10 把，全部默认解锁。首批 5 把生成枪之外，新增 [圣匣系列](#圣匣系列) 3 把 | 校准第一人称握姿和开火反馈，后续再接入发现点和独立活动件 |

武器专用脚本、配方与模型资产已落地（复现命令与验证记录见下）；已落地基础版武器系统（注册表 + 解锁/装备子系统 + 装备库方块 + 选择 HUD + 每把枪独立数值含弹丸数/散布/半自动，`sanctum_smoke.ps1 -WeaponTest` 覆盖），发现点解锁与保存规则仍为设计提案。除现有步枪外，样枪名称与数值均为试验值。现有玩法与键位以[试玩指南](../Sanctum/Sanctum_Gameplay.md)为准。

**按任务查阅**　[设计新枪](#单枪开发模板) · [首批数值](#首批三把与基准) · [制作资产](#从建模配方到-ue-资产) · [绑定动作](#动画声音与手感) · [配置攻击](#数值和攻击怎样接入) · [验证](#回归与验收)

## 新增玩家枪械

所有玩家枪械共用 [`ASanctumProjectileWeapon`](../../Source/EbbingRainbow/Sanctum/Combat/SanctumProjectileWeapon.cpp)。普通新枪在 [DT_Weapons.csv](../../Content/Weapons/Data/DT_Weapons.csv) 增加一行即可，现有 [`ASanctumRifle`](../../Source/EbbingRainbow/Sanctum/Combat/SanctumRifle.cpp) 负责装配。新增专用持枪类时继承同一个基类，把 `MuzzlePoint` 挂在第一人称枪模上，通过表现回调更新模型、动画和灯光。输入统一调用 `StartFiring` 和 `StopFiring`，发射时序、扣弹、反冲和弹丸生成由基类负责。

| 字段 | 填写方式 |
|---|---|
| `MuzzleX/Y/Z` | 主体网格局部空间的枪口锚点，单位厘米 |
| `ProjectileStyle` | 默认填 `Standard`，选择紫色半月时填 `Crescent`。弹形与发射规则独立 |
| `ProjectileSpeed` | 相对枪口的速度，单位厘米/秒。夕祷的 7800 对应 78 米/秒 |
| `PelletCount`、`SpreadDeg`、`Damage` | 每次齐射的弹丸数、散布半角和每颗弹丸基础伤害。一次齐射消耗一发弹药 |
| `bFullAuto`、`RefireRate` | 是否按住连射、两次发射的基础间隔（秒） |

基类在 `TG_PostPhysics` 等待手臂动画完成，用 `TransformWorldToFirstPerson` 对齐枪模与场景视野。每次发射只采样一次枪口位置和后坐前的三维移动速度。开放空间额外叠加天体参考系速度，圣匣内的父级变换已经携带这部分运动。所有弹丸从下一帧开始积分，离膛后独立飞行。

只改表时，在编辑器关闭后从工程根运行以下命令，同步打包使用的 DataTable 并验证。若改过 C++，先按开发流程完成全量构建。

```powershell
. ./Scripts/Common/_paths.ps1
$Importer = Join-Path $Proj 'Scripts/Weapons/import_weapons.py'
& $EditorCmdExe $UProject -run=pythonscript "-script=$Importer --catalog-only" -nullrhi -unattended -nop4
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -WeaponTest
& ./Scripts/Orbital/view_smoke.ps1
```

武器烟测逐行检查移动射击、弹丸数量、散布、枪口位置和速度，并用临时 ID 测试多弹半月。轨道视角烟测检查公转中的连射和深空高速斜飞时的开火急停。

## 一把枪从哪里开始

先写一句玩家会转述的话。例如「我在赤砾星等两块岩板合拢，拿到了那把等一拍就能把弹束收紧的枪」。然后定下三件事。

1. **发现它时做什么**。在星球已有的探索动作中多走一步。拾取后，回程立即给一次发挥长处的机会。
2. **开火时要做什么选择**。明确一种有代价的优势。比如近距离追求连射，跨层射击则放慢节奏。
3. **玩家怎么知道武器准备好了**。用枪身动作、声响和准星变化表达同一个状态。关卡环境、枪械造型和功能共用一个细节。

初期按 5 个出产地、每地约 6 把组织内容。数量只用于估算。**出产地决定视觉和故事，握姿决定动作，攻击规则决定玩法**。三者各自复用，避免为了补齐组合而生产相似武器。

| 出产地 | 可借用的环境形状 | 可试做的固有能力 | 发现方式示例 |
|---|---|---|---|
| Oasis | 陶白护板、深色密封条、舱窗刻度 | 停火后恢复首发精度 | 飞船停机坪旁的维护工具 |
| 赤砾星 | 断开的深色岩板、暗金弧轨 | 两瓣复位后散射收束 | 活动岩板对接时才能抵达的侧台 |
| 冰川星 | 半透层片、水位线、黑塔竖缝 | 蓄力越久，贯穿目标越多 | 退潮时露出的沉城高台 |
| Meridian | 轮辐、同心刻度、薄壁环 | 射击给目标留下短时导引标记 | 环站外缘的零重力维护路径 |
| 第五轨道圣匣 | 嵌套方框、窄缝虹彩 | 连续命中同一目标触发回声 | 支路内的固定藏室，先不改终试炼结算 |

建议先做「固定命名枪 + 独有动作或能力 + 共用藏品强化」。武器保持固定身份，藏品带来本局差异。等多把武器确实需要交换同一能力时，再考虑可装卸改装槽。

## 单枪开发模板

复制下表填写一把新枪。先确定玩家为何寻找它、开火时要做什么选择，再决定哪些零件和行为需要新增。下面以「错层」为例。表内 ID 仅演示关联方式，正式数值落在对应源表，避免在多处手工同步。

| 填写项 | 示例 |
|---|---|
| 武器 ID 与显示名 | `Caldera_Fault` · 错层 |
| 发现点与条件 | `Caldera_Maintenance01` · 岩板对接后从定点侧台进入，回程可试射对岸无人机 |
| 操作与代价 | 按住左键快速散射，停火等待收束可换取远处命中率 |
| 母型与人工精修件 | 赤砾星长枪，精修枪尾双弧刻线和滑槽 |
| 握姿与机械动作 | 复用长枪握姿，左右护板错位后归拢，能源舱随换弹移动 |
| 攻击配置与新增规则 | `Cone_Recovery` · 同次发射共享伤害预算，停火时间决定散布 |
| 状态反馈 | 护板合拢、准星收紧和短提示音同步 |
| 关键验收 | 对同一浮印分帧命中，监测扣点与冲量次数。切枪和重返发现点时检查余弹及领取记录 |

同一个 `WeaponId` 关联一份武器定义和对应的表现配方。多把枪可引用同一个 `AttackId`。每处放置单独分配 `SourceId`，便于分别记录玩家已探索的地点和持有的枪械。改显示名时保留这些 ID。

## 首批三把与基准

| 样枪 | 每次发射总伤害 | 间隔 | 弹匣 / 换弹 | 这把枪验证什么 |
|---|---:|---:|---:|---|
| 现有 Rifle_1 | 24 | 0.115 秒 | 30 / 1.65 秒 | 自动射击、弹速 68 m/s、现有握持和反馈完全保留 |
| 维护手枪（暂名） | 48 | 0.30 秒 | 12 / 1.35 秒 | 现有手枪资产、半自动、第二套手势与切枪 |
| 错层（暂名） | 96，8 颗各 12 | 0.64 秒 | 6 / 2.10 秒 | 原创建模、分件运动、散射、实际发现和持有状态 |

两把新枪都是初始试值。以[敌人数值表](../../Content/Sanctum/Data/DT_SanctumEnemies.csv)中压力为零、生命 90 / 165 的轻重无人机为靶。理想全中时三把分别需要 4 / 7、2 / 4、1 / 2 次发射。错层面对轻机必须 8 颗全中才能一击击毁，少中一颗就只有 84。这个临界点直接决定散射和射程手感。实际房间生命还受[生成压力](../../Source/EbbingRainbow/Sanctum/Combat/SanctumEnemy.cpp)影响。

**错层首版**　开火瞬间，两片黑色护板向外错开，露出暗金弧线。0.64 秒可再发，此时弹束半角 9°。等到 1.05 秒两道弧线合拢，半角收至 2.5°，伴随短促清音。初次装备和换弹完成时收紧。按住左键可持续宽射，松手等一拍可点射。射速加成等比例缩短两段时间。两种状态的总伤害一致。零重力时保留右键制动。

## 从建模配方到 UE 资产

### 1. 从已有脚本提取通用工序

- [Meridian 建模](../../Scripts/Orbital/model_meridian.py)已有截面放样、倒角轮廓、环段、流形和退化面检查。[Skiff 建模](../../Scripts/Orbital/model_skiff.py)展示了如何让固定件和活动件共用截面，再分开导出，还验证了驾驶员的视野。
- 建议抽出没有顶层场景操作的通用函数。直接导入现有建模入口会触发 Blender 场景重置或生成。空间站的 16 米 UV 平铺尺度、最小三角面面积和整船包围盒容差也要按道具尺度重设。
- [Skiff 导入](../../Scripts/Orbital/import_skiff.py)和 [Meridian 导入](../../Scripts/Orbital/import_meridian.py)提供按名称绑定材质、检查尺寸和导入回读的范例。[步枪材质脚本](../../Scripts/Sanctum/fix_rifle1_materials.py)可参考纹理通道修正。武器单独生成资产，不执行关卡布置或共享原件重写。
- 开始复用前确认轨道脚本和所需依赖均纳入版本控制。新 Python 脚本经[公共路径工具](../../Scripts/Common/_project_paths.py)解析工程路径。

### 2. 把精修和生成分开保存

建议在 `Art/Weapons/` 保存配方和人工源文件。一个家族先做一把精修母型，锁定握把、支撑手接触面、视线和弹匣插口。用截面序列控制主轮廓，用独立参数控制护板开口、层片节距、光带、换弹件和活动行程。调整造型时禁止通过整体非均匀缩放改变手的位置。

| 层次 | 做法 | 错层的例子 |
|---|---|---|
| 轮廓 | 手工决定前后比例、留白、主要负形 | 开叉前端，能透过中缝看到远处目标 |
| 结构 | 脚本生成有厚度的板件、接缝、导轨、限位和真实倒角 | 以同一条弧线切出两片护板，对齐时拼成整环 |
| 近景 | 手工制作焦点件、边缘磨损遮罩和刻字，烘焙小倒角与法线细节 | 视野近侧的刻线、磨亮的滑槽和弧线端点 |
| 表面 | 共享金属、陶瓷、橡胶与克制的发光材质，靠粗糙度区分黑白表面 | 外层炭黑、内轨暗金、收紧时仅一线虹彩 |

人工焦点件保存在独立的 `Overrides.blend` 集合，以稳定零件 ID 替换生成件。生成文件写入 `Saved/Weapons/<WeaponId>/`，重建时保留人工源文件。先检查[第一人称相机](../../Source/EbbingRainbow/Campaign/Host/ERFirstPersonCharacter.cpp)的 70° 视场与 0.6 渲染缩放，再看侧视和世界模型。渲染缩放不烘进 FBX。

### 3. 输出固定接口

约定 **导入 UE 后** 局部 +X 向前、+Z 向上，单位厘米，右手握点为原点。Blender 内部用米，导入时核验一个已知长度及三个基向量，避免重复换算。旧 Rifle_1 用独立偏移适配，保留已校准的局部枪口 `(0, -46.5, 20.5)`。

- 静止件合并成 `Body`，活动件独立导出，错层只需 `Plate_L`、`Plate_R`、`Cell`。世界拾取外观使用同一配方的闭合姿态。所有可见面用局部 UV 或 `LocalPosition(Primitive)`，包括磨损噪声、法线和虹彩纹理。
- 同一次生成输出 `anchors.json`，写入各件相对根的静止变换、运动轴与行程，以及 `Grip_R`、`Support_L`、`Muzzle`、`Sight`、`CellSeat`。枪口和护板从同一截面计算。导入器将锚点写入表现资产或网格 Socket，游戏不读 Blender 文件。
- 导入到 `/Game/Weapons/Generated/<WeaponId>/`。按槽名绑定材质，校验尺寸、活动件名称、锚点朝向、UV、近端相机遮挡和完整行程的穿插。生成报告记录三角面数、材质槽、贴图与部件数。先量一把精修样枪，再确定批量预算。
- 软引用目录纳入 [Cook 配置](../../Config/DefaultGame.ini)，包含复用的手枪目录。共享材质若需局部化，在 `/Game/Orbital/` 生成副本并逐槽替换。导入第二次需保持路径和引用稳定。

### 4. 分品类体量与第一人称占屏规范

不同品类的武器在建模截面与第一人称占屏上必须明确拉开梯度，**不要把常规步枪做成重炮级粗度**：

| 品类 | 横截面与轮廓原则 | 第一人称占屏边界 |
|---|---|---|
| 手枪 / 轻型副武器 | 机身纤薄、无宽大侧翼 | 紧凑收敛在右下角下沿，视野最通透 |
| 步枪 / 精确长枪 | **整体偏纤细修长**；机匣近眼段避免厚重外凸装饰（如大直径侧环/宽护板），收紧高度与宽度 | 顶部廓形压在屏幕水平中线以下，左侧远离中心准星，不压迫右下角 HUD（速度/重力/弹药） |
| 大炮 / 重型武器 | **允许粗壮厚重的截面与高存在感**，可用宽大炮身、大型环阵或外露能量腔表达火力重量 | 允许占据第四象限大部分区域，以体量换取压迫感与威力反馈 |

- **模型与机位分工**：品类轻重首先由模型自身截面比例决定；全局占屏大小由[第一人称相机](../../Source/EbbingRainbow/Campaign/Host/ERFirstPersonCharacter.cpp)的 `FirstPersonFieldOfView` 与 `FirstPersonMesh` 相对相机偏移共同控制（`FirstPersonScale` 仅压缩景深防穿墙，不改变屏幕占比）。需要按品类微调构图时应偏移手臂/相机空间挂点，**避免仅靠大幅挪动单枪 `VisualLoc` 缩景导致右手脱把**。
- **已知待校准项**：`Fifth_Vesper`（夕祷）定位为默认自动步枪，但当前[生成器](../../Scripts/Weapons/reliquary.py)的机匣侧翼环（`Y = ±45 mm`、半径 56 mm）与前部转环/上颌（外环直径约 20 cm、上颌高至 `Z = 225 mm`）已接近重炮体量，在现行 `70°` 第一人称 FOV 下几乎占满第四象限；后续需按步枪标准收窄截面与近眼外凸件，并结合第一人称 FOV 复核实机视野。

## 圣匣系列

[查看三把武器的 Blender 模型渲染图](../../Art/Weapons/Reliquary.png)

近景可分别查看 [夕祷的错轴环和悬芯](../../Art/Weapons/Fifth_Vesper_Detail.png)、[晷针的螺旋弧轨](../../Art/Weapons/Fifth_Gnomon_Detail.png)和[香炉的九叶涡轮](../../Art/Weapons/Fifth_Censer_Detail.png)。使用 Blender 后台运行 [render_reliquary.py](../../Scripts/Weapons/render_reliquary.py) 可从三个源模型重建这四张图。生成模型后，追加 `-- --motion` 可读取 `anchors.json` 并渲染[四秒运动预览](../../Art/Weapons/ReliquaryMotion.mp4)。其中流光由 Blender 近似模拟，夕祷在约第 1 至 2 秒连射。

在 `Lvl_Arena` 出生点左侧旋转方块前按 `F`。打开武器库后点击卡片，或用下表数字键选枪。三把枪沿用共用持枪、开火与换弹动作。

| 键 | 武器与源模型 | 特征 | 射击参数 | 三角面 |
|---|---|---|---|---:|
| 8 | [夕祷](../../Art/Weapons/Sources/Fifth_Vesper.blend) | 三道扭环绕紫光悬芯异轴自转，射击时加速 | 自动，36 发，间隔 0.082 秒 | 30,768 |
| 9 | [晷针](../../Art/Weapons/Sources/Fifth_Gnomon.blend) | 象牙白分枝弧轨、青色脉冲沿树枝流向枪口 | 半自动，7 发，间隔 0.72 秒 | 33,588 |
| 0 | [香炉](../../Art/Weapons/Sources/Fifth_Censer.blend) | 双侧九叶涡轮持续转动，回卷焰冠、环绕五孔枪口的琥珀光带 | 半自动，每发 5 颗，8 发，间隔 0.38 秒 | 23,668 |

[生成器](../../Scripts/Weapons/reliquary.py)用毫米描述几何，沿空间路径放样。主体 `Body`、左右曲线侧板 `Relief_L` 和 `Relief_R`、独立转动部件共用握把原点。生成时检查各转动件与固定结构的相交情况，角度间隔 5°，并校验夕祷的三圈径向范围互不重叠。

- [持枪逻辑](../../Source/EbbingRainbow/Sanctum/Combat/SanctumRifle.cpp)让附件继承枪身变换，两套视角共用转角。夕祷的外、中、内环分别以 18、26、−36°/秒旋转。每次成功射击叠加转速，最高达待机的 8 倍，松手后按 0.32 秒的时间常数衰减。香炉的 `Turbine` 以 96°/秒旋转。修改轴心、轴向或转速后，需把 `anchors.json` 的 UE 参数同步到 `Spins` 表与武器烟测。
- 夕祷每发射出一道紫色半月波。两翼随开火时的视角横向展开，约 65 毫秒后宽 90 cm。两翼只发光，命中仍由中心半径 10 cm 的球形扫掠判定。展开速度和倾角在[弹丸逻辑](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.cpp)中调整。修改弧线、颜色或尾光后，在 UE 中运行[材质生成脚本](../../Scripts/Weapons/build_vesper_wave.py)重建 `M_VesperWave`，无需重新导入枪模。
- [导入器](../../Scripts/Weapons/import_weapons.py)把晷针三块网格的 `Ion` 槽绑定至 `M_GnomonFlow`。用局部 X 和游戏时间计算脉冲，每隔 42 cm 一道，沿枪口方向每秒移动 52.5 cm。瞄点保持常亮。

材质使用 [专用色板](../../Art/Weapons/reliquary_palette.json) 和 10 cm 平铺局部 UV。要修改铸造纹理可运行 `python Scripts/Weapons/cast_grain.py`，然后重新生成和导入。

当前仓库的配方目录包含这三把圣匣武器。执行下列命令导入全部配方，并根据 [CSV](../../Content/Weapons/Data/DT_Weapons.csv) 更新供打包使用的 `DT_Weapons.uasset`。编辑器运行时可单独生成模型，导入命令在编辑器未运行时执行。

```powershell
& ./Scripts/Weapons/build_weapons.ps1 -Only Fifth_Vesper
& ./Scripts/Weapons/build_weapons.ps1 -ImportUE
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -WeaponTest
```

## 首批五把模型（已生成）

工具链：共享调色板 [weapon_palette.json](../../Art/Weapons/weapon_palette.json)（Blender 与 UE 导入共读，材质槽以此为准）· 每把枪一份配方 [Art/Weapons/Recipes/](../../Art/Weapons/Recipes) · 共用建模库 [weapon_lib.py](../../Scripts/Weapons/weapon_lib.py)（从 Skiff/Meridian 抽出并按道具尺度重设：16 m→0.10 m UV 平铺、40° 锐边法线）· 生成器 [model_weapons.py](../../Scripts/Weapons/model_weapons.py) · 一键入口 [build_weapons.ps1](../../Scripts/Weapons/build_weapons.ps1)（自动定位 Blender：参数 / `BLENDER_EXE` / PATH / 注册表 / Steam 库）· UE 导入器 [import_weapons.py](../../Scripts/Weapons/import_weapons.py)（按槽名绑定 `MI_Wep_*`，母材质 `M_Wep_PBR`/`M_Wep_Glass`）。可编辑源文件在 `Art/Weapons/Sources/<WeaponId>.blend`，生成物在 `Saved/Weapons/<WeaponId>/`（FBX + `anchors.json` + `report.json`）。

| 武器 | 显示名 · 出产地 | 模板 / 签名件 | 活动件（独立导出） | 三角面 |
|---|---|---|---|---:|
| `Caldera_Fault` | 错层 · 赤砾星 | 长枪 / 双护板 + 分叉枪口 + 暗金弧轨 | `Plate_L`、`Plate_R`（绕 X 翻转）、`Cell` | 6308 |
| `Oasis_Sluice` | 水门 · Oasis | 手枪 / 陶白枪身 + 水门光缝 | `Slide`（后坐）、`Cell`（握把内弹匣） | 1312 |
| `Glacier_Lacuna` | 缺口 · 冰川星 | 长枪 / 三段半透冰片层 + 水位刻度 | `Bolt`（拉机）、`Cell`；冰片为静态件 | 5360 |
| `Meridian_Spoke` | 辐条 · Meridian | 长枪 / 薄壁环 + 六辐 + 刻度 | `Cell`（鼓形）；环为静态件 | 6852 |
| `Fifth_Echo` | 回声框 · 第五轨道圣匣 | 长枪 / 三重嵌套方框 + 虹彩缝 | `FrameOuter`（滑移）、`Cell`；内框为静态件 | 5724 |

以下为首批模型的原始复现命令，需要先恢复首批五份配方和 `weapon_palette.json`。已导入的模型可直接使用。

```powershell
powershell -ExecutionPolicy Bypass -File Scripts/Weapons/build_weapons.ps1            # 全部 5 把
powershell -ExecutionPolicy Bypass -File Scripts/Weapons/build_weapons.ps1 -Only Caldera_Fault -Render  # 单把 + 三视图预览
powershell -ExecutionPolicy Bypass -File Scripts/Weapons/build_weapons.ps1 -ImportUE  # 生成 + 无头导入 UE（需关闭编辑器）
```

接口与验证记录（2026-12-21）：几何在武器空间以恒等变换导出（Skiff 模式），导入后 UE 局部 +X 向前、+Z 向上、右手握点为原点、单位厘米；`Saved/Weapons/<Id>/anchors.json` 给出 UE 坐标的 `Grip_R`/`Support_L`/`Muzzle`/`Sight`/`CellSeat` 与各活动件枢轴、轴向、行程（UE 侧用枢轴 SceneComponent + 网格反向偏移挂件）。生成器断言（流形、最小三角面、总长、三角面预算）与 UE 导入回读（槽名、X/Z 包围盒漂移 <2 cm）全部通过；轴向实测（不对称的护板/枪机位置）：Blender +Y → UE −Y，与 `anchors.json` 约定一致。预览图在 `Saved/Weapons/<Id>/preview/`（侧视/顶视/斜视），已逐把检查造型；`/Game/Weapons` 已加入 `DirectoriesToAlwaysCook`。

已知边界：母材质为纯参数色，尚无纹理/噪声/磨损 pass（后续按局部坐标补表面细节）；法线走 40° 锐边 + EDGE 平滑导出（与 Skiff 同基础），枪管是否圆顺以编辑器目检为准；三角面总量偏低（1.3k–6.9k/把），第一人称近景若显粗再以配方增加细节件；动画、数值与拾取接入按后文推进。

## 动画、声音与手感

[现有步枪](../../Source/EbbingRainbow/Sanctum/Combat/SanctumRifle.cpp)已经把第一人称和第三人称分别挂到 `HandGrip_R`，有开火蒙太奇、换弹姿态补偿和枪身回弹。首版每种握姿做一份 `PoseProfile`，每把枪只存自己的握点修正和活动件参数。

1. 长枪继续用 `ABP_FP_Weapon`、`ABP_TP_Rifle`、`FP_Rifle_Shoot_Montage`、`MM_Rifle_Reload`。将步枪专用的换弹镜头空间偏移和后坐轴移入配置。先让支撑手接触面符合原动画，必要时再加左手 IK。取匣时降低 IK 权重，手归位时恢复。
2. 手枪候选资产在 `/Game/Weapons/Pistol/Meshes/SM_Pistol`、`/Game/Variant_Shooter/Anims/ABP_FP_Pistol`、`ABP_TP_Pistol` 和 `/Game/Characters/Mannequins/Anims/Pistol/`。文件已存在。需要进编辑器核实骨架、动画槽、相机变量及旧蓝图依赖。换动画实例后重新绑定相机与第一人称网格。
3. 仿照 [Skiff 舱盖](../../Source/EbbingRainbow/Orbital/Player/OrbitalSkiff.cpp)用归一化进度驱动静态零件。错层护板复位、准星半径、光带和提示音读取同一个收束进度。换弹动作、弹匣显隐和插入音读取同一个换弹进度。逻辑层决定补弹时刻，每轮仅一次。换枪、死亡或登船时取消未完成动作，清理旧蒙太奇、灯光、回调和镜头偏移，保留各枪实际余弹与冷却。
4. **声音架构**：现行 [ERCombatAudio.cpp](../../Source/EbbingRainbow/Audio/ERCombatAudio.cpp) 已按 6 类武器自动映射程序化 DSP 开火、分级换弹与着弹音；**已定案的下一阶段升级为「商业干声采样 + UE5 MetaSounds 混合分层方案」**（母版 `MS_Weapon_Master` + 每枪 Preset 软引用，现行 DSP 保留为兜底），待素材筹备完成后接入。每轮齐射只触发一次枪声、后坐和零重力冲量，命中与着弹音按目标/时间窗限频。详见 [程序化 DSP 音效底座与 MetaSounds 演进路线](../AudioVisual/Audio_ProceduralSFX.md#6-演进路线已定案--素材筹备中商业采样--ue5-metasounds-混合架构)。

## 数值和攻击怎样接入

### 每项数据只有一处可编辑来源

| 建议来源 | 拥有的数据 | 谁使用 |
|---|---|---|
| `Art/Weapons/Recipes/<WeaponId>.json` | 母型、截面、部件 ID、材质、人工覆盖件及表现种子 | Blender 批处理 |
| `DT_Weapons.csv` | 稳定 ID、名称、网格、枪口、扳机模式、弹形、弹丸数、半角、弹速、单颗伤害、间隔、弹匣、换弹和视角后坐 | 公共武器目录与发射基类 |
| `DT_WeaponAttacks.csv`（规划） | 未来的多攻击模式、寿命、命中规则与可选固有能力 | 射击逻辑 |
| 生成的表现资产 | 网格软引用、锚点、活动件变换、材质实例、音画配置引用 | 持枪、掉落与预览 |
| `DT_WeaponSources.csv` | 发现点 ID、武器 ID、宿主 ID、局部变换、解锁条件 | 天体和圣匣各自的生成器 |

按 [ERRelicCatalog](../../Source/EbbingRainbow/Campaign/Catalogs/ERRelicCatalog.cpp) 和 [导表脚本](../../Scripts/Sanctum/import_sanctum_tables.py) 的方式，开发期读 CSV，打包用生成的 DataTable。检查重复 ID、无效引用、负时长及不支持的组合。没有几何变化的调数无需启动 Blender。只预载装备、切换目标和附近展示用资产。

### 沿现有依赖方向演进

- **Campaign** 维护目录、装备状态、每次发射的数据快照和公共结算。[ERRunSubsystem](../../Source/EbbingRainbow/Campaign/Progression/ERRunSubsystem.cpp) 继续负责本局藏品与倍率。保留 [现有弹丸池](../../Source/EbbingRainbow/Campaign/Combat/ERProjectilePoolSubsystem.h) 和 [扫掠命中](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.cpp)。
- **Sanctum** 先在 [角色](../../Source/EbbingRainbow/Sanctum/Combat/SanctumCharacter.cpp) 和现有步枪中替换固定参数，保持原输入与 HUD 查询入口。让同一个持枪 Actor 按定义装配。只有新增行为才扩充公共攻击逻辑。
- **Orbital** 提供公转宿主、局部拾取点、参考系及零重力冲量。[现有反冲](../../Source/EbbingRainbow/Orbital/Player/OrbitalCharacter.cpp) 固定为 48，需独立于镜头俯仰配置。自由空间弹丸延续惯性速度，圣匣内遵循战斗参考系，防止重复叠加。公共层不反向引用场景类型。

首批组合只实现自动 / 半自动、单弹 / 锥形弹束、直接命中和停火收束。后续按真实武器需要增加连发、蓄力、射线、穿透、弹跳和命中标记。现有敌方 Pulse 针对玩家做命中检测，玩家弹跳弹要单独处理目标过滤、浮印、轨道核心与参考系。

### 每次发射是一次结算单位

1. 扳机通过冷却检查后分配 `ShotId`。全自动每次实际发射有各自 ID。扣弹、音效、反冲和触发能力各执行一次。弹道随机流由独立战斗种子和发射序号驱动。装饰、房间规划和掉落各自独立。
2. 当前 `WeaponDamage = 24 + 9 × Power + ExtraDamage`。迁移第一步将基础 24 放到步枪行，公共层输出加值。每枪先加一次棱镜，再按权重分配到弹丸。保留原有棱镜说明的加法语义。另测快枪与慢枪的收益差异，若改成比例增益，须同步调整藏品表和说明。
3. [圣匣场景测试](../../Source/EbbingRainbow/Sanctum/Mode/SanctumGameMode.cpp)和[轨道关](../../Source/EbbingRainbow/Orbital/Mode/OrbitalGameMode.cpp)目前对每颗弹丸做 `max(1, round(Damage / 12))`。建议在[共同遭遇](../../Source/EbbingRainbow/Sanctum/Encounter/SanctumEncounter.cpp)中，按遭遇实例、浮印 ID 和 ShotId 累加实际命中伤害，只扣「累计折算值减已扣值」。首颗命中即时反馈，后续允许增量为 0。不能再把零增量强制抬到 1。最后一颗失活或遭遇结束时清理记录，池对象复用时重置发射数据。
4. 例子取普通试炼压力 1，完整度 7。总伤害 24 的单弹扣 2 点，拆成 8 颗全中后，逐颗计分足以一次击碎。合并后仍扣 2 点。不同浮印分别统计，未命中部分不计。
5. 平衡报告至少记录近中远三档命中率、首杀时间、持续输出、换弹暴露时间、零重力位移和池峰值。空匣立即换弹时，理论循环秒数为 `(容量 - 1) × 间隔 + 换弹时长`，现有步枪约 144.4 伤害/秒。实测另查 30 / 60 / 144 帧的发射数，现有 Tick 冷却归零会损失帧内余量。192 个池槽由玩家和敌人共用，记录溢出数量。

## 星系拾取与保存

建议固定发现点，拾取后解锁图鉴并可装备。第一轮只保存本局持有状态，再确认是否跨存档永久收藏。若采用永久收藏，另存带版本号的已解锁 ID 集合，保留重试快照与永久解锁的区别。存档不依赖关卡 Actor 指针、世界坐标或 CSV 行号。

- 发现点用稳定的 `SourceId` 和宿主局部变换。按[轨道流送规则](../Orbital/Orbital_Runtime.md)管理展示物，已领取状态由常驻数据维护。圣匣随机房间按语义标签选位，不改变主路、种子、藏品三选一或终试炼结算。
- 复用 F 交互，按最近有效目标仲裁。拾取外观和运行时共享网格、材质和装配数据。关卡预览使用 `RF_Transient | RF_DuplicateTransient | RF_TextExportTransient`、`bIsEditorOnly = true`，不写入地图。面罩只给轮廓、键帽、弹量和收束刻度，避开右键制动及数字键选藏品。

## 回归与验收

### 现有回归入口

涉及 C++ 改动时，按[开发与自动化](../Engineering/Development.md)完成全量构建，再从工程根目录运行对应烟测。无头测试加载磁盘 DLL。下面的脚本覆盖现有流程，新增武器行为需要在相应模块的 `Tests/` 补充断言。

```powershell
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -Samples 100
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest
& ./Scripts/Orbital/orbital_smoke.ps1
```

核对[圣匣脚本](../../Scripts/Sanctum/sanctum_smoke.ps1)日志中的 `plans 10000 PASS`、`real floors=100` 和 `[Sanctum] Input PASS`，以及[轨道脚本](../../Scripts/Orbital/orbital_smoke.ps1)日志中的 `[Orbital] Smoke PASS`。同时检查异常日志。NullRHI 只用于逻辑验证。

### 首批武器验收清单

- [ ] **步枪**　无强化单发 24，获得一层棱镜后单发 33。检查急拍、空匣自动换弹、枪口位置和重试状态。
- [ ] **手枪**　两套握姿反复切换，覆盖换弹中断、按住开火登船和出入圣匣。旧动画正确退出，切换不会补满弹匣。
- [ ] **错层资产**　同一配方连续重建两次，人工精修件保留，材质槽、枪口、动画轴和引用稳定。检查编辑器预览与 PIE 一致，地图无意外修改。
- [ ] **错层战斗**　覆盖部分命中、跨帧命中、多枚浮印、零重力速度继承及弹丸池复用。一次齐射只产生一次反冲。
- [ ] **星系探索**　在赤砾星发现并装备样枪，远离到卸载区域后再折返，已领武器不会重复出现。相同种子下主路与原有藏品结果保持一致。
- [ ] **实机复核**　检查手指接触、切枪穿插、准星遮挡、表面粗糙度和音画同步，单独记录 GPU 帧耗。
- [ ] **量产门槛**　制作第四把复用现有机制的枪，仅变更配方、表现资产、数据表与发现点即可完成，无需新增枪械子类。
