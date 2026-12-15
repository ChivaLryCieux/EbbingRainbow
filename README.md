# Ebbing Rainbow (虹不我与)

> **开发主线 · 无天穹**
>
> UE 5.8 第一人称动作肉鸽。玩家在看不到天空的混凝土巨构中，寻找通路、取得印记、叠加遗物，最后开启终门。
>
> 历史原型（战棋、军事指挥、搜打撤、卡牌解谜四个局内玩法旧案与股价系统局外资源旧案）已统一归档至 [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) 与 `Source/EbbingRainbow/Legacy/`，本文件仅保留当前主线策划与工程指引。

---

## 无天穹 · 第一人称封闭箱庭

**第一人称、封闭巨构、随机箱庭、肉鸽成长**

玩法参考 **3D 版《元气骑士》＋第一人称《雨中冒险 2》**。玩家在一座看不到天空的清水混凝土神殿里连续探索、实时战斗。每局重新拼接房间与走廊，每次选择遗物都可能改变下一场战斗的打法。画风目标：绝境北地 / 控制 / Blackshard——静谧、庄严、有神性。

> **当前可玩版本** · 在 UE 中打开 `/Game/Battle/Maps/Lvl_Hall` 从大厅进入第一人称后靠近接驳占位体按 `E` 呼出电影画幅出击面板点击「出发」，或直接打开 `/Game/Battle/Maps/Lvl_Sanctum` 按 Play（也可运行 `Scripts/Sanctum/play_sanctum.ps1`）。沿拱廊进入主殿，左键全自动步枪（`Rifle_1`）射击、`R` 换弹、`Shift` 疾跑、按住 `Tab` 查看楼层、按 `E` 启动试炼；与房间内自主漫游的弹幕无人机（`drone_concept` / `scifi_drone`）周旋，利用带有实体碰撞的倒塌门框与巨构废墟作掩体，在消解浮印与躲避共鸣环的实时战斗中夺取印记与遗物。固定种子 `10` 可在一局中体验双渠水钟厅、石碑档案馆和回声剧场。
>
> [试玩指南](Docs/Gameplay_Sanctum.md) · [完整策划案](Docs/Design_TempleInterior.md) · [交互平面推演](Docs/TempleInteriorStudy.html)

### 从门口仰望，再走上那座桥

穿过净高 4 米的昏暗拱廊，转角后是一座高达 64 米的**中空圣殿**。圆孔巨墙背后亮着一间封闭灯室，深井对面，一棵银树标出了通往上层的楼梯。几分钟后，玩家站在刚才仰望的连桥上，能回头看见自己进来的那扇小门。

每座主厅都要有一处**进门时看得见、探索后走得到**的地标。**悬空修院**让上下两层围绕庭院相接，**倒塔厅**让钟塔从黑色顶板垂向地面，**地下回廊**让玩家在高处连廊与下沉水道之间选路。光从顶内反射槽和墙后灯室进入，少量花木与虹彩点亮黑白建筑。

箱庭库已有 **10 类房间**。灯塔螺旋梯可以接入悬廊、折返楼梯和藏室。双渠水钟厅有坝下横道，石碑档案馆有二层悬桥，回声剧场可以从观众席绕到后台。桥位、楼梯朝向与支路随种子变化。

### 一局怎么玩

- **武器与战斗循环。** 玩家默认装备自动步枪（`Rifle_1`，30 发弹匣、后坐力反馈、`R` 手动或空匣自动换弹、`Shift` 疾跑与 FOV 拉升反馈）；各战斗箱庭配置有两类自主漫游、视线索敌、具备蓄能前摇与可躲避**非追踪弹幕**的无人机敌人（敏捷游隼型 `drone_concept` 与重型哨卫型 `scifi_drone`），击倒后触发物理坠落与翻滚残骸效果。
- **箱庭与掩体构造。** 地面由柏林噪声连续起伏砖石构成，配以侧壁/顶边斜插锥塔、中央呼吸浮动正四面体巨构以及带实体碰撞的倒塌门框、断拱、斜梁与碎石掩体；每层还会按种子在某间非降临室的封闭墙面上随机生成带玄武岩背框、黄铜压条与洗墙暖灯的巨幅肖像海报（`M_SanctumPoster` + `T_UI_SanctumDispatchPortrait`）。
- **选路与折返。** 每层生成 7、9 或 11 间箱庭，以封闭走廊双向连接。两条支路各有一枚印记，拿到任意一枚即可开启终门。折返取得第二枚，可多一次强化选择。
- **遗物叠加。** 主要遭遇结束后从三件遗物中选一件。可叠加消解/步枪伤害（`Power`）、射速与换弹/消解频率（`Haste`）或生命上限（`Vitality`）。后续计划拓展更多武器与技能触发体系。
- **共鸣压力。** 主动开启试炼会提高后续挑战的压力。驻足看建筑、阅读遗物或原路返回都不会增加压力。

### 开发路线

1. **已实现单层闭环。** 房间图先生成分岔和回环，再按门位拼接封闭箱庭与实体走廊。第一人称角色可以探索、完成试炼、取得遗物、开启终门并折返回访。
2. **已补齐箱庭空间、电影画幅接驳与基础战斗循环。** 在固定门口、侧廊局部 WFC 与可走连桥/楼梯/藏室的基础上，已接入随机起伏地面、巨构废墟掩体碰撞、随机室壁巨幅肖像海报、大厅→圣殿 `2.39:1` 电影画幅接驳面板（`SanctumDispatchActor` / `SanctumDispatchPanel`，取代原 `R` 快捷跳转）、默认步枪射击/换弹、Shift 疾跑以及两类弹幕无人机 AI 与物理击毁效果。
3. **后续扩展局内战斗节奏、掉落与肉鸽构筑深度。** 按优先级推进：将「按 E 试炼」与敌人波次打通（击破浮印触发清弹幕/破盾冲击）；新增闪避冲刺（Dash）与右键蓄力棱镜重击（可打断无人机预警）；加入敌人击杀后的物理磁吸碎晶掉落（回血/过载充能/圣殿残片）；将 `DT_SanctumRelics.csv` 扩充为机制流派化的随机三选一遗物池（折射、回弹、冲刺增伤、碎印爆破、高空压制等）；并引入近逼追猎体与高空激光狙击点以放大立体空间战体验。
4. **可选研究是 NNE 候选评分。** 有足够玩家偏好数据后再评估模型排序的收益。封闭性、门锁和通路由规则校验。

---

## 📚 文档导航

| 文档 | 内容 |
|---|---|
| [`AGENTS.md`](AGENTS.md) | **Agent 必读**：路径约定、编译命令、无天穹烟测、SteerAgents 用法与代码约定 |
| [`Docs/Design_TempleInterior.md`](Docs/Design_TempleInterior.md) | **主线策划** · 无天穹的玩法、建筑与生成方向 |
| [`Docs/Gameplay_Sanctum.md`](Docs/Gameplay_Sanctum.md) | **主线试玩** · 入口、操作、箱庭与自动验证 |
| [`Docs/Sanctum_Catalog.md`](Docs/Sanctum_Catalog.md) | **主线策划总表** · 箱庭/遗物/怪物元信息表与 CSV→DataTable 数据化工作流 |
| [`Docs/TempleInteriorStudy.html`](Docs/TempleInteriorStudy.html) | 房间图与局部生成概念交互推演 |
| [`Docs/Audio_SacredMusic.md`](Docs/Audio_SacredMusic.md) | 程序化神性配乐系统（`Audio/ERSacredMusicSubsystem`） |
| [`Docs/PainterlyStyle.md`](Docs/PainterlyStyle.md) | Painterly 后处理风格说明 |
| [`Docs/Legacy_Prototypes.md`](Docs/Legacy_Prototypes.md) | **旧案归档**：战棋 / 军事指挥 / 搜打撤 / 卡牌解谜四个局内旧案与股价系统局外旧案（含 UI 规范与源码索引） |

---

## 🛠️ 技术选型与 Source 目录布局

| 模块 | 技术方案 | 优势说明 |
|---|---|---|
| **游戏引擎** | Unreal Engine 5.8 | 现代渲染管线、Lumen 动态全局光照、Substrate 材质系统 |
| **无天穹生成** | 确定性房间图、实例化建筑模块与局部 WFC | 运行时拼接封闭楼层，支持种子复现与室内纵向变体 |
| **无天穹操作与验证** | 第一人称角色、Enhanced Input、Recast | 复用现有输入栈，验证走廊、门锁和跨层通路 |
| **HUD 与界面基础** | `ASanctumHUD` + 公共 UMG / Slate 图元 | 实时地图、目标与结算，通用图元与弹簧动效沉淀于 `UI/` |
| **视听表现** | 程序化 DSP 配乐 + Painterly 后处理 | 零第三方版权配乐与可控冷峻画风 |

### Source 目录布局

`EbbingRainbow.Build.cs` 只挂模块根 `EbbingRainbow`，所有 `#include` 一律使用模块相对路径（如 `"Sanctum/SanctumGameMode.h"`）：

| 目录 | 职责 |
| :--- | :--- |
| `Sanctum/` | **当前唯一主线（无天穹）**：楼层规划（`SanctumPlan`）、建筑拼装（`SanctumArchitecture`）、数据总表（`SanctumCatalog`）、大厅接驳占位体与电影画幅出击面板（`SanctumDispatchActor`、`SanctumDispatchPanel`）、角色与步枪（`SanctumCharacter`、`SanctumRifle`）、弹幕无人机与弹丸（`SanctumEnemy`）、局内循环/HUD（`SanctumGameMode`、`ASanctumHUD`）与自动烟测（`Sanctum/Tests/SanctumSmoke.cpp`） |
| `Core/` | 日志分类 `ERLog`、调试开关 `ERDebug`、资产目录 `ERAssetCatalog`、碰撞通道 `ERCollisionChannels` |
| `Audio/` | 程序化神性配乐子系统 `ERSacredMusicSubsystem` |
| `Rendering/` | Painterly 后处理子系统 `PainterlyStyleSubsystem` |
| `Environment/` | 动态气象与光影 `LegionWeather` |
| `UI/` | 公共基础界面层（`Common/`、`Primitives/`、`Motion/`） |
| `Legacy/` | 历史旧案统一归档（`Battle/`、`Run/`、`WFC/`、`Campaign/`、`Legion/`、`Experimental/`、`DroneSystem/`、`RelicDeck/`、`Stock/`、`Hall/`、`Spine/`、`Atrium/`、`Motorcycle/`、`ThirdPerson/`、`UI/`） |

---

## 无天穹美术与空间验收

- **封闭空间。** 走廊、主厅和上层回廊都应具备完整外壳，门洞、深井和灯室保持明确的内外边界。
- **建筑尺度。** 从低拱廊进入挑高主厅时能辨认远处地标，沿楼梯、侧龛与连桥探索后能回望入口。
- **光照与细节。** 用墙后灯室、反射槽和近地刻线指路。坐台、植被与壁龛提供近身参照，黑白混凝土维持整体明度关系。
- **走法差异。** 用多个种子检查分支、捷径和回访是否真的改变路线，并验证各层通路、印记与终门。

---

## 🛠️ 跨设备 Clone 与环境补齐说明

1. **Git LFS 拉取**：本项目资产（包括无天穹主线战斗依赖的三套 Fab 资产：`Content/Fab/Drone_Concept`、`Content/Fab/Sci_Fi_Drone` 与已配好 `M_Rifle1_PBR` 4K 材质的 `Content/Fab/FPS_Guns_4K_-_Rifle_1`）均由 Git LFS 管理，克隆前请先安装 `git-lfs`，拉取后执行：
   ```powershell
   git lfs install
   git lfs pull
   ```
   （若后续重新从 Fab 导入覆盖了 `Rifle_1`，可运行 `Scripts/Sanctum/fix_rifle1_materials.py` 一键重连 4K PBR 贴图与法线属性。）
2. **外部插件 `SteerAgents`**：
   - `EbbingRainbow.uproject` 启用了独立仓库插件 `SteerAgents`（通过目录联接 `Plugins/SteerAgents -> <SteerAgents 仓库>` 挂载，未随本仓提交）。
   - 新设备克隆后，可先克隆 `SteerAgents`（到工程根目录 `SteerAgents/` 或父目录同级），再运行一键交接脚本自动检查并完成环境变量、`Plugins/SteerAgents` 联接、`EditorSettings.ini` 与 Python 客户端配置：
     ```powershell
     powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
     ```
   - 不需要编辑器自动化工具时，也可在 `EbbingRainbow.uproject` 中临时将其设为 `"Enabled": false`。
3. **第三方插件 `SpinePlugin`**：源码与所需资产已随仓库提交于 `Plugins/SpinePlugin/`，新设备直接用 UE 5.8 编译即可。
4. **旧案大厅资产说明**：`Lvl_Hall`（旧案入口大厅）所使用的 `Sci-fi Interior 20` 8K 贴图未入库（需从 Fab 补齐），不影响主线「无天穹」运行。

> 路径约定、构建命令、SteerAgents 操作方式与全部已知坑见 [`AGENTS.md`](AGENTS.md)。

---

## 📄 许可与合规

- 配乐与声景为 100% 原创程序化 DSP 合成（包含 `/Game/Audio/Music/` 神性配乐与 `/Game/Audio/Recycle/` 声景），零第三方版权、零 AI 生成，无需 Steam AI 内容披露，溯源见 [`Content/Audio/Music/PROVENANCE.md`](Content/Audio/Music/PROVENANCE.md)。
