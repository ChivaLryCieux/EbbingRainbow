"""M_Legion_Bolt —— 光弹/闪光实例化面片材质 (无纹理, 全程序化)。

设计 (见 README 战场视觉特效方案 4.2):
  面片 UV: u 沿局部 X (飞行方向, 头在 u=1 端), v 沿局部 Y (宽度)。
  朝向数学全部在 C++ (ULegionBoltFX 写实例变换时绕飞行轴 roll 面向相机),
  材质只做 UV 塑形 + 逐实例自定义数据:
    [0]=阵营 (0=我军青 / 1=敌军红橙)
    [1]=透明度
    [2]=类型 (0=光弹 / 1=闪光)
    [3]=种子 (v1 未用)

Run inside the editor:  python -m steeragents py D:/EbbingRainbow/Scripts/legion_make_bolt_material.py
幂等: 重复运行会清空重建表达式图; 保存前清只读位并断言落盘。
"""
import os
import stat
import unreal

PKG = "/Game/VFX/Legion"
NAME = "M_Legion_Bolt"
mel = unreal.MaterialEditingLibrary

# 项目 Content 目录的 .uasset 常带只读位, 保存会静默失败
def clear_readonly(path):
    if os.path.exists(path):
        os.chmod(path, stat.S_IWRITE | stat.S_IREAD)

proj_content = unreal.Paths.project_content_dir()
os.makedirs(os.path.join(proj_content, "VFX", "Legion"), exist_ok=True)


def get_or_create():
    path = f"{PKG}/{NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        m = unreal.load_asset(path)
        mel.delete_all_material_expressions(m)
        return m
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, PKG, unreal.Material, unreal.MaterialFactoryNew())


class Graph:
    def __init__(self):
        self.m = get_or_create()
        self.x = -1600
        self.y = 0
        self.m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
        self.m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        self.m.set_editor_property("two_sided", True)
        self.m.set_editor_property("used_with_instanced_static_meshes", True)

    def _place(self):
        self.y += 90
        if self.y > 1500:
            self.y = 0
            self.x += 280
        return self.x, self.y

    def node(self, cls, **props):
        x, y = self._place()
        n = mel.create_material_expression(self.m, cls, x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(self, a, b, pin="", out=""):
        ok = mel.connect_material_expressions(a, out, b, pin)
        if not ok:
            print("LINK FAIL", type(a).__name__, "->", type(b).__name__, pin)

    def wire(self, cls, inputs, **props):
        n = self.node(cls, **props)
        for pin, src in inputs.items():
            if isinstance(src, (int, float)):
                src = self.c(src)
            self.link(src, n, pin)
        return n

    def c(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def add(self, a, b): return self.wire(unreal.MaterialExpressionAdd, {"A": a, "B": b})
    def sub(self, a, b): return self.wire(unreal.MaterialExpressionSubtract, {"A": a, "B": b})
    def mul(self, a, b): return self.wire(unreal.MaterialExpressionMultiply, {"A": a, "B": b})
    def power(self, a, b): return self.wire(unreal.MaterialExpressionPower, {"Base": a, "Exp": b})
    def sat(self, a): return self.wire(unreal.MaterialExpressionSaturate, {"": a})
    def lerp(self, a, b, t): return self.wire(unreal.MaterialExpressionLinearInterpolate, {"A": a, "B": b, "Alpha": t})
    def one_minus(self, a): return self.wire(unreal.MaterialExpressionOneMinus, {"": a})
    def comp_mask(self, a, **kw): return self.wire(unreal.MaterialExpressionComponentMask, {"": a}, **kw)


def custom_data(g, index):
    cls = getattr(unreal, "MaterialExpressionPerInstanceCustomData", None)
    if cls is None:
        raise RuntimeError("MaterialExpressionPerInstanceCustomData 不存在于该引擎 Python API")
    return g.node(cls, data_index=index)


def build():
    g = Graph()
    m = g.m

    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    ex = g.node(unreal.MaterialExpressionConstant2Vector, r=1.0, g=0.0)
    ey = g.node(unreal.MaterialExpressionConstant2Vector, r=0.0, g=1.0)
    u = g.wire(unreal.MaterialExpressionDotProduct, {"A": uv, "B": ex})
    v = g.wire(unreal.MaterialExpressionDotProduct, {"A": uv, "B": ey})

    faction = custom_data(g, 0)
    alpha = custom_data(g, 1)
    typef = custom_data(g, 2)

    # ---- 宽度轮廓: 中心白热线 + 柔和辉光 ----
    vhalf = g.sub(v, 0.5)
    vc = g.wire(unreal.MaterialExpressionAbs, {"": vhalf})
    vc2 = g.mul(vc, 2.0)
    wfall = g.sat(g.one_minus(vc2))          # 中心 1 → 边缘 0
    wprof = g.power(wfall, 2.0)              # 宽向辉光
    core = g.power(wfall, 30.0)              # 白炙核线

    # ---- 长度轮廓: 头亮尾淡, 尾端收成 0, 头部热斑 ----
    ltail = g.sat(g.mul(u, 2.2))             # 尾端 0 快速升起
    uramp = g.power(u, 1.4)
    lbody = g.add(g.mul(uramp, 0.6), 0.4)    # 0.4 尾 → 1.0 头
    lprof = g.mul(ltail, lbody)
    headhot = g.power(u, 14.0)               # 头部热斑

    boltshape = g.add(g.mul(g.add(g.mul(wprof, 1.5), g.mul(core, 2.0)), lprof),
                      g.mul(g.mul(headhot, wprof), 1.5))

    # ---- 闪光轮廓: 径向圆斑 ----
    duv = g.wire(unreal.MaterialExpressionDistance, {"A": uv, "B": g.node(unreal.MaterialExpressionConstant2Vector, r=0.5, g=0.5)})
    d = g.mul(duv, 2.0)
    fall = g.sat(g.one_minus(d))
    flashshape = g.add(g.mul(g.power(fall, 2.0), 1.8), g.mul(g.power(fall, 18.0), 3.0))

    shape = g.lerp(boltshape, flashshape, typef)

    # ---- 阵营色 (HDR, bloom 驱动) ----
    ally = g.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.25, 0.9, 1.2))
    enemy = g.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1.3, 0.3, 0.08))
    fcol = g.lerp(ally, enemy, faction)

    # 白炙核叠加: 核线与头斑偏白
    whitehot = g.add(core, headhot)
    colmix = g.lerp(fcol, g.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1.5, 1.5, 1.6)),
                    g.sat(whitehot))

    intensity = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Intensity", default_value=40.0)
    final = g.mul(g.mul(g.mul(colmix, shape), alpha), intensity)

    mel.connect_material_property(final, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(m)

    # 落盘: 清只读 + 断言
    asset_path = os.path.join(proj_content, "VFX", "Legion", NAME + ".uasset")
    clear_readonly(asset_path)
    pkg_path = f"{PKG}/{NAME}"
    pkg = unreal.load_asset(pkg_path).get_outermost() if unreal.load_asset(pkg_path) else None
    saved = unreal.EditorAssetLibrary.save_asset(pkg_path, only_if_is_dirty=False)
    if not saved and not os.path.exists(asset_path):
        raise RuntimeError(f"保存失败: {asset_path}")
    print(f"[M_Legion_Bolt] saved={saved} exists={os.path.exists(asset_path)}")


build()
