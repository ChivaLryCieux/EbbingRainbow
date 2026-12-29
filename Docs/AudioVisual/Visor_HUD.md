# 凹面视角面罩式 HUD 与彩虹玻璃干涉特效

本文说明《虹不我与》轨道关（`Lvl_Cosmos`）采用的**凹面视角面罩式 HUD**（对标 *ARC Raiders* 极简自解释风格）、**受光照驱动的彩虹玻璃薄膜干涉特效**（参考漫威隐形女力场的清透虹彩观感），以及在 UE 5.9 中制作**高清无锯齿曲面 HUD** 的标准工作流与避坑清单。

相关源码入口：
- 面罩投影与高清抗锯齿矢量/文字绘制器：[`UI/Visor/ERVisor.h`](../../Source/EbbingRainbow/UI/Visor/ERVisor.h) · [`UI/Visor/ERVisor.cpp`](../../Source/EbbingRainbow/UI/Visor/ERVisor.cpp)
- 共通战斗 HUD 底座与单色/缩放钩子：[`Campaign/ERLayerHUD.h`](../../Source/EbbingRainbow/Campaign/Host/ERLayerHUD.h) · [`Campaign/ERLayerHUD.cpp`](../../Source/EbbingRainbow/Campaign/Host/ERLayerHUD.cpp)
- 轨道面罩 HUD 与彩虹薄膜干涉：[`Orbital/OrbitalHUD.h`](../../Source/EbbingRainbow/Orbital/Mode/OrbitalHUD.h) · [`Orbital/OrbitalHUD.cpp`](../../Source/EbbingRainbow/Orbital/Mode/OrbitalHUD.cpp)

---

## 1. 视觉规范与分层布局

- **严格单色差分**：轨道层通过 `IsMonochromeHUD()` 启用纯白/灰阶 UI（`OrbWhite`、`OrbSilver`、`OrbWhiteDim`、`OrbWhiteGhost`），禁止蓝/黄/红功能色；**唯一例外**是右上角星系图雷达中代表主角朝向的金色三角 `OrbGold`，防止与白色星体、站点符号混淆。低血量、低弹量、低燃料与恒星（阑宿五）热危害改用白↔灰透明度脉冲表达。
- **极简自解释、零长句**：屏幕四周保持通透；实时 HUD 不写说明句或操作教学，仅用几何图元、刻度、数字与键帽表达状态。
- **当前轨道层布局（`Lvl_Cosmos` 非圣匣区域）**：
  - **左下角**（`1.5×`）：生命大数字 + `/ Max`、带四等分刻度与发丝外框的弯曲血条、遗物计数图标。
  - **右下角**（`1.5×`）：紧凑单行遥测 `[推进菱形] 速度 m/s | [重力形态符号] G`、弹匣大数字 + `/ Max`、对称弹匣比例条（低弹量时附 `[R]` 键帽）。旧版顶部 HUD / 高度读数与右下角 `0/9` 碎片计数已移除。
  - **底部中央**（`1.125×`）：精简 6DOF 运动仪——三段银灰转动弧（配极简竖/横/弧形轴标区分俯仰/偏航/滚转）、三根平移刻度与居中的燃料发丝条（不含速度文字与 `[T]`/`[V]` 键帽）。
  - **右上角**（`1.5×`）：实时星系星图雷达，外圈极淡瞄准环与四向微刻度。
  - **屏幕中央**：十字准星 + `DriftBall` 横向漂移速度球；世界空间天体距离标记、速度矢量与受击血条置于 `FVisorBypassScope` 内，保持与 3D 场景精确对齐。
- **两套缩放基准**：`S = min(W/1520, H/870)` 控制屏幕边距与安全留白；`U = S * GetChromeScale()`（轨道层为 `1.5×`，圣匣室内为 `1.0×`；底部 6DOF 另乘 `0.75` 得 `1.125×`）控制图元与字号，确保在 16:9 与 21:9 超宽屏下都有合理比例且不互相遮挡。

---

## 2. 凹面视角面罩投影模型

### 2.1 全局 $C^2$ 连续无死区曲率

早期版本在归一化坐标 $|n| = 0.60$ 处设置了硬阈值死区，导致横跨该边界的血条/弹药条出现折痕。现行 `ERVisor::FView` 使用全局连续、单调递增的多项式权重：

$$
g(t) = t^3 \bigl(0.45 + 0.55t\bigr), \qquad t = |n| \in [0, 1]
$$

$$
s_x = 1 + k_x \cdot g(|n_y|), \qquad s_y = 1 + k_y \cdot g(|n_x|)
$$

- **中心完全平直**：$t = 0$ 处 $g(0) = g'(0) = g''(0) = 0$，雅可比矩阵严格为单位阵。越靠近屏幕中心，元素的倾角和弯曲曲率都越不明显，向四个角落自然过渡且无任何接缝或折角。
- **宽高比平衡**：主曲率 `CurveY = 0.088 * Strength`，水平系数自动按宽高比平方平衡：
  $$
  k_x = k_y \cdot \mathrm{clamp}\!\left(\frac{\text{Half.Y}^2}{\text{Half.X}^2},\; 0.20,\; 1.0\right)
  $$
  避免在 21:9 超宽屏上出现夸张的水平剪切。
- **解析雅可比**：`FView::Jacobian` 直接计算解析导数而非有限差分，用于局部线宽补偿 `ThicknessAt`（夹紧在 `[0.92, 1.18]`）。

### 2.2 角落圆形雷达的球面正透视（`SetLocalDiscWarp`）

全局枕形映射会拉长右上角圆形雷达的 `/` 对角线，在超宽屏上产生「贴纸向外凸起/弯曲面反转」的错觉。`DrawSolarOrrery`（小雷达模式）改用 `FERVisorPainter::SetLocalDiscWarp`：

1. 雷达中心锚点仍通过 `View.Map` 落在曲面角落。
2. 取屏幕**归一化**径向单位向量 $\hat r = \mathrm{normalize}(n_x, n_y)$ 与切向 $\hat t = (-r_y, r_x)$（确保 16:9 与 21:9 下倾角一致）。
3. 对盘内任意点相对中心的位移 $(d_r, d_t)$ 施加正透视缩放：
   $$
   \mathrm{PerspScale} = \mathrm{clamp}\!\left(1 + \text{Taper}\cdot\frac{d_r}{R},\; 0.85,\; 1.18\right)
   $$
   默认参数 `RadialScale = 1.0`、`Taper = 0.075`：**右上外缘（离眼睛更近）略微放大，左下内缘（更远）略微缩小**（外侧弦宽约比内侧大 7.8%）。
4. 雷达内所有图形（外环、轨道线、阑宿五、星体、锁定框、主角三角）必须统一通过同一个带 `LocalDiscWarp` 的 `VP` 绘制；全屏星图模式（`bFullMap = true`）不调用 `SetLocalDiscWarp`，保持平面精确。

---

## 3. 高清无锯齿渲染管线（`FERVisorPainter`）

UE 默认的 `FCanvasLineItem` 与 `FCanvasTriangleItem` 不带抗锯齿，曲面倾斜 2°～6° 就会出现明显阶梯锯齿；分段线段外延叠加也会在半透明轨道接头处留下黑斑。`FERVisorPainter` 改用以下纯 C++ 几何管线（零额外 RenderTarget 开销、原生分辨率直绘）：

| 图元 | 实现方式 | 解决的问题 |
| :--- | :--- | :--- |
| 折线 / 弧线 / 方框（`Line`、`Polyline`、`Arc`、`BoxOutline`） | 曲面模式下按 `10px` 步长自适应细分，生成**连续斜接（miter-joined）抗锯齿丝带**；两侧各带 `1.15px` 线性透明羽化边（`Color.RGB, 0`）；开放端补半像素渐变封口；细于 `AA` 的线按能量守恒缩放峰值透明度 | 彻底消除斜线/圆弧锯齿、段间缺口与半透明接头双重叠加黑斑 |
| 填充矩形（`Rect`） | 沿水平方向按 `10px` 细分生成**无自交的弯曲四边形条带** + 四边解析 AA 羽化 | 解决细长血条弧垂大于条高时，质心三角扇外翻自交的问题 |
| 三角形 / 菱形 / 多边形（`Triangle`、`Diamond`、`ConvexPolygon`） | 替代旧版扫描线 `DrawRect` 菱形，统一自动判断绕序并生成外缘 AA 羽化裙边 | 消除菱形与指示箭头的像素阶梯边缘 |
| 曲面文字（`Text` / `EmitCurvedText`） | 字号 `<= 42` 时采用精确 **`2×` 超采样**（`HiFont.Size = Font.Size * 2`），配合 UE 5.9 Slate 字形图集的 `SF_Bilinear` 采样（无 Mipmap）形成精确 **2×2 盒滤波**；通过 `FBatchedElements` 直接将每个字形的四个角映射到 `View.Map` | 避免 `PushRelativeTransform` 旋转低分辨率位图字形造成的模糊与抖动，任意长度文本无缝贴合曲率 |

> **关键细节**：
> - `2×` 超采样是无 Mipmap 双线性图集的最优倍率；`3×`/`4×` 反而会跳采 texel 产生闪烁。
> - 调用 `FCharacterList::GetCharacter` 时必须将 `FCharacterEntry` **按值拷贝**（缓存扩容可能使旧引用悬垂）。
> - 在 `FVisorBypassScope`（世界空间标记、全屏星图、模态弹窗）内，`bAllowWarp = false` 会跳过曲面映射，但仍保留全套解析 AA 矢量绘制；文字与 `FontCache` 未就绪时（如 `-nullrhi`）自动回退至整数像素对齐的原生 `FCanvasTextItem`。

---

## 4. 彩虹玻璃薄膜干涉特效

实现位于 `AOrbitalHUD::DrawVisorFrame` → `DrawVisorIridescence`，由三部分组成：

1. **程序化清透玻璃色散贴图（`GetVisorIridescenceTexture`）**
   - 启动时一次性在内存中生成 `512×256`、`PF_B8G8R8A8`、`TF_Bilinear`、`TA_Clamp`、**`SRGB = true`** 的瞬态 `UTexture2D`（零 `.uasset` 依赖，通过 `AddToRoot()` 缓存）。使用 sRGB 编码可提高暗场太空背景下的渐变精度，避免 8-bit 色带断层。
   - 采用沿头盔曲面内弯的**单月牙弧形玻璃折射**与极低频柔滑波动（彻底去除高频颗粒噪点），叠加珠光玻璃高光脊与极细次级力场折射光丝，呈现隐形女力场式明亮清透的玻璃质感。
   - 色彩采用高明度三原色棱镜色散：**外侧淡珊瑚红 → 核心明亮浅金黄与珠光白 → 内侧清透冰天蓝**；将淡黄严格收敛在高亮度核心、外围衰减仅保留冰蓝与淡粉薄纱，避免在暗场太空背景上衰减出浑浊发脏的橄榄灰。
2. **单块局部弧面布置与准星/HUD 避让**
   - 仅在强光朝向对应的**单一局部弧面区域**绘制一块经 `Visor.Map` 映射的 `18×10` 弯曲月牙网格（直视强光时平稳停留在空旷的左上方玻璃曲面上，避免在准星附近旋转抖动）。
   - 中心准星与速度球大片区域（`max(160*S, 0.23*H)` 内）严格归零，平滑过渡至 `max(250*S, 0.36*H)`，确保瞄准完全通透；同时柔和避让底部 HUD 栏（血条/6DOF/弹匣）、右上角星图雷达与屏幕最外缘。
3. **真实物理照度、遮挡与直视视角驱动**
   - 按 `OrbitalLighting::SolarKeyCandelas / DistMeters^2` 计算恒星（阑宿五）物理照度，结合每 `0.08s` 一次的 `ECC_Visibility` 射线遮挡检测（身处 Oasis 内部时复用滚筒采光窗解析透射公式，透过窗格放行、遇舱壁/大厅/地形遮挡归零；近距离直视 Oasis 轴心强光灯管时亦按同等物理照度与遮挡规则响应）。
   - **暗场/背光彻底关闭 + 持续注视自适应变淡**：照度低于阈值（`< 0.55 lx`）、被遮挡或背对/大侧角（`cos < 0.35`）时严格归零；初见强光且接近直视时清晰绽放约 `0.85s`，若持续盯着同一光源看则经约 `3.2s` 平滑变淡至仅剩约 `17%` 的极淡余色，移开视线或转向另一光源后自动恢复。非 Shipping 版本可通过控制台变量 `ER.VisorIridescence`（默认 `1.0`，`0` 为关闭）实时微调。
   - 采用 **`SE_BLEND_Additive`** 叠加绘制在面罩暗角之后、全部 HUD 图元之下。

> **UE 5.9 `SE_BLEND_Additive` 踩坑**：`FBatchedElements` 中 `SE_BLEND_Additive` 的混合状态是 `BF_One, BF_One`，**不会将 `RGB` 乘以 `Alpha`**。所有强度、遮罩与淡出必须直接乘进顶点颜色或贴图的 `RGB` 通道，仅改 `Alpha` 不会生效。

---

## 5. 如何正确制作高清曲面 HUD（工作流）

### 5.1 新增 HUD 元素的标准步骤

1. **先区分坐标系**：
   - 屏幕固定 chrome（状态条、仪表盘、雷达、键帽）放在 `DrawLayerPlayingHUD` 的面罩区域，经 `MakeVisorPainter()` 自动曲面映射。
   - 3D 投影标记（天体航点、敌人血条、掉落菱形、速度矢量）及模态弹窗必须包裹在 `FVisorBypassScope Scope(this);` 内，防止与真实世界位置错位；它们仍会自动走解析 AA 管线。
2. **统一使用 `FERVisorPainter`，禁止回退到原始 `DrawLine` / 扫描线填充**：
   - 线条/折线/边框/圆弧 → `VP.Line`、`VP.Polyline`、`VP.BoxOutline`、`VP.Arc`（或带渐变的 `*Gradient` 重载）。
   - 填充块/菱形/三角 → `VP.Rect`、`VP.Diamond`、`VP.Triangle`、`VP.ConvexPolygon`。
   - 文字 → `DrawResonantTextAligned(..., EERVisorAlign::Left/Center/Right)`，靠右数字一律用 `Right` 排版防位数变化重叠；字号与尺寸按 `U = S * GetChromeScale()` 缩放，屏幕边距按 `S` 缩放。
   - 若要制作独立的局部曲面仪器（如新角落圆形控件），统一经同一个 `VP` 调用并启用 `SetLocalDiscWarp`，不要混调 `AERLayerHUD::DrawDiamond` 等会新建默认 Painter 的辅助函数。
3. **遵循单色与自解释规则**：轨道面罩使用白/灰差分（仅星系图主角三角用金色），禁止新增文字教学或长句提示。
4. **多分辨率边距校核**：修改位置、尺寸或 `CurveY` 后，至少核对 `1280×720`、`1920×1080`、`1600×1000`、`2560×1080`、`3440×1440` 五组分辨率下经 `View.Map` 映射后的外缘留白与元素间距，确认无裁切或互相碰撞（`[F]` 交互键帽通过 `GetInteractPromptY` 避开底部仪器）。
5. **需要透明薄膜/光学叠加层时**：
   - 优先使用内存瞬态 `SRGB = true` 贴图 + `SE_BLEND_Additive`（强度 bake 进 RGB），并逐顶点施加 HUD 排除遮罩与 `-nullrhi` 空指针保护（`Tex && Tex->GetResource()`）。
   - 在 `DrawVisorFrame` 内先画暗角与光学层，再画文字与矢量图元，保证文字高对比锐利。

### 5.2 迭代与交付验证

1. **视觉微调期（仅改 `.cpp` 数值/配色/布局）**：保持编辑器常开，直接触发 Live Coding 快速进 PIE 看效果：
   ```powershell
   python -m steeragents call LiveCodingToolset.LiveCodingToolset CompileLiveCoding
   ```
   改 `.h` 声明、虚函数或类布局时不要依赖 Live Coding 作为最终验证。
2. **定稿收尾（必须全量编译 + 无头烟测 + 重开编辑器）**：先确认无脏资产，再执行：
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Common/finalize_build.ps1 -NoReopen -Smoke Orbital
   ```
   核对输出包含 `Result: Succeeded` 与 `[Orbital] Smoke PASS`，随后重新打开编辑器并确认 `IsLiveCodingReady` 为 `true`。NullRHI 烟测仅验证逻辑与不崩溃，抗锯齿清晰度、曲率观感与彩虹明暗需在 PIE 实机验收。

---

## 6. 关键参数速查

| 参数 | 位置 | 当前值 | 作用 |
| :--- | :--- | :--- | :--- |
| `CurveY` | `ERVisor::FView::Setup` | `0.088f * Strength` | 主弯曲强度（`CurveX` 随宽高比平方自动平衡） |
| `Weight(t)` | `ERVisor::FView` | $t^3(0.45 + 0.55t)$ | 中心平直、边缘平滑弯曲的 $C^2$ 权重 |
| `VisorAAWidth` | `ERVisor.cpp` | `1.15f` | 解析抗锯齿羽化宽度（像素） |
| `VisorSubdivideStep` | `ERVisor.cpp` | `10.f` | 曲面路径细分步长（像素） |
| `Oversample` | `ERVisor.cpp` | `2`（`Font.Size <= 42`） | 曲面文字 2×2 双线性盒滤波超采样倍率 |
| `SetLocalDiscWarp` | `OrbitalHUD.cpp` | `RadialScale=1.0, Taper=0.075` | 右上角雷达正透视（右上略大、左下略小） |
| `GetChromeScale` | `OrbitalHUD.cpp` | `1.5f`（6DOF 再乘 `0.75f`） | 轨道面罩 HUD 整体缩放倍率（圣匣室内为 `1.0f`） |
| `DrawVisorIridescence` 增益 | `OrbitalHUD.cpp` | 单块局部弧面 `0.68`（CVar `ER.VisorIridescence`） | 受物理照度/遮挡/直视角度驱动的淡红黄蓝玻璃折射亮度 |
