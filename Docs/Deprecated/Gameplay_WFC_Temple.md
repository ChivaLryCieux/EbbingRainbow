# 清水混凝土神殿 · WFC 场景实验

> **状态：早期 WFC 场景实验归档（源码已迁入 `Source/EbbingRainbow/Legacy/WFC/`）**。《虹不我与》现已正式定位为**UE 5.9 太空 FPS + RPG 游戏**（玩法参考《元气骑士》《雨中冒险 2》《星际拓荒》，当前核心关卡 `Lvl_Cosmos`），详见根目录 [`README.md`](../../README.md) 与早期原型总档案 [`Legacy_Prototypes.md`](Legacy_Prototypes.md)。

直接打开 `/Game/Battle/Maps/Lvl_ConcreteArena`，按 Play。战斗开始后按 **Home** 拉到全景，全景会暂时收起头顶名牌，保留阵营底盘与先攻栏。按住中键调整观察角度，滚轮回到战术视距并恢复名牌。关卡在开局生成，编辑器静态视口里没有完整神殿。大厅、航线入口和自然岛保持原状。

| 种子 | 构图 | 建议观察位置 |
| --- | --- | --- |
| `1` | 环庭 Cloister | 日蚀。侧后方有缺口的双层巨环与中心下沉光井呼应，低角度冷光投出长影 |
| `6` | 轴殿 Nave | 倒殿。沿主轴登高，转向侧后方看上下对峙的倒置神殿、悬柱与光缝 |
| `12` | 叠桥 Crossing | 折阶。近处两座可通行桥高差 4.8 米，远处的石阶沿三个重力方向折返 |

在项目根目录用 PowerShell 固定种子启动。省略 `-ArenaSeed` 可随机开局，使用航线进入时沿用遭遇种子。

```powershell
. ./Scripts/Common/_paths.ps1
Start-Process -FilePath $EditorExe -ArgumentList @(
    "`"$UProject`"", '"/Game/Battle/Maps/Lvl_ConcreteArena"', '-game', '-ArenaSeed=12'
)
```

`-ArenaGenerator=3` 可显式指定神殿。用 `0` 对照之前的体素场，`1` 对照旧中庭，`2` 是自然岛。默认保留关卡的天空、雾和曝光，游戏世界缺少方向光时按构图补方向光。原有 `-Atmo` 仍可单独启用。

## 黑白与虹

混凝土的浅灰、近黑的柱脚和银白花树形成明度对比。日晷附近的光谱投影会沿实际台面、踏步缓慢移动，视点靠近时淡出。外殿内环、少量花瓣与巨构上的细小切面保留虹彩。投影来自世界坐标材质，场景没有做真实光线色散模拟。

[TempleVista.cpp](../../Source/EbbingRainbow/Legacy/WFC/Temple/TempleVista.cpp) 在棋盘下方生成沉没柱廊，在更远处分组布置约 204 米高的巨墙。三个主题各有一处侧景，部分石块通过材质缓慢浮动。所有这些远景都关闭碰撞、导航与投影，避免遮暗棋盘。异常重力只作用于场景表现。

## 随机路线与构图

每个遭遇种子先抽取建筑构图，再独立抽取路线。三类构图都可用于以下三种路线。表内为 `-ArenaSeed` 示例。

| 路线 | 走法 | 环庭 | 轴殿 | 叠桥 |
| --- | --- | --- | --- | --- |
| Fork 分流 | 两翼各自决定转弯位置，部分支路延伸到最外圈 | 1 | 5 | 12 |
| Braid 折返 | 两端分别向相反的外角折返，封住直接截断折返的横向出口 | 21 | 4 | 10 |
| Rift 裂谷 | 两侧各有一座跨过空格的长桥，一高一低。叠桥构图中另有两座中央长桥 | 20 | 6 | 101 |

规划层记录相邻开口及跨空桥的真实端点。叠桥交叉处没有换层节点。每个候选都要通过全图连通检查，然后逐一移除任意一座非出生庭院，检查东西两队之间是否仍有路可走。该检查只保证庭院图的连通性，不模拟战斗中角色占位或技能封路。水池遇到外侧楼梯会顺着通路退到尽头，屏风和矮墙也会避开长桥口。

## 生成流程

- [TemplePlan.cpp](../../Source/EbbingRainbow/Legacy/WFC/Temple/TemplePlan.cpp) 在 76 米见方的战场里布置 5×5 个庭院位置。每格的 61 个候选包括空场，以及四种标高与十五种开口组合。先约束出生台、两条侧路和高点，再按最少候选优先坍缩，传播相邻开口、标高约束，矛盾时回溯。可选庭院至少一条连接指向离主路更近的格子。每次固定构图与路线类型，最多求解 12 个候选，用目标占地、相邻平台面积差、标高、支路、两侧出口和地标间距评分。只实例化最高分方案，同分保留较早者。日志中 `choice` 为一基序号。旧版种子在本版仍保留构图类型，布局可能改变。
- `FitCourts` 单独使用从种子派生的随机流，沿四个方向分别确定庭院边界。小台、狭长廊台、开阔庭院和缺角平台共享路口坐标。最小落脚台为 6.8 × 6.8 米，四角采样点沿两轴距台沿至少 1.3 米。花园面积至少为最小落脚台的三倍，遇到环庭光井退台时改选侧翼。相邻台面会为楼梯让出至少 5.6 米，缺角避开通道，东西出生台等大。修改平台尺度时关注 `MinReach`、`MinFlight` 和 `FFootprint::Mouth`。
- [TempleGenerator.cpp](../../Source/EbbingRainbow/Legacy/WFC/Temple/TempleGenerator.cpp) 按两端的实际台沿拼接整片台地、窄桥或 14 级楼梯。单格只有一个可走标高，叠桥用留空中心上的两条独立长跨实现。外殿、天际柱列和光井属于远景，没有导航和拾取碰撞。侧庭分置花坛和浅水池，另一座庭院嵌入日晷刻度。矮墙和屏风优先放在封闭边，狭窄落脚台留空。建筑与植被按网格和材质批量实例化。
- [BattleArena.cpp](../../Source/EbbingRainbow/Legacy/Battle/Arena/BattleArena.cpp) 构建动态 Recast 后检查各段路径长度、桥中点、庭院四角和两队阵位。失败走原有换种重试，日志中的 `Arena ready. Seed` 为实际使用的种子。通路检查覆盖规划的路径，未对所有可点击位置做穷举。
- [build_temple_surface.py](../../Scripts/WFC/build_temple_surface.py) 生成 `/Game/WFC/Temple/M_TemplePrecast`，使用已有 Megascans 混凝土纹理、世界投影、2.4 × 1.2 米分缝和立面拉杆孔。材质资产已生成，平时无需运行此脚本。改材质时用 UE Python 和 `-RenderOffscreen` 编译，脚本会重建该材质节点。
- [build_temple_inlay.py](../../Scripts/WFC/build_temple_inlay.py) 生成 `M_TempleInlay`，供金属嵌条和池面共用。池面用动态材质参数控制色彩、粗糙度和微波法线，池沿下方的实体底座负责碰撞。

## 桥体与银树资产

[model_temple_bridges.py](../../Scripts/WFC/model_temple_bridges.py) 用 Blender 后台生成三个桥底模块，输出至 `Saved/Temple/`。[import_temple_bridges.py](../../Scripts/WFC/import_temple_bridges.py) 通过 UE Python 导入并绑定材质。工程中已包含成品，开局直接加载。每个模块顶面中心为原点，本地 X 跨度 10 米、Y 宽 4 米，运行时按台沿间距和桥面宽度缩放。宽廊采用三道拱肋，窄桥用悬臂翼板，长桥用镂空桁架。叠桥上层跳过深桥底，保留下层净空。桥底实例无碰撞，导航使用桥面。日志 `kits` 依次是拱肋、翼板、桁架数量。


工程内已包含树网格和材质。仅在修改资产时，先用 Blender 后台执行 [model_temple_tree.py](../../Scripts/WFC/model_temple_tree.py) 生成 `Saved/Temple/SM_TempleSilverTree.fbx`。再用 UE 编辑器的 `-ExecutePythonScript`、`-RenderOffscreen` 运行 [build_temple_eclipse.py](../../Scripts/WFC/build_temple_eclipse.py)，这会重新导入树、生成树皮和花瓣材质、悬石材质、光谱材质并重建混凝土材质。另开一次编辑器以同样的参数执行 [verify_temple_assets.py](../../Scripts/WFC/verify_temple_assets.py)，检查树和桥体的材质槽、桥体尺寸与七种材质的着色器编译。

## 自动验证

编译 `EbbingRainbowEditor Win64 Development` 后执行以下命令。无头测试不会截图。

```powershell
& ./Scripts/WFC/temple_smoke.ps1
& ./Scripts/WFC/temple_smoke.ps1 -SkipPlan -Seeds 12,101
& ./Scripts/WFC/temple_smoke.ps1 -SkipPlan -Seeds @() -NavSeeds 4096
```

第一条命令运行 `EbbingRainbow.WFC.Temple.Plan`，重复求解 4,096 个种子，检查候选排序、九种组合、通路冗余与含浮动余量的远景包围盒。连接图按格位、开口与跨空桥端点去重，忽略标高、平台尺寸和装饰，镜像及旋转会分开计数。之后依次进入五个代表种子的实际关卡，要求首轮生成成功、导航校验通过、8 人进入先攻队列、全景名牌计数从 8 到 0 再回到 8。第二条只检查指定种子的实际关卡。

第三条用一个无头游戏进程，从种子 1 开始逐个重建场景与 Recast，校验规划路径、落脚点与阵位。每个种子只试一次，失败记录原种子。该检查复用同一个场景，不重新跑每场战斗。日志在 `Saved/Logs/TemplePlan.log`、`Saved/Logs/Temple_<种子>.log` 与 `Saved/Logs/TempleNav.log`。
