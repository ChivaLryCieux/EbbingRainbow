# Ebbing Rainbow（虹不我与）

> **UE 5.9 太空开放世界 FPS + RPG 游戏**：《虹不我与》是以太空为舞台的第一人称射击与角色扮演游戏，当前核心关卡为 `Lvl_Cosmos`，视觉参考《Blackshard》的清水混凝土巨构、高反差黑白空间与克制的虹彩点缀。未来演进方向参考《泰拉瑞亚》，围绕**永久成长的随机化太空开放世界**持续扩展：引入模块化科幻吸附建造、更多地表 FPS 与驾驶 Skiff 迎战的巨型太空 Boss、多样化武器/饰品流派及可入驻基地的 NPC 系统，详见[未来开发方向](Docs/Design_FutureDirection.md)。

项目早期尝试过多种玩法原型，均已归档（见[归档索引](Docs/Deprecated/README.md)）。当前 `Source/EbbingRainbow/Legacy/`（已通过 `SkipSourceDirectories` 退出编译，仅作源码备份）仅保留两项等待后续实装的参考模块：**Relic 遗物围棋卡牌解谜**（`Legacy/RelicDeck/`、`Legacy/UI/RelicDeck/`）与**风声音效**（`Legacy/WindAudio/`）。

## 快速开始

环境要求：**Windows、UE 5.9、Git LFS**。在工程根目录执行：

```powershell
git lfs install
git lfs pull
powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
```

- 用 UE 5.9 打开 `EbbingRainbow.uproject`，进入核心关卡 `/Game/Battle/Maps/Lvl_Cosmos`。Play 后先显示复用 `WBP_HallHUD` 的标题前端，点「继续游戏」或「开始新游戏」都直接接管玩家控制器进入 HUD；游玩中按 `Esc` 打开同一暂停界面。默认从 [Oasis 大厅基地](Docs/Gameplay_Sanctum.md#轨道关) 出发，沿主绿道穿过巨构门框抵达中央破败停机坪上的 Skiff 飞船（机头正对生态筒大门与天球 Boss），可前往第五轨道的[圣匣](#第五轨道的圣匣)。按 `B` 开关背包（50 格，同类堆叠上限 999），按 `K` 回到出生点并让飞船归位到停机坪。
- **调试模式（非 Shipping 构建）**　在 `Lvl_Cosmos` 游玩时按 `Esc`，在暂停菜单的调试面板点击「开启无敌与无限体力」。喷气背包燃料会立即补满，推进、加速和制动都不再消耗燃料。关闭后恢复正常受伤和燃料消耗。
- `Lvl_Woodland`、`Lvl_Sanctum` 是**场景测试关卡**，用于单独测试林地与圣匣场景，不属于当前核心关卡流程。其中 `Lvl_Sanctum` 可直接点击 Play，或用 `& ./Scripts/Sanctum/play_sanctum.ps1 -Seed 1`，在原点生成与轨道圣匣同一套代码、同一套房间陈设与交互构件的圣匣场景。试炼打完不会跳关或触发事件。
- 固定种子 `10` 可在 `Lvl_Sanctum` 场景测试关卡体验双渠水钟厅、石碑档案馆与回声剧场：`/Game/Battle/Maps/Lvl_Sanctum?SanctumSeed=10`。
- **Arena 试验场** `/Game/Battle/Maps/Lvl_Arena` 专门测试武器、可重复召唤的无人机与原创 Boss「女王」：在出生点终端按 `F` 召唤敌人或打开全部武器库，越过琥珀刻度线唤醒女王；详见 [Arena 与女王 Boss](Docs/Arena_Boss.md)。
- 完整键位与规则见[试玩指南](Docs/Gameplay_Sanctum.md)；克隆依赖、可选插件与构建说明见[开发与自动化](Docs/Development.md)。

## 当前开发主线：太空关卡场景

当前开发与验收以 **`Lvl_Cosmos` 及其圣匣**为主。`Lvl_Woodland`、`Lvl_Sanctum` 是场景测试关卡，可单独打开测试对应场景，不属于核心关卡流程。

| 入口 | 当前用途 |
| :--- | :--- |
| **`Lvl_Cosmos`** | 核心关卡。探索 Caldera、Oasis、Glacier、Meridian，也可前往[第五轨道的圣匣](#第五轨道的圣匣)挑战随机箱庭。终试炼完成后目前没有额外事件或跳关。 |
| `Lvl_Woodland` | 场景测试关卡。单独测试林地场景。 |
| **`Lvl_Sanctum`** | 场景测试关卡。使用同一个 `ASanctumEncounter`、楼层规划和场景装配，无需先进入轨道；相同 `SanctumSeed` 会得到相同的圣匣楼层与房间陈设。 |

太空场景采用“星系坐标组织天体、天体局部坐标组织地表与舱内物件”的结构，覆盖球面高度图、任意法向重力、参考系连续切换、离心生态筒和局部内容流送。实现接入见[轨道运行架构](Docs/Orbital_Runtime.md)，地形、建筑、植被与性能方案见[轨道重构设计](Docs/Orbital_Redesign.md)。

> **公转关卡材质铁律：随公转移动的可见表面，纹理、噪声、法线和风场必须使用局部 UV 或 `LocalPosition(Primitive)` 采样，禁止使用 `WorldPosition`。** 公转会让世界坐标每帧变化，造成纹理高速滑动或植被抖动。共享材质不能直接改时，在 `/Game/Orbital/` 生成局部化副本，并在运行时逐槽替换；具体做法见[轨道运行架构](Docs/Orbital_Runtime.md#第五轨道的圣匣)与[编码规范](Docs/Coding_Guidelines.md)。

### 第一轨道的赤砾星 · 月蚀教堂

沿赤砾星的橙红色沙丘和陨石坑飞向北极，可以看到两座高低错落的尖顶。沿 52 级长阶穿过七层退进的拱门，屋脊天窗一直延伸到祭台后的竖窗。两侧的曲面扶壁和内凹玻璃窄窗采用[曲线粗野主义](Docs/Design_CurvilinearBrutalism.md)设计。教堂随星球公转、自转，地壳破裂时随所在区域的岩板一起运动。

在 `Lvl_Cosmos` 的世界大纲里展开 **Planet_Caldera**，选中 **Caldera | 月蚀教堂**，按 `F` 聚焦。教堂是独立 Actor，保持它直接挂在行星下即可随星球运动。

| 想调整的内容 | 在编辑器中的操作 |
| --- | --- |
| 位置、朝向和大小 | 用 `W` 移动、`E` 旋转、`R` 缩放。点击 **贴合赤砾星表面**，让教堂沿星面扶正，最低一级台阶接地。手动倾角留到贴合后再调。 |
| 建筑轮廓 | 在教堂的 **Chapel → Shape** 调整正面尖顶高度、后殿抬升、扶壁外展、天窗最大宽度和台阶底宽。 |
| 夜间补光 | 教堂的 **Chapel → Lighting → 夜间侧光强度** 默认为 **0**。需要侧光时可调高。门廊灯和祭台灯独立工作，只有祭台光环使用自发光材质。 |
| 地表颜色 | 在行星的 **Orbital → Caldera** 调整地表亮度、饱和度和染色。想让红砂更暗、更沉稳，可先试亮度 `0.7`、饱和度 `0.8`。 |
| 自转与破碎预览 | 选中行星，搜索 **自转速率**。当前为 5°/秒，72 个模拟秒转一圈，设为 0 停转，负值反转。切换 **Caldera Preview Mode** 可对照完整与破碎地表。 |

恒星主点光开启全局动态阴影。可见光球半径为 2250 米，有效发光半径为 600 米。为避免公转、自转与高速驾驶 Skiff 时远处点光立方体阴影纹素过粗引发锯齿闪烁，运行时在视点 `2.2 km` 内通过互补光函数将直射光与阴影切分到相机居中的 VSM Clipmap 方向光组件（`LocalSolarSun`，关卡仍保持 `0` 个 `ADirectionalLight` Actor）。按 `Alt+4` 切到光照视图观察投影。开场时北极地面背光，教堂上部仍可能被恒星照亮。详见[摆放与调色](Docs/Orbital_Runtime.md#赤砾星的月蚀教堂和地表颜色)和[光照与帧率测试](Docs/Orbital_Runtime.md#编辑器持久化光照)。在工程根目录运行 `& ./Scripts/Orbital/solar_shadow_bench.ps1` 可复测，汇总表写入 `Saved/Profiling/SolarShadowBench.csv`。

### 第三轨道的冰川星 · 永昼之海

沿冰川星的暖白主环飞向背光面，可以看到冰川星的影子落在金色细丝上，随潮汐变宽或收窄。**星环正反两面都能着陆和步行**，脚下的冰层厚 2 米，重力为 0.065 G。两道暗带仍是实心冰层，驾驶 Skiff 换面时要绕过内缘或外缘。

在风暴眼附近减速穿过云壳，远处的冰原和建筑逐渐隐入深蓝浓雾。抬头时，**云壳完全遮住星空**，琥珀黄与青蓝色的流纹和从太空看到的一样。停在黑塔旁的浮冰泊位，可以观察完整的 180 秒潮汐周期。退潮时，横桥、第二座塔和沉城街区依次露出云海，塔顶和浮冰始终留在云壳内。

**调整星环大小**　在 `Lvl_Cosmos` 中选中 `Planet_Glacier`，在细节面板的 `Orbital → Planet` 下分别调整「星环内半径」和「星环外半径」。类默认值分别为 400 米和 760 米，关卡实例可单独设置。详见[行星开发方案](Docs/Design_OrbitalPlanets.md#3-冰川星--永昼之海)。

以下四个**奇观构想尚未实装**，建议优先试做环上神殿与沉城苏醒。

- **环上神殿**　在星环两面散布残缺的黑色神殿，玩家沿环面低重力跳跃，绕过边缘寻找倒悬的入口。
- **天环投影**　当恒星、星环和沉城对齐时，巨大的弧形阴影从云海扫过塔群。
- **逆流冰瀑**　涨潮时，冰晶与碎冰被上升气流从裂谷托起，汇入高空的星环。
- **沉城苏醒**　退潮末期，街区灯带从两座塔向城市中心依次亮起，中央巨构随之启动。

### 第四轨道的子午环站

子午环站（`Meridian`）的大小两个轮式舱段采用周期性大面积玻璃与实墙交替围护：**除了桁架全透明 → 左右透明、上下不透明 → 全不透明 → 上下透明、左右不透明 → 全透明**，并在上下左右四向规律开设少量出入口（每轮 12 处，四向各 3 处、呈三重旋转对称）。大小轮之间架设 **3 条对称径向激光滑索**（位于 `60° / 180° / 300°`，与三条桁架臂保持 `60°` 夹角错开），瞄准光束按 `F` 即可往返穿梭大小轮。详见[第四轨道的子午环站](Docs/Orbital_Runtime.md#第四轨道的子午环站)。

### 第五轨道的圣匣

**圣匣（Reliquary）** 是一座边长 800 米的立方体巨构，沿星系最外圈公转，始终保持同一朝向。六面玄武岩外壳上，方形凹槽层层嵌套，形成分形浮雕。外壳与泊位固定，内部则按本局种子生成一座有 7、9 或 11 个房间的圣殿。

1. **从太空入港**　在 `Lvl_Cosmos` 点击 Play，按住 `Tab` 在星图最外圈找到双层方框。驾驶 Skiff 飞向两道竖向亮边之间的方形入口，沿灯线驶入泊位。停稳后按 `F` 离船，穿过人工重力区的低廊即可步行进入降临室，全程无需传送或切换地图。
2. **沿支路取印**　穿过内门后，`Tab` 显示圣殿地图。避开或击落轻重无人机，靠近金色钥匙按 `F` 开启试炼。躲开共鸣环和弹幕，击碎全部浮印，拾取黑白立方体选择藏品。两条支路任选其一取得印记，即可开启终门。
3. **打完仍留在圣匣**　终试炼完成后目前不会触发事件，也不会自动跳关；圣匣保持可活动，可原路返回飞船。生命和藏品强化随角色带回太空，圣匣内的击杀与共鸣压力单独计算。中途离开再折返，已击败的守卫不会重生，试炼进度和未拾取的藏品也会保留。

开发时可退到泊位内门外至少 10 米，在控制台输入 `Orbital.ReliquarySeed 10` 单独刷新箱庭。请使用与当前布局不同的正整数。换种会重置守卫、试炼、门禁和未拾取的掉落，保留已选强化与信标进度。详见[圣匣试玩指南](Docs/Gameplay_Sanctum.md#第五轨道的圣匣)和[生成与流送机制](Docs/Orbital_Runtime.md#第五轨道的圣匣)。

圣匣外壁六个面上还分布着 **24 根可手动编辑并自动吸附正交的能量柱**（每面 4 根，`AOrbitalReliquaryPillar`），复用生态筒的 `NS_Zipline` 激光滑索系统构成 **46 条激光边**：24 条垂直光束、18 条面内两两连线，以及 4 条跨棱连线（将 `+Z / +Y / -Z / -Y` 四个侧面/顶底面首尾相连成闭环；正反面 `-X / +X` 暂不与其他面相连）。在 `Lvl_Cosmos` 大纲的 `圣匣 / 能量柱` 文件夹中拖动柱体即可微调并自动正交吸附，详见[圣匣能量柱与跨面滑索](Docs/Orbital_Runtime.md#圣匣能量柱与跨面滑索)。

## 未来开发方向（演进规划）

> 现行代码与关卡内容仍以当前太空探索、第五轨道圣匣与 `Lvl_Arena` 试验场为基线；以下为已确定的中长期演进方向，完整架构映射与分阶段路线见[未来开发方向：随机化太空开放世界](Docs/Design_FutureDirection.md)。

- **随机化太空开放世界（参考《泰拉瑞亚》）**：在现有 `Lvl_Cosmos` 无缝公转星系上引入世界种子（`WorldSeed`）、小行星带与漂流残骸、多星球随机箱庭遗迹，以及日珥暴、流星坠落、集群侵袭等动态星系事件。
- **永久成长世界**：从单局重置逐步演进为「世界存档 + 角色存档」模式；死亡回 Oasis 或行星前哨复活，建筑、背包、装备、NPC 与世界阶段里程碑永久保留。
- **模块化科幻吸附建造**：以天体局部坐标系（`AOrbitalOrbitPivot`）与局部材质为底座，支持在 Oasis 主基地与各行星搭建结构舱室、制造工作台、星际传送锚点、NPC 居住舱与 Boss 战前工事。
- **多样化 Boss（含驾驶 Skiff 太空巨型 Boss）**：延续 `AQueenBoss` 分件程序化管线，扩展地表/箱庭 FPS Boss，并升级 `AOrbitalSkiff` 机载武装以迎战百米级太空巨型 Boss，通过击败关键 Boss 推进星系世界阶段。
- **武器多流派与 NPC 系统**：扩展实弹、光束、爆炸、近战/钩爪与浮游无人机等武器流派及可合成饰品；在星系中发现与接引不同职能的 NPC 入驻合规居住舱，结合天体偏好驱动跨星前哨建设。

## 散布在星系各处的武器（开发规划）

武器设计参考《遗迹2》，计划让玩家在 `Lvl_Cosmos` 探索时发现几十把各有来历的原创枪械。**每把枪都要有值得记住的发现地点和射击方式。** 例如，玩家等赤砾星的岩板对接，走到隐藏的维护平台，找到散射枪「错层」。拿到枪后，同样的节奏也能用在战斗中。连续开火时弹束散开，等两片护板合拢再打，就能集中火力命中远处的无人机。

制作时，先为每个武器家族精修一把母型，再用 Blender 参数化生成枪体与活动件。UE 导入脚本负责校验握点、枪口和材质，武器共用持枪与换弹动作，通过数据表配置攻击方式、数值和星系发现点。这样，同一套握姿可以支撑多种外形和射击节奏。

**当前进度**　游戏已接入全自动步枪。首批计划用现有步枪验证数值迁移，用库存手枪验证切换与握姿，再用「错层」走通从建模到拾取的全过程。详见[星系武器开发指南](Docs/Design_WeaponPipeline.md)。

## 主题曲《第五轨道的回信》

[试听完整版 · 2 分 56 秒](Art/Audio/FifthOrbit/SW_FifthOrbit.wav) · [游戏循环版 · 2 分 51 秒](Art/Audio/FifthOrbit/SW_FifthOrbit_Loop.wav) · [分轨 MIDI](Art/Audio/FifthOrbit/FifthOrbit.mid)

从 Oasis 发出的四个音 **D–A–C–B**，在第五轨道等到回信。开头的玻璃泛音像断续的信号，约 0:15 时独奏小提琴把它连成旋律。到 1:55，圆号在低八度重现这句旋律，弦乐向上展开，长号和定音鼓托住低音。尾声又只剩下几声遥远的回响。

进入 `Lvl_Cosmos` 后，主题曲从 Oasis 一直伴随太空探索。遇敌时音乐会让出一些音量。步行越过圣匣泊位内门，主题曲淡出并暂停，管风琴、圣咏和试炼音层接手。离开圣匣后，主题曲从暂停处续播。可用 `ER.Music.Volume` 调节总音量，或用 `ER.Music.Mute 1` 静音、`ER.Music.Mute 0` 恢复。

### 制作方式

1. **作曲与配器**　[Python 乐谱](Scripts/Audio/fifth_orbit_score.py)以八分音符为单位写出 96 小节的 6/8 拍乐曲，沿用圣咏的 D 多利亚调式。逐句编排速度、力度与连奏，并导出含速度变化的 14 个乐器轨。
2. **音色与空间**　[渲染脚本](Scripts/Audio/generate_fifth_orbit.py)使用 NumPy 和 SciPy 合成声音。弦乐叠加琴体共鸣、揉弦和换把滑音，铜管随吹奏力度增加高次谐波。各声部按舞台位置混合，再用程序生成的立体声脉冲响应做卷积混响。全曲未使用外部录音、采样库、外部 MIDI 或神经音频模型。
3. **循环与接入**　完整版保留最后两小节的收束。游戏版在第 94 小节结束后回到开头，把自然衰减的余响叠回首拍，导出为 48 kHz、16 位立体声 WAV。[导入脚本](Scripts/Audio/import_fifth_orbit.py)只将循环版保存为 `/Game/Audio/Music/SW_FifthOrbit_Loop`，由[音乐子系统](Source/EbbingRainbow/Audio/ERSacredMusicSubsystem.cpp)控制播放。

修改乐谱后，在工程根目录重新渲染。第二条命令通过已打开的 UE 编辑器更新游戏资产。

```powershell
uv run --no-project --with numpy --with scipy --with mido python Scripts/Audio/generate_fifth_orbit.py
python -m steeragents py (Resolve-Path Scripts/Audio/import_fifth_orbit.py).Path
```

## 美术与交互方向

**建筑外立面统一采用[曲线粗野主义](Docs/Design_CurvilinearBrutalism.md)。** 曲线既是技法，也是关键元素。墙脚向外舒展，墙面向高处收束，洁白的清水混凝土之间嵌入透明玻璃。深凹的裂隙让光影勾出结构。在星球的黑色夜空下，连续曲面与巨大的尺度赋予建筑教堂般的神性。

**Oasis Hall 是第一个标准样本。** 后续建筑用少量参数控制轮廓、曲率与开口，保留各自的用途和辨识度。在 `Lvl_Cosmos` 中选中「大厅基地」，展开 **Hall → Shape** 即可调形。参见[造型参数与验收](Docs/Design_CurvilinearBrutalism.md#标准样本-01-oasis-hall)。

- **圣殿室内**：严格封闭的室内边界、可见且可抵达的地标、可回望的多层路线；远行看轮廓，交战读构造，近看有分形粗野主义细节。详见[圣殿空间设计](Docs/Design_TempleInterior.md)与[素材及构件登记](Docs/Sanctum_Art.md)。
- **视听**：现行配乐以 D Dorian 统一调性驱动分层混音（见[神性配乐系统](Docs/Audio_SacredMusic.md)），实时战斗、多枪系开火与轨道飞船音效由 **RBJ 滤波 + 软饱和 + 粗野主义混响 DSP 底座** 预合成与池化复用，并已规划升级为 **商业干声采样 + UE5 MetaSounds 混合分层架构**（现行 DSP 保留作兜底，见[音效底座与 MetaSounds 演进路线](Docs/Audio_ProceduralSFX.md)）；可选的厚涂手绘后处理见[Painterly 风格](Docs/PainterlyStyle.md)。
- **UI/UX 与面罩式 HUD**：坚持「自解释的 UI/UX，使用图形而非文字」。实时 HUD 不写长句教学或播报，以几何图元、键帽、数字刻度、进度条与世界标记表达状态；轨道关采用 **C² 连续凹面视角面罩式 HUD**（白/灰单色规范、解析抗锯齿丝带、2× 超采样逐字形曲面文字、右上角正透视星图雷达）及受恒星（阑宿五）光照方向与遮挡驱动的**薄膜彩虹玻璃干涉特效**，原理与高清 HUD 制作工作流见[凹面面罩式 HUD 与彩虹干涉](Docs/Visor_HUD.md)。

### Niagara 战斗特效与环境 VFX

在 `Lvl_Arena` 换上散射枪「错层」，横移开火后急停。枪口只闪一次，烟雾和火星沿开火瞬间的运动方向继续飘散，每颗弹丸命中时各自溅出火花。再到 `Lvl_Cosmos` 的 Oasis 绿道上朝能量柱开枪，观察同一套特效如何随生态筒公转。

战斗特效由 [`UERCombatVFX`](Source/EbbingRainbow/Campaign/ERCombatVFX.cpp) 统一加载并复用 Niagara 组件。三套系统从 Lyra 示例派生，连同发射器、模块、材质和贴图独立保存在 `/Game/EbbingRainbow/VFX/Combat`。日常编辑、运行和打包均无需原始示例目录。

| Niagara 系统 | 表现 | 运动方式 |
| :--- | :--- | :--- |
| `NS_WeaponFire` | 枪口闪光 | 跟随枪口，散射武器的多颗弹丸共用一次闪光 |
| `NS_MuzzleEjecta` | 烟雾与火星 | 继承后坐力施加前的玩家速度，喷出后保留惯性 |
| `NS_ImactSparksCharacter` | 命中火花与尘屑 | 以接触点为原点，按表面法线和相对入射方向喷溅 |

**角色与地表共转时**，枪口烟火随天体运动，只额外计算玩家相对地表的移动。命中火花跟随被击中的天体。两种火花都按粒子自身速度计算拖尾，避免相机随天体公转时把火花向后拉长。弹道与伤害判定仍由武器和弹丸系统负责。

**环境特效**使用[局部空间网格与材质](Source/EbbingRainbow/Environment/ERLightFilaments.cpp)绘制，随场景一起运动。

- **Oasis 生态筒**　从大厅逆光看天窗下的浮尘与光柱。走上绿道，抬头看 12 条竖线和 15 条跨线组成的[激光滑索网](Docs/Orbital_Runtime.md#oasis-能量柱与激光滑索zipline)。近看能分辨黑白颗粒和时缓时急的横向撕裂，远看光束收成细线。瞄准光束按 `F` 搭乘。
- **第四轨道子午环站**　大小轮之间以 3 条对称径向 `NS_Zipline` 激光滑索相连（与三条桁架臂呈 `60°` 错开），瞄准光束按 `F` 往返穿梭两轮。
- **第五轨道圣匣**　外壁 24 根能量柱共用 `NS_Zipline` 组成 46 条滑索激光边（含 `+Z / +Y / -Z / -Y` 四面跨棱闭环，正反面暂保持面内相连）；室内金色流光与悬浮几何微粒环绕试炼核心，击碎核心后碎片在房间内向外崩散。
- **阑宿五**　乘 Skiff 从远处观察恒星边缘，可以看到弧形日珥交替拱起、回落。

资产接口、调色与重建脚本、武器及公转场景的离屏渲染烟测见[战斗与环境特效](Docs/Combat_VFX.md)。

## 核心玩法与顶层架构

随着背包、NPC 对话、多武器库、圣匣箱庭、地表/轨道双 Boss 与大尺度星系公转的陆续接入，工程按**单向分层、领域与世界代理分离、热点零每帧扫描/零高频 GC** 的原则收敛为六大核心架构支柱（完整源码地图与扩展约定见 [架构与源码地图](Docs/Architecture.md)）：

```mermaid
flowchart TB
    Data["1. O(1) 数据目录与持久化底座\nER*Catalog (TMap + ER.ReloadCatalogs) · UERSaveSubsystem"]
    Domain["2. 跨关领域子系统 (GameInstance)\nERRun · ERInventory(50格) · ERWeapon · ERDialogue"]
    Runtime["3. 世界运行时底座 (World)\nERModalInput(统一模态/Esc/Token锁) · ERWorldRegistry(O(1)自注册)\nERProjectilePool · UArenaEffectsPool · IERCombatEnemy / IERBossHUDProvider"]
    Host["4. 无缝星系与遭遇宿主\nLvl_Cosmos(天体局部坐标系/公转显著性/Meadow流送) · ASanctumEncounter · Boss 遭遇"]
    Present["5. 视听表现层\nERVisor::FBatch(凹面矢量帧合批) · 进程级 PCM 音频池 · ERSacredMusic"]

    Present --> Runtime
    Present --> Domain
    Host --> Runtime
    Host --> Domain
    Runtime --> Domain
    Runtime --> Data
    Domain --> Data
```

| 架构支柱 | 核心模块 / 入口 | 解决的关键问题与设计约定 |
| :--- | :--- | :--- |
| **1. 数据驱动与持久化底座** | `ERItemCatalog` · `ERWeaponCatalog` · `ERRelicCatalog` · `ERDialogueCatalog` · `UERSaveSubsystem` | 4 张业务表统一三级加载（CSV → DataTable → C++ 兜底）+ `TMap` O(1) 查找 + 开发期 `ER.ReloadCatalogs` 统一热重载；`UERCharacterSaveGame` / `UERWorldSaveGame` 统一协调角色与世界存档及新局重置，承接 M1 永久成长世界演进。 |
| **2. 统一模态栈与输入锁** | `UERModalInputSubsystem` · `AERLayerPlayerController` · `AERLayerHUD` | 背包（50 格 + 右键菜单）、NPC 对话、武器库、藏品三选一与结算共享同一 `ResolveActiveModal` 优先级与 `HandleEscape` 链路；移动/视角锁定改为具名 Token 边沿计数，杜绝嵌套暂停泄漏与 Esc 竞态。 |
| **3. O(1) 实体注册与对象池战斗** | `UERWorldRegistrySubsystem` · `UERProjectilePoolSubsystem` · `UArenaEffectsPoolSubsystem` | 拾取物、NPC、武器站自注册并按 `ItemId` 共享材质（零每帧全图 `TActorIterator`）；弹丸、Boss 导弹、地面预警环与冲击波全池化复用，消除战斗期高频 `SpawnActor` / 同步 `LoadObject` / MID GC 抖动。 |
| **4. 通用 Boss 与多舞台战斗** | `IERCombatEnemy` · `IERBossHUDProvider` · `AQueenBoss` · `AOrbitalSpiderBoss` · `ASanctumEncounter` | 统一地表 FPS Boss、轨道巨构 Boss 与未来 Skiff 太空巨型 Boss 的血条/阶段刻度/音乐威胁度协议；轨道静系弱点命中强制执行 `ER_TRACE_BATTLELOS` 遮挡校验；圣殿守卫采用分帧交错避障与锁定一次性贴地预警环。 |
| **5. 大尺度公转与显著性流送** | `AOrbitalStageActor` · `UOrbitalLocalISM` · `UOrbitalMeadowStreamer` · `FOrbitalReliquary` · `UOrbitalDetailGrid` | 天体局部坐标系 + 局部材质采样铁律；PCG 植被启用保守包围盒免逐帧遍历实例数组；Oasis 草花流送带滞回与整筒完成态锁存；远距天体大气/岩板/圣匣/信标按距离显著性与脏标记门禁更新。 |
| **6. 批处理凹面 HUD 与零 GC 程序化音频** | `ERVisor::FBatch` · `AOrbitalHUD` · `UERProceduralAudioSubsystemBase` · `UERSacredMusicSubsystem` | 凹面面罩矢量图元帧级合批提交并复用 Scratch 缓冲，缓存静态开普勒轨道与对话折行、节流血条与光源 LOS；程序化 DSP 音效底座内置 RBJ Biquad 滤波、非对称软饱和与粗野主义空间混响，进程级版本化缓存 PCM 并池化 `USoundWaveProcedural`，支持 6 类武器轮循开火与全战斗/轨道声景（详见[程序化 DSP 音效底座](Docs/Audio_ProceduralSFX.md)）。 |

## 工程结构速览

| 模块 | 职责 |
| :--- | :--- |
| `Campaign/` | 跨关底座：状态与存档（`ERRunSubsystem`、`UERSaveSubsystem`）、O(1) 四大目录、背包/NPC/武器/奖励子系统、`UERModalInputSubsystem`、`UERWorldRegistrySubsystem`、弹丸池、通用角色/生命/战斗与 Boss 接口、GameMode / PlayerController / HUD 基类、独立烟测驱动 |
| `Sanctum/` | 圣匣遭遇与共享圣殿玩法：`ASanctumEncounter`、楼层规划与建筑生成、步枪、无人机、藏品、场景测试关卡 GameMode / HUD |
| `Orbital/` | 核心太空关卡 `Lvl_Cosmos`：轨道运动、局部内容与草花流送、重力与 6DOF 移动、星球与 Oasis 生态筒、圣匣外壳/泊位与蜘蛛 Boss、Skiff 飞船、音频、凹面面罩 HUD |
| `Arena/` | 独立 Boss 试验场：`AArenaGameMode`、运行时 `AArenaChamber`、蛛形机械「女王」`AQueenBoss`、`UArenaEffectsPoolSubsystem`（池化导弹/预警环/冲击波）、无人机与 `AArenaHUD` |
| `Core/`、`Audio/`、`Rendering/`、`Environment/`、`UI/` | 日志/碰撞/资源目录、程序化 DSP 音效底座（RBJ 滤波/软饱和/混凝土混响/PCM 池）与神性配乐、事件驱动后处理、动态气象、帧合批面罩绘制器（`ERVisor::FBatch`）与公共界面图元 |

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 使用模块相对路径。活跃代码不依赖 `Legacy/`；`Legacy/` 已通过 `SkipSourceDirectories` 退出编译与 UHT，目前仅保留等待后续实装的 **Relic 遗物围棋卡牌解谜** 与 **风声音效** 备份。完整源码地图与扩展约定见[架构与源码地图](Docs/Architecture.md)。

## 文档导航

| 目的 | 入口 |
| :--- | :--- |
| 查找全部现行文档 | **[文档中心](Docs/README.md)** |
| 未来演进方向与分阶段路线图 | **[未来开发方向](Docs/Design_FutureDirection.md)** |
| 核心主旨与世界观设定 | [设定集](Docs/设定集.md) |
| 建筑外立面、参数化设计与首个标准样本 Oasis Hall | [曲线粗野主义](Docs/Design_CurvilinearBrutalism.md) |
| 试玩、规则与完整键位 | [圣匣试玩与场景测试关卡指南](Docs/Gameplay_Sanctum.md) |
| Arena 试验场与女王 Boss | [玩法、模型、烟测与已知边界](Docs/Arena_Boss.md) |
| 枪械参数化建模、动画、攻击配置与星系拾取 | [星系武器开发指南](Docs/Design_WeaponPipeline.md) |
| Niagara 开火与命中、轨道随动、环境光效及渲染烟测 | [战斗与环境特效](Docs/Combat_VFX.md) |
| 房型、藏品、敌人和 CSV 工作流 | [圣殿数据总表](Docs/Sanctum_Catalog.md) |
| 道具目录、50 格背包、拾取物与铀电池 | [道具目录与背包系统](Docs/Item_Catalog.md) |
| 架构、源码目录与模块边界 | [架构与源码地图](Docs/Architecture.md) |
| 凹面面罩式 HUD、彩虹干涉与高清制作流 | [凹面视角面罩式 HUD 与彩虹玻璃干涉](Docs/Visor_HUD.md) |
| 程序化 DSP 音效底座、MetaSounds 混合方案与素材清单 | [程序化 DSP 音效底座与 MetaSounds 演进](Docs/Audio_ProceduralSFX.md) · [程序化神性配乐](Docs/Audio_SacredMusic.md) |
| 克隆、构建、烟测、MCP / SteerAgents | [开发与自动化](Docs/Development.md) |
| UE 5.9 编码约束与避坑 | [编码规范](Docs/Coding_Guidelines.md) |
| Agent 工作约束 | [AGENTS.md](AGENTS.md) |
| 历史归档与待实装参考 | **[归档索引](Docs/Deprecated/README.md)**（含 Relic 遗物解谜与风声音效说明） |

## 版权与合规

配乐与声景为原创程序化 DSP 合成。制作记录见[主题曲说明](Art/Audio/FifthOrbit/README.md)与[神性配乐溯源](Content/Audio/Music/PROVENANCE.md)。第三方素材与插件的入库边界见[环境准备](Docs/Development.md#1-克隆与依赖)。
