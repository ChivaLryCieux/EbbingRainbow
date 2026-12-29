# VFX 特效图鉴与制作指南

特效全名采用 **表现名 · 核心算法**。讨论画面时用中文短名，在 UE 内容浏览器里按表中的资产名搜索。`NS_*` 是 Niagara 系统，`M_*` 是材质，`MI_*` 是材质实例。Prism 运行时按 `EERPrism` 枚举名拼接系统路径。

| 全名 | 主要资产 | 画面辨识点 | 适用场景 |
| --- | --- | --- | --- |
| [熔星焰核 · 体积射线步进与涡流折射](#熔星焰核) | `NS_Pyre` | 紫焰与琥珀色熔流翻卷，厚片喷流撕裂成碎滴，外圈推开背景 | 反应炉、敌人蓄力、大型弹体 |
| [鎏金涡痕 · 流场折射与褶皱高光](#鎏金涡痕) | `NS_Aurum` | 透明空气沿轴扭结，金白亮纹在褶面上断续掠过，金屑绕轴上升 | 遗物、神性信标、门框与空间裂隙 |
| [赤曜焰脉 · 三维 fBm 域扭曲与亮脉提取](#赤曜焰脉) | `MI_OrbitalSun` | 黑红斑块间浮现橙赤色脉网，日面边缘先暗后亮 | 阑宿五光球层 |
| [永昼墨潮 · 双重域扭曲与分通道消光](#永昼墨潮) | `MI_GlacierCloudShell`、`M_GlacierAtmosphere` | 青黑与琥珀墨纹绕风暴眼回旋，穿云后远景沉入蓝雾 | 冰川星大气与潮汐云海 |

[Arena](#arena-预览) 展示可挂接的 Prism 系统。[天体材质](#天体材质)在 `Lvl_Cosmos` 中观察。枪口、命中、公转随动、圣匣流光、滑索、浮尘与日珥见[战斗与环境特效](Combat_VFX.md)。

## Arena 预览

打开 `/Game/Battle/Maps/Lvl_Arena`，开启编辑器实时视口，或在 Play 后原地转身 180°，退到唤醒线前看全排。沿出生点后墙从左至右是熔星焰核、鎏金涡痕、金环、光丝、光束。金环和光束末端共用一批余烬。

[展位布局](../../Source/EbbingRainbow/Arena/ArenaLayout.cpp)负责背板、铜杆和无碰撞展台。火球与光束末端另有无阴影补光。单独挂接 Niagara 系统时不带这些陈列物。编辑器预览使用瞬态组件。

在 `/Game/EbbingRainbow/VFX/Prism` 双击 `NS_*` 预览独立系统。要看清折射，先确认半透明扭曲已启用，选有直线或纹理的背景，从正面和斜侧面观察。临时将折射层的 `Refraction` 设为 0，观察背景恢复原状，再还原参数。这样能单独判断空气扭曲的贡献。

## 熔星焰核

**第一展位** · `NS_Pyre` · `EERPrism::Pyre` · 局部中心 `(-3530, 840, 178)` cm。`WidthCm = 212`，折射面宽约 488 cm。用宽度等比缩放，`Axis` 保留非零默认值。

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

## 鎏金涡痕

**第二展位** · `NS_Aurum` · `EERPrism::Aurum` · 局部中心 `(-3530, 420, 158)` cm。`WidthCm = 168` 控制横向范围，`Axis = (0, 0, 270)` 的方向和长度决定轴向及高度。沿轴俯视时精灵朝向容易失稳，主观察方向宜与轴线错开。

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

## 其他 Prism 系统

| 系统 | 形态及用途 | 展示宽 × 高或长度（cm） |
| --- | --- | --- |
| `NS_Mirage` | 蓝白边缘和循环扩散的折射波，适合传送场和护盾 | 保留为独立资产 |
| `NS_Aureole` | 金色弧光、放射纹和压力波，适合敌人蓄力 | 336 × 336 |
| `NS_Helix` | 交织的玫紫光丝，适合拾取物和能量核 | 260 × 260 |
| `NS_Lance` | 沿轴传输的紫色光束，适合串联两点或批量弹迹 | 82 × 300 |
| `NS_Cinders` | 局部漂移的火星，适合火源、能量泄漏及命中余辉 | 7 × 6–21 |

这些系统的同名 `MI_*` 用 `Hue` 和 `Hot` 控制外层及亮芯，`Radiance` 控制发光，`Rate` 控制流速，`Detail` 控制细节。

## 蓝图和 C++ 接入

Niagara 负责粒子的生成、局部运动和分层渲染，HLSL 材质负责流动、发光和折射。[C++ 蓝图函数库](../../Source/EbbingRainbow/Environment/ERPrismVFX.h)提供 `Attach Prism` 和 `Update Prism` 两个节点。建筑、敌人骨骼挂点或武器弹幕都可使用同一接口。

1. **挂接**。给 `AttachPrism` 传入父场景组件、`EERPrism` 类型和非空的 `FERPrismSprite` 数组，保存返回的 Niagara 组件。每个源的 `Center` 和 `Axis` 使用父组件局部空间，单位为厘米。`Axis` 必须非零。普通精灵用轴长作为高度，余烬用不同轴长错开相位。光束连接 A、B 时，中心填 `(A+B)/2`，轴填 `B-A`。
2. **调色与缩放**。每批共用正数 `WidthCm`、线性颜色 `Tint` 和亮度倍率 `Gain`，接口默认分别为 144、白色和 1。需要不同外观时可分批。修改 `MI_*` 会影响所有引用它的实例。熔星焰核和鎏金涡痕用 `Particles.DynamicMaterialParameter.x` 传入 `Emitter.Age`，材质 `Rate` 只调整材质动画，金屑公转等粒子运动由 Niagara 更新栈控制。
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

### 重建熔星焰核

在工程已打开且 SteerAgents 已连接时执行。[配置脚本](../../Scripts/VFX/configure_pyre.py)修改编辑器内存中的粒子栈，[材质脚本](../../Scripts/VFX/build_pyre.py)绑定四个渲染器并保存。只改 HLSL 时执行最后一行即可。已有体积图默认复用，重新烘焙后需给 `run_path` 增加 `init_globals={'REIMPORT': True}` 才会重新导入。

```powershell
python Scripts/VFX/bake_pyre.py
python Scripts/VFX/configure_pyre.py
python -m steeragents exec-py --timeout 180 "import unreal as u, pathlib, runpy; runpy.run_path(str(pathlib.Path(u.Paths.project_dir()).resolve()/'Scripts/VFX/build_pyre.py'), run_name='__main__')"
```

### 重建鎏金涡痕

首次创建时先执行下方命令生成 `NS_Aurum` 基础系统，再运行 `python Scripts/VFX/configure_aurum.py` 配置粒子栈，随后再次执行下方命令，由[材质脚本](../../Scripts/VFX/build_aurum.py)绑定两个渲染器并保存。只改 HLSL 时执行下方命令一次即可。

```powershell
python -m steeragents exec-py --timeout 180 "import unreal as u, pathlib, runpy; runpy.run_path(str(pathlib.Path(u.Paths.project_dir()).resolve()/'Scripts/VFX/build_aurum.py'), run_name='__main__')"
```

## Prism 验证

全量构建后运行 [Arena 烟测](../../Scripts/Arena/arena_smoke.ps1)，按[测试实现](../../Source/EbbingRainbow/Arena/Tests/ArenaSmokeSubsystem.cpp)核对日志。

| 工程根目录命令 | 日志与检查项 |
| --- | --- |
| `& ./Scripts/Arena/arena_smoke.ps1` | `Saved/Logs/ArenaSmoke.log` 中检查 `Prism PASS`、`Smoke PASS` |
| `& ./Scripts/Arena/arena_smoke.ps1 -RenderVFX` | `Saved/Logs/ArenaSmokeRender.log` 中检查 `Pyre layers=1/1/60/450`、`Aurum PASS lens=1 dust=127`、`Prism PASS systems=6 sources=43 sprites=681 rendered=1`、`Prism volley PASS`、`Smoke PASS` |

七套系统中，`NS_Mirage` 只保留独立资产。展厅五个主展位加一批余烬，共六个系统。离屏测试覆盖分层、粒子位置、尺寸、空间分布及远原点弹幕更新。最终的折射细节、泛光、运动连续性和 GPU 帧耗需在实机上检查。

## 天体材质

两套效果使用 `/Game/Orbital/Materials` 下的 UE 材质，HLSL 源码嵌在各自的 Python 生成脚本中。下列数值为脚本默认值，查看关卡效果时以组件绑定的材质实例和运行时参数为准。

### 赤曜焰脉

**阑宿五太阳表层** · `PhotosphereMesh` → `MI_OrbitalSun` → `M_OrbitalSun`。从轨道看，黑子压住大片暗红底色，橙赤亮脉沿颗粒边界连成网。接近日轮边缘时，表面逐渐变暗，最外缘留一线炽光。

**三维 fBm 域扭曲与亮脉提取**。[光球着色器](../../Scripts/Orbital/build_sun_visuals.py)的 `SUN_SHADER_CODE` 在不透明、无光照球面上直接生成纹理。

1. 以归一化球面法线作为三维采样坐标，避免经纬贴图接缝。用三路缓慢变化的低频梯度噪声偏移坐标，让相邻的对流颗粒各自变形。
2. 用分形布朗运动（fBm）叠加不同频率的梯度噪声。大、中尺度各叠加四个倍频层，细尺度叠加两层。对中、细两层的值 `x` 计算 `(1 − |2x − 1|)⁸`，只留下靠近 0.5 等值线的窄亮带。两组亮带分别形成主脉和细裂纹，独立的低频黑子遮罩压暗局部。
3. 令 `μ = saturate(N·V)`。用 `√μ` 控制临边昏暗，再用 `(1 − μ)⁵` 叠加窄亮边。这样从正面到轮廓能依次看到颗粒、暗带和炽边。

**调参**。先把 `FlowSpeed` 从默认的 1 调到 0，静看 `DeepColor` 与 `MidColor` 的暗部层次。用 `HotColor` 调亮脉，`RimColor` 调轮廓，再恢复流动，最后用 `EmissiveScale`（默认 1）控制光球整体亮度。场景受光由[恒星主点光源](../Orbital/Orbital_Runtime.md#编辑器持久化光照)独立控制。

**分层验收**。绕行观察球面是否连续，黑子内部应保留暗区，主脉与细裂纹应能分辨。轮廓外的光晕由 [`CoronaMesh`](../../Source/EbbingRainbow/Orbital/World/OrbitalSolarSystem.cpp) 上的 `MI_OrbitalCorona` 绘制，按视线到星心的垂距计算衰减。调外部耀斑用 `FlareScale`，独立拱形日珥见[天窗与日珥](Combat_VFX.md#天窗与日珥)。重跑 `build_sun_visuals.py` 会把脚本中的标量和颜色重新写入两个太阳材质实例，重建前应记录要保留的调色。

### 永昼墨潮

**冰川星大气** · `Planet_Glacier`。从轨道看，青黑、深青、青绿、琥珀、乳白五色沿风暴眼卷成墨纹。穿过云壳后，抬头仍能看到暖色流纹，平视时远处建筑先褪去暖色，近处座舱保持清晰。

| 视觉层 | 材质 | 核心算法与作用 |
| --- | --- | --- |
| 外层墨纹 | `MI_GlacierCloudShell` → `M_GlacierCloudShell` | 双面不透明球壳。围绕风暴眼差速旋转，双重域扭曲生成墨纹，有限差分模拟浮雕 |
| 潮汐云海 | `M_GlacierCloudSea` | 半透明内球面。经纬波纹与视角控制明暗和透明度，低潮时减薄沉城上方云层 |
| 壳内蓝雾 | `M_GlacierAtmosphere` | 后处理按视线穿过各层的长度估算光学厚度，分别衰减红、绿、蓝三个通道 |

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
