# 战斗与环境特效

本页记录**战斗反馈与局部环境特效的运行时接口、公转随动机制及烟测入口**。全工程核心 VFX 主名册（体积熔焰球 `NS_Pyre`、流场折射涡柱 `NS_Aurum`、周期闪烁光束 `NS_Zipline`、对流恒星光球、漩涡云壳与分通道大气）、参数化组合架构与全资产盘点清理规划见 [VFX 特效图鉴与制作指南](VFX.md)。

## 试玩

- 在 `Lvl_Arena` 的武器站切换「无天穹」「错层」「夕祷」。贴近明暗两种墙面射击，再横移并转身连射。每发只应出现一次枪口闪光，散弹各自命中。弹丸速度、命中判定和灯光仍由原武器管线负责。
- 在 `Lvl_Cosmos` 的 Oasis Hall 沿中轴走向门廊，逆光观察天窗下的浮尘。从飞船观察阑宿五边缘，等待约半分钟看日珥拱起和回落。
- 在第五轨道圣匣或 `Lvl_Sanctum` 拾取试炼钥匙，观察浮印周围的金色轨迹和几何微粒。击碎浮印后，碎片应留在房间内，约一秒内消散。暂停和重返时检查是否残留。编辑器可在圣匣入口唤醒方块上预览同款金色轨迹，试炼核心只在运行时生成。

## Niagara 资产

`/Game/EbbingRainbow/VFX/Combat` 包含从本工程提供的 Lyra 示例派生的三套系统、发射器、模块、材质和贴图。运行、打包及日常编辑只需此目录和引擎插件。保留了源文件的拼写 `NS_ImactSparksCharacter`。编辑系统副本时，保留以下接口。

| 系统 | 接口和坐标 | 入口 |
| --- | --- | --- |
| NS_WeaponFire | 瞬时闪光跟随枪口，局部 +X 为朝向。保留原武器灯。 | `ASanctumProjectileWeapon::LaunchPellets` |
| NS_MuzzleEjecta | 烟雾和火星共用开火瞬间的速度。与闪光一样使用 Direction 和 Trigger，关闭发射器内部的 InheritVelocity。 | `UERCombatVFX::Muzzle` |
| NS_ImactSparksCharacter | 每次传一个相对命中点为零的 Position 数组、一条法线和 150 cm 的入射线。组件按命中点世界位姿挂在参考系上，局部模拟无需 LWC 瓦片偏移。 | `ASanctumProjectile::Tick`、圣匣核心和轨道静系命中分支 |

[UERCombatVFX](../../Source/EbbingRainbow/Campaign/Combat/ERCombatVFX.cpp) 在游戏世界初始化时取得资产。每帧最多接受 12 次命中表现，超过 400 米省略。该限制只影响特效。沿用的火花模块可能报告对 Position 做点积或长度运算的编译警告，请保留局部短向量输入。

开火时，烟雾和火星的模拟原点与弹丸共用后坐力施加前的速度采样，从下一帧开始移动。共转时，枪口烟火挂在天体轴心下，圣匣内优先挂在战斗参考系下，两者都只积分玩家相对速度。自由飞行时继承玩家移动速度和参考天体的平移速度。Niagara 局部阻力只影响喷射运动。横移开枪后立即急停或转身，已喷出的粒子应保持惯性。

普通弹丸命中时，先沿命中对象的挂接链查找天体，再按位置兜底。计算入射方向时扣除命中点的参考系速度。轨道静系扫掠和圣匣内的弹丸已经使用相对位移，直接传给特效。两种火花共用的 `MF_MotionStretch` 只用粒子自身速度乘帧时长计算拖尾。相机的跨帧位移含公转，不能单独叠加到局部模拟的火花上。

## 环境

环境特效统一在局部空间绘制并随对应天体共转：
- **Oasis 生态筒**：大厅天窗下浮尘与光柱；绿道 12 条竖线 + 15 条跨线组成的[激光滑索网](../Orbital/Orbital_Runtime.md#oasis-能量柱与激光滑索zipline)（瞄准按 `F` 搭乘）。
- **Oasis 伴飞卫星**：双侧光伏翼 2 段 `NS_Zipline` 充能光束；舱内静态日光光柱复用 `M_ERFilament`，地面光斑复用 `M_SkiffContact`。
- **第四轨道子午环站**：大小轮间 3 条对称径向 `NS_Zipline` 激光滑索（与三条桁架臂呈 `60°` 错开），按 `F` 往返穿梭。
- **第五轨道圣匣**：外壁 24 根能量柱共用 `NS_Zipline` 组成 46 条滑索激光边（含 `+Z / +Y / -Z / -Y` 跨棱闭环）；室内金色流光与悬浮几何微粒环绕试炼核心，击碎后碎片在房内崩散。
- **阑宿五**：恒星边缘 11 组错峰拱起/回落的弧形日珥细丝。

### 滑索光束的 Niagara 接口

滑索黑白故障光束已编入主名册第三项并接入 `Lvl_Arena` 展厅，完整算法、四处轨道部署与调参见[周期闪烁光束（Glitch Flicker Beam）](VFX.md#周期闪烁光束)与[滑索光束调参](../Orbital/Orbital_Runtime.md#滑索光束调参)。

[UOrbitalPillarLinks](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp) 在 C++ 中维护路径和动态挂点，整张网共用 `/Game/Orbital/VFX/NS_Zipline`（局部空间 CPU 发射器，首轮按数组长度生成精灵并按执行索引更新；编辑器瞬态预览与运行时共用）。

| Niagara 输入 | 数据约定 |
| --- | --- |
| `User.Centers` | 局部中心点数组，单位为厘米（如 Oasis 前 15 项为跨线、后 12 项为随柱顶运动的竖线）。 |
| `User.Axes` | 与中心点同序的完整向量 `B - A`，保留长度供 Niagara 计算 `SpriteSize.Y`，渲染器对齐时归一化。 |
| `User.Style` | 由 `ZiplineVisuals` 写入，RGBA 依次传递抖动强度、变化速度、发光亮度和宽度倍率。 |

日常外观调节直接编辑 `MI_Zipline`（`Signal` 组）或关卡实例的 `ZiplineVisuals`；重建母材质见 [build_zipline_material.py](../../Scripts/Orbital/build_zipline_material.py)。

### 天窗与日珥

[UERLightFilaments](../../Source/EbbingRainbow/Environment/ERLightFilaments.cpp) 在单个局部空间网格中合批晶体和带渐变的光带，使用独立表现随机流。光束以大厅天窗的七个采样点为起点，模拟可见的散射光柱，不计算体积雾或实时遮挡。日珥由十一组错峰的拱形细丝组成。常驻效果以 30 Hz 更新，运行时不可见会跳过网格更新。预览与运行时共用 `M_ERFilament`，重建入口为 [build_vfx_material.py](../../Scripts/Orbital/build_vfx_material.py)。

### 无人机排烟与飞船擦地火花（CPU 合批）

除上述 Niagara 与 `UERLightFilaments` 外，当前还有两套基于 `UProceduralMeshComponent` 的局部/世界空间 CPU 粒子合批：
- **无人机受损排烟与火星**：[USanctumDroneExhaust](../../Source/EbbingRainbow/Sanctum/Combat/SanctumDroneExhaust.cpp)（每机 48 槽）配 `/Game/Sanctum/Art/M_DroneExhaust`（3 层 fBm 烟羽与冷却余烬自定义 HLSL，重建脚本 [build_drone_exhaust.py](../../Scripts/Sanctum/build_drone_exhaust.py)）。
- **单人飞船擦地火花与扬尘**：[UOrbitalSkiffTrail](../../Source/EbbingRainbow/Orbital/Player/OrbitalSkiffTrail.cpp)（128 槽，在接触天体参考系内模拟）配 `/Game/Orbital/Skiff/M_SkiffContact`（随 [import_skiff.py](../../Scripts/Orbital/import_skiff.py) 生成）。两者后续规划见 [VFX 资产盘点](VFX.md#全工程-vfx-资产盘点与整编规划)。

## 验证与维护

编辑器打开并就绪时运行以下只读检查，验证战斗特效的发射器、编译状态和项目内资产依赖。滑索使用下方的轨道烟测。

```powershell
& ./Scripts/Weapons/check_niagara.ps1
```

全量构建后可运行以下烟测。带 `-RenderVFX` 的命令启动离屏渲染，不截图。武器测试检查实际粒子生成、自由移动和随动参考系中的喷出物位移。亮度、形态和帧耗需另行在实机验收。

```powershell
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -WeaponTest
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -WeaponTest -RenderVFX
& ./Scripts/Sanctum/sanctum_smoke.ps1 -Seed 1 -InputTest -RenderVFX
& ./Scripts/Orbital/orbital_smoke.ps1 -OasisGameplayTest -RenderVFX
```

轨道渲染测试会向 Oasis 第一根能量柱开枪，检查枪口与命中两个局部 GPU 发射器是否生成粒子，并记录六帧内组件跟随天体的位移和相对偏移。查找 `Orbit sparks PASS`。材质中的拖尾接线由 `check_niagara.ps1` 另行验证。

同一测试在换线后读取滑索粒子，检查累计生成数和存活数均为 27，并从粒子的中心、朝向和尺寸还原两端位置，与滑索路径逐段比较。查找 `Zipline Niagara PASS`。如果中心正确但两端重合，先检查 `User.Axes` 的长度和 `SpriteSize.Y`。完整命令与通过条件见[滑索验证](../Orbital/Orbital_Runtime.md#滑索验证)。

仅从示例首次派生时，才需要原始 `CT_Components`。使用 UE Python Commandlet 执行 [derive_niagara.py](../../Scripts/Weapons/derive_niagara.py) 做高级复制和调色，再在编辑器中运行 `Scripts/Weapons/check_niagara.ps1 -ConfigureNewCopy` 应用发射器设置。已有资产应直接从版本控制还原。
