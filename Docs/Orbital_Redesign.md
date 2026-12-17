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
   - **生物群系与峭壁分离**：冰川星（`IceBlend = 1.0`）使用 `T_Ice_Diffuse` / `T_Ice_Normal_1` 冰川基底与高光冰盆（Roughness `0.18`–`0.52`），陡坡切入 `T_Rock_2` 暗色基岩峭壁（`0.86`）；赤砾星（`IceBlend = 0.0`）使用 `T_Rock_1` / `T_Rock_2` 火山砂砾与黑曜石岩脊，并在低洼盆地触发地热自发光脉络。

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

---

## 3. 重建与验证命令

```powershell
# 1. 重建两颗星球的确定性高度图
D:\UE_5.9\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe Scripts/Orbital/bake_orbital_heights.py

# 2. 重建并 SM6 验证星球三平面材质
powershell -ExecutionPolicy Bypass -Command ". ./Scripts/Common/_paths.ps1; & \$EditorCmdExe \$UProject -run=pythonscript `"-script=`$Proj/Scripts/Orbital/build_orbital_material.py`" -unattended -AllowCommandletRendering -d3d12 -nosound -nop4 -SCCProvider=None"
powershell -ExecutionPolicy Bypass -Command ". ./Scripts/Common/_paths.ps1; & \$EditorCmdExe \$UProject -run=pythonscript `"-script=`$Proj/Scripts/Orbital/build_orbital_material.py`" -unattended -AllowCommandletRendering -d3d12 -OrbitalVerifyMaterial -nosound -nop4 -SCCProvider=None `"-abslog=`$LogDir/OrbitalMatVerify.log`""

# 3. 编译并执行无头烟测矩阵
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1 -Seed 1 -Mode Orbital
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1 -Seed 8 -Mode Orbital
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1 -Seed 42 -Mode Orbital
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1 -Seed 1 -Mode View
powershell -ExecutionPolicy Bypass -File Scripts/Orbital/orbital_smoke.ps1 -Seed 8 -Mode Campaign
```
