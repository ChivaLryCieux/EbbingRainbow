# UE 5.9 编码规范与避坑清单

本文保存修改代码和资产脚本前需要核对的具体约束。目录职责见[架构与源码地图](Architecture.md)，构建与验证命令见[开发与自动化](Development.md)。

1. **UE 5.9 编译与 API 约束**  
   Target 启用 `BuildSettingsVersion.V8`（`IncludeTestsFolder = false`）与 `EngineIncludeOrderVersion.Unreal5_9`。`FormatStringSan` 严格要求 `%d` 传 32 位整型，`UE_ARRAY_COUNT` 等 `size_t` 须 `static_cast<int32>`；已弃用的 `TIsArray` 改用 `UE::CArray`；PIE 新委托位于 `Editor/EditorEngineDelegates.h`（`UE::Editor::PIE`）。

2. **PIE WorldContext 陷阱**  
   `GEngine->GetCurrentPlayWorld()` 在 `FTSTicker` 等非 PIE 栈可能返回 `nullptr`，凡 PIE 可触达的调用必须显式传 `WorldContext`。

3. **模块与旧案隔离**  
   `EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 用模块相对路径。`Sanctum/` 与 `Orbital/` 禁止依赖 `Legacy/`；`Legacy/` 已通过 `SkipSourceDirectories` 退出编译与 UHT，仅作源码备份。旧案资料见[归档索引](../Deprecated/README.md)。

4. **打包烹饪（`Config/DefaultGame.ini`）**  
   字符串 / 软引用目录必须列入 `DirectoriesToAlwaysCook`，`OpenLevel` 地图必须列入 `MapsToCook`。新增资产路径时同步检查配置，不假设编辑器能加载就代表打包可用。

5. **Slate `SLATE_ARGUMENT` POD 初始化**  
   指针、数值、bool、枚举必须在 `SLATE_BEGIN_ARGS` 初始化列表赋默认值；`MakeCustomVerts` 统一通过 `ERUI::GetWhiteTexture()` 获取纹理句柄。

6. **UMG 复合字体与控件树**  
   字体统一使用 `/Game/UI/Fonts/F_ERUI_Composite` 或 `UERUITheme::GetFont()`；C++ 兜底建树放 `RebuildWidget()`；运行时不得覆盖 Designer 手调布局。

7. **第一人称 AnimBP 绑定**  
   `/Game/Variant_Shooter/Anims/ABP_FP_Weapon` 内部会尝试 Cast 旧类。`ASanctumCharacter::BindFirstPersonAnimRefs()` 在 `SetAnimInstanceClass` 时临时设置 `bUseRefPoseOnInitAnim = 1`，直接注入 `First Person Camera` 与 `First Person Mesh`，保持零 `Legacy/` 依赖；不要恢复旧 Cast 链。

8. **Python 材质图、只读位与地图复制**  
   提取 UV 分量用 `DotProduct(uv, (1,0)/(0,1))`，不要使用无效的 `ComponentMask` 路径；保存 `.uasset` 前清理只读位。资产生成脚本应幂等，并对保存或回读结果做断言。复制 `.umap` 必须使用编辑器 `duplicate_asset`，禁止文件系统直接拷贝。

9. **随机流、表现与模拟**  
   楼层规划、室内 `DetailSeed`、事件、掉落与表现使用独立随机流。显示层不得消耗会改变玩法模拟的随机数；修改装饰不得影响规划、可达性或藏品结果。

10. **调试隔离与验证**  
    调试命令 / CVar 加 `#if !UE_BUILD_SHIPPING` 或 `ECVF_Cheat`，测试放 `Tests/`。C++ 改动按最小层级编译并运行对应无头烟测，最终全量构建；NullRHI 结果不用于宣称实际渲染帧率。

11. **UI/UX 美学铁律**  
    **除非当前任务就是在改 UI 或用户明确要求，禁止自作主张往 HUD 里加东西。** 坚持「自解释的 UI/UX，使用图形而非文字」：实时 HUD 禁止长句说明、操作教学框和播报提示。战斗状态、交互与方向统一使用极简几何图元、键帽图标、数字刻度、进度条、色彩语义和世界空间标记；精炼文字只用于藏品三选一、大厅终端等全屏功能面板。

12. **空间验收**  
    圣殿房间和走廊必须拥有完整地坪、实体墙与顶盖；未用门洞以同厚墙体封闭，圆孔 / 顶槽接背室或挡板。主要行走面和掩体与装饰碰撞分离。详细尺寸、地标和回望验收见[圣殿空间设计](../Sanctum/Temple_Interior.md)，Oasis 性能边界见[轨道重构设计](../Orbital/Orbital_Redesign.md)。

13. **公转关卡材质必须使用局部采样**：随公转根移动的可见表面（建筑、圣匣室内、植被、特效），纹理、噪声、法线和风场禁止使用 `WorldPosition`，改用材质默认 UV 或 `LocalPosition(Primitive, ExcludeOffsets)`；`WorldAlignedTexture` 也要接入该局部坐标，法线则转到同一局部空间。公转速度可达数十米每秒（圣匣约 42 m/s、Oasis 约 57 m/s），世界坐标采样会表现为纹理高速流动或植被抖动。共享材质不能直接修改时，在 `/Game/Orbital/` 建局部化副本并在轨道路径逐槽替换（参考 `FSanctumBuilder` 的轨道材质开关与 `Scripts/Orbital/build_orbital_material.py`），并确认轨道烟测通过。详见[轨道运行架构](../Orbital/Orbital_Runtime.md#第五轨道的圣匣)。

14. **新增玩家枪械** 统一使用 [ASanctumProjectileWeapon](../../Source/EbbingRainbow/Sanctum/Combat/SanctumProjectileWeapon.h)。优先在 `DT_Weapons.csv` 加行，专用持枪类也继承该基类。弹形只控制表现，枪口对齐、开火时序、速度继承和整发结算由基类统一处理。接入步骤及烟测见[武器开发指南](../Systems/Weapon_Pipeline.md#新增玩家枪械)。

15. **关卡新增内容预览约束**  
    往关卡新增视觉或结构内容时，至少提供仅编辑器可见的瞬态预览组件（`RF_Transient | RF_DuplicateTransient | RF_TextExportTransient` 且 `bIsEditorOnly = true`），与运行时共用同一份几何数据与材质资产，确保编辑器视口预览与 PIE 一致且不弄脏 `.umap`；**只有用户明确要求做成 Actor 以便手动调整时**，才做成关卡中可摆放的持久化 Actor。

16. **曲线粗野主义巨构建筑统一采用 Geometry Script 烘焙体系**  
    新建曲线粗野主义巨构建筑统一继承 [`AERMonumentActor`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentActor.h)（`Environment/Architecture/`），使用 [`UERMonumentGeometryOps`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentGeometryOps.h) 进行参数化实体建模与局部 Box UV 收尾，编辑期以瞬态 `UDynamicMeshComponent` 调参预览，定版后通过 Details 面板或 [`UERMonumentBakeLibrary`](../../Source/EbbingRainbow/Environment/Architecture/ERMonumentBaker.h) 一键烘焙为带 Nanite + Lumen MDF + Chaos 碰撞的模块化 `UStaticMesh` 及可复用蓝图 Actor（透明玻璃件须单独拆分且关闭 Nanite；输出目录保持在 `/Game/Architecture` 或 `/Game/Orbital` 等 `DirectoriesToAlwaysCook` 路径内）。详情见[曲线粗野主义](../Design/Curvilinear_Brutalism.md)。
