# 核心关卡 `Lvl_Cosmos`：大尺度运行与内容接入

## 坐标系与每帧更新

**星系坐标描述天体在哪里，天体局部坐标描述物件在地表或舱内的哪里。** 例如，Oasis 停机坪只需记录相对生态筒的位置。空间站绕恒星运行时，停机坪、舱壁和引力区共用运动根节点 `AOrbitalOrbitPivot`。玩家按 `K` 召回时，系统用当前根节点位姿计算出生点。因此扩大轨道间距不会改变地表建筑的相对位置或近景加载网格。

**材质约束：** 凡随公转根移动的可见表面，纹理、噪声、法线和风场必须使用局部 UV 或 `LocalPosition(Primitive)` 采样，禁止 `WorldPosition`；否则公转会让采样点逐帧滑动。共享材质的局部化副本与替换入口见[第五轨道的圣匣](#第五轨道的圣匣)及 [`build_orbital_material.py`](../../Scripts/Orbital/build_orbital_material.py)。

1. **求解所有天体的运动。** [`AOrbitalStageActor`](../../Source/EbbingRainbow/Orbital/World/OrbitalSceneBuilder.cpp) 在物理模拟前推进双精度时钟；[`FOrbitalKeplerOrbit`](../../Source/EbbingRainbow/Orbital/World/OrbitalSolarSystem.cpp) 根据同一时刻的轨道参数解析求出位置、姿态、线速度和角速度。顺行空间站的角速度包含轨道切线转向和轴向自转。全部状态写入 `FOrbitalBodyRuntime` 后才移动各天体根节点，角色、射弹与锁定系统读取同一时刻的数据。
2. **确定角色由谁携带。** [`AOrbitalCharacter`](../../Source/EbbingRainbow/Orbital/Player/OrbitalCharacter.cpp) 先按上一参考系随动，再由[引力子系统](../../Source/EbbingRainbow/Orbital/Framework/OrbitalGravitySubsystem.cpp)一次采样选出主引力场。进入天体引力区时角色随天体平移和旋转；离开引力区但仍在捕获范围内时只跟随平移。当前天体有 45 m 额外退出余量，阑宿五与独立场没有公转宿主。
3. **切换参考系时保持世界速度连续。** 参考系在角色位置的速度等于天体质心速度加 `ω × r`，仅共转时计入旋转项。按 `新相对速度 = 旧相对速度 + 旧参考系点速度 − 新参考系点速度` 换算。[移动组件](../../Source/EbbingRainbow/Orbital/Framework/OrbitalMovementComponent.cpp)在手动随动时抑制引擎重复施加基座运动，避免跳跃时再次叠加公转速度。移动后的角色速度保存在当前参考系中。

### 轨道命中与引力查询

公转根的 `BodyIndex` 全部就绪后，Stage 为信标和方柱灯建立 [FOrbitalProjectileTargets](../../Source/EbbingRainbow/Orbital/World/OrbitalProjectileTargets.cpp) 索引。每组保存目标在原数组中的下标，以及能包住全部目标的最大半径。弹丸将上帧起点换算到当前参考系，再用世界碰撞允许的那段弹道检查整组边界。每个天体只换算一次起点，最多补做一次遮挡扫掠。若多个目标命中比例相同，依次按信标、方柱灯和各自原数组顺序选择。

索引仅适用于相对公转根位置和大小固定的目标。新增、移除、换宿主或调整位置后需要重建索引。击碎只改变目标状态，查询会跳过已击碎目标。独立移动的 Boss 继续使用各自的碰撞判定。用轨道烟测的 `Projectile targets PASS` 检查运动补偿、弹道截断和已击碎目标过滤。

引力子系统先比较优先级和包围球半径平方，候选区再做精确采样。只有当前仍注册的引力区能使用退出缓冲，流送注销即生效。`-GravityTest` 的 `Gravity unregister PASS` 检查注销后对象仍有效的情形。

## 调整赤砾星自转

在 `Lvl_Cosmos` 世界大纲选中 **Planet_Caldera**，保持 **Use Orbit** 勾选，在细节面板搜索 **自转速率**（`Orbit.AxialSpinDegPerSec`）。例如 0.85°/秒约 424 个模拟秒转一圈，5°/秒为 72 秒一圈。设为 0 停转，负值反转。公转周期由 **Orbital Period Seconds** 独立控制。

PIE 时选中运行世界中的同名行星即可试调。退出 PIE 后要保留数值，在编辑世界修改并保存关卡。普通编辑视口显示静态姿态。运行时在每个模拟步开始时读取速率变化，按上一帧末的朝向衔接，完整球壳、碎板和地表建筑共用同一运动根。执行 `Scripts/Orbital/orbital_smoke.ps1 -CalderaFractureTest` 可检查 `Caldera spin PASS` 和破碎复原流程。

## 赤砾星的月蚀教堂和地表颜色

在 `Lvl_Cosmos` 世界大纲展开 **Planet_Caldera**，选中 **Caldera | 月蚀教堂**，按 **F** 聚焦。初始位置在北极平地，沿建筑局部 `+X` 由长阶进入中殿。正面尖顶和更高的后殿之间是一道鞍形屋脊，天窗沿屋脊延伸到祭台背后。两侧的曲面扶壁夹住内退的窄窗。

1. 在行星的 **Intact** 预览下用 **W** 将教堂移向目标区域。保持教堂直接挂在 **Planet_Caldera** 下。
2. 在教堂细节面板点 **贴合赤砾星表面**。按钮按星心到建筑的方向扶正教堂，将当前朝向投影到切平面，并按最低一级台阶中央的地形高度计算落点。不会修改地形。陡坡、井口或板块交界处需检查台阶两侧和地基。
3. 切换到局部坐标，用 **E** 绕局部 Z 轴调入口朝向，用 **R** 调大小，建议等比缩放。朝向或大小改变后可再次贴合。想保留手动倾角或悬空高度，在最后一次贴合之后微调并保存关卡。
4. **Chapel → Shape** 中可以调整正面尖顶高度（默认 41 m）、台阶底宽（17 m）、后殿抬升（9 m）、扶壁外展（7.5 m）及天窗最大宽度（5.6 m）。尺寸按缩放前的米数计算。
5. **Chapel → Lighting → 夜间侧光强度** 默认为 **0**，即关闭夜间补光。调高后，侧光在日落后逐渐增强，日出时淡出。初始北极位置的恒星中心在地平线下约 14°。星球曲率使得顶部仍可照到阳光，地面此时没有完整的日照投影。门廊和祭台的短程点光保留近距离投影，从 55 m 起淡出，90 m 外停止渲染。混凝土无自发光，祭台光环使用发光材质，透明窗不遮挡直射光。

关卡保存 [教堂 Actor](../../Source/EbbingRainbow/Orbital/Caldera/OrbitalCalderaChapel.h) 的变换与参数。编辑器预览和运行时共用[几何生成器](../../Source/EbbingRainbow/Orbital/Caldera/OrbitalCalderaChapel.cpp)。运行时教堂随完整球壳公转和自转，破裂时改挂所在方向最近的常驻外壳板，复原时挂回完整球壳。破碎预览只偏移临时组件，不会改写摆放位置。

选中 **Planet_Caldera**，在细节面板 **Orbital → Caldera** 调整下列参数。编辑时可以切换 **Caldera Preview Mode** 核对两种状态，确认后保存关卡。

| 参数 | 初始值 | 用法 |
| --- | ---: | --- |
| 地表亮度 | 1 | 按线性反照率缩放外壳，试用 0.7 可压暗砂岩。不会压暗井底、热缝、内层和建筑。 |
| 地表饱和度 | 1 | 0 为灰度。想要低饱和铁锈色，可先试 0.8。 |
| 地表染色 | 白色 | 与砂岩颜色相乘。白色保持原色，降低绿色和蓝色可偏红。 |

用 `Scripts/Orbital/orbital_smoke.ps1 -CalderaFractureTest` 核对 `Caldera chapel PASS`。编辑器预览校验用 `-run=pythonscript -script=Scripts/Orbital/verify_caldera_chapel.py -nullrhi`，仅在命令行进程内试调，不保存地图。

## 摆放单人飞船

在 `Lvl_Cosmos` 世界大纲里搜索 **Skiff | 单人飞船**。选中 **Oasis | 奥尼尔生态筒** 下的这艘船，按 `F` 聚焦，切到局部坐标，用 `W` 移动、`E` 旋转，保存关卡。机头朝局部 +X，前后两对翼尖之间各留一条步行通道。默认停泊在主绿道中央破败停机坪正中 `(0, 0, -44265.6)` cm、偏航 `180°`，机头正对 `-X` 生态筒大门与天球 Boss。摆放时让底部支脚贴近地面，翼尖与建筑、树木保持间距。初始等比缩放为 1.2，翼展约 11.1 米，机长约 8.8 米。

游戏直接读取关卡里的 [`AOrbitalSkiff`](../../Source/EbbingRainbow/Orbital/Player/OrbitalSkiff.cpp)，保留一个实例即可。按 `K` 会回到开局记录的相对位置、朝向和缩放。选中 `PilotEye` 箭头可微调驾驶视点的位置。弧形玻璃罩停放时绕横轴向后翻起，按 `F` 入座后自动合拢。外部视角能看到主角坐在驾驶席上，第一人称隐藏自身模型。

用 [Blender 脚本](../../Scripts/Orbital/model_skiff.py) 生成四片曲翼、中央座舱和半幅舱罩，再运行 [UE 导入脚本](../../Scripts/Orbital/import_skiff.py) 更新模型与专用材质。玻璃罩沿局部 Y 镜像装配，两半共用座舱原点作为转轴。调整翼形或喷口时需同步检查 `OrbitalSkiff.cpp` 的 `Sections` 和 `ExhaustPorts`。仅在关卡缺少飞船时才需要运行[放置脚本](../../Scripts/Orbital/place_skiff.py)，加 `-SkiffRelocate` 可将已有飞船归位到停机坪默认位姿并保存，加 `-SkiffVerify` 可只读检查。

## Oasis 伴飞卫星

[卫星](../../Source/EbbingRainbow/Orbital/Structures/OrbitalSatellite.cpp)初始在生态筒局部 `(0, 0, -78000)` cm，沿筒轴负向看去可辨认两翼间的白色舱体。相对筒体每 360 秒环绕一周。入口在卫星的局部 `-X` 端，与生态筒大门同向，琥珀色灯圈内径 3.1 m。从外面接近后减速，以单人飞行姿态沿 `+X` 进入。离开时可以沿前壁靠近舱口，在失重区对准圆心再飞出。

- 卫星共用星系时钟，使用独立运动参考系，在距中心 115 m 内捕获。它不占用五条恒星轨道的导航槽位。筒体与卫星的轴线平行，卫星不随相对轨道相位滚转。舱内 0.8 g 的方向从生态筒中心指向卫星中心。端墙小球按重力在环槽切线上的分量滚动，带惯性和阻尼。
- 外壳由四段白色清水混凝土曲面组成，依次为前伸的入口檐、承托双翼的鞍形舱、抬高的采光舱和分叉尾舱。三道斜切深缝露出深灰色连接件。八面内壁与前后端墙共十扇透明舷窗。白色太阳翼沿中轴留出充电槽，两翼共用一个独立的 `NS_Zipline`，两束从翼尖指向翼根，不参与搭乘判定。编辑器使用生态筒上的瞬态预览，无须保存关卡。
- 舱内四片倾斜的清水混凝土墙从前后端墙交错伸入中庭，墙背保留通路。重力转动时两面均可落脚，角色沿重力方向探测实际脚下的表面。调造型时在 `Interior()` 中改角度和挑出长度，同时保持入口到滚珠的视线、墙后通路和舷窗净空。
- 三处舷窗的光束在 `Daylight()` 中设定，各自沿舱体局部方向投射。斜墙和舱壁截断光束，散射和光斑按实际落点构建。光向与窗洞一起随卫星运动，重力变化只改变玩家站立和观察的角度。
- 开发版 PIE 中，离船并脱离滑索后可用控制台命令 `Orbital.VisitSatellite` 从入口外观察，或用 `Orbital.VisitSatellite inside` 在舱内落下。运行 `./Scripts/Orbital/orbital_smoke.ps1 -SatelliteTest` 检查穿舱、玻璃双向视线、斜射光、墙背通路、八向落地与滚珠，追加 `-RenderVFX` 检查两条充电光束的粒子。

## Oasis 大厅基地

在 `Lvl_Cosmos` 的世界大纲搜索 **大厅基地**。[`AOrbitalOasisHall`](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisHall.cpp) 是挂在 **Oasis | 奥尼尔生态筒** 下的关卡 Actor。选中后按 `F` 聚焦，切到局部坐标，用 `W` 移动、`E` 旋转。大厅、门廊、坡道和曲面外壳会一起移动。局部 +X 沿坡道朝外，+Z 朝筒轴。主绿道（Strip 0）以玩家从大厅面向 `-X` 生态筒大门为正方向（左侧 `+Y` 为左绿道 Strip 2，右侧 `-Y` 为右绿道 Strip 1）：大厅位于 `(60000, 0, -44350)` cm、偏航 `180°`，与 `-X` 侧 `(-60000, 0, -28000)` cm 的天球核心 Boss 严格对称；主绿道正中 `(0, 0)` 为破败的粗野主义飞机停机坪，初始 Skiff 停泊其正中且机头正对 `-X` 大门。保持父子关系，停玩后调整并保存关卡。坡道长度固定，移动后检查坡脚与地表的衔接。

| 调整内容 | 在细节面板中的位置 |
| --- | --- |
| 外形与曲率 | 选中 Actor，在 **Hall → Shape** 调整尖顶高度、翼墙曲线指数、天窗尾宽、背墙压顶进深和墙脚外展。详见[曲线粗野主义 · 标准样本 01](../Design/Curvilinear_Brutalism.md#标准样本-01-oasis-hall)。 |
| 大厅局部照明 | 选中组件 `AtriumLight`（主厅）、`PortalLight`（门廊）、`CorridorLight`（走廊）、`GalleryLight`、`RearLight`、`WestLight` 或 `EastLight`，直接改位置、强度、颜色、衰减半径。室内网格使用光照通道 1。 |
| 外墙和发光标记 | 选中 Actor，在 **Hall → Facade** 调整 `Stone Color`、`Glow Color`、`Glow Strength`。 |
| 室内出生与召回 | 移动 `HomeMarker` 箭头到可行走地面上方约 1 m，转动箭头指定面朝方向。大厅或林地的开关保留在生态筒上，见[试玩指南](../Sanctum/Sanctum_Gameplay.md#轨道关)。 |

Hall 是**曲线粗野主义**的第一个标准样本。停玩后编辑 `Shape`，视口随参数变化重建外壳，尖顶与背墙保持等高。还原默认值可回到标准样本。要保留自己调整的外形，保存关卡里的 Actor 参数即可。加载预览无需重存地图。下方的 `-OasisHallVerify` 在内存中验证默认值、单项上下限和组合极值，并检查灯光覆盖值是否保留。

主窗玻璃退入两侧倒角混凝土边柱后方 2.7–4.1 m。双面清水混凝土 `MI_HallPrecast` 继承 `M_OrbitalPrecast` 的局部投影，竖窗、侧窗和天窗使用无色透明的 `M_HallClearGlass`。材质可用 [build_hall_finishes.py](../../Scripts/Orbital/build_hall_finishes.py) 在 Unreal Python 中重建。

室内沿用离心重力。编辑器和游戏共用同一套局部几何，布局与灯光覆盖值保存在关卡内。`PCG_Oasis` 源数据已为默认大厅位（`+600 m`）、中央停机坪、巨构门框基座、侧翼尖塔与 12 座能量柱预留净空；若在关卡中手动移动大厅，开始游戏时仍会按大厅当前位置动态清理建筑和坡道附近植被。用 `place_oasis_hall.py` 可以在缺少实例的关卡放置大厅，已有实例默认保留微调结果；加 `-OasisHallRelocate` 可将其迁回默认坐标并保存，加 `-OasisHallVerify` 只回读验证。

内饰副本 `/Game/Orbital/Oasis/SM_OasisHall` 保留 `Sci_fi_interior_20` 材质槽和复杂碰撞。走廊在模型局部 Y = −3480 cm 处截断，门廊接下层，门楣封上层。源模型与旧大厅玩法保持独立，旧玩法代码仅在 `Source/EbbingRainbow/Legacy/` 归档。新机器要还原材质外观，需在 `Content/Fab/Sci-fi_Interior_20` 装好原始 Fab 贴图。只在更新源模型时重建副本，改动切面或地坪后同步检查 [OrbitalOasisHall.h](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisHall.h)。

```powershell
. ./Scripts/Common/_paths.ps1
$Script = Join-Path $Proj 'Scripts/Orbital/build_oasis_hall.py'
& $EditorCmdExe $UProject -run=pythonscript "-script=$Script" -EnablePlugins=GeometryScripting -nullrhi -AgentMode -nosound -nop4
$Place = Join-Path $Proj 'Scripts/Orbital/place_oasis_hall.py'
& $EditorCmdExe $UProject -run=pythonscript "-script=$Place" -OasisHallVerify -nullrhi -AgentMode -nosound -nop4
& ./Scripts/Orbital/orbital_smoke.ps1
& ./Scripts/Orbital/orbital_smoke.ps1 -HallOffsetTest
& ./Scripts/Orbital/orbital_smoke.ps1 -TrailStart
```

## Oasis 能量柱与激光滑索（Zipline）

在 `Lvl_Cosmos` 的世界大纲中，**Oasis | 奥尼尔生态筒** 下的 `能量柱` 文件夹内摆放着 12 座可手动编辑的持久化 [`AOrbitalEnergyPillar`](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisGameplay.h) Actor（`Oasis | 能量柱 主绿道 01..04`、`右绿道 01..04`、`左绿道 01..04`）。位置已烘焙进 `Lvl_Cosmos.umap`，每局固定不变，不再随机重新生成。

- **编辑器手动微调**：直接拖动任意能量柱时，`bAutoAlignToCylinder`（默认开启）会自动保持柱体 `+Z` 轴严格垂直于底下圆面切面，并保留绕自身轴的偏航角；松手后自动更新所属绿道 `StripIndex` 并实时刷新全部激光连线预览。若需贴合起伏草地，可点击 **Oasis → Pillar → SnapToOasisSurface**。
- **烘焙与校验脚本**：[`place_oasis_pillars.py`](../../Scripts/Orbital/place_oasis_pillars.py)（`-OasisPillarsVerify` 只读校验，`-OasisPillarsRelocate` 恢复默认坐标并保存）。
- **光束与路径**。[`UOrbitalPillarLinks`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp) 维护 12 条随柱顶微动的竖线和 15 条跨线。每条绿道用 Kruskal 最小生成树连接四根柱子，生态筒两端各有一个跨绿道的闭合三角。编辑器预览与运行时共用 `/Game/Orbital/VFX/NS_Zipline`，每条边对应一个局部空间精灵。故障错位只改变材质覆盖范围，瞄准和换线沿原路径计算。
- **滑索玩法（Deadlock 式运输线）**：
  - **瞄准与搭乘（`F`）**：准星对准可见光束（距离 `≤ 160 m`、锥角 `≤ 8.5°`、`ECC_Visibility` 无遮挡，忽略柱体自身碰撞盒）并按 `F` 即可平滑拉入挂载；按搭乘瞬间视角与光束正/反方向夹角最小的一侧高速滑行（默认 `5500 cm/s`，按住 `Shift` 加速至 `8200 cm/s`）；搭乘竖直光束会先升至顶部折点再切入最接近朝向的跨线。
  - **节点换线与视角对齐**：到达折点时排除回头边，自动切入与当前视角最接近的下一条跨线（在生态筒两端三角节点可跨绿道切线，穿过中心零重力区不断线）。上索后视角会在 `0.85 s` 内平滑转向滑行前方并微低约 `3.1°`，确保激光稳定位于视角上方；移动鼠标会立即打断俯仰/偏航自动转向，全程保持 360° 自由瞄准与开火，仅保留温和滚转扶正。
  - **按 `F` 下落**：滑行中按 `F` 立即脱离并进入重力下落（或中心零重力区失重飘浮），保留前向滑翔惯性并按指数衰减快速收束，避免飞出过远。
- **手感参数调整**：在世界大纲选中 **Oasis | 奥尼尔生态筒**，展开 **Oasis → Zipline → Zipline | 激光滑索参数**（`FOrbitalZiplineTuning`，**PIE 中修改即时生效**）。

| 参数 | 默认 | 作用 |
| --- | --- | --- |
| 滑行速度 / Shift 加速速度 | `5500` / `8200 cm/s` | 常态与按住 `Shift` 时的滑行目标速度 |
| 加速度 / 悬挂偏移 | `12000 cm/s²` / `145 cm` | 滑行加减速速率，以及角色相对空中激光束的径向外偏距离 |
| 脱离惯性保留比例 / 初速上限 / 向下初速 | `0.65` / `3200 cm/s` / `180 cm/s` | 按 `F` 下落瞬间保留的前向惯性与轻落下冲量 |
| 惯性衰减持续时间 | `2.4 s` | 脱离后的空气阻尼作用窗口（落地、上船或重新搭索立即清零） |
| 高速 / 低速惯性衰减率 / 空控速度下限 | `1.35` / `0.85 / s` / `650 cm/s` | 超过空控下限的多余水平速度衰减率，以及无方向输入时的柔和收束 |
| 零重力惯性衰减率 / 零重力速度下限 | `1.1 / s` / `1400 cm/s` | 中心零重力区脱离且未开喷气时的速度衰减 |
| 再搭乘冷却 | `0.25 s` | 脱离后防止误触连按重新搭索的冷却 |

### 滑索光束调参

在 `Lvl_Cosmos` 选中 **Oasis | 奥尼尔生态筒**，展开 **Oasis → Zipline → Zipline | 黑白故障光束**。四项默认均为 `1`。在 PIE 中可实时试调，退出 PIE 后把选定的数值填回关卡实例并保存，才能保留这些改动。

| 细节面板 | 蓝图字段 | 范围 | 效果 |
| --- | --- | --- | --- |
| 抖动强度 | `Jitter` | 0–2 | 控制横向错位幅度。设为 0 后仍有颗粒和亮度变化。 |
| 变化速度 | `Tempo` | 0–3 | 控制整个故障动画的快慢。设为 0 可冻结材质动画，柱顶仍随场景运动。 |
| 发光亮度 | `Brightness` | 0–5 | 调整发光强度，保留黑色缺块。 |
| 光束宽度倍率 | `Width` | 0.35–1.8 | 改变可见线宽，搭乘判定范围保持不变。 |

**蓝图控制**直接使用 [`AOrbitalHabitat`](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalHabitat.h) 的 `ZiplineVisuals` 属性。要在事件中只改一项，可读取该结构体，用 `Set Members in Orbital Zipline Visuals` 修改对应字段，再写回 `ZiplineVisuals`。工程没有单独的滑索特效蓝图。滑行速度等玩法参数仍由 `ZiplineTuning` 控制。

**材质细节**在 `/Game/Orbital/VFX/MI_Zipline` 的 **Signal** 组中调整。`Grain` 控制颗粒对比度，`Tearing` 控制横向撕裂，`Blackout` 控制黑色缺块，`Surge` 控制爆发亮度。保存材质实例会影响所有使用该实例的光束。单独打开同目录的 `NS_Zipline` 可预览三段样例，关卡内则显示完整的 27 段。实现与维护见[滑索光束的 Niagara 接口](../AudioVisual/Combat_VFX.md#滑索光束的-niagara-接口)。

### 滑索验证

```powershell
. ./Scripts/Common/_paths.ps1
$Pillars = Join-Path $Proj 'Scripts/Orbital/place_oasis_pillars.py'
& $EditorCmdExe $UProject -run=pythonscript "-script=$Pillars" -OasisPillarsVerify -nullrhi -AgentMode -nosound -nop4
& ./Scripts/Orbital/orbital_smoke.ps1 -OasisGameplayTest
& ./Scripts/Orbital/orbital_smoke.ps1 -OasisGameplayTest -RenderVFX
```

两种烟测都应输出 `Greenway links PASS`、`Oasis gameplay PASS` 和 `Oasis zipline PASS`。离屏渲染模式还应输出 `Orbit sparks PASS` 和 `Zipline Niagara PASS`。后者检查多轮循环后的实际粒子数量和两端位置。故障节奏、亮度和帧耗需在编辑器或实机验收。

## 编辑器持久化光照

`Lvl_Cosmos` 的自然光由 `阑宿五 | 恒星`（`AOrbitalSunActor`）及其子 Actor `阑宿五 | 恒星主点光源（物理）`（`AOrbitalSolarPointLight : APointLight`）提供。主点光使用平方反比衰减与坎德拉单位，色温 5778 K。关卡没有定向光。`Orbital_CosmicAmbient` SkyLight 与 `Orbital_PostProcess` 也保存在关卡中，自动曝光范围保持 `2.0..4.0 EV100`。调节 Oasis 亮面时使用筒内的 Sunlit Gain，避免改变行星与太空的曝光。

在编辑器视口选择 **Lit**（`Alt+4`）。主点光启用 **Cast Shadows** 和 **Cast Dynamic Shadows**，使用虚拟阴影贴图。可见光球半径为 225000 cm，主点光的有效发光半径 **Source Radius** 为 60000 cm，在赤砾星轨道上约为 4.3° 的角半径。分开调节两者能保留巨大的日轮，同时让建筑落影更清楚。Oasis 窗口遮罩仍采用可见光球半径。只迁移主点光半径时可以给 `optimize_orbital_lighting.py` 加 `-SolarSourceOnly`。

运行 `Scripts/Orbital/solar_shadow_bench.ps1` 可在独立游戏进程复测，建议先让其他高 GPU 负载工作停止。脚本用 1920×1080、100% 渲染比例、关闭垂直同步的离屏渲染。模拟每步 1/60 秒，帧耗按实际经过的时间计算。相机挂在教堂上，随星球运动，依次在模拟第 0 和 430 秒重放。每种设置正反序各跑一次，每段预热 48 帧、记录 96 帧。GPUTime 由 UE CSV Profiler 提供，每段首尾各去掉 3 帧以隔离流水线延迟。

汇总表位于 `Saved/Profiling/SolarShadowBench.csv`。同一时段对照 `old_sun_off/on` 或 `new_sun_off/on` 可分离恒星阴影开销。对照 `new_sun_long_lamps` 与 `new_sun_on` 可分离门廊和祭台灯的距离优化。Y8 是计时结束后四个局部 8×8 采样区的显示亮度，范围为 0–255。地面探针按默认北极摆放选点，移动教堂后遮挡关系会改变。结果只代表这两个镜头。

`FOrbitalBuilder::BuildSky()` 绑定关卡保存的恒星和天空光。为消除大尺度公转与自转下 `SolarKey` 六面点光 VSM 立方体阴影贴图（赤砾星约 `1 m/纹素`、圣匣约 `5.4 m/纹素`）产生的锯齿与飞船光影闪烁，`AOrbitalStageActor` 在运行时创建仅作用于光照通道 0、跟随视点对齐太阳方向的 `LocalSolarSun`（`UDirectionalLightComponent`）与 `TG_PostUpdateWork` 同步组件，利用方向光相机居中 VSM Clipmap 提供厘米级近景阴影；`M_OasisSunWindows` 通过 `LocalCenter / LocalRadius / LocalMode` 在 `2.2 km` 内外与 `SolarKey` 互补切分，靠近 Oasis 时筒内直射光仍交给投影聚光灯 `CanopySun`，三者通过互补光函数避免重复照明或能量叠加，关卡仍保持 0 个 `ADirectionalLight` Actor 且 `SolarKey` 全局阴影保持开启。五段轴灯负责背光区的树影。

### 调节 Oasis 内部光照

在 `Lvl_Cosmos` 大纲选择 **Oasis | 奥尼尔生态筒**，在 Actor 细节面板的 **Oasis → Lighting** 调节。进 PIE 后看实际窗光分布，停玩后在编辑世界设置并保存常用值。

| 调节项 | 默认 | 范围与作用 |
| --- | --- | --- |
| Axial Strip Brightness | 0.5 | 倍率。0 关闭五段光源与桁架灯带自发光，1 为每段 30,000 cd。不要直接改子组件强度，重载会按总控同步。 |
| Window Transmission | 0.52 | 0 到 1，调节玻璃透光率。设为 0 时，窗光及雾中的暖色分量都关闭。 |
| Sunlit Gain | 1.65 | 1 到 3，只增强窗光较强的区域。设为 1 恢复原曲线，最高亮度受无遮蔽的恒星光限制。 |
| Interior Haze | 1 | 0 到 3，控制随筒体移动的局部薄雾。设为 0 可以关闭全部 18 个雾体，单独看直射光。 |

表中为类默认值，关卡实例可以覆盖。树木和建筑投影由虚拟阴影贴图计算。筒壳和桁架共用一个网格，窗洞和中轴仍按几何公式近似遮挡。`Interior Haze` 控制原有 18 个局部雾体。

### 调节林间空气感

选中生态筒下的 **Oasis | 林间空气透视**，展开 **Oasis → Atmosphere**。`Enabled` 单独开关空气透视。`Density` 默认为 1.45，想让 50 到 200 米范围的树林更朦胧就增加它。`Start Distance Meters` 默认为 14 米，控制近景清晰范围。`Max Opacity` 默认 0.42，限制对面筒壁雾量。`Mist Color` 控制雾色。保持 Actor 在筒心，摄像机与着色点都在筒内才生效。该效果和球形局部雾独立，两者都设为 0 可以检查无雾画面。

在 Oasis 下选 MeadowStreamer 组件，可在开始游戏前调整草花半径。细草默认到 54 米，近景与中景在 68 到 96 米交接，中景与远景在 155 到 205 米交接。观察者在筒内（与 HUD 筒内判定相同的 `|LocalX| ≤ 1090 m` 且 `Radial ≤ 460 m`，包括零重力轴心）时，远景草花覆盖整个生态筒，不再在固定半径淡出：`OasisFar*` 的实例裁剪距离为 `10000–12000 m`，超过筒内约 `1.98 km` 的最远视线，因此从筒内任意一处看草花都不会被裁剪。离开筒体后所有草花实例清零，再入筒时重新铺设。修改时让相邻层有重叠，避免花草之间露出空圈。

## 第四轨道的子午环站

子午环站（`Orbital_Meridian`）的大小两个轮式舱段由 [`model_meridian.py`](../../Scripts/Orbital/model_meridian.py) 生成，[`import_meridian.py`](../../Scripts/Orbital/import_meridian.py) 导入更新 `/Game/Orbital/Meridian/SM_Meridian`：

- **四相周期围护与规律开口**：轮式舱段围护按「除了桁架全透明 → 左右透明、上下不透明 → 全不透明 → 上下透明、左右不透明 → 全透明」四相周期循环排布，并保留连续四角空间桁架与平齐地板；每个轮式舱段在上下左右四向各开 3 处出入口（每轮共 12 处，呈 3 重旋转对称）。
- **三条对称径向滑索**：[`UOrbitalPillarLinks::CreateForMeridian`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp) 在大小轮之间架设 3 条对称径向 `NS_Zipline` 穿梭滑索（位于 `60° / 180° / 300°`，与 `0° / 120° / 240°` 的三条桁架臂各成 `60°` 夹角错开）。编辑视口通过 `AOrbitalHabitat` 上的瞬态组件 `MeridianZiplinePreview`（`bIsEditorOnly = true`）与运行时共用同一套几何和材质预览；运行时按 `F` 可在大小轮间双向滑行，瞄准射线自动穿透透明玻璃，抵达端站自动带切向滑行速度离索。
- **重建与验证**：重新导入已有材质的资产时可加 `-MeridianReusePalette` 避免重建 `M_Meridian`，加 `-MeridianVerify` 执行只读校验；`& ./Scripts/Orbital/orbital_smoke.ps1` 会检查 `Meridian PASS`、`Meridian ziplines PASS` 和 `Meridian ziplines two-way ride PASS`。

## 第五轨道的圣匣

`Lvl_Cosmos` 中已摆放持久化的 `AOrbitalReliquaryActor`（编辑器内通过瞬态组件预览外壳、泊位、门禁与滑索，运行时由 [`FOrbitalBuilder::BuildReliquary`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalReliquary.cpp) 接管并销毁预览）生成边长 800 m 的立方体。第五轨道半长轴 44.5 km，周期 6600 s，姿态固定，无轴向自转。轨道参数见 [OrbitalStation.cpp](../../Source/EbbingRainbow/Orbital/Structures/OrbitalStation.cpp)。外壳、泊位、门、定向重力和室内各段共享一个运动根。局部 −X 面留出 88 m 方形开口，向内 35 m 后进入人工重力区。星图用双层方框表示圣匣。

[`FSanctumStructure`](../../Source/EbbingRainbow/Sanctum/Architecture/SanctumStructure.cpp) 负责房间与走廊。圣匣只在施工副本的降临室西墙增加外部端口，原图仍按同一套楼层规则验证。室内实例使用局部坐标、独立照明通道和可移动碰撞。全局雾只在 `Lvl_Sanctum` 场景测试关卡生成，圣匣不依赖它。

[`ASanctumEncounter`](../../Source/EbbingRainbow/Sanctum/Encounter/SanctumEncounter.cpp) 承载圣匣与 `Lvl_Sanctum` 场景测试关卡共用的钥匙、浮印、共鸣环、印记、门锁、塔楼藏品、银树、房间守卫，以及浮印和悬浮巨石/卫星体等全部房间视觉构件。圣匣把分段构建得到的巨石记录收拢后交给同一个 `ASanctumEncounter` 生成，因此两个入口不各自维护一份陈设清单。圣匣的实例挂在公转根下，以降临室为原点。步行越过泊位内门后，交互、地图、血条和奖励池切换到圣殿。太空无人机仍由轨道 GameMode 管理，生命与藏品构筑共享，圣匣内的压力、击杀和局部胜利单独计算。终试炼完成后目前没有额外事件，也不会触发关卡跳转；两条入口都保持场景可活动。

圣匣外壳、泊位以及内部陈设都随公转根平移。`FSanctumBuilder` 在轨道模式下逐槽换用 `/Game/Orbital/Materials/M_Orbital*` 和 `/Game/Orbital/Foliage/MI_Orbital*` 的局部投影副本，覆盖 `M_TemplePrecast`、`M_TempleInlay`、`M_TempleBark`、`M_TempleSilver`、`M_TemplePearl`、`M_TempleOrbit`、`M_TempleSpectrum`、`M_SanctumAshlar`、`M_Voxel_Glow` 以及原版植被风场；`ASanctumEncounter` 的门、核心、钥匙、藏品和悬浮巨石也使用同一套轨道材质。`Lvl_Sanctum` 场景测试关卡仍保留原材质。否则约 42 m/s 的公转会令世界坐标投射纹理逐帧滑动。新增共享圣殿或植被材质若含 `WorldPosition`，需在 [`build_orbital_material.py`](../../Scripts/Orbital/build_orbital_material.py) 增加局部化副本并接入替换表；轨道烟测会检查圣匣根节点下不再出现这些原始材质。

距立方体中心 2.5 km 内开始逐帧创建，每帧一个房间，最后一帧建连接走廊。内门在全层就绪后开放。泊位和走廊保持可通行，房间碰撞以各自中心为原点，在局部各轴距离都小于等于 96 m 时启用，任一轴超过 115 m 时释放。守卫在 74 m 内首次生成或唤醒，超过 90 m 时停止模拟。离开 3.1 km 后关门，每帧回收一段建筑。保留本局布局与遭遇状态，折返可继续。可在 Insights 中查看 `Orbital_StreamReliquary`。单帧构建时间仍取决于房型和首次资产加载，需在渲染环境测量。

圣匣姿态固定，弹丸跟随公转根平移，步枪只叠加一次公转位移。弹丸回池时解除挂接。打开三选一只清理当前战斗区域的弹丸。玩家离开时收回室内弹丸、暂停试炼，远处未拾取的掉落停止物理模拟并随圣匣移动。

轨道圣匣的试炼奖励方块保留地面和墙体碰撞，忽略 Pawn 碰撞，避免折返时角色胶囊把公转速度传给方块。按 F 拾取仍检查所在战斗区域、距离和视线。`Lvl_Sanctum` 的静止试炼房间保留原有碰撞规则。烟测的 `Reliquary loot landing PASS` 记录折返后玩家与方块的水平距离。

### 圣匣能量柱与跨面滑索

在 `Lvl_Cosmos` 的世界大纲中，圣匣 Actor 下的 `能量柱` 文件夹内摆放着 24 根可手动编辑的持久化 [`AOrbitalReliquaryPillar`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalReliquary.h) Actor（六个面每面 4 根，`Reliquary | 能量柱 正面(-X) 01..04` 至 `底面(-Z) 01..04`）。能量柱复用生态筒 `BuildPillarVisuals` 造型与局部空间材质（`M_OrbitalPrecast` / `M_OrbitalAshlar` / `M_OrbitalInlay` / `M_OrbitalGlow`），底部带有延伸至 `37600 cm` 岩基的深玄武岩基座，避免在凹陷浮雕处悬空。

- **编辑器手动微调与自动正交吸附**：直接拖动任意能量柱时，`bAutoSnapOrthogonal`（「移动时自动吸附正交」，默认开启）会自动识别最近的立方体表面（`0:-X, 1:+X, 2:+Y, 3:-Y, 4:+Z, 5:-Z`），将本地 `+Z` 对齐外法线、本地 `+X/+Y` 正交吸附至最近的 90° 立方体轴向，并在松手时吸附回表面 `±39800 cm`；细节面板提供 **SnapToReliquaryFace** 一键吸附按钮，移动时自动刷新 `AOrbitalReliquaryActor` 上的瞬态激光滑索预览。选中圣匣 Actor 还可展开 **Orbital → Reliquary → Zipline → Zipline | 黑白故障光束**（`ZiplineVisuals`）实时调节光束样式。
- **滑索网络拓扑（46 条激光边）**：[`UOrbitalPillarLinks::CreateForReliquary`](../../Source/EbbingRainbow/Orbital/Structures/OrbitalPillarLinks.cpp)（`EOrbitalZiplineMode::ReliquaryCube`，共用 `/Game/Orbital/VFX/NS_Zipline`）维护 24 条垂直光束（沿面外法线射出，端点高 `76 m`、中部错落为 `60 m / 66 m`）、18 条面内两两连线（每面 4 柱按 Kruskal 最小生成树连接 3 条），以及 **4 条跨棱连线**，将四个非正反面首尾相连成闭环：**`+Z (顶面) → +Y (右侧) → -Z (底面) → -Y (左侧) → +Z`**（越过 90° 棱边净空约 `28 m`，位于 `160 m` 满重力高度带内）。正反面（`-X` 正面 / `+X` 背面）暂保持不与其他面相连。
- **立方体表面乘坐与平滑跨棱**：仅在圣匣外部（`|local| ≤ 96000 cm` 且不在核心内）可按 `F` 瞄准搭乘；[`AOrbitalCharacter`](../../Source/EbbingRainbow/Orbital/Player/OrbitalCharacter.cpp) 在 `ReliquaryCube` 模式下使用连续立方体外法线 `(P - Clamp(P, -H, +H)).GetSafeNormal()` 计算悬挂偏移与视角上方向，确保各面及跨越 90° 棱边滑行时视角与重力平滑过渡。
- **烘焙与验证**：[`place_reliquary_pillars.py`](../../Scripts/Orbital/place_reliquary_pillars.py) 用于将 24 根能量柱烘焙进 `Lvl_Cosmos.umap`（加 `-ReliquaryPillarsVerify` 只读校验，加 `-ReliquaryPillarsRelocate` 恢复默认正交坐标并保存）。运行 `& ./Scripts/Orbital/orbital_smoke.ps1 -ReliquaryOnly` 会校验 `Reliquary ziplines PASS`（24 根正交烘焙柱、46 条边与 Niagara 数组、正反面 0 跨面连线及 `+Z→+Y` 实乘跨棱）以及 `Reliquary materials PASS`。

### 单独刷新箱庭

在 PIE 或开发版中，退到泊位内门外至少 10 m，或离开圣匣。在控制台输入 `Orbital.ReliquarySeed 10`，数字可换成与当前布局不同的正整数。内门先关闭，旧结构逐段回收，完成新布局后重新开门。若从远处刷新，下次靠近时才生成建筑。更换种子会重置守卫、门锁、试炼和未拾取的室内掉落。已选强化、外壳、泊位、飞船、天体时钟及信标进度不变。

运行时接口为 `AOrbitalStageActor::RequestReliquaryLayout(Seed)`。返回 true 表示已接收请求，`GetReliquary().IsReady()` 表示可以通行。玩家在室内、已有待处理请求或种子无效时拒绝操作。当前未绑定睡眠和死亡事件，普通离开与返回不会更换种子。

## 扩大轨道

轨道长度使用厘米，时间使用游戏秒。编辑关卡中行星、生态筒或子午环站轨道组件的半长轴和周期。半长轴与周期按同一倍率放大时，公转线速度保持原量级，跨星飞行时间增加。只放大半长轴会同比增大线速度，需另行评估推进、制动和弹速上限。子午环站固定为径向姿态：桁架长端始终对准恒星，仅绕桁架轴自转，轨道组件中的俯仰/偏航偏移不再改变朝向。

地图保存的前四条轨道以原版半长轴和周期的 5 倍运行，半长轴依次为 8.00 / 15.50 / 23.25 / 34.25 km，周期依次为 800 / 1700 / 2800 / 4500 s。阑宿五（Languen V）光球直径为 4.5 km，日冕外半径为 6 km，热区与引力区半径分别为 3 / 4.5 km。星空球半径为 100 km，随视点移动；主点光强按平方反比补偿至 2.25×10⁹ cd，保持原有曝光标定。

通过 `Scripts/Orbital/build_orbital_solar_system.py` 加 `-OrbitalResizeOnly` 可直接更新现有地图的天体轨道、出生点、恒星与光照，加 `-OrbitalResizeVerifyOnly` 可回读校验。

关卡按轨道远点与捕获范围向下扩展 KillZ，保留世界边界检查。

## 为天体增加内容

| 内容 | 接入方式 | 生命周期 |
|---|---|---|
| 主要轮廓、行走面、任务目标、引力体 | [`FOrbitalBuilder`](../../Source/EbbingRainbow/Orbital/World/OrbitalBuilder.cpp)挂在对应 `AOrbitalOrbitPivot` 下 | 常驻，参与远程射击与碰撞 |
| 大量同类刚性几何 | 以 [`UOrbitalLocalISM`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalLocalISM.h) 组织局部实例批次 | 实例增删改时更新局部包围盒，随公转只变换整个批次的包围盒 |
| 可重复生成的近景灯具、机械装饰等 | [`UOrbitalDetailSource` / `UOrbitalDetailGrid`](../../Source/EbbingRainbow/Orbital/Framework/OrbitalDetailGrid.h)，或 `RegisterDetail` | 按玩家附近的局部网格生成和销毁 |
| 有血量、拾取状态或任务进度的对象 | 独立维护持久状态，现有核心与无人机继续走战斗系统 | 禁止将唯一状态只保存在可卸载 Actor 上 |

在关卡内选中对应的行星、Oasis 或 Meridian 主体，添加 **Orbital Detail Source** 组件，在 Placements 中填写 ActorClass 和 LocalTransform。位置、朝向与缩放以运行时公转根为基准，主体网格的额外缩放需计入放置坐标。使用有可移动根组件、可反复创建和销毁的 Actor。Tint 供内置灯具使用。现有关卡无需重存，程序生成灯具的接入示例在 `FOrbitalBuilder::Lamp`。

网格边长 200 m，进入一个新格时只查询周围 3×3×3 个格，已加载对象在外面再保留一格。公转不会触发放置记录重建。所有天体共享每帧 24 次生成和销毁操作，轮换起始天体，单格分多帧处理。这个预算控制对象数量，复杂蓝图的构造时间仍应单测。远处保留放置记录和类引用，网格控制 Actor 实例生命周期，类资产仍驻留内存。当前视点取单人玩家 Pawn。

## 验证

从工程根目录执行以下命令。测试使用 NullRHI，不能据此推断实机 GPU 帧率。

```powershell
& ./Scripts/Orbital/orbital_smoke.ps1
& ./Scripts/Orbital/orbital_smoke.ps1 -FrontEndTest
& ./Scripts/Orbital/orbital_smoke.ps1 -ScaleTest
& ./Scripts/Orbital/orbital_smoke.ps1 -Fps 30 -Profile
& ./Scripts/Orbital/orbital_smoke.ps1 -Fps 144 -Profile
```

`-FrontEndTest` 以正常开局（不跳过 Cosmos 标题前端）验证开局显示复用 Hall 的 `WBP_HallHUD`、不出现加载屏、`继续游戏` 与 `开始新游戏` 都进入玩家 HUD，退出前端后按键 W 能真实推动角色且移动/视角 ignore 计数为空，`设置` 打开空设置界面、`Esc` 先关设置再恢复，以及 `Esc` 暂停 / 恢复。常规烟测末尾同样检查 `Esc` 暂停前端与恢复。`-ScaleTest` 只在本次非 Shipping 进程内将五条轨道的半长轴、周期和主点光衰减半径同步放大 100 倍，保持轨道巡航速度和光源坎德拉值不变。它还在独立根节点上注册 10012 条放置，检查每步最多 5 次操作、边界保留、远距离变换、卸载中折返和全部回收。常规烟测检查解析点速度与中心差分的一致性，以及圣匣入口净空、走廊、双向步行和卸载。两种模式都会检查以下日志。

- `Reliquary combat PASS` 覆盖守卫、钥匙、弹丸命中浮印、印记开门、三选一与局部胜利，同时检查太空无人机、压力、信标和弹丸隔离。
- `Reliquary revisit PASS` 覆盖中途离开、掉落休眠与折返拾取，以及通关后更换种子时保留角色强化和信标进度。

`Lvl_Sanctum` 是圣匣的场景测试关卡：它从原点直接启动同一个 `ASanctumEncounter`，与 `Lvl_Woodland` 一样可单独打开测试对应场景，不属于核心关卡流程。`Scripts/Sanctum/sanctum_smoke.ps1` 用于验证这条直启路径上的规划、视觉构件、碰撞与交互；终门试炼完成后不会进入关卡胜利或跳图流程。

性能采集文件路径见对应日志的 `Writing CSV to file`。在 Insights 中可分别观察 `Orbital_EvaluateBodies`、`Orbital_MoveHierarchy`、`Orbital_StreamDetails`、`Orbital_StreamMeadow`。

[扩容烟测](../../Source/EbbingRainbow/Orbital/Tests/OrbitalSmoke.cpp)已在约 3530.5 km 的系统范围内通过随动、飞行、着陆和射击检查。独立网格测试注册 10,012 条放置记录，验证附近 12 个 Actor 分批生成、折返时恢复与远离后全部回收。`-Profile` 采集前 18 秒 CSV，`-Fps` 指定固定模拟步长。

## 已知待办

- **Oasis 近景树叶风动实机精调**。`MI_OrbitalTreeLeaves`、`MI_OrbitalBushLeaves` 与 `/Game/Orbital/Foliage/Megaplant/MI_Orbital_*_Foliage` 已全部切换至站体局部坐标 `LocalPosition(Primitive, ExcludeOffsets)` 与局部 `UV0` 驱动轻微树冠风动（经 `Local -> World` 变换随筒体刚性旋转，并在 `22–26 m` 平滑衰减至 0；组件在 `26 m`（冷杉/灌木/虎杖）或 `30 m`（Megaplant 乔木）关闭 WPO）；后续仅需按实机观感微调风幅与频率。草花保留自己的局部风。
