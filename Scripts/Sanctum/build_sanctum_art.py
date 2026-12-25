"""UE Python commandlet. Rebuild the Sanctum finishes and two registered source assets."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

folder = "/Game/Sanctum/Art"
library = PROJECT_ROOT / "Blackshard/Assets"
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary


def writable(name):
    path = PROJECT_ROOT / "Content/Sanctum/Art" / (name + ".uasset")
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def save(obj):
    writable(obj.get_name())
    assert assets.save_loaded_asset(obj, only_if_is_dirty=False), obj
    ue.log("[SanctumArt] Saved " + obj.get_path_name())


def import_source(relative, cls, prefix=""):
    src = library / relative
    assert src.is_file(), src
    writable(prefix + src.stem)
    task = ue.AssetImportTask()
    task.filename = str(src)
    task.destination_path = folder
    task.automated = task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    obj, = [o for o in task.get_objects() if isinstance(o, cls)]
    assert obj.get_path_name() == f"{folder}/{prefix}{src.stem}.{src.stem}", obj.get_path_name()
    return obj


def material(name):
    writable(name)
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        mat = ue.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    return mat


def node(cls, x, y, **properties):
    expr = mel.create_material_expression(mat, cls, x, y)
    for key, value in properties.items():
        expr.set_editor_property(key, value)
    return expr


def custom(label, x, y, code, result, **sources):
    pins = []
    for name in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expr = node(ue.MaterialExpressionCustom, x, y, inputs=pins, description=label,
                output_type=result, code=code)
    for key, src in sources.items():
        assert mel.connect_material_expressions(src, "", expr, key)
    return expr


def finish(**outputs):
    for key, source in outputs.items():
        assert mel.connect_material_property(source, "", getattr(ue.MaterialProperty, "MP_" + key))
    errors = mel.recompile_material(mat)
    assert not errors, errors
    save(mat)


if "-SanctumVerifyArt" in ue.SystemLibrary.get_command_line():
    # Compile the saved graphs in a fresh process, without intermediate edits.
    for name in ("M_SanctumAshlar", "M_SanctumCorona"):
        saved = ue.load_asset(folder + "/" + name)
        assert saved and saved.get_editor_property("used_with_instanced_static_meshes")
        errors = mel.recompile_material(saved)
        assert not errors, errors
        ue.log("[SanctumArt] Verified " + saved.get_path_name())
else:
    mesh = import_source("Fractals/Meshes/frac_03.glb", ue.StaticMesh, "frac_03/StaticMeshes/")
    assert len(mesh.get_editor_property("static_materials")) == 1
    mesh.set_material(0, ue.load_asset("/Game/WFC/Temple/M_TempleInlay"))
    ue.log(f"[SanctumArt] Sculpture {mesh.get_bounding_box()}")
    save(mesh)
    stone = import_source("Marble_Textures_v1/Textures/T_darkmarble.png", ue.Texture2D)
    stone.set_editor_property("srgb", True)
    stone.set_editor_property("virtual_texture_streaming", False)
    save(stone)

    out = ue.CustomMaterialOutputType
    mat = material("M_SanctumAshlar")
    pos = node(ue.MaterialExpressionWorldPosition, -1480, -330)
    normal = node(ue.MaterialExpressionPixelNormalWS, -1480, -80)
    plane = custom("Stone cutting plane (cm)", -1190, -320, """
float3 a = abs(N);
return a.z >= max(a.x,a.y) ? P.xy : (a.x > a.y ? P.yz : P.xz);
""", out.CMOT_FLOAT2, P=pos, N=normal)
    uv = node(ue.MaterialExpressionMultiply, -920, -500, const_b=1./640.)
    assert mel.connect_material_expressions(plane, "", uv, "A")
    sample = node(ue.MaterialExpressionTextureSample, -700, -530,
                  texture=stone, sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_COLOR)
    assert mel.connect_material_expressions(uv, "", sample, "UVs")
    tint = node(ue.MaterialExpressionVectorParameter, -680, 0, parameter_name="Tint",
                default_value=ue.LinearColor(.032, .041, .056, 1))
    polish = node(ue.MaterialExpressionScalarParameter, -680, 210,
                  parameter_name="Roughness", default_value=.31)
    base = custom("Honed slabs / recessed joints", -350, -470, """
float2 tile = float2(160., 160.);
float2 aa = max(fwidth(U), .03);
float2 edge = abs(frac(U / tile + .5) - .5) * tile;
float2 seam = saturate(1. - edge / (.42 + aa)) * saturate(.95 / aa);
float2 lip = saturate(1. - abs(edge - .78) / (.22 + aa)) * saturate(.45 / aa);
float cut = frac(dot(floor(U / tile), float2(.75487767, .56984029)));
float grain = saturate(sqrt(max(0., Vein.r)) * 2.);
return Tone * (.88 + cut * .085 + grain * .44 - .52 * max(seam.x, seam.y)
               + .14 * max(lip.x, lip.y)) + .038 * grain * grain;
""", out.CMOT_FLOAT3, U=plane, Vein=sample, Tone=tint)
    rough = custom("Vein gloss", -350, 30, """
return saturate(Polish + .16 * saturate(sqrt(max(0., Vein.r)) * 3.) - .035);
""", out.CMOT_FLOAT1, Vein=sample, Polish=polish)
    finish(BASE_COLOR=base, ROUGHNESS=rough)

    # A circular light source inside the solid oculus reveal. The model and
    # suspended metalwork in front of it provide parallax at oblique angles.
    mat = material("M_SanctumCorona")
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    uv = node(ue.MaterialExpressionTextureCoordinate, -920, -360)
    time = node(ue.MaterialExpressionTime, -920, -120)
    light = node(ue.MaterialExpressionVectorParameter, -920, 80, parameter_name="Radiance",
                 default_value=ue.LinearColor(1., .88, .65, 1))
    mask = custom("Round aperture", -400, 150, """
return 1. - step(.5, length(UV - .5));
""", out.CMOT_FLOAT1, UV=uv)
    emission = custom("Solar limb and engraved meridian scale", -410, -330, """
float2 q = 2. * UV - 1.;
float r = length(q);
float aa = max(fwidth(r), .0004);
float angle = atan2(q.y, q.x + .00001);
float phase = angle * 3. + Seconds * .095;
float rays = .63 + .24 * sin(phase + sin(7. * angle - Seconds * .04))
                + .13 * cos(23. * angle + 4. * r);
float limb = abs(r - .515);
float glow = exp2(-limb * 10.) * rays + 3.6 * exp2(-limb * 55.);
float2 rings = abs(r - float2(.76, .955));
float2 lines = saturate(1. - rings / (aa + .003)) * saturate(.006 / aa);
float ticks = saturate(1. - abs(sin(60. * angle)) * 5.) * saturate(.009 / aa);
float dial = ticks * smoothstep(.775, .782, r) * (1. - smoothstep(.815, .822, r));
return Hue * (.042 + glow + 1.6 * lines.x + .75 * lines.y + 1.3 * dial);
""", out.CMOT_FLOAT3, UV=uv, Seconds=time, Hue=light)
    finish(EMISSIVE_COLOR=emission, OPACITY_MASK=mask)
    ue.log("[SanctumArt] Complete")
