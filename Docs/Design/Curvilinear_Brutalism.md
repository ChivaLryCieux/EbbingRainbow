# 曲线粗野主义（巨构科幻美学与 Geometry Script 建筑体系）

《虹不我与》后续所有建筑外立面与纪念碑式巨构统一采用**曲线粗野主义**（Curvilinear Brutalism），视觉气质融合《Blackshard》的纯白清水混凝土高反差几何与《沙丘》电影的神圣巨构尺度感。**所有新建粗野主义建筑统一采用基于 UE 5.9 `GeometryScripting` 插件的参数化生成与一键烘焙体系**（`Environment/Architecture/`，基类 [`AERMonumentActor`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentActor.h)），不再手写 `UProceduralMeshComponent` 顶点拼接；早期手写样本 **Oasis Hall** 与 **赤砾星月蚀教堂** 保留为历史参考。

> 黑色夜空下，洁白而沉默的几何巨构矗立在星球上。混凝土从地表舒展，向高处收束。两片巨墙之间，一道窄而深的裂隙让恒星光劈入大殿。

曲线是技法，也是建筑的关键元素。先画出决定轮廓、受力感与视线的曲线，再用曲线生成连续的实体体量。神性来自人在百米巨构前感受到的尺度、秩序、真实厚度与掠射光影。观测站、圣殿、机库、前哨与居所各自拥有明确的功能形态，无须千篇一律地长出教堂尖顶。

## 从三条曲线开始

| 观察位置 | 先画什么 | 在巨构上的构形要求 |
| --- | --- | --- |
| 从地表迎面走近 | 从地面到最高点的轮廓线。让低处舒展，高处收紧，保留入口尺度与压迫感。 | 两翼向高处收束。厚重清水混凝土边柱夹住内退的透明竖窗，坡道或阶梯对准中轴。 |
| 从飞船上俯视 | 平面上的开合曲线。让相邻边线的间距随行进方向张合。 | 天窗裂隙从尖顶向背墙张成喇叭口或偏移光缝，末端留下厚实的实体混凝土压顶。 |
| 沿侧面绕行 | 墙角与屋面相遇的曲线。让相邻两面共享连续曲率，墙脚向外延伸锚入地表。 | 四条脊线带动立面弯曲，飞扶壁或低翼顺着曲面抬升，平滑汇入高耸背墙。 |

大轮廓尽量少用生硬直线；直线集中在需要稳定基准的位置（门槛、对接面、窗棂、阶梯与厚重收顶边）。检查模型时先隐藏灯光与装饰，从远景剪影、高空俯视与近景贴墙三个视角确认曲率、壁厚与光缝仍然清楚可读。

## 《沙丘》级巨构材质与光影准则

- **白色/冷灰清水混凝土承担宏大体量。** 大面留白，依靠真实几何倒角（6–18 cm）与浅凹模板分缝（`CutFormworkGrooves`）在恒星掠射光下勾勒轮廓高光；近看能读到模板缝、拉杆孔与 Substrate 微骨料粗糙度。所有洞口、檐口与转角必须具备真实实体壁厚（通常 80–200 cm），严禁单层纸片薄边。
- **凹陷裂隙 + Lumen 间接光制造神圣感。** 让阴影缝从体量错位或布尔切割中真实凹陷下去，补齐深色内壁（`Recess` 槽位）；烘焙为模块化 `StaticMesh` 后，借助高分辨率 Mesh Distance Field（默认 `2.0x`）与 Lumen Surface Cache，让恒星强光穿过窄缝在混凝土大殿内产生柔和真实的二次反弹光与墙角接触阴影。
- **无色透明玻璃独立分件。** 玻璃退到混凝土边柱或深凹窗框之后，透过玻璃可见的内壁与顶面必须完整；玻璃必须拆为独立子部件并关闭 Nanite（`bEnableNanite = false`），以免半透材质触发 Nanite 不兼容回退。
- **克制的暗金/青铜与暖光导引。** 金属仅用于窗棂、悬吊圣环、结构接头与引导刻度；夜空下以大块黑白体量为主，入口处用有限暖光建立尺度锚点。
- **公转材质铁律。** 建筑随行星公转与自转运动，所有表面必须使用局部空间 Box UV（由 `FinalizeBrutalistSurface` 自动投影，默认 4 m 混凝土模板单元）或 `LocalPosition(Primitive)`，**严禁 `WorldPosition`**。

圣殿室内继续沿用[封闭箱庭与分形细节](../Sanctum/Temple_Interior.md)的空间规则；新外立面以连续曲面、深邃留白与真实倒角为主，分形构件仅作近景焦点点缀。

## Geometry Script 巨构统一生产架构（强制标准）

> **强制约定**：今后新增的所有曲线粗野主义建筑（教堂、观星圣所、行星前哨、机库、巨构遗迹等）**统一基于 `GeometryScripting` 插件与 `Environment/Architecture/` 底座开发**，采用**「参数化源（可逆调形）→ 一键烘焙 Nanite / Lumen / Chaos `StaticMesh` 与可复用蓝图 Actor」**标准流程。

### 核心类与职责（`Source/EbbingRainbow/Environment/Architecture/`）

| 文件 / 类 | 职责 |
| :--- | :--- |
| [`ERMonumentTypes.h`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentTypes.h) | 定义质量档位（`Preview` / `Bake`）、Chaos 碰撞策略（`AutoConvexHulls` / `ComplexAsSimple` / `CustomCollisionMesh` / `NoCollision`）、子部件规格 `FERMonumentPartSpec` 与烘焙配置 `FERMonumentBakeSettings` |
| [`ERMonumentGeometryOps`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentGeometryOps.h) | 曲线粗野主义几何算子库（C++ & 蓝图双暴露）：变截面放样 `AppendCurvedLoft`、路径扫掠 `AppendSweptProfile`、实体加厚 `ThickenShell`、布尔切洞与裂隙 `CutAperture`、体量融合 `UnionSolid`、模板分缝 `CutFormworkGrooves`、棱边倒角 `ApplyBrutalistBevel`、对称镜像 `MirrorSymmetry`、表面收尾 `FinalizeBrutalistSurface`（锐边法线 + 局部 Box UV + MikkT 切线） |
| [`ERMonumentBaker`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentBaker.h) | 编辑器一键烘焙引擎：将 `FERMonumentPartSpec` 列表原地更新或新建为 `UStaticMesh` 资产（开启 **Nanite** + 显式切线 + **Lumen 2.0x MDF** + **HWRT 代理** + **Chaos 碰撞**），支持自动落盘、导出/同步可复用蓝图 Actor（`BP_<AssetPrefix>`）及无头自测 `RunMonumentPipelineSelfTest` |
| [`AERMonumentActor`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentActor.h) | 所有粗野主义巨构的统一 Placeable/Movable Actor 基类：支持编辑期瞬态 `UDynamicMeshComponent` 实时调参预览（绝不脏 `.umap`）、Details 面板一键烘焙与运行时零开销挂载烘焙 `StaticMeshComponent` |

### 标准开发与烘焙流水线

1. **继承基类并锁定功能边界**：新建 C++ 或蓝图子类继承 `AERMonumentActor`，只暴露表达造型意图的 `UPROPERTY`（如尖顶高度、收束指数、天窗宽、墙脚外展、壁厚，标注米单位与范围）。先锁定地坪、入口净空、出生点与对接锚点。
2. **用实体算子构形（`BuildMonumentParts`）**：
   - 先用 `AppendCurvedLoft` / `AppendSweptProfile` 建完整连续壳体；
   - 用 `ThickenShell` 生成真实内外双面壁厚（或直接构造闭合实体）；
   - 用 `CutAperture` 布尔切出所有门廊、窗洞、斜裂隙与天窗（切刀在穿透方向比墙厚多伸出 `10–50 cm` 防共面退化，并把切刀赋予 `Recess` 材质槽 `1`）；
   - `Quality == EERMonumentQualityTier::Bake` 时拉高曲面细分并执行 `CutFormworkGrooves` 与 `ApplyBrutalistBevel`；`Preview` 档可适当降细分保证调形丝滑；
   - 末尾统一调用 `FinalizeBrutalistSurface` 生成锐边法线、局部空间 Box UV（默认 `400 cm`）与 MikkT 切线。
3. **百米巨构合理分件（保障 Lumen 精度）**：
   - 将一座百米级巨构按逻辑拆为 **2–6 个 `FERMonumentPartSpec`**（例如 `MainShell`、`Portal`、`Buttresses`、`Sanctuary`、`Glass`），避免整座巨构塞进单一网格导致 Lumen Surface Cache 与 Mesh Distance Field 分辨率被摊薄；
   - 所有玻璃/透明件拆入独立 `Glass` 子部件，显式设 `bEnableNanite = false`、`bCastShadow = false`、`bAffectDistanceFieldLighting = false`、`bVisibleInRayTracing = false`。
4. **Chaos 碰撞选型**：
   - 含曲面坡道、阶梯与可行走室内通道的主体建筑选 `ComplexAsSimple` 或提供低模 `CustomCollisionMesh`；
   - 独立尖塔、飞扶壁、碑柱等不可入内体量选 `AutoConvexHulls`（凸包分解）。
5. **一键烘焙为 StaticMesh 与可复用蓝图 Actor**：
   - 在编辑器 Details 面板确认 `BakeSettings.OutputFolder`（默认 `/Game/Architecture/Generated`，已在 `Config/DefaultGame.ini` 登记 `DirectoriesToAlwaysCook`；轨道专属建筑也可放在 `/Game/Orbital/Architecture/<Name>`）与 `AssetPrefix`；
   - 点击 **「一键烘焙 StaticMesh (Nanite/Lumen/Chaos)」** 原地更新所有 `SM_<Prefix>_<Part>` 资产并立刻在视口切换为 Nanite + Lumen 实时渲染；
   - 需要跨星球复用或动态生成时，点击 **「烘焙并导出可复用蓝图 Actor」**，生成/更新 `BP_<Prefix>`（同时保留全部参数化属性与烘焙 `StaticMesh` 引用，日后改参重烘零破坏）。
6. **无头逻辑自测**：在编辑器控制台运行 `ER.MonumentSelfTest`，或在命令行执行：
   ```powershell
   . ./Scripts/Common/_paths.ps1
   & $EditorCmdExe $UProject -run=pythonscript "-script=$Proj/Scripts/Common/verify_monument_pipeline.py" -nullrhi -unattended -nop4
   ```

## 历史参考样本 01：Oasis Hall（旧手写曲面管线）

Oasis Hall 为最早确立曲线粗野主义美学比例的参考样本（使用旧 `UProceduralMeshComponent` 生成代码 [OrbitalOasisHall.cpp](../../Source/EbbingRainbow/Orbital/Oasis/OrbitalOasisHall.cpp)，保持运行稳定，新建筑不再仿照其手写 `Patch` 实现）。

在 `Lvl_Cosmos` 世界大纲搜索 **大厅基地**，选中 Actor，按 `F` 聚焦。展开 **Hall → Shape**，先用正视图调尖顶和翼墙，再用俯视图调天窗和压顶，最后从地面看墙脚。参数右侧的重置箭头可恢复默认造型。

| 参数 | 默认值 | 调节范围 | 增大后的变化 |
| --- | ---: | ---: | --- |
| 尖顶高度 | 110 m | 85–145 m | 尖顶和背墙同步升高，保留等高关系 |
| 翼墙曲线指数 | 2.65 | 1.8–3.4 | 离开尖顶后屋面下降更快，塔身显得更纤细 |
| 天窗尾宽 | 31 m | 16–44 m | 喇叭口向两侧打开，靠近尖顶的一端保持约 3.7 m |
| 背墙压顶进深 | 9 m | 5–15 m | 背墙位置固定，实体压顶向前加厚，天窗相应缩短 |
| 墙脚外展 | 12 m | 6–18 m | 四个角沿两条局部轴向外伸展，底部最大总宽随之增加 |

默认形体保留 12 m 宽的门廊、1 m 深的天窗凹口和 88 m 宽的背墙顶沿。操作与验证见 [Oasis 大厅基地](../Orbital/Orbital_Runtime.md#oasis-大厅基地)。

## 巨构验收清单

- **远看剪影**：在黑色夜空与不同行星背景下，轮廓是否一眼可辨建筑用途、主入口与神圣尺度感？Nanite 远景聚簇是否无撕裂？
- **俯看与缝隙**：屋面是否有明确的张合方向？天窗边线、实体压顶与转角是否有真实厚度与倒角，且无布尔破面或穿插？
- **近看光影与材质**：移步时凹陷裂隙阴影与 Lumen 窄缝间接反弹光是否饱满柔和？公转时局部 UV 与混凝土模板缝是否完全稳定不滑动？
- **参数化与碰撞**：修改造型参数 → 瞬态动态预览更新 → 一键重烘 StaticMesh 后，关卡引用与灯光锚点是否完好？步行进出、贴墙移动与 6DOF 着陆 Chaos 碰撞是否顺畅无卡脚？

