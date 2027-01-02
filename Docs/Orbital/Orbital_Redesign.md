# 核心关卡 `Lvl_Cosmos` 重构与美术方案

## 1. 星球地形调研与方案选型

### 为什么不采用 UE `ALandscape` + Landscape Material？
- UE5 的 `ALandscape` / `LandscapeComponent` 原生面向平面投影（+Z 单一垂直高度轴与 XY 分块四叉树 LOD），无法包裹成 360° 封闭球体，在赤道与两极无法无缝对接，也不适配自定义球心向心重力场（`EOrbitalGravityShape::SphericalPoint`）下的环绕步行与任意极点着陆。

### 采用方案：确定性烘焙球面高度图 + Cube-Sphere 焊接碰撞体 + 双尺度三平面材质
1. **无随机固定两颗星球（`Scripts/Orbital/bake_orbital_heights.py`）**：
   - 离线生成两份固定 `512 × 257` 16-bit 无符号小端序等距圆柱高度图：`Content/Orbital/Heights/glacier.u16`（冰川星）与 `caldera.u16`（赤砾星），零 RNG、与关卡种子解耦。
   - **冰川星（Glacier）**。原图保留折叠岩层、阶梯断层、冰峡谷与极地观测站。加载后由 `PrepareGlacierSite` 处理遗迹地基，`Offset` 在插值后调用 [SculptOffsetM](../../Source/EbbingRainbow/Orbital/Glacier/OrbitalGlacierOcean.cpp) 形成大陆架和海盆。沉城、两极与四个石碑岛周围平滑衔接原地貌。改海域时无需重烘高度图。
   - **赤砾星（Caldera）**：阶梯火山台地、12 座多层撞击陨石坑与中央隆起峰，并在 `-X` 观测台点与 `+Z` 极点保留平稳着陆区。
2. **渲染与物理同源拓扑（`OrbitalTerrain.cpp` / `OrbitalTerrainMesh.h`）**：
   - 使用立方体投影球（Cube-Sphere）并在置换前通过整数键焊接 12 条棱与 8 个顶点，消除接缝与法线撕裂；按短对角线剖分破碎坡面。
   - `UOrbitalTerrainMesh::IdentifySurface` 基于顶点位置与三角索引计算 Blake3 哈希作为 `GetMeshId()`，确保每颗星球拥有独立的 Chaos 碰撞体缓存，避免跨星球复用错误半径。
   - `AOrbitalGravityZone::GetSurfaceRadiusAt` 直接采样同一份高度数据，保证高空重力衰减与真实地表高度严格一致。
   - [冰川星海洋](Orbital_Planets.md#35-永昼之海--从冰林到废弃航母)复用岩体索引并将顶点投影到静水球面。查询地表半径仍返回岩体，水面起伏由 `OrbitalGlacierOcean::SampleHeightM` 给出。水面无碰撞，浮力与落水交互留给 B8。
3. **随天体运动的地表材质**。两颗行星都从 `LocalPosition(Primitive)` 和局部顶点法线投影，在局部空间合成凹凸后转回世界空间参与光照。
   - **赤砾星外壳**。完整球壳和破碎后的最外层岩板共用 `/Game/Orbital/Materials/M_CalderaRegolith`。地貌图 `T_CalderaGeology`（4096 × 2048）全星只铺一遍。RG 记录向东、向北的法线偏移，B 控制暗红至浅橙的色阶，A 控制岩石裸露度。烘焙复用高度图的 12 处撞击位置，新增小坑和沙丘仅影响着色。球面横向循环、纵向钳制，用方向导数处理经线接缝。
   - **近景与断面**。砂砾与岩石各用一组三平面投影，尺度为 2.73 m 和 6.19 m，两组旋转错开并弯曲采样坐标。顶点色 R 表示相对高度，G 表示坡度或断面，B 只在井底和断层热缝发光。预览和运行时都由 `CreateRegolithMID` 设置 `MetresPerUnit`。在 [着色代码](../../Scripts/Orbital/caldera_regolith.hlsl) 中调颜色，材质参数 `SurfaceRelief` 和 `SandRipples` 分别控制凹凸和细沙纹强度。
   - **冰川星和赤砾星内层**。保留 `M_OrbitalStrata` 的 285 cm 和 1450 cm 双尺度投影。冰川星使用 `TEX_MWAM_Snow_col` / `TEX_MWAM_Snow_nrm` 与高光冰盆（粗糙度 0.18–0.52），陡坡切入 `T_Rock_2` 暗色基岩峭壁。赤砾星内层继续使用赭铜与靛蓝两套岩层参数。
   - 轨道建筑独立使用 `M_OrbitalPrecast`、`M_OrbitalAshlar`、`M_OrbitalInlay` 和 `M_OrbitalGlow`。投影跟随整个 ISM 组件，避免单个立方体缩放拉伸模板缝。白石和黑石的选面法线也要转换到组件空间，否则自转会切换贴图轴。圣殿的棱镜和水波分支不用于轨道。第五轨道圣匣内部的共享构建器也切换到这组材质，并补上 `M_OrbitalTempleBark` / `M_OrbitalTempleOrbit` / `M_OrbitalTempleSpectrum` 与 `MI_OrbitalGroundCover` / `MI_OrbitalTreeLeaves` 的逐槽替换，避免公转时世界坐标采样造成纹理滑动。

---

## 2. 空间站、离心环与卫星

新建及重做的建筑外立面采用[曲线粗野主义](../Design/Curvilinear_Brutalism.md)，以 [Oasis Hall](Orbital_Runtime.md#oasis-大厅基地) 为第一个标准样本。以下记录既有分形浮雕与空间站构件的实现，供近景细节和构件复用参考。

1. **分形粗野主义浮雕引擎（`FOrbitalPanelField` in `OrbitalBuilder.cpp`）**：
   - 将 `Sanctum/` 箱庭的递归 BSP 步进体块语言（`Fill` → `Tile` → `Branch` 主脊/配重/折返肋/齿状碎块 + `Flutes` 垂直凹槽柱廊）推广至 3D 任意局部坐标系法向面（`PanelFace`、`PanelFlutes`）。
   - 全部装饰块设为无碰撞批处理实例（`NoCollision`），确保与行走面/烟测射线完全隔离，并紧扣 `AOrbitalStageActor` 总 ISM 批次上限 `<= 16`（当前 11 立方体批次 + 3 圣殿构件批次 = 14 批次）。
2. **真实透明玻璃集成（`OrbitalBuilder.cpp` + `Config/DefaultGame.ini`）**：
   - 弃用旧发光占位玻璃，接入项目自带的 `/Game/AdvancedRealisticGlass/Materials/MI_GlassClean_NoCaustic`（`BLEND_TRANSLUCENT`，支持 ISM），配置菲涅耳反射、低不透明度（`0.22`）与低阴影遮挡（`0.08`），并列入 `DefaultGame.ini` 的 `DirectoriesToAlwaysCook`。
3. **建筑与随机簇升级（`OrbitalStation.cpp` & `OrbitalBuilder.cpp`）**：
   - **主舱 / 倾覆舱 / 倒悬舱**：内外双层分形装甲与天花暗槽、全景透明玻璃幕墙、断桥高架与圣殿拱门肋架（`SM_SanctumArch`）。
   - **离心回廊（`Centrifuge`）**：在环形重力区中央的 0G 自由空域新增八角粗野主义轴心核与 `frac_03` 分形雕塑，并以 4 条径向高空桁架辐条连接四座轴向闸门（保持行走环道 `Local Z <= 340 cm` 与 96 点探针走廊完全净空）。
   - **多原型随机卫星（`Satellite`，每局随机 4–6 座）**：随种子切换 3 类粗野主义架构——分形太阳能阵列、玻璃观测舱（内部悬浮分形核心）与竖向凹槽中继塔（`SM_SanctumArch` + `SM_SanctumTetra`）。
   - **星球观测站与外围方尖碑**：重塑极地观测站（保留极轴着陆净空），并在每颗星球斜向非主轴方位布置 4 座半埋粗野主义勘测方尖碑（`PlanetMonolith`）。
4. **Oasis 植被局部风场（`/Game/Orbital/Foliage`，`Scripts/Orbital/build_orbital_foliage_wind.py`）**：
   - 草花的颜色噪声与风场分开采样。`MI_OrbitalGroundCover` 开启了 `Enable Color Variation Noise?`。在 `M_OrbitalFoliage` 的 `WorldAlignedTexture` 上，位置接筒体局部坐标并排除顶点风偏移，投影法线接插值后转入局部空间的顶点法线。两个引脚留空会让颜色斑块随公转扫过草叶。只迁移这两个引脚可给第 4.3 步加 `-FoliageColorOnly`，无需重建植被实例。
   - 原版植被风（`SimpleGrassWind` / `MF_Tree_Wind` / `MTL_MWAM_CoverFoliage_MASTER`）以**绝对世界坐标**采样风场噪声；空间站以约 57 m/s 公转时采样点逐帧跳变，树叶与草会高频抖动。
   - 脚本把整条风链复制到 `/Game/Orbital/Foliage`：`MF_OrbitalGrassWind`（副本内 2 个 `WorldPosition` 节点替换为 `LocalPosition(Primitive, ExcludeOffsets)`，在站体局部空间采样）、`MF_OrbitalTreeWind` → `M_OrbitalFoliage` → `MI_OrbitalTreeLeaves` / `MI_OrbitalBushLeaves` / `MI_OrbitalGroundCover`、`MTL_OrbitalCoverFoliage` → `MI_OrbitalGrass`，并同步在 `/Game/Orbital/Foliage/Megaplant/` 建立 PVE Megaplant 的局部化副本（`MF_OrbitalMegaNoiseMask` 用 `LocalPosition(Primitive)` 替换 `WorldPosition`，`MF_OrbitalMegaInstanceRandom` 用 `TransformPosition(INSTANCE→LOCAL)` 替换 `ObjectPositionWS`/`ObjectPivotPoint`，`MA_OrbitalMegaTrees` 在叶簇分支通过 `SetMaterialAttributes` 接入基于 `LocalPosition(Primitive)` + 局部 `UV0` 的轻微树冠风动，12 个 `MI_Orbital_*` 重挂父材质），原始共享资产保持不变。
   - 运行时 `AOrbitalHabitat::EnsureMovableHierarchy()` 将 PCG 林地/灌木 ISM 与 Megaplant `UInstancedSkinnedMeshComponent` 以及 `UOrbitalMeadowStreamer` 流式草花槽位中的 `M_Foliage` / `MTL_MWAM_CoverFoliage_MASTER` / `MA_Foliage_Trees` 实例替换为上述轨道实例；若轨道材质缺失则回退为关闭 WPO 以避免抖动。`OrbitalSmoke` 的 `CheckOasis` 会断言植被 ISM 与 Megaplant 蒙皮批次均不再使用世界坐标材质。
   - 重建：`UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript -script=Scripts/Orbital/build_orbital_foliage_wind.py -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -SCCProvider=None -nosound -unattended -nosplash -nopause`（需渲染，不能 `-nullrhi`；必须带 `-SCCProvider=None` 避免 GitSourceControl 触发 `git rm`）。替换函数调用必须走 `MaterialExpressionMaterialFunctionCall.SetMaterialFunction()` 并在替换前后按引脚名快照/恢复连线（直接改 `material_function` 属性会让缓存的 `FunctionInputs` 失去绑定，只有完整重载时才以 `Missing function input` 暴露）；追加 `-OasisMegaOnly` 可只重建 Megaplant 局部材质链，追加 `-FoliageVerifyOnly` 可在新进程中从磁盘重载并校验引脚与重编译（报告 `Saved/OrbitalFoliageVerify.txt`）。

---

## 3. 奥尼尔生态筒（Oasis）大尺度地编技术路径

### 3.1 为什么不采用 `ALandscape` + 全量静态烘焙？
- **几何限制**：UE5 的 `ALandscape` 仅面向单一 `+Z` 平面高度轴，无法铺设在封闭 `360°` 旋转圆柱内壁（`R = 450 m`、长 `1,760 m`、三条 `60°` 扇区地表总面积约 `2.49M m²`，对角线约 `1.98 km`），原生 `LandscapeGrass` 也不会对静态网格生效。
- **静态烘焙瓶颈**：早期按 `5%` 比例把 `Lvl_Woodland` 的 `LGT_MWAM_Grass` 静态烘焙进 `PCG_Oasis.uasset`（41.9 MB）与 `Lvl_Cosmos.umap`（62.3 MB），结果出现“**又稀又卡**”——玩家脚下密度仅 `~0.21 簇/m²`（只有 `Lvl_Woodland` 满密度 `4.16 簇/m²` 的 1/20），却同时把 `475,920` 个带全距 WPO、阴影与光追/SDF 标记的实例塞进常驻场景，每帧随公转触发巨量渲染与碰撞脏标记。

### 3.2 四层远景生态管线（参考《地平线 5》等开放世界方案）

| 层级 | 覆盖距离 | 实现方式 | 性能策略与质感目标 |
| :--- | :--- | :--- | :--- |
| **层 1 · 近景满密度几何草花** | `0 – 96 m`（细草 `0 – 54 m`） | `UOrbitalMeadowStreamer` 以 `14 m` 确定性分块实时读取 `Lvl_Woodland` 的 `LGT_MWAM_Grass`（`SM_Grass_01..07` + `SM_Flower_01..03`）并叠加 `SM_MWAM_GrassA..D` | 恢复 `Lvl_Woodland` 100% 满密度；野花按多倍频噪声聚合成生态漂移与路边花带；无阴影/RT/DF/NavMesh；WPO 禁用距离 `26–36 m`；`Nanite` 设为 `PRESERVE_AREA` |
| **层 2 · 中/远景簇状 LOD 代理** | 中 `68 – 205 m` / 远 `155 m – 全筒`（观察者在筒内时） | `28 m` / `44 m` 分块生成 `1.35–2.20×` 与 `2.35–3.60×` 放大草簇及野花群落 | 远景层不按相机半径取块，筒内始终铺满三条陆带，只在 `155–205 m` 从层 1 淡入、不做外圈淡出；实例裁剪距离 `10–12 km`，出筒后才清零。完全关闭 WPO、阴影、RT/DF 与 NavMesh；`PRESERVE_AREA` 防止草叶随距离抽稀变秃，无缝衔接远景地表 |
| **层 3 · 持久宏观林地与灌木（`PCG_Oasis`）** | 树木 `0 – 2,600 m` / 灌木 `0 – 750 m` | 降密均衡后的 **6,066 株**乔木（6 大树种近似 1/6 均匀分布，域扭曲拉丁方 ~70 m 生态林群）：8 种冷杉 `SM_Fir_Tree_01..08`（`1,111` 株）+ 5 种 Megaplant 乔木 / 20 成熟带叶变体（`4,955` 株：雪松 1,072 / 扁柏 923 / 黑桤木 1,003 / 银杏 1,003 / 吉野樱 954）+ 4 种 `SM_Bush_01/03/06/08`（`1,448` 株）+ 开花虎杖 `Shrub_Japanese_Knotweed_01`（`543` 株） | 乔木总量较旧版（10,776 株）降低约 44% 以减轻动态 VSM 阴影与 Nanite 簇开销；树木裁剪距离 `2200–2600 m` 覆盖整筒 `1.98 km` 对角线；冷杉、灌木与 Megaplant 全部使用 Nanite `VOXELIZE` / Assemblies + 局部空间轻风动（`26–30 m` 截断 WPO）；保留大厅基地、中央停机坪、巨构门框基座、侧翼尖塔与 12 座能量柱净空 |
| **层 4 · 远景草甸（`M_OasisMeadow`）** | `45 – 2,000 m`（全筒覆盖） | 保留 `5.2 m / 19 m / 83 m` 贴图、土径和动态粗糙度。在 `45–205 m` 淡入连续的冷暖草坡和白、金、粉紫花带。 | 三片陆地共用 UV，用筒体局部位置错开色带，路径仍按原 UV 采样。避免用 `floor` 或二值阈值画花簇，隔筒看会露出米级方格。 |

### 3.3 同源曲面采样与零漂移流式架构（`OrbitalMeadowStreamer`）
1. **严格同源几何**：[`oasis_surface.py`](../../Scripts/Orbital/oasis_surface.py) 与 [`OrbitalMeadowStreamer.cpp`](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalMeadowStreamer.cpp) 共享完全一致的柱面参数（`R = 450 m`、`HalfLength = 880 m`、`Sector = π/3`、`NX = 176`、`NA = 80`）、FBX `Y` 轴镜像约定以及道路 SDF（`DistanceToPathMeters`）。运行时一次性预缓存 `3 × 177 × 81` 顶点数组，采样直接做同向三角面插值与内法线计算，零 `sin/cos` 查表开销。
2. **挂根零漂移与分帧构建**：全部流式 `UInstancedStaticMeshComponent`（26 个常驻批次）直接挂载于 `AOrbitalHabitat` 根节点，使用 UE 5.9 原生 `AddInstancesById` / `RemoveInstancesById` 在站体局部空间做确定性哈希增删，随公转零漂移（`0.00 cm`）且不触发 `bRenderTransformTeleported`。首次进入、传送和移动时都按各层的每帧分块预算从近到远构建，高速飞行时减少近景工作量。近景、细草和中景按相机半径取块；远景两层在筒内总是期望整个生态筒的 `44 m` 地表网格（`1440` 块），不再有 `400 m` 外圈。细草独立维护覆盖范围，刚性实例按天体局部空间缓存包围盒。新增随站物件的接入方式见[大尺度运行与内容接入](Orbital_Runtime.md)。观察者位于筒内（`|LocalX| ≤ 1090 m` 且 `Radial ≤ 460 m`，与 HUD 筒内判定一致，含零重力轴心）时远景保持全筒覆盖；离开该范围后自动清零至 `0` 实例。
3. **打包依赖**：`Config/DefaultGame.ini` 已将 `/Game/Fishermans_Cabin/Meshes/Foliage`、`/Game/MWLandscapeAutoMaterial/Procedurals` 与 `/Game/MWLandscapeAutoMaterial/Meshes/Plants` 列入 `DirectoriesToAlwaysCook`，确保打包期可正常加载流式草花资源与 `LGT_MWAM_Grass`。

### 3.4 公转与自定义引力框架下的性能优化清单
- **恒星动态阴影**。独立的恒星主点光源开启 `CastShadows` 和 `CastDynamicShadows`。行星、建筑和可投影的地表结构随公转、自转改变遮挡。六个方向的阴影页更新会增加 GPU 开销，保留草花、远景植被及透明玻璃原有的投影限制。
- **自定义引力采样早退**：`AOrbitalGravityZone::SampleGravityAtPoint` 在 `SphericalPoint` 与 `CentrifugalRing` 分支内改为先做平方距离与轴向边界判断，跳过无效区间的开方、`Atan2`/`Acos` 地形高度采样及多余归一化。
- **隔离动态 NavMesh / Lumen SDF / 光追 TLAS**：`AOrbitalHabitat` 与 `Meridian` 壳体强制关闭 `CanEverAffectNavigation` 与 `GenerateOverlapEvents`（消除 `SM_Oasis` 700,396 三角面动态导航导出警告）；所有移动植被 ISM 与 Megaplant 蒙皮实例化关闭 `CanEverAffectNavigation`、`bAffectDistanceFieldLighting` 与 `bVisibleInRayTracing`；玻璃与发光建筑批次同样关闭 SDF/RT；草花与灌木关闭 `CastShadow` 与 `bAffectDynamicIndirectLighting`。
- **筒内照明重要性剔除**：`AOrbitalHabitat` 的 5 盏 `AxialLight` 按距离（`3200 m` 滞回）自动显隐，远离生态筒后停止无效点光着色。

### 3.5 编辑器持久化恒星光系统（`Lvl_Cosmos`）
- **独立 Editor PointLight Actor**：`阑宿五 | 恒星主点光源（物理）`（`AOrbitalSolarPointLight`，继承 `APointLight`）以 `阑宿五 | 恒星` 为父 Actor 持久保存在关卡中，可在 Outliner / Details 中直接选中与调节。`AOrbitalSunActor` 只负责光球、日冕、热危害与引力配置，不再自带 `SunPointLight` 组件；`PhotosphereMesh`、`CoronaMesh` 也改为可在编辑器中直接显示的持久组件。
- **黑红恒星的画面表现**：`M_OrbitalSun`（无光照不透明）与 `M_OrbitalCorona`（无光照叠加）由 `Scripts/Orbital/build_sun_visuals.py` 幂等重建，全部程序化、无贴图，任何距离都保持锐利。光球用域扭曲 fBm + 梯度噪声生成对流脉络、黑色黑子本影、临边昏暗与一圈被点燃的色球边缘；`CoronaMesh` 改为一张由材质顶点着色器（World Position Offset）转向相机的面片，像素阶段按**撞击参数**（视线到恒星中心的垂距）求光晕与耀斑，在 `HaloRadius`（默认 `600,000 cm`）处精确衰减到 0，不再出现旧版菲涅尔球壳的硬边大气罩；同一张面片还绘制向外流动的日珥火舌与稀疏日冕射线。关卡实际挂的是材质实例 `MI_OrbitalSun` / `MI_OrbitalCorona`（母材质 `M_OrbitalSun` / `M_OrbitalCorona` 只留默认值），配色、强度、流动速度全部在 Details 面板里调，不需要重新编译；`AOrbitalSunActor::RebuildVisuals` 会保留组件上已指定的 `/Game/` 材质，运行时以它为父创建 MID 并只覆盖 `SunRadius` / `HaloRadius` / `HalfSize` 三个几何参数。复制 `MI_OrbitalCorona`（例如 `MI_PlanetAtmosphere`，`FlareScale=0`）即可把同一套日冕面片复用到行星大气。
- **物理量标定**。主点光使用坎德拉单位和平方反比衰减，`2,250,000,000 cd` 在 Oasis 的 `15.5 km` 轨道约为 `9.36 lx`，色温为 5778 K。有效发光半径 `SourceRadius = 60000 cm` 控制半影和掠射光包裹，可见光球半径 `SunRadius = 225000 cm` 控制日轮大小和 Oasis 窗口遮罩。`AttenuationRadius = 25,000,000 cm` 覆盖全部轨道。
- **没有定向光**：`Lvl_Cosmos` 中不存在任何 `DirectionalLight`；`build_orbital_solar_system.py` 与 `optimize_orbital_lighting.py` 都会清理所有定向光 Actor，PIE 中的 `FOrbitalBuilder::BuildSky` 也不创建任何灯光、`SkyLight` 或 `PostProcessVolume`，只绑定已有 Editor Actor（缺失时记录错误）。
- **环境光与曝光协同**：`Orbital_CosmicAmbient`（SkyLight）与 `Orbital_PostProcess` 仍为 Editor Actor；曝光范围为 `2.0..4.0 EV100`。调节 Oasis 亮面时使用筒内的 Sunlit Gain，避免改变行星与太空的曝光。
- **Oasis 窗光与投影**。`M_OasisSunWindows` 的 `SunPass` 决定投影区域。近处恒星点光只照筒外（−1），同位置的 5° 聚光灯只照筒内（+1），树木、建筑和五段桁架灯开启动态阴影。筒壳网格关闭自投影，三窗及中轴由光照函数遮挡。远离筒体时关闭聚光灯并恢复单一窗光（0）。
- **空气透视**。`build_oasis_atmosphere.py` 生成 `M_OasisAerialPerspective` 并将 `AOrbitalOasisAtmosphere` 挂在生态筒下。脚本追加 `-OasisAtmosphereVerify` 只读校验。局部后处理有包围盒，再按圆柱裁切，仅处理筒内几何。近景树叶单独重建时给风场脚本加 `-OasisCanopyOnly`。
- **筒内薄雾**。三条陆带各有 6 个半径 210 m 的局部雾体，中心距轴线 232 m，轴向最远 655 m。球体始终位于半径 450 m、半长 880 m 的筒内。主体每 0.25 秒按窗光估算散射，远离后随轴灯一起停用。只重建窗光和植被过渡时，可分别给下方光照脚本添加 `-OasisWindowsOnly`、植被风场脚本添加 `-OasisFadeOnly`。
- **桁架照明**。五个已有 `AxialLight` 组件沿筒轴照明，单段长 280 m，影响半径 850 m，色温 6800 K。强度为 `30000 cd × Axial Strip Brightness`。同一倍率通过筒壳自定义图元数据第 0 项调节 `M_OasisStrip` 的灯带与灯环，外壳标记保持低亮。任务核心和局部装饰灯维持 6 cd、11 cd。
- **重建与验证**：`Scripts/Orbital/optimize_orbital_lighting.py` 幂等更新并保存 `Lvl_Cosmos`；附加 `-OrbitalLightingVerifyOnly` 可重载地图做持久化校验，`OrbitalSmoke` 则验证运行时无定向光、主点光参数、曝光范围及辅助光强度层级。

### 3.6 历史性能与体量对比（260 m 版本）

下表为旧版基准，不能用于推断当前全筒远景版本的帧率。当前版本把各层淡入和淡出距离写入组件自定义数据 4 到 7，材质在筒体局部位置上错开草叶的消隐；远景层把 `FadeEnd` 置 0，只保留从层 1 的淡入。分块每移动四分之一块更新一次。`FlowerDriftWeight` 的花种相位与地表着色器一致，超过几何覆盖范围后仍保留花带。

| 指标 | 改造前（静态 5% 烘焙） | 改造后（四层流式 + `VOXELIZE`） | 变化 |
| :--- | :--- | :--- | :--- |
| `PCG_Oasis.uasset` 体积 | `41.88 MB` | **`1.46 MB`** | 缩小 **28.7×** |
| `Lvl_Cosmos.umap` 体积 | `62.30 MB` | **`1.61 MB`** | 缩小 **38.7×** |
| 玩家脚下草花密度 | `~0.21 簇/m²`（5%） | **满密度（100% `LGT_MWAM_Grass`）** | 约 **20×** 加密 |
| 活跃草花实例数（出生点） | `475,920`（全筒常驻） | **`129,281`**（筒外 **`0`**） | 下降 **3.7×** |
| 真实草花覆盖半径 | 全筒极稀 + 远距无变化 | **`260 m` 三层几何 + 全筒 `M_OasisMeadow`** | 几何距翻倍 + 全筒有细节 |
| 树木 / 灌木种类与远距可见 | 5 种冷杉 + 5 种 Megaplant（冷杉 `None` 易消失） | **8 种冷杉 + 5 种 Megaplant + 4 种灌木 + 开花虎杖（`VOXELIZE` 全筒 `2.2–2.6 km`）** | 种群与远景立体感全面升级 |
| D3D12 烟测总耗时（2,489 帧） | `118.6 s` | **`18.8 s`** | 提速 **6.3×** |
| 材质 / Nanite / NavMesh 告警 | `M_OrbitalStrata`、`M_Temple*`、`700396 tris` | **0 告警** | 完全清零 |

---

### 3.7 筒内遗迹与视线

进入 PIE 后，[`BuildOasisRuins`](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisRuins.cpp) 在公转根上与卫星共用 ISM 批次；编辑器视口中由 `AOrbitalHabitat::RebuildOasisEditorPreview()` 复用同一份几何生成瞬态预览组件（主绿道停机坪、巨构门框、尖塔、天球断环、12 座能量柱与六瓣大门）。选址使用 `SampleSurface(陆带, 轴向米数, 弧长米数)`，对应 `oasis_surface.py` 的展开坐标。绿道以玩家从 Hall 面向 `-X` 大门为正方向定义：Strip 0 为**主绿道**，Strip 2（`+Y`）为**左绿道**，Strip 1（`-Y`）为**右绿道**。

| 观察位置 | 主要轮廓 |
| --- | --- |
| 主绿道（Strip 0）中轴沿 −X | **三地标对称序列**：大厅基地（`X = +600 m`）↔ 完整巨构门框 `Gate 1`（`+300 m`，跨度 184 m、高 172 m）↔ 中央**破败粗野主义停机坪 + 初始 Skiff**（`X = 0 m`，机头正对 `-X`）↔ 断裂拱顶巨构门框 `Gate 2`（`-300 m`，跨度 188 m、高 168 m）↔ 正四面体天球 Boss 与 91 m 断环（`X = -600 m, Z = -280 m`，两侧 `±155 m` 对称护卫尖塔）→ 远端 `X = -997 m` 六瓣大门；两侧侧翼尖塔与 4 座能量柱均匀交错于各段区间，彼此保持 `>= 135 m` 净距。 |
| 右绿道（Strip 1，`-Y`） | 斜门内悬四面体与中段坍塌长廊。 |
| 左绿道（Strip 2，`+Y`） | 分形柱群与仪式塔林。 |

调整点位时复核树木、道路和登机区净空。几何改动只需构建 C++，改草甸着色只执行 4.1，无需重烘 PCG 或重存关卡。

### 3.8 金属饰面试装

[`build_oasis_metal.py`](../../Scripts/Orbital/build_oasis_metal.py) 以 `/Game/MetalMat/Materials/MI_MetallMat_Inst6/7/9/10` 为父材质实例，在 `/Game/Orbital/Oasis/` 生成四个 `MI_Oasis_Metal*` 灰阶子实例，并只替换 `SM_Oasis` 的四个金属槽：Alloy→06、Gunmetal→10、Carbon→07、Copper→09。所有子实例把 `Saturation` 置零，并以中性灰 `Color Tint`（依次为 1.0 / 0.8 / 0.3 / 0.7）保留原暗部到亮部的层次。其余 8 个槽位及 Meridian、Skiff 共用的原 `MI_Meridian_*` 材质不改。脚本默认应用并校验；追加 `-OasisMetalVerifyOnly` 只读校验，追加 `-OasisMetalRevert` 恢复四个槽位的 Meridian 原材质。

## 4. 重建与验证命令

```powershell
# 先执行 . ./Scripts/Common/_paths.ps1，再使用公共变量
# 1. 重建两颗星球的确定性高度图
& $UEPythonExe Scripts/Orbital/bake_orbital_heights.py

# 1.1 赤砾星外壳。桌面 Python 需 NumPy、SciPy。只改着色代码时跳过烘焙，在构建命令加 -CalderaShaderOnly。
python Scripts/Orbital/bake_caldera_regolith.py
$regolith = @($UProject, '-run=pythonscript', "-script=$Proj/Scripts/Orbital/build_caldera_regolith.py", '-AllowCommandletRendering', '-d3d12', '-RenderOffScreen', '-AgentMode', '-unattended', '-nop4', '-SCCProvider=None', '-nosound')
& $EditorCmdExe @regolith
& $EditorCmdExe @regolith -CalderaVerify
& ./Scripts/Orbital/orbital_smoke.ps1 -CalderaFractureTest

# 2. 迁移已有行星材质并生成轨道建筑副本，再从磁盘回读检查投影连线
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/build_orbital_material.py" -unattended -AllowCommandletRendering -d3d12 -RenderOffScreen -nosound -nop4 -SCCProvider=None
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/build_orbital_material.py" -unattended -AllowCommandletRendering -d3d12 -RenderOffScreen -OrbitalVerifyMaterial -nosound -nop4 -SCCProvider=None "-abslog=$LogDir/OrbitalMatVerify.log"

# 3. 编译并执行无头烟测矩阵
& $BuildBat EbbingRainbowEditor Win64 Development "-Project=$UProject" -WaitMutex
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/view_smoke.ps1
powershell -ExecutionPolicy Bypass -File Scripts/Sanctum/sanctum_smoke.ps1 -Seed 8 -Samples 2
# 3.1 编译后重写/校验 Lvl_Cosmos 的编辑器持久化光照；只读校验追加 -OrbitalLightingVerifyOnly
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/optimize_orbital_lighting.py" -AgentMode -nop4 -nosound -nullrhi -unattended -nosplash -nopause -ExitTimeout=300

# 4. Oasis 植被/材质改动后的重建顺序（先 . ./Scripts/Common/_paths.ps1）
# 4.0 更新窗光和灯带材质及 SM_Oasis 的两个槽位。只校验可加 -OasisLightingVerifyOnly
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/build_oasis_lighting.py" -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -nosound -NoSourceControl -unattended -nosplash -nopause
# 4.1 仅重建远景草甸材质 M_OasisMeadow（需渲染）
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/import_oasis.py" -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -nosound -OasisMeadowOnly -NoSourceControl -ExitTimeout=300 -unattended -nosplash -nopause
# 4.2 PCG 图（8 种冷杉 + 5 种 Megaplant 乔木 + 灌木 + 开花虎杖，-nullrhi）
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/import_oasis.py" -AgentMode -nop4 -nosound -nullrhi -OasisGraphOnly -NoSourceControl -ExitTimeout=420 -unattended -nosplash -nopause
# 4.3 局部风材质与实例（含 MI_OrbitalTreeLeaves / MI_OrbitalBushLeaves / MI_OrbitalGroundCover / MI_OrbitalGrass 及 Megaplant 局部材质链，需渲染；只重建 Megaplant 加 -OasisMegaOnly）
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/build_orbital_foliage_wind.py" -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -SCCProvider=None -nosound -NoSourceControl -ExitTimeout=420 -unattended -nosplash -nopause
# 4.4 在 Lvl_Cosmos 重烘 PCG 并保存（-nullrhi）
& $EditorCmdExe $UProject /Game/Battle/Maps/Lvl_Cosmos "-ExecutePythonScript=$Proj/Scripts/Orbital/place_oasis.py" -nullrhi -AgentMode -nop4 -SCCProvider=None -nosound -NoSourceControl -ExitTimeout=420 -unattended -nosplash -nopause
# 4.5 真实 D3D12 离线烟测（校验材质/Nanite/NavMesh 告警清零与帧耗时）
Start-Process -FilePath $EditorExe -Wait -ArgumentList "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Cosmos"', '-game', '-AgentMode', '-d3d12', '-RenderOffScreen', '-nosound', '-nop4', '-DisablePython', '-OrbitalSmoke', '-UseFixedTimeStep', '-FPS=60', '-ExitTimeout=240', "-abslog=`"$LogDir/OrbitalSmokeRT_Verify.log`""

# 4.6 重跑 Oasis 金属饰面试装；只读校验加 -OasisMetalVerifyOnly，回退加 -OasisMetalRevert
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/build_oasis_metal.py" -nullrhi -AgentMode -nop4 -nosound -NoSourceControl -unattended -nosplash -nopause -ExitTimeout=180
```
