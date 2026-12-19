# 第三关大尺度运行与内容接入

## 坐标系与每帧更新

**星系坐标描述天体在哪里，天体局部坐标描述物件在地表或舱内的哪里。** 例如，Oasis 停机坪只需记录相对生态筒的位置。空间站绕恒星运行时，停机坪、舱壁和引力区共用运动根节点 `AOrbitalOrbitPivot`。玩家按 `B` 召回时，系统用当前根节点位姿计算出生点。因此扩大轨道间距不会改变地表建筑的相对位置或近景加载网格。

1. **求解所有天体的运动。** [`AOrbitalStageActor`](../Source/EbbingRainbow/Orbital/OrbitalSceneBuilder.cpp) 在物理模拟前推进双精度时钟；[`FOrbitalKeplerOrbit`](../Source/EbbingRainbow/Orbital/OrbitalSolarSystem.cpp) 根据同一时刻的轨道参数解析求出位置、姿态、线速度和角速度。顺行空间站的角速度包含轨道切线转向和轴向自转。全部状态写入 `FOrbitalBodyRuntime` 后才移动各天体根节点，角色、射弹与锁定系统读取同一时刻的数据。
2. **确定角色由谁携带。** [`AOrbitalCharacter`](../Source/EbbingRainbow/Orbital/OrbitalCharacter.cpp) 先按上一参考系随动，再由[引力子系统](../Source/EbbingRainbow/Orbital/OrbitalGravitySubsystem.cpp)一次采样选出主引力场。进入天体引力区时角色随天体平移和旋转；离开引力区但仍在捕获范围内时只跟随平移。当前天体有 45 m 额外退出余量，太阳与独立场没有公转宿主。
3. **切换参考系时保持世界速度连续。** 参考系在角色位置的速度等于天体质心速度加 `ω × r`，仅共转时计入旋转项。按 `新相对速度 = 旧相对速度 + 旧参考系点速度 − 新参考系点速度` 换算。[移动组件](../Source/EbbingRainbow/Orbital/OrbitalMovementComponent.cpp)在手动随动时抑制引擎重复施加基座运动，避免跳跃时再次叠加公转速度。移动后的角色速度保存在当前参考系中。

## 编辑器持久化光照

`Lvl_Orbital` 的自然光由 Editor Actor 提供：`Sol | 太阳恒星`（`AOrbitalSunActor`）及其子 Actor `Sol | 恒星主点光源（物理）`（`AOrbitalSolarPointLight : APointLight`）。主点光使用平方反比衰减与坎德拉单位，`5778 K` 色温，`SourceRadius` 与太阳光球半径一致，是唯一主导光源；关卡中没有 `DirectionalLight`。`Orbital_CosmicAmbient` SkyLight 与 `Orbital_PostProcess` 也是 Editor Actor，自动曝光范围保持 `2.0..4.0 EV100`。调节 Oasis 亮面时使用筒内的 Sunlit Gain，避免改变行星与太空的曝光。

在编辑器视口确认左上角渲染模式为 **Lit**（`Alt+3` 可在 Unlit 与 Lit 间切换）；Unlit 模式会直接显示 BaseColor / Emissive，任何光照优化都不会产生明暗面。主点光的 `SourceRadius = 225000 cm` 会产生真实的太阳半影包裹（Caldera 约 ±16°）；`CastShadows` 为性能默认关闭，可在点光 Actor 的 Details 中打开做全局六面 VSM 阴影，但成本很高。

`FOrbitalBuilder::BuildSky()` 绑定关卡保存的恒星和天空光。靠近 Oasis 时，`AOrbitalStageActor` 将筒内直射光交给始终指向生态筒的投影聚光灯。它与恒星同位置，两个互补的光函数避免重复照明。五段轴灯负责背光区的树影。

### 调节 Oasis 内部光照

在 `Lvl_Orbital` 大纲选择 **Oasis | 奥尼尔生态筒**，在 Actor 细节面板的 **Oasis → Lighting** 调节。进 PIE 后看实际窗光分布，停玩后在编辑世界设置并保存常用值。

| 调节项 | 默认 | 范围与作用 |
| --- | --- | --- |
| Axial Strip Brightness | 0.5 | 倍率。0 关闭五段光源与桁架灯带自发光，1 为每段 30,000 cd。不要直接改子组件强度，重载会按总控同步。 |
| Window Transmission | 0.52 | 0 到 1，调节玻璃透光率。设为 0 时，窗光及雾中的暖色分量都关闭。 |
| Sunlit Gain | 1.65 | 1 到 3，只增强窗光较强的区域。设为 1 恢复原曲线，最高亮度受无遮蔽的恒星光限制。 |
| Interior Haze | 1 | 0 到 3，控制随筒体移动的局部薄雾。设为 0 可以关闭全部 18 个雾体，单独看直射光。 |

表中为类默认值，关卡实例可以覆盖。树木和建筑投影由虚拟阴影贴图计算。筒壳和桁架共用一个网格，窗洞和中轴仍按几何公式近似遮挡。`Interior Haze` 控制原有 18 个局部雾体。

### 调节林间空气感

选中生态筒下的 **Oasis | 林间空气透视**，展开 **Oasis → Atmosphere**。`Enabled` 单独开关空气透视。`Density` 默认为 1.45，想让 50 到 200 米范围的树林更朦胧就增加它。`Start Distance Meters` 默认为 14 米，控制近景清晰范围。`Max Opacity` 默认 0.42，限制对面筒壁雾量。`Mist Color` 控制雾色。保持 Actor 在筒心，摄像机与着色点都在筒内才生效。该效果和球形局部雾独立，两者都设为 0 可以检查无雾画面。

在 Oasis 下选 MeadowStreamer 组件，可在开始游戏前调整草花半径。细草默认到 54 米，近景与中景在 68 到 96 米交接，中景与远景在 155 到 205 米交接。远景在 288 到 400 米淡出，地表材质保留连续花带。修改时让相邻层有重叠，避免花草之间露出空圈。

## 第五轨道的圣匣

[`FOrbitalBuilder::BuildReliquary`](../Source/EbbingRainbow/Orbital/OrbitalReliquary.cpp) 在游戏运行时创建边长 800 m 的立方体，编辑器未运行时看不到它。第五轨道半长轴 44.5 km，周期 6600 s，姿态固定，无轴向自转。轨道参数见 [OrbitalStation.cpp](../Source/EbbingRainbow/Orbital/OrbitalStation.cpp)。外壳、泊位、门、定向重力和室内各段共享一个运动根。局部 −X 面留出 88 m 方形开口，向内 35 m 后进入人工重力区。星图用双层方框表示圣匣。

[`FSanctumStructure`](../Source/EbbingRainbow/Sanctum/Architecture/SanctumStructure.cpp) 仅负责房间与走廊，第一关按原顺序一次构建，保留全局雾与战斗流程。圣匣只在施工副本的降临室西墙增加外部端口，原图仍能按第一关规则验证。室内实例使用局部坐标、独立照明通道和可移动碰撞，无全局雾、战斗对象或额外信标。原有战役结算条件不变。

距立方体中心 2.5 km 内开始逐帧创建，每帧一个房间，最后一帧建连接走廊。内门在全层就绪后开放。泊位和走廊保持可通行，房间碰撞以各自中心为原点，在局部各轴距离都小于等于 96 m 时启用，任一轴超过 115 m 时释放。远房间仍能看见，后续接入远程战斗时需把射线与弹丸纳入加载范围。离开 3.1 km 后关门，每帧回收一段。保留本局布局，折返可继续构建。在 Insights 中查看 `Orbital_StreamReliquary`。单帧构建时间仍取决于房型和首次资产加载，需在渲染环境测量。

## 扩大轨道

轨道长度使用厘米，时间使用游戏秒。编辑关卡中行星、生态筒或 Meridian 轨道组件的半长轴和周期。半长轴与周期按同一倍率放大时，公转线速度保持原量级，跨星飞行时间增加。只放大半长轴会同比增大线速度，需另行评估推进、制动和弹速上限。

地图保存的前四条轨道以原版半长轴和周期的 5 倍运行，半长轴依次为 8.00 / 15.50 / 23.25 / 34.25 km，周期依次为 800 / 1700 / 2800 / 4500 s。Sol 光球直径为 4.5 km，日冕外半径为 6 km，热区与引力区半径分别为 3 / 4.5 km。星空球半径为 100 km，随视点移动；主点光强按平方反比补偿至 2.25×10⁹ cd，保持原有曝光标定。

通过 `Scripts/Orbital/build_orbital_solar_system.py` 加 `-OrbitalResizeOnly` 可直接更新现有地图的天体轨道、出生点、恒星与光照，加 `-OrbitalResizeVerifyOnly` 可回读校验。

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

`-ScaleTest` 只对本次非 Shipping 进程放大五条轨道的半长轴和周期。它还在独立根节点上注册 10012 条放置，检查每步最多 5 次操作、边界保留、远距离变换、卸载中折返和全部回收。常规烟测检查解析点速度与中心差分的一致性，并检查圣匣入口净空、走廊、双向步行和卸载。性能采集文件路径见对应日志的 `Writing CSV to file`。在 Insights 中可分别观察 `Orbital_EvaluateBodies`、`Orbital_MoveHierarchy`、`Orbital_StreamDetails`、`Orbital_StreamMeadow`。

[扩容烟测](../Source/EbbingRainbow/Orbital/Tests/OrbitalSmoke.cpp)已在约 3530.5 km 的系统范围内通过随动、飞行、着陆和射击检查。独立网格测试注册 10,012 条放置记录，验证附近 12 个 Actor 分批生成、折返时恢复与远离后全部回收。`-Profile` 采集前 18 秒 CSV，`-Fps` 指定固定模拟步长。

## 已知待办

- **Oasis 近景树叶**。`MI_OrbitalTreeLeaves` 和 `MI_OrbitalBushLeaves` 启用 `Oasis Gentle Canopy` 静态开关，绕过原有树风。`CanopyAmplitudeCm` 默认 0.8 厘米，6 到 22 米逐渐减弱，26 米后组件停止计算 WPO。草花保留自己的局部风。
