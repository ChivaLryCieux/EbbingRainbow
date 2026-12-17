# 无天穹 · 随机室内美术与素材登记

## Blackshard 素材使用记录

累计引入以下两份源文件。路径相对工程根目录，UE 资产路径省略对象名。运行和打包使用 `/Game/Sanctum/Art` 下的资产，重建时才读取素材库。楼梯、栏杆、花萼雕塑和正四面体均为程序建模，没有新增素材库引用。

| 源文件 | UE 资产 | 使用位置与处理 |
| --- | --- | --- |
| `Blackshard/Assets/Marble_Textures_v1/Textures/T_darkmarble.png` | `/Game/Sanctum/Art/T_darkmarble` | 1024 × 1024 原纹理。新材质 `M_SanctumAshlar` 按世界坐标投射石纹，控制颜色和粗糙度。用于降临室、档案馆、终门与连廊地坪，以及各厅黑石基座、暗槽和门扇。 |
| `Blackshard/Assets/Fractals/Meshes/frac_03.glb` | `/Game/Sanctum/Art/frac_03/StaticMeshes/frac_03` | 仅取静态几何。终门圆孔前悬浮一件，按网格包围盒居中，最长边 9.9 米，绕竖轴随种子转向。沿用工程内 `M_TempleInlay` 金属材质，关闭组件碰撞和导航。 |

源文件 SHA-256，顺序同上。

```text
0C018CA46BBF1B4C549A3995C30FA5C096CA4AB8F8DC303DF08B24340E8C4D17  T_darkmarble.png
F5F442F7ABDD57B09DB420ED5D4754EE16D5C7C51D2FF112844E496367516ECA  frac_03.glb
```

新材质 `M_SanctumCorona` 由数学函数生成亮环、刻度与缓慢变化的光晕。外圈金属刻针、碎片、白石浮雕、方灯与嵌条由 [SanctumArchitecture.cpp](../Source/EbbingRainbow/Sanctum/SanctumArchitecture.cpp) 实例化。参考图仅供构图和配色参考。

## 曲面构件与雕塑

[构件生成脚本](../Scripts/Sanctum/build_sanctum_kit.py) 在 `Saved/SanctumKit` 生成中间 GLB，再由 UE Interchange 导入 12 个静态网格。在下方重建命令末尾加 `-SanctumArchOnly` 可以单独重建拱门。下表列出资产名去掉 `SM_Sanctum` 前缀的部分。每个网格的 UE 路径为 `/Game/Sanctum/Art/<完整名>/StaticMeshes/<完整名>`。

| 构件 | 生成方式与位置 |
| --- | --- |
| Arch | 降临室、侧廊、地下回廊与斜置残拱。内半径 280 cm，外半径 342 cm，起拱高 250 cm。沿半圆连续扫掠带倒角的截面，两侧弧形浮雕与拱身共用 Ivory 槽，Basalt 仅用于柱脚和起拱处的横套。 |
| HelixL、HelixR | 倒塔厅左右旋扶手与连续外侧梁。每段 12 级、72°、升高 216 cm，每度采样一次，握杆截面 24 边。48、60、72 级分别拼 4、5、6 段。 |
| Sector、SectorL、Tread | 两种旋向的扇形踏步及直梯踏步。前缘以六段圆弧收边，嵌一道金属防滑条。行走面沿用原矩形碰撞。 |
| Grip、Wire、Shoe、Spindle | 多层握杆、细金属杆、栏座和带槽立柱。直梯与桥面交接处共用端柱。独立简化碰撞承担阻挡，装饰网格不参与导航。 |
| Calyx、Tetra | 七瓣扭转花萼、倒角正四面体。主殿圆孔两侧各一件花萼，花园水池一件。倒塔厅保留六塔，两座主塔下垂两层大小不同的棱锥。终门的四面体环绕分形雕塑。 |

在工程根目录可单独重建这套构件。脚本会验证三角形面积和法线方向。

```powershell
. ./Scripts/Common/_paths.ps1
$KitScript = Join-Path $Proj 'Scripts/Sanctum/build_sanctum_kit.py'
& $EditorCmdExe $UProject -run=pythonscript "-script=$KitScript" -unattended -nullrhi -nosound -nop4 -SCCProvider=None
```

## 取景与复核

- 种子 **1**，从出生点平视。低拱与直角白框交替，低位方灯沿深色石路引向主殿。经过连廊时看门套的细金边和中段的亮顶。
- 种子 **1、3**，登上中空圣殿横桥。冷白空环在背室内，斜看时实体孔壁和金属刻针应呈现视差。到终门，观察同一构图如何转为暖金色实体核心。圆孔始终由实体墙封底。
- 种子 **7、8**，在汇合处的倒塔厅从灯塔底部沿扶手向上看，再走到上层平台和折返梯，检查连续曲线、转角接头与握杆高度。
- 种子 **10**，比较水钟厅的青白反光、档案馆的深石地坪和剧场的冷色高光。试炼时检查琥珀色目标与地面预警的可读性。高处看远墙，体积雾应保留门洞轮廓。

室内细节使用房间原有的 `DetailSeed` 派生独立随机流。门洞、房间图、遗物和试炼不消费这些随机数。每间保留一盏投影主光，补光仅少量参与体积散射。检查光照时注意实际使用的阴影、Lumen 与体积雾质量设置。

## 重建与验证

在工程根目录、编辑器关闭时运行。第一条 UE 命令重建四份资产。第二条独立加载已保存的两份材质并请求 SM6 编译，可以单独执行，不读取素材库。

```powershell
. ./Scripts/Common/_paths.ps1
$ArtScript = Join-Path $Proj 'Scripts/Sanctum/build_sanctum_art.py'
$ArgsArt = @($UProject, '-run=pythonscript', "-script=$ArtScript", '-unattended', '-nosound', '-nop4', '-SCCProvider=None')
& $EditorCmdExe @ArgsArt -nullrhi
& $EditorCmdExe @ArgsArt -AllowCommandletRendering -d3d12 -SanctumVerifyArt "-abslog=$LogDir/SanctumArtVerify.log"
```

复核日志中两条 `[SanctumArt] Verified`，并确认没有 `Failed to compile Material`。运行 [标准烟测](../Scripts/Sanctum/sanctum_smoke.ps1) 时还会检查光盘、分形雕塑、石材、花萼和四面体实例，并比对螺旋扶手的方向、每段首末踏步位置与段数。无头测试不判断画面亮度或帧率。
