"""Rebuild only the temple's world-scale architectural concrete in Unreal Python."""
import stat
import sys
from pathlib import Path
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

name = "M_TemplePrecast"
folder = "/Game/WFC/Temple"
asset = PROJECT_ROOT / "Content/WFC/Temple" / (name + ".uasset")
lib = u.EditorAssetLibrary
mel = u.MaterialEditingLibrary
if asset.exists():
    asset.chmod(asset.stat().st_mode | stat.S_IWRITE)
    material = u.load_asset(folder + "/" + name)
    mel.delete_all_material_expressions(material)
else:
    material = u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, u.Material, u.MaterialFactoryNew())
material.set_editor_property("used_with_instanced_static_meshes", True)


def node(kind, x, y, **kwargs):
    obj = mel.create_material_expression(material, kind, x, y)
    for key, value in kwargs.items():
        obj.set_editor_property(key, value)
    return obj


def custom(label, x, y, code, result, **inputs):
    pins = []
    for key in inputs:
        pin = u.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    expr = node(u.MaterialExpressionCustom, x, y, inputs=pins, code=code,
                description=label, output_type=result)
    for key, (src, channel) in inputs.items():
        assert mel.connect_material_expressions(src, channel, expr, key)
    return expr


# Dominant plane in world centimetres, independent of instance stretch.
pos = node(u.MaterialExpressionWorldPosition, -1550, -260)
normal = node(u.MaterialExpressionPixelNormalWS, -1550, 20)
plane = custom("Formwork (cm)", -1260, -240, """
float3 a = abs(N);
return a.z >= max(a.x,a.y) ? P.xy : (a.x > a.y ? P.yz : P.xz);
""", u.CustomMaterialOutputType.CMOT_FLOAT2, P=(pos, ""), N=(normal, ""))
uv = node(u.MaterialExpressionMultiply, -1010, -450, const_b=1.0/420.0)
assert mel.connect_material_expressions(plane, "", uv, "A")
texture = u.load_asset("/Game/Fab/Megascans/Surfaces/Smooth_Precast_Concrete_sekjcawb/"
                       "Raw/sekjcawb_tier_0/Textures/T_sekjcawb_8K_B")
sampler = (u.MaterialSamplerType.SAMPLERTYPE_VIRTUAL_COLOR
           if texture.get_editor_property("virtual_texture_streaming")
           else u.MaterialSamplerType.SAMPLERTYPE_COLOR)
stone = node(u.MaterialExpressionTextureSample, -790, -480, texture=texture, sampler_type=sampler)
assert mel.connect_material_expressions(uv, "", stone, "UVs")
tint = node(u.MaterialExpressionVectorParameter, -730, 130, parameter_name="Tint",
            default_value=u.LinearColor(.49, .46, .41, 1))
finish = custom("Panel seams and recessed ties", -380, -180, """
float2 panel = float2(240.,120.);
float2 edge = abs(frac(U / panel + .5) - .5) * panel;
float2 aa = max(fwidth(U), .05);
float2 seam = saturate(1.-edge / (.45+aa)) * saturate(1.3/aa);
float2 tie = (frac(U / 60.) - .5) * 60.;
float fw = max(aa.x,aa.y);
float hole = (1.-smoothstep(1.35-fw,1.75+fw,length(tie))) * saturate(2./fw);
float grain = dot(Grain, float3(.3,.6,.1));
float pour = frac(sin(dot(floor(U/panel),float2(43.37,17.19)))*2143.1);
return Tone * clamp(.65 + grain * 1.1, .56, 1.33)
    * ( .967 + .066 * pour - .28 * max(seam.x,seam.y) - .68 * hole * (1.-abs(N.z)) );
""", u.CustomMaterialOutputType.CMOT_FLOAT3, U=(plane, ""), Grain=(stone, "RGB"),
                Tone=(tint, ""), N=(normal, ""))
# A single refracted caustic across the dial. Reproject the same beam on
# neighbouring steps and decks. Attenuate at inspection distance and at grazing angles.
anchor = node(u.MaterialExpressionVectorParameter, -1530, 420, parameter_name="PrismOrigin",
              default_value=u.LinearColor(0, 0, 0, 1))
power = node(u.MaterialExpressionScalarParameter, -1530, 640, parameter_name="PrismPower", default_value=0.)
time = node(u.MaterialExpressionTime, -1530, 800)
eye = node(u.MaterialExpressionCameraPositionWS, -1530, 970)
prism = custom("Spectral caustic", -850, 510, """
float3 delta = P - Anchor;
float2 q = delta.xy + delta.z * float2(.58, -.31);
float axial = dot(q, float2(.835, .55));
float lateral = dot(q, float2(-.55, .835)) - 104.*sin(Seconds*.113);
float spread = clamp(130. + axial*.041, 78., 206.);
float t = .5 + .5*lateral/spread;
float3 rgb = .5 + .5*cos(6.2831853*(float3(0.,.3333,.6667)-saturate(t)*.785));
float envelope = (1.-smoothstep(.63, 1., abs(2.*t-1.))) *
    (1.-smoothstep(580.,1650.,abs(axial))) * smoothstep(420.,1520.,length(ViewPos-P));
return pow(saturate(rgb),1.7) * envelope * Power * (.76+.24*cos(Seconds*.16))
    * smoothstep(.05,.8,N.z);
""", u.CustomMaterialOutputType.CMOT_FLOAT3, P=(pos, ""), Anchor=(anchor, ""),
               Seconds=(time, ""), ViewPos=(eye, ""), Power=(power, ""), N=(normal, ""))
assert mel.connect_material_property(prism, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
rough = node(u.MaterialExpressionConstant, -350, 160, r=.81)
assert mel.connect_material_property(finish, "", u.MaterialProperty.MP_BASE_COLOR)
assert mel.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
errors = mel.recompile_material(material)
assert not errors, errors
assert lib.save_loaded_asset(material, only_if_is_dirty=False)
u.log("[Temple] Saved " + material.get_path_name())
