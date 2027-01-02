# VFX 特效图鉴与制作指南

本页是全工程 VFX 的**主名册、参数化组合架构与资产总表**。核心名册采用 **中文功能名（English Name） · 核心算法** 命名，不走文学化命名：讨论画面与功能时用中英文标准名，在 UE 内容浏览器里按资产名搜索。`NS_*` 是 Niagara 系统，`M_*` 是母材质，`MI_*` 是材质实例。Prism 运行时按 `EERPrism` 枚举名拼接系统路径。

## 核心 VFX 名册

| 序号 | 名称与核心算法 | 主要资产 | 画面辨识点 | 适用场景 |
| --- | --- | --- | --- | --- |
| 1 | [体积熔焰球（Volumetric Plasma Orb） · 体积射线步进与涡流折射](#体积熔焰球) | `NS_Pyre` | 紫焰与琥珀色熔流翻卷，厚片喷流撕裂成碎滴，外圈推开背景 | 反应炉、敌人蓄力、大型弹体与爆心 |
| 2 | [流场折射涡柱（Flow Refraction Vortex） · 流场折射与褶皱高光](#流场折射涡柱) | `NS_Aurum` | 透明空气沿轴扭结，亮纹在褶面上断续掠过，微粒绕轴上升 | 遗物、信标、门框与空间裂隙 |
| 3 | [周期闪烁光束（Glitch Flicker Beam） · 双振子撕裂与像素消光](#周期闪烁光束) | `NS_Zipline`、`MI_Zipline` | 黑白颗粒、横向故障撕裂与断续黑缺交替爆发，远看收束成抗锯齿细线 | 轨道滑索网、空间站穿梭索、卫星充能束、电网与激光外鞘 |
| 4 | [片状飞舞能量（Fluttering Energy Foils） · 解析三维翻滚薄片与薄膜高光](#第一阶段新原语) | `NS_Petals` | 暗色吸光金箔/残片沿三维涡流翻飞，掠过光照角时迸发高 HDR 镜面与薄膜虹彩闪光 | 敌人消散、圣匣碎片、环境花瓣/金箔与爆炸残片 |
| 5 | [引力奇点与空间裂隙（Spatial Rift & Gravity Lens） · 暗核视界与色散爱因斯坦折射](#第一阶段新原语) | `NS_Distortion` | 绝对暗核搭配 RGB 色散光子环、宽域引力透镜弯曲背景及吸积/撕裂光丝（支持 `Polarity` 吸入/炸开） | 空间裂隙、引力奇点、重击空间坍缩与传送场 |
| 6 | [分层爆轰内核（Layered Volumetric Blast） · 反色打击帧与体积燃烟侵蚀](#第一阶段新原语) | `NS_Detonation` | 极短暗核反色闪爆与星芒 → 16 步体积火球冷却转炭黑浓烟侵蚀 → 30 股爆焰 → 224 枚重力弧破片 | 导弹/手雷爆炸、Boss 重击与高能弹体爆轰 |
| 7 | [受光体积烟雾与尘环（Lit Volumetric Smoke & Dust） · 伪三维法线定向受光与噪声侵蚀](#第一阶段新原语) | `NS_Plume` | 带明暗体积感与逆光银边（Silver-Lining）的翻滚浓烟，支持 `Mode=0` 上升烟柱与 `Mode=1` 贴地气浪尘环 | 爆炸滞留烟、Boss 踩地尘环、受损排烟与环境雾团 |
| 8 | [对流恒星光球（Convective Photosphere） · 三维 fBm 域扭曲与亮脉提取](#对流恒星光球) | `MI_OrbitalSun`、`MI_OrbitalCorona` | 黑红斑块间浮现橙赤色脉网，日面边缘先暗后亮，外圈附视线垂距日冕 | 阑宿五光球层与外冕 |
| 9 | [漩涡云壳与分通道大气（Vortex Cloud Shell & Spectral Fog） · 双重域扭曲与分通道消光](#漩涡云壳与分通道大气) | `MI_GlacierCloudShell`、`M_GlacierAtmosphere` | 青黑与琥珀墨纹绕风暴眼回旋，穿云后远景按 RGB 分通道沉入蓝雾 | 冰川星云壳与大气消光 |

- **体系划分**：1–2、4–7 号属 [Prism 通用 Niagara 族](#其他-prism-原子模块)（另有 5 套基础原子模块，共 12 套统一参数化原语）；3 号为轨道局部数组光束母体（亦是 Prism 发射器克隆原型）；8–9 号属[天体与大气着色器](#天体材质)。1–7 号与 Prism 基础模块均已在 `Lvl_Arena` 10 展位长廊统一陈列。
- **文档分工**：本页负责**主名册、算法原理、参数化组合架构、资产盘点与收口规范**；枪口/命中火花、公转惯性随动、`UERLightFilaments`（浮尘/日珥/圣匣流光）及离线战斗烟测细节见[战斗与环境特效](Combat_VFX.md)；全屏厚涂风格见[厚涂手绘风格](Painterly_Style.md)。

## Arena 预览

打开 `/Game/Battle/Maps/Lvl_Arena`，开启编辑器实时视口，或在 Play 后原地转身 180°，退到唤醒线前看全排。沿出生点后墙共 **10 个对称展位**（中心 `X = -3530 cm`，间距 `420 cm`，中央 6 位 + 两侧翼各 2 位）：

1. **第 1 展位（`Y = +1050`）**：体积熔焰球（`NS_Pyre`）
2. **第 2 展位（`Y = +630`）**：流场折射涡柱（`NS_Aurum`）
3. **第 3 展位（`Y = +210`）**：周期闪烁光束（`NS_Zipline`，3 段门架，背板带明暗分区）
4. **第 4 展位（`Y = -210`）**：径向蓄力环（`NS_Aureole`）
5. **第 5 展位（`Y = -630`）**：双螺旋能量丝（`NS_Helix`）
6. **第 6 展位（`Y = -1050`）**：轴向能量光束（`NS_Lance`）
7. **左翼 7 号位（`Y = +1470`）**：片状飞舞能量（`NS_Petals`，`SanctumGold` + 薄膜虹彩）
8. **左翼 8 号位（`Y = +1890`）**：引力奇点与空间裂隙（`NS_Distortion`，`EbbingPrism` 暗核 + `Polarity=-1`）
9. **右翼 9 号位（`Y = -1470`）**：分层爆轰内核（`NS_Detonation`，`VolcanicAmber` 2.4 秒循环展演）
10. **右翼 10 号位（`Y = -1890`）**：受光体积烟雾（`NS_Plume`，`EbbingPrism` 逆光明暗背板）

第 4 与第 6 展位末端共用一批漂移余烬粒子（`NS_Cinders`）。[展位布局](../../Source/EbbingRainbow/Arena/ArenaLayout.cpp)负责背板、铜杆、锚点基座和无碰撞展台，第 1、第 6 与第 9 展位另有无阴影补光；单独挂接 Niagara 系统时不带这些陈列物。编辑器预览使用瞬态组件（不弄脏 `.umap`）。

在 `/Game/EbbingRainbow/VFX/Prism` 或 `/Game/Orbital/VFX` 双击 `NS_*` 可预览独立系统。要看清折射，先确认半透明扭曲已启用，选有直线或纹理的背景，从正面和斜侧面观察。临时将折射层的 `Refraction` 设为 0，观察背景恢复原状，再还原参数，即可单独判断空气扭曲的贡献。

## 体积熔焰球

**第 1 展位** · Volumetric Plasma Orb · `NS_Pyre` · `EERPrism::Pyre` · 局部中心 `(-3530, 1050, 178)` cm。`WidthCm = 212`，折射面宽约 488 cm。用宽度等比缩放，`Axis` 保留非零默认值。

**体积射线步进（Volume Ray Marching）**。面向相机的精灵承载[火核着色器](../../Scripts/VFX/Pyre.hlsl)。着色器沿视线穿过球体的弦，从前向后累积发光并衰减透射率。前层浓密的火丝会遮住后层，疏松处能看到更深的冷焰。按屏幕投影尺寸从小到大采用 8、14、24 步采样。

[体积烘焙脚本](../../Scripts/VFX/bake_pyre.py)把三通道周期噪声打包为 `T_PyreVolume`。有效体积为 126 × 126 × 128，切片按 8 × 16 排列，每片带一圈 1 像素的循环边界。着色器在相邻切片间插值。改变图集布局时需同步更新 `FPlasma.volume` 的寻址。

**涡流折射**。火核与[外层折射](../../Scripts/VFX/PyreLens.hlsl)共享 [PyreFlow.hlsl](../../Scripts/VFX/PyreFlow.hlsl) 的涡流场。火核用它拉动轮廓，外层把径向压力波、切向旋流和微小尾迹合成二维屏幕偏移。两层 `Rate` 建议保持一致，使背景弯折跟随熔流。

[Niagara 更新栈](../../Scripts/VFX/configure_pyre.py)用 `Particles.VisibilityTag` 分配四个精灵渲染器。每个源占用 512 个常驻 CPU 粒子。下表数值为材质生成脚本的默认值，材质实例可覆盖。

| 标签 | 材质与每源数量 | 调参 |
| --- | --- | --- |
| 0 | `MI_Pyre` × 1 | `Melt = 1` 控制熔流和轮廓起伏。`Violet`、`Amber`、`Hot` 分别调整冷焰、暖焰和高温亮边 |
| 1 | `MI_PyreLens` × 1 | `Refraction = 0.054` 决定背景偏移强度。`MicroRipple = 1` 调细褶和尾迹，保持主波半径 |
| 2 | `MI_PyreJet` × 60 | `SheetWidth = 1` 控制[弧形熔浆片](../../Scripts/VFX/PyreJet.hlsl)的宽度。贴着喷流的小飞沫由材质生成 |
| 3 | `MI_PyreShard` × 450 | 每股喷流带 7 枚碎滴，另有 30 枚独立碎滴。[碎滴](../../Scripts/VFX/PyreShard.hlsl)在折射之后绘制，用 `Radiance` 单独调亮度 |

**调试顺序**。先用 `Melt` 调出轮廓翻卷和冷热层次，再用 `SheetWidth` 拉开喷流与细碎飞沫的粗细差。最后调 `MicroRipple`。如果波纹吞掉球壳亮边，略降 `Refraction`。近看应能分辨前后火丝，退远后仍能看清球体轮廓。多个大火球重叠时需关注体积采样和半透明覆盖成本，密集弹幕可选 `NS_Lance` 或 `NS_Cinders`。

## 流场折射涡柱

**第 2 展位** · Flow Refraction Vortex · `NS_Aurum` · `EERPrism::Aurum` · 局部中心 `(-3530, 630, 158)` cm。`WidthCm = 168` 控制横向范围，`Axis = (0, 0, 270)` 的方向和长度决定轴向及高度。沿轴俯视时精灵朝向容易失稳，主观察方向宜与轴线错开。

**流场折射与褶皱高光**。[主材质](../../Scripts/VFX/Aurum.hlsl)在一张沿轴对齐的精灵上实现以下过程。

1. 用中心主涡和上下两处较小的鼓包塑造收放的轮廓。对 `T_ERFlow` 做五次不同尺度的采样，用前一层扰动下一层的采样位置，形成由宽到窄的流纹。
2. 将径向鼓起、切向旋转和细纹合成二维斜率 `slope`。斜率受轮廓遮罩、邻近表面深度和视距衰减，输出到 UE 的 `MP_Refraction`，使用 `RM_2D_OFFSET` 偏移屏幕背景。
3. 将同一组斜率投影到固定方向，从窄亮带、碎片状亮面和边缘提取高光。噪声切断连续亮带，暗褶之间保留可透视的空隙，让金白光随背景弯折移动。

[Niagara 更新栈](../../Scripts/VFX/configure_aurum.py)另在轴线周围建立局部正交基，让 127 枚[金屑](../../Scripts/VFX/AurumDust.hlsl)沿不同半径螺旋上升。每个源共 128 个粒子。透明褶面提供折射，独立金屑提供前后视差。

| 材质实例 | 参数与生成默认值 | 画面作用 |
| --- | --- | --- |
| `MI_Aurum` | `Waist = 1`、`Wrinkles = 1` | 分别改变涡身宽度和细褶的扰动幅度 |
| `MI_Aurum` | `Refraction = 0.063` | 控制背景的二维偏移幅度 |
| `MI_Aurum` | `Gold`、`Ivory`、`Gilding = 1` | 暖金底色、象牙白高光和亮褶强度 |
| `MI_Aurum` | `Radiance = 4.6`、`Rate = 1` | 主体发光强度和材质流速 |
| `MI_AurumDust` | `Radiance = 3.7` | 单独调金屑亮度 |

**调试顺序**。先降低 `Gilding`，用背板竖线检查中心扭结和上下收束，再用 `Wrinkles` 调细纹。逐步恢复 `Gilding`，直到亮纹贴着弯折处闪现，空隙里仍能看清铜杆。最后调金屑亮度，避免碎光盖过主涡。用于低调的环境标记时，可一并降低主体 `Radiance` 与 `Refraction`。

## 周期闪烁光束

**第 3 展位** · Glitch Flicker Beam · `/Game/Orbital/VFX/NS_Zipline` · `MI_Zipline` → `M_Zipline` · 展厅局部中心 `(-3530, 210, 158)` cm（展示 3 段门架：`280 cm` 与 `232 cm` 两根竖线 + `235 cm` 顶跨，`User.Style = (1, 1, 1, 0.55)`）。整套局部空间数组发射器（`User.Centers` / `User.Axes` / `User.Style`）最初即为此效果设计，也是全部 Prism 系统的克隆母体。当前除 `Lvl_Arena` 展厅外，已在 `Lvl_Cosmos` 四处实装：

| 部署位置 | C++ 入口 | 线段规模与用途 |
| --- | --- | --- |
| Oasis 生态筒 | [`UOrbitalPillarLinks::CreateForHabitat`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp) | 12 条动态柱顶竖线 + 15 条跨绿道 MST/闭合三角滑索（共 27 段） |
| 第四轨道子午环站 | [`UOrbitalPillarLinks::CreateForMeridian`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp) | 大小轮间 3 条对称径向穿梭滑索（与桁架臂错开 60°） |
| 第五轨道圣匣 | [`UOrbitalPillarLinks::CreateForReliquary`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp) | 24 柱竖线 + 18 面内边 + 4 跨棱闭环边（共 46 段） |
| Oasis 伴飞卫星 | [`OrbitalSatellite.cpp`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalSatellite.cpp) | 双侧光伏翼充能束（2 段，固定 `Style=(0.45, 1.25, 1.15, 0.48)`） |

**双振子撕裂与像素消光**。[母材质生成脚本](../../Scripts/Orbital/build_zipline_material.py) 在面向相机的沿轴精灵（基准宽 144 cm、长度由 `User.Axes` 模长写入 `SpriteSize.Y`）上执行自定义 HLSL：

1. **异频节奏调制**：以 `Seed * 37.3` 错开各段相位，积分两组不同步正弦振子（`1.91t` 与 `3.73t`）并叠加行波，形成单调推进、波峰加速的节拍 `beat`；两端 `0.85 m` 内由 `lockEnds` 锁定不撕裂，保证端点稳贴能量柱。
2. **量化横向撕裂与多轨回声**：按 14 Hz 离散节拍采样行/块/切片三层哈希噪声，在 `Tearing` 与 `Style.r` 驱动下横向错位主光带，并叠加细导轨 `rail` 与高爆发时的偏移回声 `echo`。
3. **黑白分离消光与像素 LOD**：在发光通道独立乘以 `1 - cut` 保留亮背景上的黑色缺块（`Blackout`），同时由 `fwidth` 估算像素覆盖尺度 `px`——近看分辨黑白颗粒（`Grain`）与爆发亮块（`Surge`），远看在 `detail → 0` 时平滑退化为带宽补偿的抗锯齿细线，避免远距闪烁。

**接口与调参**。编辑器瞬态预览与运行时共用资产；双击 `NS_Zipline` 可独立预览三段样例。关卡实例参数（`FOrbitalZiplineVisuals`）与材质实例参数分级控制：

| 入口 | 参数 | 默认 / 范围 | 画面作用 |
| --- | --- | --- | --- |
| 细节面板 `ZiplineVisuals` → `User.Style` | `Jitter` / `Tempo` / `Brightness` / `Width` | 均默认 `1`（宽度 `0.35–1.8`） | 分别映射 RGBA：横向错位幅度、故障流速、整体发光亮度、线宽倍率（不影响搭乘判定） |
| `MI_Zipline`（`Signal` 组） | `Grain` / `Tearing` / `Blackout` / `Surge` / `Tint` | 标量默认 `1`，`Tint` 默认纯白 `(1,1,1)` | 细粒度颗粒对比、横向撕裂强度、黑色缺块比例、爆发尖峰亮度、全局默认色调 |
| 统一接口按实例染色（CPD Slot 0） | `InstanceTint`（`FERVFXParams::Palette` / `CustomTint`） | 默认 `Alpha = 0`（沿用 `Tint`） | 通过 `SetCustomPrimitiveDataVector4(0, (R,G,B,1))` 单独染色，零 MID 分配且不影响轨道滑索黑白原色 |

**重建与验证**。日常调色直接编辑 `MI_Zipline` 或关卡 `ZiplineVisuals`（详见[滑索光束调参](../Orbital/Orbital_Runtime.md#滑索光束调参)）；仅修改 HLSL 时在编辑器执行 `Scripts/Orbital/build_zipline_material.py`。全量构建后运行 `& ./Scripts/Orbital/orbital_smoke.ps1 -OasisGameplayTest -RenderVFX`，核对日志 `Zipline Niagara PASS`（校验 27 段存活数及端点还原误差）；圣匣与子午环站分别由 `-ReliquaryOnly` 与默认 `orbital_smoke.ps1` 校验。

## 第一阶段新原语

为提升至《遗迹2》/《33号远征队》级高反差实体与体积质感，第一阶段新增 4 套多层 Niagara 原语（统一接入零 MID CustomPrimitiveData 4 槽三段色板与 `User.Control` 动力学总线，位于 `/Game/EbbingRainbow/VFX/Prism/`）：

| 资产 | 每源粒子与渲染分层 | 动力学参数（`FERVFXParams` / `User.Control`） | 源码与材质 |
| --- | --- | --- | --- |
| `NS_Petals` | 256 粒子 = 192 枚解析三维翻滚薄片（`AlphaComposite`）+ 64 枚闪烁微尘（`Additive`） | `Mode=0` 三维涡流飘舞 / `Mode=1` 爆散拖滞；`Polarity=-1` 向心卷入；`Iridescence` 调薄膜虹彩边 | [configure_phase1_vfx.py](../../Scripts/VFX/configure_phase1_vfx.py) · [Petals.hlsl](../../Scripts/VFX/Petals.hlsl) · [PetalsMote.hlsl](../../Scripts/VFX/PetalsMote.hlsl) |
| `NS_Distortion` | 128 粒子 = 1 暗核色散视界 + 1 宽域爱因斯坦折射透镜（`RM_2D_OFFSET`）+ 126 枚速度拉伸光丝 | `Polarity=-1` 引力奇点吸入 / `Polarity=+1` 裂隙斥力炸开；`Progress 0..1` 驱动一次性开裂收束 | [DistortionCore.hlsl](../../Scripts/VFX/DistortionCore.hlsl) · [DistortionLens.hlsl](../../Scripts/VFX/DistortionLens.hlsl) · [DistortionSliver.hlsl](../../Scripts/VFX/DistortionSliver.hlsl) |
| `NS_Detonation` | 256 粒子 = 1 反色打击帧闪爆 + 1 十六步体积火球转烟（复用 `T_PyreVolume`）+ 30 股爆焰 + 224 枚重力弧破片 | `Progress<0` 自动 2.4 秒循环展演；`Progress 0..1` 绑定爆发子系统单次引爆 | [DetonationFlash.hlsl](../../Scripts/VFX/DetonationFlash.hlsl) · [DetonationCore.hlsl](../../Scripts/VFX/DetonationCore.hlsl) · [DetonationJet.hlsl](../../Scripts/VFX/DetonationJet.hlsl) · [DetonationSpark.hlsl](../../Scripts/VFX/DetonationSpark.hlsl) |
| `NS_Plume` | 128 粒子 = 96 团伪三维法线受光浓烟（`Translucent` + 28 cm 软深度淡出）+ 32 枚逆光余烬灰片 | `Mode=0` 沿 `Axis` 上升翻滚烟柱 / `Mode=1` 贴地扩张气浪尘环 | [PlumeSmoke.hlsl](../../Scripts/VFX/PlumeSmoke.hlsl) · [PlumeAsh.hlsl](../../Scripts/VFX/PlumeAsh.hlsl) |

## 其他 Prism 原子模块

| 资产 | 中文功能名（English Name） | 形态及用途 | Arena 展位与展示尺寸（cm） |
| --- | --- | --- | --- |
| `NS_Mirage` | 折射波场（Refraction Field） | 蓝白边缘和循环扩散的折射波，适合传送场、护盾与冲击波外圈 | 保留为独立资产 |
| `NS_Aureole` | 径向蓄力环（Radial Charge Ring） | 放射弧光、径向纹与压力波，适合敌人蓄力、地面预警与阵法环 | 第 4 展位 · 336 × 336 |
| `NS_Helix` | 双螺旋能量丝（Helical Energy Core） | 交织螺旋光丝，适合拾取物、能量核与充能导管 | 第 5 展位 · 260 × 260 |
| `NS_Lance` | 轴向能量光束（Axial Energy Beam） | 沿轴高速传输的定向光束，适合串联两点、激光炮与批量弹迹 | 第 6 展位 · 82 × 300 |
| `NS_Cinders` | 漂移余烬粒子（Drifting Embers） | 局部漂移的微粒/火星，适合火源、能量泄漏、蓄力吸聚及命中余辉 | 第 4 & 6 展位共用 · 7 × 6–21 |

这些系统的同名 `MI_*` 用 `Hue` 和 `Hot` 控制外层及亮芯，`Radiance` 控制发光，`Rate` 控制流速，`Detail` 控制细节。

## 统一参数化 + 组合化 VFX 架构（已实装）

全工程通用 VFX 已抽象为位于 `Source/EbbingRainbow/Environment/` 的统一顶层接口（零跨模块依赖，所有关卡与蓝图可直接调用），按 **四维正交模型** 驱动：

```text
复合特效 = 原子内核（EERVFXPrimitive） × 配色方案（EERVFXPalette） × 几何形态（Shape Builder） × 多层配方与生命周期（FERVFXLayerSpec / UERVFXRecipe）
```

### 核心源码与抽象层次

| 文件 | 职责 |
| --- | --- |
| [`ERVFXTypes.h`](../../Source/EbbingRainbow/Environment/ERVFXTypes.h) | 定义 `EERVFXPrimitive`（12 个原子：11 Prism + `GlitchBeam`）、`FERVFXPaletteColors`（三段语义色板：Core 亮芯 / Primary 主色 / Dark 暗部 + 薄膜虹彩权重）、`EERVFXPalette`（含标志性 `EbbingPrism`）、`FERVFXParams`（含 `Polarity` / `Mode` / `Progress` / `Iridescence` / `SeedOffset`）、`FERVFXShapeDesc`（含 `Cone` / `BoxVolume`）、`FERVFXLayerSpec`（含 `TailSeconds` / `bSoftDeactivate` 软停尾韵）与 `FERVFXHandle` |
| [`ERVFXLibrary.h`](../../Source/EbbingRainbow/Environment/ERVFXLibrary.h) / [`.cpp`](../../Source/EbbingRainbow/Environment/ERVFXLibrary.cpp) | **统一入口、零 MID 四槽 CPD 总线与几何构造器**：<br>• 几何构造：`MakePoint`、`MakeSegment`、`MakePolyline`、`MakeNetwork`、`MakeRing`、`MakeArc`、`MakeCylinderShell`、`MakeRadialBurst`、`MakeCone`、`MakeBoxVolume`、`BuildShape`<br>• 零 MID 四槽 CPD 映射：`Slot 0 (0..3)` Primary + Override、`Slot 1 (4..7)` Core + Iridescence、`Slot 2 (8..11)` Dark + Polarity、`Slot 3 (12..15)` Progress/Gain/Mode/SeedOffset，并同步 `User.Control`<br>• 多层配方：`AttachLayers`、`AttachRecipe`、`UpdateHandleLayer`、`StopHandle`<br>• 内置配方工厂：`MakeBeaconRecipe`、`MakeChargeRingRecipe`、`MakeBeamSweepRecipe`、`MakeShockwaveBurstRecipe`、`MakeDetonationRecipe`、`MakeSingularityRecipe`、`MakeAmbientDriftRecipe` |
| [`ERVFXSubsystem.h`](../../Source/EbbingRainbow/Environment/ERVFXSubsystem.h) / [`.cpp`](../../Source/EbbingRainbow/Environment/ERVFXSubsystem.cpp) | **一次性爆发调度子系统**（`UTickableWorldSubsystem`，零空载 Tick，上限 64 并发）：按每层的 `DelaySeconds`、`DurationSeconds`、`FadeInFraction` / `FadeOutFraction`、`EndScaleMultiplier` 与 `TailSeconds`/`bSoftDeactivate`（软停 `Deactivate()` + 尾韵平滑淡出）自动驱动 `Progress` 并在结束后销毁瞬态组件；挂接在目标参考系 `Parent` 下，天然随天体双精度公转 |

### 跨领域组合范例（内置预设）

| 内置配方 / 场景 | 领域 | 原子组合 × 几何形态 × 配色 |
| --- | --- | --- |
| `MakeBeaconRecipe`（遗物 / 信标 / 空间裂隙） | 场景 | `Aurum`（轴柱） + `Helix`（内核） + `Cinders`（慢漂点云），按 `Palette` 换色 |
| `MakeChargeRingRecipe`（蓄力预警） | 敌人/Boss | `Aureole`（蓄力环） + `Cinders`（外圈微粒），支持常驻或定时淡出 |
| `MakeBeamSweepRecipe`（扫射激光 / 重型光束） | 敌人/武器 | `Lance`（主光束） + `GlitchBeam`（CPD 染色故障外鞘） + 末端 `Cinders` |
| `MakeShockwaveBurstRecipe`（一次性冲击波爆发） | 敌人/爆破 | `Mirage`（扩张折射波） + `Aureole`（扩张压力环） + 错峰 `Cinders`（自动回收） |
| `MakeDetonationRecipe`（分层爆轰与软停余烟） | 武器/Boss | `Detonation`（打击帧+体积火球） + `Distortion`（色散冲击透镜） + `Plume`（贴地尘环 + 软停余烟） + `Petals`（爆散翻滚残片） |
| `MakeSingularityRecipe`（引力奇点 / 空间裂隙） | 场景/敌人 | `Distortion`（`Polarity=-1` 暗核奇点） + `Petals`（向心卷入金箔/虹片） + `Plume`（暗色旋雾） |
| `MakeAmbientDriftRecipe`（空间级漂浮氛围） | 环境 | `BoxVolume` 区域内 `Petals`（漂浮金箔/花瓣） + `Plume`（轻薄受光雾团） |

> 注：底层 [`UERPrismVFX`](../../Source/EbbingRainbow/Environment/ERPrismVFX.h) 保持 100% 向后兼容；新代码与蓝图统一优先调用 `UERVFXLibrary` 与 `UERVFXSubsystem`。[`ArenaLayout.cpp`](../../Source/EbbingRainbow/Arena/ArenaLayout.cpp) 展厅已切换至 `UERVFXLibrary`。

## 蓝图和 C++ 接入

Niagara 负责粒子的生成、局部运动和分层渲染，HLSL 材质负责流动、发光和折射。[C++ 蓝图函数库](../../Source/EbbingRainbow/Environment/ERPrismVFX.h)提供 `Attach Prism` 和 `Update Prism` 两个节点。建筑、敌人骨骼挂点或武器弹幕都可使用同一接口。

1. **挂接**。给 `AttachPrism` 传入父场景组件、`EERPrism` 类型和非空的 `FERPrismSprite` 数组，保存返回的 Niagara 组件。每个源的 `Center` 和 `Axis` 使用父组件局部空间，单位为厘米。`Axis` 必须非零。普通精灵用轴长作为高度，余烬用不同轴长错开相位。光束连接 A、B 时，中心填 `(A+B)/2`，轴填 `B-A`。
2. **调色与缩放**。每批共用正数 `WidthCm`、线性颜色 `Tint` 和亮度倍率 `Gain`，接口默认分别为 144、白色和 1。需要不同外观时可分批。修改 `MI_*` 会影响所有引用它的实例。体积熔焰球（`NS_Pyre`）和流场折射涡柱（`NS_Aurum`）用 `Particles.DynamicMaterialParameter.x` 传入 `Emitter.Age`，材质 `Rate` 只调整材质动画，微粒公转等粒子运动由 Niagara 更新栈控制。
3. **更新与回收**。父节点整体移动无需重传数据。相对位置改变时调用 `UpdatePrism`，源数不变且组件处于激活状态时复用现有粒子。数量变化时重新初始化，传空数组立即停止，传回非空数组可以恢复。组件随拥有者销毁。对象池回收时应停止或销毁组件。

[运行时实现](../../Source/EbbingRainbow/Environment/ERPrismVFX.cpp)按索引配对 `User.Centers` 和 `User.Axes`，局部位置数组关闭 LWC 重定位。`User.Style.rgb = Tint.rgb × max(Gain, 0)`，Alpha 存宽度倍率，余烬基准 7 cm，其余 144 cm。共享流场 `T_ERFlow` 的 RG 存平铺速度，B 存扰动密度。材质使用局部 UV，远处减弱细节与折射，交界处按深度淡出。

## Prism 资产重建

日常调色直接改材质实例。HLSL 由生成脚本写入材质的 Custom 节点，修改后需重新执行对应的 `build_*` 脚本。首次生成依赖工程内的 `/Game/Orbital/VFX/NS_Zipline`，运行时只依赖 Prism 目录和引擎插件。以下命令从工程根目录执行，桌面 Python 烘焙贴图需要 NumPy 和 SciPy。

### 共享流场与基础系统

先[烘焙共享流场](../../Scripts/VFX/bake_prism.py)，再[生成基础系统](../../Scripts/VFX/build_prism.py)。脚本保留已有的 `NS_Pyre`，仅在缺失时创建其基础系统。

```powershell
. ./Scripts/Common/_paths.ps1
python Scripts/VFX/bake_prism.py
$script = Join-Path $Proj 'Scripts/VFX/build_prism.py'
& $EditorCmdExe $UProject -run=pythonscript "-script=$script" -unattended -AllowCommandletRendering -RenderOffscreen -nosound -nop4 -NoSourceControl
```

### 重建体积熔焰球（`NS_Pyre`）

在工程已打开且 SteerAgents 已连接时执行。[配置脚本](../../Scripts/VFX/configure_pyre.py)修改编辑器内存中的粒子栈，[材质脚本](../../Scripts/VFX/build_pyre.py)绑定四个渲染器并保存。只改 HLSL 时执行最后一行即可。已有体积图默认复用，重新烘焙后需给 `run_path` 增加 `init_globals={'REIMPORT': True}` 才会重新导入。

```powershell
python Scripts/VFX/bake_pyre.py
python Scripts/VFX/configure_pyre.py
python -m steeragents exec-py --timeout 180 "import unreal as u, pathlib, runpy; runpy.run_path(str(pathlib.Path(u.Paths.project_dir()).resolve()/'Scripts/VFX/build_pyre.py'), run_name='__main__')"
```

### 重建流场折射涡柱（`NS_Aurum`）

首次创建时先执行下方命令生成 `NS_Aurum` 基础系统，再运行 `python Scripts/VFX/configure_aurum.py` 配置粒子栈，随后再次执行下方命令，由[材质脚本](../../Scripts/VFX/build_aurum.py)绑定两个渲染器并保存。只改 HLSL 时执行下方命令一次即可。

```powershell
python -m steeragents exec-py --timeout 180 "import unreal as u, pathlib, runpy; runpy.run_path(str(pathlib.Path(u.Paths.project_dir()).resolve()/'Scripts/VFX/build_aurum.py'), run_name='__main__')"
```

### 重建第一阶段 4 套新原语（`NS_Petals` / `NS_Distortion` / `NS_Detonation` / `NS_Plume`）

在编辑器已打开且 SteerAgents 已连接时执行（首次创建先跑带 `BOOTSTRAP=True` 的第一行；只改 HLSL 时只执行最后一行即可）：

```powershell
python -m steeragents exec-py --timeout 180 "import unreal as u, pathlib, runpy; runpy.run_path(str(pathlib.Path(u.Paths.project_dir()).resolve()/'Scripts/VFX/build_phase1_vfx.py'), init_globals={'BOOTSTRAP': True}, run_name='__main__')"
python Scripts/VFX/configure_phase1_vfx.py
python -m steeragents exec-py --timeout 180 "import unreal as u, pathlib, runpy; runpy.run_path(str(pathlib.Path(u.Paths.project_dir()).resolve()/'Scripts/VFX/build_phase1_vfx.py'), run_name='__main__')"
```

## Prism 验证

全量构建后运行 [Arena 烟测](../../Scripts/Arena/arena_smoke.ps1)，按[测试实现](../../Source/EbbingRainbow/Arena/Tests/ArenaSmokeSubsystem.cpp)核对日志。

| 工程根目录命令 | 日志与检查项 |
| --- | --- |
| `& ./Scripts/Arena/arena_smoke.ps1` | `Saved/Logs/ArenaSmoke.log` 中检查 `UnifiedVFX PASS shapes=11 ... softTail=1`、`Prism PASS systems=11 sources=50 sprites=1452`、`Smoke PASS` |
| `& ./Scripts/Arena/arena_smoke.ps1 -RenderVFX` | `Saved/Logs/ArenaSmokeRender.log` 中检查 `Pyre layers=1/1/60/450`、`Aurum PASS lens=1 dust=127`、`Zipline PASS segments=3`、`Petals PASS foils=192 motes=64`、`Distortion PASS core=1 lens=1 slivers=126`、`Detonation PASS layers=1/1/30/224`、`Plume PASS smoke=96 ash=32`、`UnifiedVFX PASS shapes=11 recipeLayers=3 softTail=1 burstAutoClean=1 rendered=1`、`Prism PASS systems=11 sources=50 sprites=1452 rendered=1`、`Prism volley PASS`、`Smoke PASS` |

十二套统一原语中，`NS_Mirage` 保留为独立资产；展厅十个主展位（含 `NS_Zipline` 三段门架及第一阶段 4 套侧翼新原语）加一批余烬，共十一个系统。离屏测试覆盖分层、粒子位置、尺寸、空间分布、软停爆发尾韵及远原点弹幕更新。最终的折射细节、泛光、运动连续性和 GPU 帧耗需在实机上检查。

## 天体材质

两套效果使用 `/Game/Orbital/Materials` 下的 UE 材质，HLSL 源码嵌在各自的 Python 生成脚本中。下列数值为脚本默认值，查看关卡效果时以组件绑定的材质实例和运行时参数为准。

### 对流恒星光球

**阑宿五太阳表层** · Convective Photosphere · `PhotosphereMesh` → `MI_OrbitalSun` → `M_OrbitalSun`。从轨道看，黑子压住大片暗红底色，橙赤亮脉沿颗粒边界连成网。接近日轮边缘时，表面逐渐变暗，最外缘留一线炽光。

**三维 fBm 域扭曲与亮脉提取**。[光球着色器](../../Scripts/Orbital/build_sun_visuals.py)的 `SUN_SHADER_CODE` 在不透明、无光照球面上直接生成纹理。

1. 以归一化球面法线作为三维采样坐标，避免经纬贴图接缝。用三路缓慢变化的低频梯度噪声偏移坐标，让相邻的对流颗粒各自变形。
2. 用分形布朗运动（fBm）叠加不同频率的梯度噪声。大、中尺度各叠加四个倍频层，细尺度叠加两层。对中、细两层的值 `x` 计算 `(1 − |2x − 1|)⁸`，只留下靠近 0.5 等值线的窄亮带。两组亮带分别形成主脉和细裂纹，独立的低频黑子遮罩压暗局部。
3. 令 `μ = saturate(N·V)`。用 `√μ` 控制临边昏暗，再用 `(1 − μ)⁵` 叠加窄亮边。这样从正面到轮廓能依次看到颗粒、暗带和炽边。

**调参**。先把 `FlowSpeed` 从默认的 1 调到 0，静看 `DeepColor` 与 `MidColor` 的暗部层次。用 `HotColor` 调亮脉，`RimColor` 调轮廓，再恢复流动，最后用 `EmissiveScale`（默认 1）控制光球整体亮度。场景受光由[恒星主点光源](../Orbital/Orbital_Runtime.md#编辑器持久化光照)独立控制。

**分层验收**。绕行观察球面是否连续，黑子内部应保留暗区，主脉与细裂纹应能分辨。轮廓外的光晕由 [`CoronaMesh`](../../Source/EbbingRainbow/Orbital/World/OrbitalSolarSystem.cpp) 上的 `MI_OrbitalCorona` 绘制，按视线到星心的垂距计算衰减。调外部耀斑用 `FlareScale`，独立拱形日珥见[天窗与日珥](Combat_VFX.md#天窗与日珥)。重跑 `build_sun_visuals.py` 会把脚本中的标量和颜色重新写入两个太阳材质实例，重建前应记录要保留的调色。

### 漩涡云壳与分通道大气

**冰川星大气** · Vortex Cloud Shell & Spectral Fog · `Planet_Glacier`。从轨道看，青黑、深青、青绿、琥珀、乳白五色沿风暴眼卷成墨纹。穿过云壳后，抬头仍能看到暖色流纹，平视时远处建筑先褪去暖色，近处座舱保持清晰。

| 视觉层 | 材质 | 核心算法与作用 |
| --- | --- | --- |
| 外层墨纹 | `MI_GlacierCloudShell` → `M_GlacierCloudShell` | 双面不透明球壳。围绕风暴眼差速旋转，双重域扭曲生成墨纹，有限差分模拟浮雕 |
| 壳内蓝雾 | `M_GlacierAtmosphere` | 有界后处理按视线穿过同心球壳的弦长估算光学厚度，分别衰减红、绿、蓝三通道（含高低云与潮位调制） |

> 注：早期文档中的独立半透明内层 `M_GlacierCloudSea` 资产已移除，云雾与潮位透射已合并进 `M_GlacierAtmosphere` 后处理与 `M_GlacierOcean` 球形水体。冰川星外围另配有双面星环 `M_GlacierRing`（见下方全盘点表）以及暂用 `M_OrbitalGlow` 拼装的冰晶流带 `IceStreamers` 与雷暴电弧 `StormArcs`。

**双重域扭曲**。[云壳着色器](../../Scripts/Orbital/build_glacier_materials.py)从 `LocalPosition(Primitive)` 取得球面方向，绕进场轴旋转并施加随纬度变化的剪切。经线处混合跨缝副本，极区切换到另一轴向的投影，避免墨纹在两极挤成尖点。每次 fBm 叠加五个倍频层。第一组噪声偏移第二组的采样坐标，第二组再扭曲最终色场。对相邻两点做差分得到起伏明暗，远处细节小于像素时淡出浮雕。

**分通道消光**。视线与同心球壳求交，按场景深度截断到首个可见表面，跳过相机前 3 m。云海穿越距离和风暴强度共同影响光学厚度 `τ`。壳内透射率为 `exp(−τ × (1.85, 1.12, 0.92))`，红光衰减最快。雾色在 `AbyssBlue` 和 `SurfaceBlue` 之间变化。接近云壳表面时减弱消光，保留头顶的琥珀色纹路。

**调参**。在 `MI_GlacierCloudShell` 中先用 `InkFlowSpeed = 0` 冻结墨纹，按下表从大到小调整。重建脚本会保留已有云壳实例的参数覆盖。

| 参数与生成默认值 | 观察重点 |
| --- | --- |
| `Seed = 7`、`ViewScale = 3.2` | 固定图案后调整云团尺度，先从轨道检查大块明暗分布 |
| `Warp = 1.2`、`Contrast = 1.4` | 控制卷曲程度和色带分离，保留青绿与琥珀之间的过渡 |
| `Relief = 2.5`、`ReliefStep = 1.2 / 536` | 控制浮雕强度与差分采样间距，靠近云层检查细纹是否闪烁 |
| `InkFlowSpeed = 1` | 默认整体旋转周期 360 秒，纬向形变周期 180 秒。运行时跟随模拟时钟，编辑器实时预览使用材质时间 |
| `EmissiveScale = 1.6`、`LimbGlow = 0`、`EyeGlow = 0` | 分别控制整体亮度、青蓝临边和风暴眼白环 |

**穿云验收**。按[冰川星试玩路线](../Orbital/Orbital_Planets.md)从风暴眼接近。当前规格下，大气外半径为 432 m，可见云壳半径随潮汐在 300–305 m 间变化。穿壳前最后 5 m 应平滑过渡到蓝雾。入壳后回望，检查内外墨纹是否衔接，再平视检查近处座舱与远处沉城的层次。[运行时大气组件](../../Source/EbbingRainbow/Orbital/Glacier/OrbitalGlacierAtmosphere.cpp)负责同步模拟时间、风暴强度、潮位和各层半径。

---

## 全工程 VFX 资产盘点与整编规划

为解决早期各模块各自实现导致的目录分散、技术栈割裂与占位特效残留，下表对全工程现存非名册 VFX 资产按体系归档，并给出清理与收口方向。

### 1. 已体系化但未入主名册的战斗特效（Combat 体系）

位于 `/Game/EbbingRainbow/VFX/Combat/`，由 [`UERCombatVFX`](../../Source/EbbingRainbow/Campaign/Combat/ERCombatVFX.cpp) 统一池化并支持公转惯性随动，已有检查脚本 `Scripts/Weapons/check_niagara.ps1` 与离屏烟测（细节见[战斗与环境特效](Combat_VFX.md)）：

- `NS_WeaponFire`（枪口闪光）、`NS_MuzzleEjecta`（枪口烟火与惯性喷出物）、`NS_ImactSparksCharacter`（命中火花 + `MF_MotionStretch` 拖尾，含 Lyra 派生的 7 个 `NE_*` 发射器与 4 个 `NM_*` 模块）。

### 2. 散落的细碎与非体系化 VFX 盘点

#### A. 手写 `UProceduralMeshComponent` CPU 粒子 / 光带（未统一走 Niagara）

| 效果 | 资产路径 | C++ 入口 / 重建脚本 | 现状与收口建议 |
| --- | --- | --- | --- |
| 天窗光柱浮尘、太阳日珥、圣匣试炼流光与碎裂 | `/Game/EbbingRainbow/VFX/Environment/M_ERFilament` | [`UERLightFilaments`](../../Source/EbbingRainbow/Environment/ERLightFilaments.cpp) · [`build_vfx_material.py`](../../Scripts/Orbital/build_vfx_material.py)；[`OrbitalSatellite.cpp`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalSatellite.cpp) 另复用做 `SatelliteRays` | 一套 CPU 顶点色合批网格身兼 4 类风格差异很大的效果。日珥与天窗光柱可暂留，圣匣核心流光/击碎可逐步改用 Prism（`NS_Aurum` / `NS_Helix` / `NS_Cinders`） |
| 无人机受损冒烟与火星 | `/Game/Sanctum/Art/M_DroneExhaust` | [`USanctumDroneExhaust`](../../Source/EbbingRainbow/Sanctum/Combat/SanctumDroneExhaust.cpp) · [`build_drone_exhaust.py`](../../Scripts/Sanctum/build_drone_exhaust.py) | 每架受损无人机每帧 CPU 重建 48 槽公告板 + 自定义 3 层 fBm HLSL。表现完整，但目录散在 `Sanctum/Art`，长期可并入 Combat/Niagara 或集中归档 |
| 单人飞船擦地火花与扬尘 | `/Game/Orbital/Skiff/M_SkiffContact` | [`UOrbitalSkiffTrail`](../../Source/EbbingRainbow/Orbital/Player/OrbitalSkiffTrail.cpp) · [`import_skiff.py`](../../Scripts/Orbital/import_skiff.py)；[`OrbitalSatellite.cpp`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalSatellite.cpp) 复用做地面光斑 | CPU 每帧重建 128 槽顶点缓冲。与 `M_DroneExhaust` 同构，建议后续统一为轻量 Niagara 接触粒子，避免 `M_SkiffContact` 跨用途复用 |

#### B. 独立定制 HLSL 武器 / 敌弹 / 环境光学着色器（分散在各业务目录）

| 类别 | 材质资产 | 入口与脚本 | 表现说明 |
| --- | --- | --- | --- |
| 武器弹丸 | `/Game/Weapons/Generated/Fifth_Vesper/M_VesperWave` | [`ERProjectile.cpp`](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.cpp) · [`build_vesper_wave.py`](../../Scripts/Weapons/build_vesper_wave.py) | 「夕祷」紫色新月光刃与尾迹波纹（双面加色自定义 HLSL） |
| 武器枪身 | `/Game/Weapons/Generated/ReliquaryMaterials/M_GnomonFlow` | [`import_weapons.py`](../../Scripts/Weapons/import_weapons.py) | 圣匣武器枪身离子脉冲流光（LocalPosition 无缝跨件） |
| 敌方弹丸 | `/Game/Sanctum/Art/M_DronePulse` | [`SanctumDroneWeapons.cpp`](../../Source/EbbingRainbow/Sanctum/Combat/SanctumDroneWeapons.cpp)、[`ERProjectile.cpp`](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.cpp) · [`build_drone_pulse.py`](../../Scripts/Sanctum/build_drone_pulse.py) | 白芯黑边电磁脉冲球（视向轮廓 + 动态电丝 HLSL） |
| 圣殿穹顶 | `/Game/Sanctum/Art/M_SanctumCorona` | [`SanctumBuilder.cpp`](../../Source/EbbingRainbow/Sanctum/Architecture/SanctumBuilder.cpp) · [`build_sanctum_art.py`](../../Scripts/Sanctum/build_sanctum_art.py) | 圣殿天窗日轮光环与旋转子午刻度盘 |
| 生态筒大气/采光 | `/Game/Orbital/Oasis/M_OasisAerialPerspective`、`M_OasisSunWindows` | [`OrbitalOasisAtmosphere.cpp`](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisAtmosphere.cpp)、[`OrbitalSolarLightingSubsystem.cpp`](../../Source/EbbingRainbow/Orbital/World/OrbitalSolarLightingSubsystem.cpp) · [`build_oasis_atmosphere.py`](../../Scripts/Orbital/build_oasis_atmosphere.py)、[`build_oasis_lighting.py`](../../Scripts/Orbital/build_oasis_lighting.py) | 生态筒有界林间空气透视后处理；筒壁窗格互补日光 LightFunction |
| 冰川星环与海洋 | `/Game/Orbital/Materials/M_GlacierRing`、`M_GlacierOcean` | [`OrbitalSkyBuilder.cpp`](../../Source/EbbingRainbow/Orbital/World/OrbitalSkyBuilder.cpp)、[`OrbitalGlacierOcean.cpp`](../../Source/EbbingRainbow/Orbital/Glacier/OrbitalGlacierOcean.cpp) · [`build_glacier_ring.py`](../../Scripts/Orbital/build_glacier_ring.py)、[`build_glacier_ocean.py`](../../Scripts/Orbital/build_glacier_ocean.py) | 带行星本影的冰川双面碎晶星环（`T_GlacierFacets` / `T_GlacierFilaments`）；SingleLayerWater 球面波列水体 |
| 深空与兜底 | `/Game/Orbital/Materials/M_OrbitalSkybox`、`M_OrbitalAtmosphere` | [`OrbitalEditableActors.cpp`](../../Source/EbbingRainbow/Orbital/World/OrbitalEditableActors.cpp)、[`OrbitalSolarSystem.cpp`](../../Source/EbbingRainbow/Orbital/World/OrbitalSolarSystem.cpp) | 深空程序化星穹；`M_OrbitalAtmosphere` 仅作 `M_OrbitalCorona` 缺失时兜底 |
| 风格化后处理 | `/Game/Style/Painterly/M_PP_Painterly`（+3 `MI_*`） | `PainterlyStyleSubsystem` · [`Painterly_Style.md`](Painterly_Style.md) | 屏幕空间厚涂油画后处理（`DefaultGame.ini` 中 `MaterialPath=` 当前默认留空关闭） |

#### C. 基础几何体 + 简单发光 / 加色材质拼装的占位表现（最优先升级区）

| 场景 | 当前拼装方式 | 涉及代码与材质 | 升级方向（复用 Prism / Combat） |
| --- | --- | --- | --- |
| Arena 女王 Boss | 预警圈 `AArenaMarkerRing`、冲击波 `AArenaShockRing`、双圆柱体激光 `LaserCore/GlowMesh`、无尾焰导弹 `AArenaMissile` | [`ArenaEffects.cpp`](../../Source/EbbingRainbow/Arena/ArenaEffects.cpp)、[`QueenBoss.cpp`](../../Source/EbbingRainbow/Arena/QueenBoss.cpp) + `/Game/Arena/Materials/M_Arena_Additive` | 蓄力/冲击改接 `NS_Aureole` + `NS_Cinders`，激光改接 `NS_Lance`，导弹爆炸/重击接 `NS_Pyre` |
| 冰川星风暴与冰晶流 | 36 个 `Cube` ISM 模拟飘浮冰晶 `IceStreamers`、6 条倾斜 `Cube` ISM 闪动模拟雷暴电弧 `StormArcs` | [`OrbitalGlacierAtmosphere.cpp`](../../Source/EbbingRainbow/Orbital/Glacier/OrbitalGlacierAtmosphere.cpp) + `M_OrbitalGlow` | 电弧改接 `NS_Zipline` 或 `NS_Lance` 变体，冰晶流改接轻量局部 Niagara 精灵 |
| 赤砾星地层扬尘与教堂光晕 | `Cube` ISM 贴 `M_OrbitalGlow` 做地层接缝扬尘 `DustBatch`；教堂祭坛光晕、裂隙/地壳发光块 | [`OrbitalCalderaShifter.cpp`](../../Source/EbbingRainbow/Orbital/Caldera/OrbitalCalderaShifter.cpp)、[`OrbitalCalderaChapel.cpp`](../../Source/EbbingRainbow/Orbital/Caldera/OrbitalCalderaChapel.cpp)、[`OrbitalCalderaRift.cpp`](../../Source/EbbingRainbow/Orbital/Caldera/OrbitalCalderaRift.cpp) | 教堂信标/裂隙优先接入 `NS_Aurum` / `NS_Mirage`，接缝扬尘改接软烟雾粒子 |
| 单人飞船推进尾焰 | 4 个随油门拉伸的静态网格圆锥 | [`OrbitalSkiff.cpp`](../../Source/EbbingRainbow/Orbital/Player/OrbitalSkiff.cpp) + `/Game/Orbital/Skiff/M_SkiffWake`（`MI_SkiffBeacon`） | 可保留克制半透明圆锥基体，叠加短程离子流或局部微粒 |
| 通用弹丸、震荡弹、拾取物、蜘蛛 Boss 核心 | 多处混用 `M_Voxel_Glow` 与 `M_OrbitalGlow` 贴基础球/柱/立方体 | [`ERProjectile.cpp`](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.cpp)、[`ERItemPickup.cpp`](../../Source/EbbingRainbow/Campaign/World/ERItemPickup.cpp)、[`ERRelicDrop.cpp`](../../Source/EbbingRainbow/Campaign/Progression/ERRelicDrop.cpp)、[`ERWeaponStation.cpp`](../../Source/EbbingRainbow/Campaign/Combat/ERWeaponStation.cpp)、[`OrbitalSeismicBomb.cpp`](../../Source/EbbingRainbow/Orbital/Player/OrbitalSeismicBomb.cpp)、[`OrbitalSpiderBoss.cpp`](../../Source/EbbingRainbow/Orbital/Combat/OrbitalSpiderBoss.cpp) | 先统一收口双份万能发光材质（淘汰 `M_Voxel_Glow` 冗余），遗物/拾取核接 `NS_Helix` / `NS_Aurum`，Boss 核接 `NS_Pyre` |

### 3. 孤儿 / 已废弃 VFX 资产待清理清单

以下资产经全工程源码、脚本与配置核对，主线运行与烟测均**零引用**；带「打包中」标记的位于 `Config/DefaultGame.ini` 的 `DirectoriesToAlwaysCook` 目录下，确认无人工关卡引用后应在 UE 编辑器内删除（避免在文件系统直接删 `.uasset` 留下 Redirector 问题）：

| 资产 / 脚本 | 状态 | 是否在 `DirectoriesToAlwaysCook` | 备注 |
| --- | --- | --- | --- |
| `/Game/EbbingRainbow/VFX/Prism/NS_Expedition_WarpImpact` | 未接入孤儿资产 | **是**（`/Game/EbbingRainbow/VFX`） | 混在 Prism 目录内，不在 `EERPrism` 枚举、Arena 展厅或任何脚本中 |
| `/Game/Orbital/Materials/M_OrbitalPillarLinks` + `Scripts/Orbital/build_pillar_links.py` | 已被取代 | **是**（`/Game/Orbital`） | 旧版程序化网格连线材质，已被 `NS_Zipline` + `M_Zipline` 完全替换 |
| `/Game/VFX/Legion/M_Legion_Bolt`、`/Game/VFX/Particle_Beam/`（`BP_Particle_Beam`、`NS_Particle_Beam`） | 历史原型残留 | 否 | 仅见于归档文档 `Docs/Deprecated/Design_LegionVFXUpgrade.md`，但占用了顶层 `/Game/VFX/` 极易误导 |
| `/Game/Run/Materials/M_Route_{Glow,Halo,Nebula,Rainbow,Rays}` | 历史原型残留 | 否 | 仅见于归档文档 `Docs/Deprecated/Deprecated_WFC_Roguelike_Tactics.md` |
| `/Game/LevelPrototyping/Interactable/JumpPad/Assets/NS_JumpPad` | UE 模板残留 | 否 | 模板跳板特效，主线未用 |
| `/Game/Variant_Shooter/Blueprints/Pickups/Projectiles/Materials/M_Explosion` | UE 模板残留 | **是**（`/Game/Variant_Shooter`） | 模板旧爆炸材质，主线未用 |
| `/Game/CT_Components/`（Lyra 原始包） | 仅首次派生源 | 否 | `Combat` 资产已独立派生完成，日常运行与打包不依赖 |

### 4. 目录与演进收敛约定

1. **新通用 Niagara / HLSL 特效统一落位** `/Game/EbbingRainbow/VFX/`：
   - `Prism/`：可复用的程序化局部数组特效（均经 `UERPrismVFX` 接入，且在 `Lvl_Arena` 留展位验收）；
   - `Combat/`：枪口、命中、弹体受击等战斗反馈（经 `UERCombatVFX` 池化管理）；
   - `Environment/`：跨天体共享的环境特效材质与系统。
   - 天体/载具/武器强耦合的专有材质（如太阳、冰川大气、单枪专属弹迹、滑索现行 `/Game/Orbital/VFX/`）保持随模块就近存放，**但在本页总名册或盘点表登记**，不再放任新增「无主着色器」。
2. **禁止继续扩展占位拼装**：新 Boss 技能、遗物信标、空间裂隙优先通过 `UERPrismVFX::AttachPrism` 接入已有的 7 套 Prism 系统或复用 `NS_Zipline`，不再新增 `BasicShape + M_OrbitalGlow/M_Voxel_Glow` 的临时特效。
3. **文档真相源单一化**：新增完整 VFX 时按 **中文功能名（English Name） · 核心算法** 编入本页核心名册；修改/删除材质资产（如之前的 `M_GlacierCloudSea`）须同步更新本页与对应生成脚本。
