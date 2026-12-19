# 第三关（`Lvl_Orbital`）重构与美术方案

## 1. 星球地形调研与方案选型

### 为什么不采用 UE `ALandscape` + Landscape Material？
- UE5 的 `ALandscape` / `LandscapeComponent` 原生面向平面投影（+Z 单一垂直高度轴与 XY 分块四叉树 LOD），无法包裹成 360° 封闭球体，在赤道与两极无法无缝对接，也不适配自定义球心向心重力场（`EOrbitalGravityShape::SphericalPoint`）下的环绕步行与任意极点着陆。

### 采用方案：确定性烘焙球面高度图 + Cube-Sphere 焊接碰撞体 + 双尺度三平面材质
1. **无随机固定两颗星球（`Scripts/Orbital/bake_orbital_heights.py`）**：
   - 离线生成两份固定 `512 × 257` 16-bit 无符号小端序等距圆柱高度图：`Content/Orbital/Heights/glacier.u16`（冰川星）与 `caldera.u16`（赤砾星），零 RNG、与关卡种子解耦。
   - **冰川星（Glacier）**：多倍频折叠岩层、阶梯断层（`terrace`）、主断裂冰峡谷、极地环盆，并在南北两极保留平坦的观测台着陆带。
   - **赤砾星（Caldera）**：阶梯火山台地、12 座多层撞击陨石坑与中央隆起峰，并在 `-X` 观测台点与 `+Z` 极点保留平稳着陆区。
2. **渲染与物理同源拓扑（`OrbitalTerrain.cpp` / `OrbitalTerrainMesh.h`）**：
   - 使用立方体投影球（Cube-Sphere）并在置换前通过整数键焊接 12 条棱与 8 个顶点，消除接缝与法线撕裂；按短对角线剖分破碎坡面。
   - `UOrbitalTerrainMesh::IdentifySurface` 基于顶点位置与三角索引计算 Blake3 哈希作为 `GetMeshId()`，确保每颗星球拥有独立的 Chaos 碰撞体缓存，避免跨星球复用错误半径。
   - `AOrbitalGravityZone::GetSurfaceRadiusAt` 直接采样同一份高度数据，保证高空重力衰减与真实地表高度严格一致。
3. **双尺度 Ice/Rock 三平面材质（`Scripts/Orbital/build_orbital_material.py` -> `/Game/Orbital/Materials/M_OrbitalStrata`）**：
   - 放弃传统 UV 展开（球面极点畸变）与单一尺度贴图，改用世界坐标 `WorldPosition` + `VertexNormalWS` 四次方权重混合的三平面投影（`285 cm` 微观细节 + `1450 cm` 宏观地层）。
   - **生物群系与峭壁分离**：冰川星（`IceBlend = 1.0`）使用雪冰贴图（`/Game/MWLandscapeAutoMaterial/Textures/Ground/TEX_MWAM_Snow_col` / `TEX_MWAM_Snow_nrm`，已替换原缺失的 `T_Ice_*` 节点并通过 SM6 零错误编译）与高光冰盆（Roughness `0.18`–`0.52`），陡坡切入 `T_Rock_2` 暗色基岩峭壁（`0.86`）；赤砾星（`IceBlend = 0.0`）使用 `T_Rock_1` / `T_Rock_2` 火山砂砾与黑曜石岩脊，并在低洼盆地触发地热自发光脉络。
   - 圣殿共用材质 `M_TemplePrecast`、`M_TempleInlay`、`M_TempleBark` 已开启 `used_with_nanite = True`，消除第三关 Nanite 构件回退默认材质告警。

---

## 2. 空间站、离心环与卫星：分形粗野主义 + 透明玻璃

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
   - 原版植被风（`SimpleGrassWind` / `MF_Tree_Wind` / `MTL_MWAM_CoverFoliage_MASTER`）以**绝对世界坐标**采样风场噪声；空间站以约 57 m/s 公转时采样点逐帧跳变，树叶与草会高频抖动。
   - 脚本把整条风链复制到 `/Game/Orbital/Foliage`：`MF_OrbitalGrassWind`（副本内 2 个 `WorldPosition` 节点替换为 `LocalPosition(Primitive, ExcludeOffsets)`，在站体局部空间采样）、`MF_OrbitalTreeWind` → `M_OrbitalFoliage` → `MI_OrbitalTreeLeaves` / `MI_OrbitalBushLeaves` / `MI_OrbitalGroundCover`、`MTL_OrbitalCoverFoliage` → `MI_OrbitalGrass`，原始共享资产保持不变。
   - 运行时 `AOrbitalHabitat::EnsureMovableHierarchy()` 将 PCG 林地/灌木 ISM 与 `UOrbitalMeadowStreamer` 流式草花槽位中的 `M_Foliage` / `MTL_MWAM_CoverFoliage_MASTER` 实例替换为上述轨道实例；若轨道材质缺失则回退为关闭 WPO 以避免抖动。`OrbitalSmoke` 的 `CheckOasis` 会断言植被 ISM 不再使用世界坐标风材质。
   - 重建：`UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript -script=Scripts/Orbital/build_orbital_foliage_wind.py -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -nosound -unattended -nosplash -nopause`（需渲染，不能 `-nullrhi`）。替换函数调用必须走 `MaterialExpressionMaterialFunctionCall.SetMaterialFunction()` 并在替换前后按引脚名快照/恢复连线（直接改 `material_function` 属性会让缓存的 `FunctionInputs` 失去绑定，只有完整重载时才以 `Missing function input` 暴露）；追加 `-FoliageVerifyOnly` 可在新进程中从磁盘重载并校验引脚与重编译（报告 `Saved/OrbitalFoliageVerify.txt`）。

---

## 3. 奥尼尔生态筒（Oasis）大尺度地编技术路径

### 3.1 为什么不采用 `ALandscape` + 全量静态烘焙？
- **几何限制**：UE5 的 `ALandscape` 仅面向单一 `+Z` 平面高度轴，无法铺设在封闭 `360°` 旋转圆柱内壁（`R = 450 m`、长 `1,760 m`、三条 `60°` 扇区地表总面积约 `2.49M m²`，对角线约 `1.98 km`），原生 `LandscapeGrass` 也不会对静态网格生效。
- **静态烘焙瓶颈**：早期按 `5%` 比例把第二关 `LGT_MWAM_Grass` 静态烘焙进 `PCG_Oasis.uasset`（41.9 MB）与 `Lvl_Orbital.umap`（62.3 MB），结果出现“**又稀又卡**”——玩家脚下密度仅 `~0.21 簇/m²`（只有第二关满密度 `4.16 簇/m²` 的 1/20），却同时把 `475,920` 个带全距 WPO、阴影与光追/SDF 标记的实例塞进常驻场景，每帧随公转触发巨量渲染与碰撞脏标记。

### 3.2 四层远景生态管线（参考《地平线 5》等开放世界方案）

| 层级 | 覆盖距离 | 实现方式 | 性能策略与质感目标 |
| :--- | :--- | :--- | :--- |
| **层 1 · 近景满密度几何草花** | `0 – 72 m`（细草 `0 – 36 m`） | `UOrbitalMeadowStreamer` 以 `14 m` 确定性分块实时读取第二关 `LGT_MWAM_Grass`（`SM_Grass_01..07` + `SM_Flower_01..03`）并叠加 `SM_MWAM_GrassA..D` | 恢复第二关 100% 满密度；野花按多倍频噪声聚合成生态漂移与路边花带；无阴影/RT/DF/NavMesh；WPO 禁用距离 `26–36 m`；`Nanite` 设为 `PRESERVE_AREA` |
| **层 2 · 中/远景簇状 LOD 代理** | 中 `56 – 145 m` / 远 `122 – 260 m` | `28 m` / `44 m` 分块生成 `1.35–2.20×` 与 `2.35–3.60×` 放大草簇及野花群落 | 完全关闭 WPO、阴影、RT/DF 与 NavMesh；`PRESERVE_AREA` 防止草叶随距离抽稀变秃，无缝衔接远景地表 |
| **层 3 · 持久宏观林地与灌木（`PCG_Oasis`）** | 树木 `0 – 2,600 m` / 灌木 `0 – 750 m` | 全部 8 种冷杉 `SM_Fir_Tree_01..08`（`8,430` 株）+ 5 种 Megaplant 乔木 / 21 变体（`2,346` 株：雪松 533 / 扁柏 576 / 黑桤木 414 / 银杏 414 / 吉野樱 409）+ 4 种 `SM_Bush_01/03/06/08`（`2,057` 株）+ 开花虎杖 `Shrub_Japanese_Knotweed_01`（`531` 株） | 树木裁剪距离拉至 `2200–2600 m`，覆盖整筒 `1.98 km` 对角线；冷杉与灌木开启 **UE 5.9 Nanite `VOXELIZE`**（与 Megaplant 一致），彻底解决 900 m 对面筒壁冷杉抽稀“消失”的问题；保留出生点、飞船停机坪与登机通道净空 |
| **层 4 · 远景地表宏观着色器（`M_OasisMeadow`）** | `65 – 2,000 m`（全筒覆盖） | `5.2 m / 19 m / 83 m` 三尺度贴图 + 多倍频草浪色差、林荫苔藓暗部、边缘抖动土径与动态粗糙度（`0.70–0.94`），用 `Distance(WorldPosition, CameraPositionWS)` 在 `65–260 m` 平滑淡入雏菊白/金黄/粉紫野花漂移与微噪点 | 自发光从 `0.24` 降至 `0.045` 恢复日照与阴影层次；基于相机相对距离避免公转抖动；在真实几何淡出后保持 900 m 抬头视野的丰富度 |

### 3.3 同源曲面采样与零漂移流式架构（`OrbitalMeadowStreamer`）
1. **严格同源几何**：[`oasis_surface.py`](../Scripts/Orbital/oasis_surface.py) 与 [`OrbitalMeadowStreamer.cpp`](../Source/EbbingRainbow/Orbital/OrbitalMeadowStreamer.cpp) 共享完全一致的柱面参数（`R = 450 m`、`HalfLength = 880 m`、`Sector = π/3`、`NX = 176`、`NA = 80`）、FBX `Y` 轴镜像约定以及道路 SDF（`DistanceToPathMeters`）。运行时一次性预缓存 `3 × 177 × 81` 顶点数组，采样直接做同向三角面插值与内法线计算，零 `sin/cos` 查表开销。
2. **挂根零漂移与分帧构建**：全部流式 `UInstancedStaticMeshComponent`（26 个常驻批次）直接挂载于 `AOrbitalHabitat` 根节点，使用 UE 5.9 原生 `AddInstancesById` / `RemoveInstancesById` 在站体局部空间做确定性哈希增删，随公转零漂移（`0.00 cm`）且不触发 `bRenderTransformTeleported`。首次进入、传送和移动时都按各层的每帧分块预算从近到远构建，高速飞行时减少近景工作量。细草独立维护覆盖范围，刚性实例按天体局部空间缓存包围盒。新增随站物件的接入方式见[大尺度运行与内容接入](Orbital_Runtime.md)。离开生态筒（`|LocalX| > 1060 m` 或 `Radial < 190 m` / `> 530 m`）后自动清零至 `0` 实例。
3. **打包依赖**：`Config/DefaultGame.ini` 已将 `/Game/Fishermans_Cabin/Meshes/Foliage`、`/Game/MWLandscapeAutoMaterial/Procedurals` 与 `/Game/MWLandscapeAutoMaterial/Meshes/Plants` 列入 `DirectoriesToAlwaysCook`，确保打包期可正常加载流式草花资源与 `LGT_MWAM_Grass`。

### 3.4 公转与自定义引力框架下的性能优化清单
- **消除全向恒星阴影灾难**：独立太阳主点光源的 `CastShadows` 保持关闭（默认 `false`），避免可移动 `PointLight` 每帧重绘 6 面动态 VSM 立方体阴影覆盖全部公转天体与生态筒植被。需要局部接触阴影时由小半径点光承担。
- **自定义引力采样早退**：`AOrbitalGravityZone::SampleGravityAtPoint` 在 `SphericalPoint` 与 `CentrifugalRing` 分支内改为先做平方距离与轴向边界判断，跳过无效区间的开方、`Atan2`/`Acos` 地形高度采样及多余归一化。
- **隔离动态 NavMesh / Lumen SDF / 光追 TLAS**：`AOrbitalHabitat` 与 `Meridian` 壳体强制关闭 `CanEverAffectNavigation` 与 `GenerateOverlapEvents`（消除 `SM_Oasis` 700,396 三角面动态导航导出警告）；所有移动植被 ISM 与 Megaplant 蒙皮实例化关闭 `CanEverAffectNavigation`、`bAffectDistanceFieldLighting` 与 `bVisibleInRayTracing`；玻璃与发光建筑批次同样关闭 SDF/RT；草花与灌木关闭 `CastShadow` 与 `bAffectDynamicIndirectLighting`。
- **筒内照明重要性剔除**：`AOrbitalHabitat` 的 5 盏 `AxialLight` 按距离（`3200 m` 滞回）自动显隐，远离生态筒后停止无效点光着色。

### 3.5 编辑器持久化恒星光系统（`Lvl_Orbital`）
- **独立 Editor PointLight Actor**：`Sol | 恒星主点光源（物理）`（`AOrbitalSolarPointLight`，继承 `APointLight`）以 `Sol | 太阳恒星` 为父 Actor 持久保存在关卡中，可在 Outliner / Details 中直接选中与调节。`AOrbitalSunActor` 只负责光球、日冕、热危害与引力配置，不再自带 `SunPointLight` 组件；`PhotosphereMesh`、`CoronaMesh` 也改为可在编辑器中直接显示的持久组件。
- **黑红恒星的画面表现**：`M_OrbitalSun`（无光照不透明）与 `M_OrbitalCorona`（无光照叠加）由 `Scripts/Orbital/build_sun_visuals.py` 幂等重建，全部程序化、无贴图，任何距离都保持锐利。光球用域扭曲 fBm + 梯度噪声生成对流脉络、黑色黑子本影、临边昏暗与一圈被点燃的色球边缘；`CoronaMesh` 改为一张由材质顶点着色器（World Position Offset）转向相机的面片，像素阶段按**撞击参数**（视线到恒星中心的垂距）求光晕与耀斑，在 `HaloRadius`（默认 `134,400 cm`）处精确衰减到 0，不再出现旧版菲涅尔球壳的硬边大气罩；同一张面片还绘制向外流动的日珥火舌与稀疏日冕射线。关卡实际挂的是材质实例 `MI_OrbitalSun` / `MI_OrbitalCorona`（母材质 `M_OrbitalSun` / `M_OrbitalCorona` 只留默认值），配色、强度、流动速度全部在 Details 面板里调，不需要重新编译；`AOrbitalSunActor::RebuildVisuals` 会保留组件上已指定的 `/Game/` 材质，运行时以它为父创建 MID 并只覆盖 `SunRadius` / `HaloRadius` / `HalfSize` 三个几何参数。复制 `MI_OrbitalCorona`（例如 `MI_PlanetAtmosphere`，`FlareScale=0`）即可把同一套日冕面片复用到行星大气。
- **物理量标定**：主点光使用 `IntensityUnits = Candelas` 与 `bUseInverseSquaredFalloff = true`；`90,000,000 cd` 在 Oasis 的 `3.1 km` 轨道约为 `9.36 lx`（保持旧版曝光标定），`5778 K` 黑体色温，`SourceRadius = 42000 cm` 与太阳光球半径一致，`AttenuationRadius = 5,000,000 cm` 覆盖全部轨道。由于太阳系尺度被压缩到公里级，这是按游戏尺度标定的真实平方反比点光，而不是 1 AU 的太阳照度。
- **没有定向光**：`Lvl_Orbital` 中不存在任何 `DirectionalLight`；`build_orbital_solar_system.py` 与 `optimize_orbital_lighting.py` 都会清理所有定向光 Actor，PIE 中的 `FOrbitalBuilder::BuildSky` 也不创建任何灯光、`SkyLight` 或 `PostProcessVolume`，只绑定已有 Editor Actor（缺失时记录错误）。
- **环境光与曝光协同**：`Orbital_CosmicAmbient`（SkyLight）与 `Orbital_PostProcess` 仍为 Editor Actor；曝光范围为 `1.6..5.0 EV100`。太空画面大面积为黑底，不能把自动曝光下限继续降低，否则直方图测光会把白色站体/冰面推到过曝并洗掉晨昏线；`1.6 EV100` 的下限保证亮面不过曝、背光面保持黑暗，`5.0 EV100` 上限允许近太阳的 Caldera 自动压暗。
- **其余点光统一物理单位**：Oasis 的 5 盏 `AxialLight` 改为 `30,000 cd / 1500 m / 5600 K` 的辅助点光（单盏低于太阳主光 `0.04%`，不改变主光地位）；任务核心辉光 `6 cd`、局部装饰灯 `11 cd` 也显式使用 `Candelas` 与平方反比。太阳点光没有阴影（`CastShadows = false`），主光保持中心恒星唯一主导。
- **重建与验证**：`Scripts/Orbital/optimize_orbital_lighting.py` 幂等更新并保存 `Lvl_Orbital`；附加 `-OrbitalLightingVerifyOnly` 可重载地图做持久化校验，`OrbitalSmoke` 则验证运行时无定向光、主点光参数、曝光范围及辅助光强度层级。

### 3.6 实测性能与体量对比

| 指标 | 改造前（静态 5% 烘焙） | 改造后（四层流式 + `VOXELIZE`） | 变化 |
| :--- | :--- | :--- | :--- |
| `PCG_Oasis.uasset` 体积 | `41.88 MB` | **`1.46 MB`** | 缩小 **28.7×** |
| `Lvl_Orbital.umap` 体积 | `62.30 MB` | **`1.61 MB`** | 缩小 **38.7×** |
| 玩家脚下草花密度 | `~0.21 簇/m²`（5%） | **满密度（100% `LGT_MWAM_Grass`）** | 约 **20×** 加密 |
| 活跃草花实例数（出生点） | `475,920`（全筒常驻） | **`129,281`**（筒外 **`0`**） | 下降 **3.7×** |
| 真实草花覆盖半径 | 全筒极稀 + 远距无变化 | **`260 m` 三层几何 + 全筒 `M_OasisMeadow`** | 几何距翻倍 + 全筒有细节 |
| 树木 / 灌木种类与远距可见 | 5 种冷杉 + 5 种 Megaplant（冷杉 `None` 易消失） | **8 种冷杉 + 5 种 Megaplant + 4 种灌木 + 开花虎杖（`VOXELIZE` 全筒 `2.2–2.6 km`）** | 种群与远景立体感全面升级 |
| D3D12 烟测总耗时（2,489 帧） | `118.6 s` | **`18.8 s`** | 提速 **6.3×** |
| 材质 / Nanite / NavMesh 告警 | `M_OrbitalStrata`、`M_Temple*`、`700396 tris` | **0 告警** | 完全清零 |

---

## 4. 重建与验证命令

```powershell
# 先执行 . ./Scripts/Common/_paths.ps1，再使用公共变量
# 1. 重建两颗星球的确定性高度图
& $UEPythonExe Scripts/Orbital/bake_orbital_heights.py

# 2. 重建并 SM6 验证星球三平面材质
powershell -ExecutionPolicy Bypass -Command ". ./Scripts/Common/_paths.ps1; & \$EditorCmdExe \$UProject -run=pythonscript `"-script=`$Proj/Scripts/Orbital/build_orbital_material.py`" -unattended -AllowCommandletRendering -d3d12 -nosound -nop4 -SCCProvider=None"
powershell -ExecutionPolicy Bypass -Command ". ./Scripts/Common/_paths.ps1; & \$EditorCmdExe \$UProject -run=pythonscript `"-script=`$Proj/Scripts/Orbital/build_orbital_material.py`" -unattended -AllowCommandletRendering -d3d12 -OrbitalVerifyMaterial -nosound -nop4 -SCCProvider=None `"-abslog=`$LogDir/OrbitalMatVerify.log`""

# 3. 编译并执行无头烟测矩阵
& $BuildBat EbbingRainbowEditor Win64 Development "-Project=$UProject" -WaitMutex
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/view_smoke.ps1
powershell -ExecutionPolicy Bypass -File Scripts/Sanctum/campaign_smoke.ps1 -Seed 8
# 3.1 编译后重写/校验 Lvl_Orbital 的编辑器持久化光照；只读校验追加 -OrbitalLightingVerifyOnly
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/optimize_orbital_lighting.py" -AgentMode -nop4 -nosound -nullrhi -unattended -nosplash -nopause -ExitTimeout=300

# 4. Oasis 植被/材质改动后的重建顺序（先 . ./Scripts/Common/_paths.ps1）
# 4.1 仅重建远景草甸材质 M_OasisMeadow（需渲染）
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/import_oasis.py" -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -nosound -OasisMeadowOnly -NoSourceControl -ExitTimeout=300 -unattended -nosplash -nopause
# 4.2 PCG 图（8 种冷杉 + 5 种 Megaplant 乔木 + 灌木 + 开花虎杖，-nullrhi）
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/import_oasis.py" -AgentMode -nop4 -nosound -nullrhi -OasisGraphOnly -NoSourceControl -ExitTimeout=420 -unattended -nosplash -nopause
# 4.3 局部风材质与实例（含 MI_OrbitalTreeLeaves / MI_OrbitalBushLeaves / MI_OrbitalGroundCover / MI_OrbitalGrass，需渲染）
& $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Orbital/build_orbital_foliage_wind.py" -AllowCommandletRendering -RenderOffScreen -AgentMode -nop4 -nosound -NoSourceControl -ExitTimeout=420 -unattended -nosplash -nopause
# 4.4 在 Lvl_Orbital 重烘 PCG 并保存（-nullrhi）
& $EditorCmdExe $UProject /Game/Battle/Maps/Lvl_Orbital "-ExecutePythonScript=$Proj/Scripts/Orbital/place_oasis.py" -nullrhi -AgentMode -nop4 -nosound -NoSourceControl -ExitTimeout=420 -unattended -nosplash -nopause
# 4.5 真实 D3D12 离线烟测（校验材质/Nanite/NavMesh 告警清零与帧耗时）
Start-Process -FilePath $EditorExe -Wait -ArgumentList "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Orbital"', '-game', '-AgentMode', '-d3d12', '-RenderOffScreen', '-nosound', '-nop4', '-DisablePython', '-OrbitalSmoke', '-UseFixedTimeStep', '-FPS=60', '-ExitTimeout=240', "-abslog=`"$LogDir/OrbitalSmokeRT_Verify.log`""
```
