# 第三关大尺度运行与内容接入

## 坐标系与每帧更新

**星系坐标描述天体在哪里，天体局部坐标描述物件在地表或舱内的哪里。** 例如，Oasis 停机坪只需记录相对生态筒的位置。空间站绕恒星运行时，停机坪、舱壁和引力区共用运动根节点 `AOrbitalOrbitPivot`。玩家按 `B` 召回时，系统用当前根节点位姿计算出生点。因此扩大轨道间距不会改变地表建筑的相对位置或近景加载网格。

1. **求解所有天体的运动。** [`AOrbitalStageActor`](../Source/EbbingRainbow/Orbital/OrbitalSceneBuilder.cpp) 在物理模拟前推进双精度时钟；[`FOrbitalKeplerOrbit`](../Source/EbbingRainbow/Orbital/OrbitalSolarSystem.cpp) 根据同一时刻的轨道参数解析求出位置、姿态、线速度和角速度。顺行空间站的角速度包含轨道切线转向和轴向自转。全部状态写入 `FOrbitalBodyRuntime` 后才移动各天体根节点，角色、射弹与锁定系统读取同一时刻的数据。
2. **确定角色由谁携带。** [`AOrbitalCharacter`](../Source/EbbingRainbow/Orbital/OrbitalCharacter.cpp) 先按上一参考系随动，再由[引力子系统](../Source/EbbingRainbow/Orbital/OrbitalGravitySubsystem.cpp)一次采样选出主引力场。进入天体引力区时角色随天体平移和旋转；离开引力区但仍在捕获范围内时只跟随平移。当前天体有 45 m 额外退出余量，太阳与独立场没有公转宿主。
3. **切换参考系时保持世界速度连续。** 参考系在角色位置的速度等于天体质心速度加 `ω × r`，仅共转时计入旋转项。按 `新相对速度 = 旧相对速度 + 旧参考系点速度 − 新参考系点速度` 换算。[移动组件](../Source/EbbingRainbow/Orbital/OrbitalMovementComponent.cpp)在手动随动时抑制引擎重复施加基座运动，避免跳跃时再次叠加公转速度。移动后的角色速度保存在当前参考系中。

## 编辑器持久化光照

`Lvl_Orbital` 的自然光由 Editor Actor 提供：`Sol | 太阳恒星`（`AOrbitalSunActor`）及其子 Actor `Sol | 恒星主点光源（物理）`（`AOrbitalSolarPointLight : APointLight`）。主点光使用平方反比衰减与坎德拉单位，`5778 K` 色温，`SourceRadius` 与太阳光球半径一致，是唯一主导光源；关卡中没有 `DirectionalLight`。`Orbital_CosmicAmbient` SkyLight 与 `Orbital_PostProcess` 也是 Editor Actor，自动曝光范围保持 `1.6..5.0 EV100`：太空黑底占比高，曝光下限不能过低，否则测光会把受光面推到过曝并抹平明暗交界。

在编辑器视口确认左上角渲染模式为 **Lit**（`Alt+3` 可在 Unlit 与 Lit 间切换）；Unlit 模式会直接显示 BaseColor / Emissive，任何光照优化都不会产生明暗面。主点光的 `SourceRadius = 42000 cm` 会产生真实的太阳半影包裹（Caldera 约 ±15°）；`CastShadows` 为性能默认关闭，可在点光 Actor 的 Details 中打开做全局六面 VSM 阴影，但成本很高。

`FOrbitalBuilder::BuildSky()` 只绑定这些已保存的 Actor，不再在 PIE 中创建灯光、SkyLight 或 PostProcessVolume；缺失时只报错。Oasis 的 5 盏 `AxialLight`、任务核心辉光与流式局部灯也都使用坎德拉平方反比参数。修改光照请运行 `Scripts/Orbital/optimize_orbital_lighting.py`（加 `-OrbitalLightingVerifyOnly` 只读校验），不要回到运行时生成模式。

## 扩大轨道

轨道长度使用厘米，时间使用游戏秒。编辑关卡中行星、生态筒或 Meridian 轨道组件的半长轴和周期。半长轴与周期按同一倍率放大时，公转线速度保持原量级，跨星飞行时间增加。只放大半长轴会同比增大线速度，需另行评估推进、制动和弹速上限。

关卡按轨道远点与捕获范围向下扩展 KillZ，保留世界边界检查。

## 为天体增加内容

| 内容 | 接入方式 | 生命周期 |
|---|---|---|
| 主要轮廓、行走面、任务目标、引力体 | [`FOrbitalBuilder`](../Source/EbbingRainbow/Orbital/OrbitalBuilder.cpp)挂在对应 `AOrbitalOrbitPivot` 下 | 常驻，参与远程射击与碰撞 |
| 大量同类刚性几何 | 以 [`UOrbitalLocalISM`](../Source/EbbingRainbow/Orbital/OrbitalLocalISM.h) 组织局部实例批次 | 实例增删改时更新局部包围盒，随公转只变换整个批次的包围盒 |
| 可重复生成的近景灯具、机械装饰等 | [`UOrbitalDetailSource` / `UOrbitalDetailGrid`](../Source/EbbingRainbow/Orbital/OrbitalDetailGrid.h)，或 `RegisterDetail` | 按玩家附近的局部网格生成和销毁 |
| 有血量、拾取状态或任务进度的对象 | 独立维护持久状态，现有核心与无人机继续走战斗系统 | 禁止将唯一状态只保存在可卸载 Actor 上 |

在关卡内选中对应的行星、Oasis 或 Meridian 主体，添加 **Orbital Detail Source** 组件，在 Placements 中填写 ActorClass 和 LocalTransform。位置、朝向与缩放以运行时公转根为基准，主体网格的额外缩放需计入放置坐标。使用有可移动根组件、可反复创建和销毁的 Actor。Tint 供内置灯具使用。现有关卡无需重存，程序生成灯具的接入示例在 `FOrbitalBuilder::Lamp`。

网格边长 200 m，进入一个新格时只查询周围 3×3×3 个格，已加载对象在外面再保留一格。公转不会触发放置记录重建。所有天体共享每帧 24 次生成和销毁操作，轮换起始天体，单格分多帧处理。这个预算控制对象数量，复杂蓝图的构造时间仍应单测。远处保留放置记录和类引用，网格控制 Actor 实例生命周期，类资产仍驻留内存。当前视点取单人玩家 Pawn。

## 验证

从工程根目录执行以下命令。测试使用 NullRHI，不能据此推断实机 GPU 帧率。

```powershell
& ./Scripts/Orbital/orbital_smoke.ps1
& ./Scripts/Orbital/orbital_smoke.ps1 -ScaleTest
& ./Scripts/Orbital/orbital_smoke.ps1 -Fps 30 -Profile
& ./Scripts/Orbital/orbital_smoke.ps1 -Fps 144 -Profile
```

`-ScaleTest` 只对本次非 Shipping 进程放大四条轨道的半长轴和周期。它还在独立根节点上注册 10012 条放置，检查每步最多 5 次操作、边界保留、远距离变换、卸载中折返和全部回收。常规烟测检查解析点速度与中心差分的一致性。性能采集文件路径见对应日志的 `Writing CSV to file`。在 Insights 中可分别观察 `Orbital_EvaluateBodies`、`Orbital_MoveHierarchy`、`Orbital_StreamDetails`、`Orbital_StreamMeadow`。

[扩容烟测](../Source/EbbingRainbow/Orbital/Tests/OrbitalSmoke.cpp)已在约 708 km 的系统范围内通过随动、飞行、着陆和射击检查。独立网格测试注册 10,012 条放置记录，验证附近 12 个 Actor 分批生成、折返时恢复与远离后全部回收。`-Profile` 采集前 18 秒 CSV，`-Fps` 指定固定模拟步长。

## 已知待办

- **Oasis 植被局部风场的可见摆动仍需实机复核。** `/Game/Orbital/Foliage/`（由 [`build_orbital_foliage_wind.py`](../Scripts/Orbital/build_orbital_foliage_wind.py) 生成，运行时代码在 [`OrbitalHabitat.cpp`](../Source/EbbingRainbow/Orbital/OrbitalHabitat.cpp)）已把 `SimpleGrassWind` 的风场采样从世界坐标换成 `LocalPosition(Primitive)`，消除公转导致的世界坐标风场抖动。轨道专用实例当前调量为：`MI_OrbitalTreeLeaves` / `MI_OrbitalGroundCover` 的 `WindWeight (S) = 0.4`、`Leaf Wind Speed = 0.8`；`MI_OrbitalBushLeaves` 为 `0.35 / 0.75`；`MI_OrbitalGrass` 的 `MW_WindIntensity = 0.7`、`MW_WindSpeed = 1.2`。其它关卡原版材质未改。如需继续调强弱或快慢，修改生成脚本中的 `set_scalar(...)`，并按[重建与验证流程](Orbital_Redesign.md#4-重建与验证命令)回读验证。
