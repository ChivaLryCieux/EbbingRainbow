"""Author the glacier ring and bake its mip-filtered data maps in UE Python."""
import math
from pathlib import Path
import random
import struct
import sys

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from _project_paths import PROJECT_ROOT
from build_glacier_materials import (
    PKG, clear_readonly, lib, load_or_create_material, make_custom, mel, mp, save_material, tools,
)


def smooth(lo, hi, x):
    t = min(1., max(0., (x - lo) / (hi - lo)))
    return t * t * (3 - 2 * t)


def threads(width, height):
    # R: optical density, G: mineral mix, B: isolated reflective grains.
    rng = random.Random(8137)
    profiles = []
    for period in (1, 3, 11, 47, 159):
        knots = [rng.uniform(-1, 1) for _ in range(width // period + 2)]
        profiles.append([knots[i // period] * (1 - i % period / period)
                         + knots[i // period + 1] * (i % period / period) for i in range(width)])
    bands = []
    for x, (hair, fibre, rope, lane, mass) in enumerate(zip(*profiles)):
        r = 313.335 + 246.665 * (x + .5) / width

        def belt(a, b, feather):
            return smooth(a - feather, a + feather, r) * (1 - smooth(b - feather, b + feather, r))

        ivory = belt(335, 395, 3)
        amber = belt(410, 475, 4)
        outer = belt(495, 557, 3) * (1 - smooth(507, 563, r))
        inner = belt(314, 335, 2)
        base = .06 + .29 * inner + .71 * ivory + .48 * amber + .33 * outer
        density = base * (1 + .19 * mass + .28 * lane + .31 * rope + .38 * fibre + .44 * hair)
        gold = .06 + .12 * lane + .42 * amber + .18 * outer + .21 * fibre
        # Irregular bright lines survive in the divisions. Broader veins mark their lips.
        if rng.random() < .049:
            density += rng.uniform(.25, .67)
            gold = rng.choice((.02, .75, 1.))
        for centre, spread in ((333.4, .32), (396.7, .21), (408, .46), (478, .23), (500, .55), (539, .28)):
            accent = math.exp(-((r - centre) / spread) ** 2)
            density += accent * .78
            gold += accent * .75
        bands.append((max(.015, density), min(1, max(0, gold)), rng.random() * math.tau))

    for y in range(height):
        phase = math.tau * y / height
        for density, gold, seed in bands:
            light = .98 + .15 * math.sin(phase * 3 + seed) + .1 * rng.uniform(-1, 1)
            glint = rng.uniform(.45, 1.) if rng.random() < .007 else 0.
            yield min(1., density * light), gold, glint


def fractures(width, height):
    # Periodic warped cellular field. Store grain facets, fissures and bright lips separately.
    rng = random.Random(7903)
    n = 9
    sites = [[(rng.uniform(.12, .88), rng.uniform(.12, .88), rng.random())
              for _ in range(n)] for _ in range(n)]
    for y in range(height):
        for x in range(width):
            u, v = x / width, y / height
            a = u * n + .053 * math.sin(math.tau * (8*v - 3*u)) + .013 * math.sin(math.tau * 37*v)
            b = v * n + .044 * math.sin(math.tau * (6*u + 5*v)) + .015 * math.sin(math.tau * 41*u)
            first = second = 10.
            for j in range(math.floor(b)-1, math.floor(b)+2):
                for i in range(math.floor(a)-1, math.floor(a)+2):
                    p, q, tint = sites[j % n][i % n]
                    d = (a-i-p)**2 + (b-j-q)**2
                    if d < first:
                        second, first, facet = first, d, tint
                    elif d < second:
                        second = d
            edge = math.sqrt(second) - math.sqrt(first)
            yield facet, 1 - smooth(0., .028, edge), 1 - smooth(0., .023, abs(edge - .037))


def bake(name, width, height, generator):
    folder = PROJECT_ROOT / "Saved" / "GlacierRing"
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / (name + ".tga")
    data = bytearray()
    for red, green, blue in generator(width, height):
        data.extend((round(255*blue), round(255*green), round(255*red)))
    assert len(data) == width * height * 3
    path.write_bytes(struct.pack("<BBB9xHHBB", 0, 0, 2, width, height, 24, 32) + data)
    clear_readonly(f"{PKG}/{name}")
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = PKG
    task.automated = task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    tex, = [o for o in task.get_objects() if isinstance(o, ue.Texture2D)]
    assert tex.get_path_name() == f"{PKG}/{name}.{name}"
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    # Custom polar lookup on a procedural mesh has no static streaming UV factors.
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("address_x", ue.TextureAddress.TA_CLAMP if generator is threads else ue.TextureAddress.TA_WRAP)
    tex.set_editor_property("address_y", ue.TextureAddress.TA_WRAP)
    assert lib.save_loaded_asset(tex, only_if_is_dirty=False)
    ue.log(f"[Glacier] PASS saved {name} {width}x{height}")
    return tex


SHADER = r"""
// CPD 0..3 carry local sun direction and cloud radius in mesh units.
// CPD 4 converts mesh units to design metres, including the scaled level preview.
float3 p = LocalPos * MetresPerUnit;
float radius = length(p.xy);
float u = UV.x;
float2 polar = float2(u, UV.y * 24.0);
float3 thread = Texture2DSample(Threads, ThreadsSampler, polar).rgb;
float density = thread.r;
float gold = thread.g;
float depthM = DepthCm * 0.01;
float nearIce = 1.0 - smoothstep(12.0, 85.0, depthM);
float edge = smoothstep(0.0, 0.024, u) * (1.0 - smoothstep(0.92, 1.0, u));
float facing = abs(dot(NWS, VWS));
float grazing = (1.0-facing) * (1.0-facing);

float3 ivory = float3(1.0, 0.905, 0.773);
float3 brass = float3(1.0, 0.532, 0.195);
float3 graphite = float3(0.074, 0.062, 0.053);
float3 tint = lerp(ivory, brass, gold);
float3 light = graphite + tint * (0.30 * density + 1.84 * density * density);
float opacity = 0.20 + 0.66 * sqrt(density);
light += thread.b * lerp(ivory, brass, saturate(0.26 + gold)) * 4.8;

// Analytic eclipse: distance from this point's sunward ray to the planet centre.
float3 sun = float3(SunX, SunY, SunZ);
float along = max(0.0, -dot(p, sun));
float miss = sqrt(max(0.0, dot(p,p) - along * along));
float penumbra = 3.0 + 0.065 * along;
float planet = CloudRadius * MetresPerUnit;
float lit = smoothstep(planet - penumbra, planet + penumbra, miss);

// Local ice plates on both faces. Rotate the second octave to break tile repetition.
// Derivatives are taken outside the branch so adjacent fragments can cross the LOD.
float2 cell = p.xy / 12.0;
float2 fine = float2(1.73*cell.x - 1.27*cell.y, 1.27*cell.x + 1.73*cell.y);
float2 dx = ddx(cell), dy = ddy(cell), dx2 = ddx(fine), dy2 = ddy(fine);
float radialFootprint = fwidth(radius);
[branch] if (nearIce > 0.0)
{
    float3 a = Texture2DSampleGrad(Ice, IceSampler, cell, dx, dy).rgb;
    float3 b = Texture2DSampleGrad(Ice, IceSampler, fine, dx2, dy2).rgb;
    float fracture = saturate(a.g + 0.4*b.g);
    float bevel = a.b + 0.28*b.b;
    float facet = a.r * 0.7 + b.r * 0.3;
    float3 slab = light * (0.48 + 0.30 * facet) + graphite * (1.1 + 1.6 * facet);
    slab *= 1.0 - 0.68 * fracture;
    slab += lerp(ivory, brass, gold) * bevel * (0.13 + facet * 0.24 + grazing * 0.23);
    // Narrow strata are displaced at fractures. Fade before a pixel spans a vein.
    float layers = radius * 4.7 + 0.37 * facet + 0.12 * b.g;
    float vein = 1.0 - smoothstep(0.0, 0.055 + 0.048*a.r, abs(frac(layers)-0.5));
    vein *= (1.0 - smoothstep(0.008, 0.036, radialFootprint)) * gold * b.r;
    slab += brass * vein * (0.65 + grazing);
    light = lerp(light, slab, nearIce);
    opacity = lerp(opacity, 0.78 + 0.14 * facet, nearIce);
}
light *= (0.16 + 0.84 * lit) * (1.0 + 0.24 * grazing);
light += brass * gold * density * 0.07;
opacity *= lerp(0.19 + 0.81 * edge, 1.0, nearIce);
return float4(light * Intensity, saturate(opacity + 0.065 * grazing));
"""


def build():
    bands = bake("T_GlacierFilaments", 4096, 256, threads)
    plates = bake("T_GlacierFacets", 512, 512, fractures)
    name = "M_GlacierRing"
    mat = load_or_create_material(name)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", False)  # Separate outward faces on the closed slab.
    mat.set_editor_property("use_translucency_vertex_fog", False)
    sources = {}

    def node(key, cls, **props):
        expr = mel.create_material_expression(mat, cls, -1150, -960 + len(sources) * 172)
        for prop, value in props.items():
            expr.set_editor_property(prop, value)
        sources[key] = expr

    node("LocalPos", ue.MaterialExpressionLocalPosition, local_origin=ue.LocalPositionOrigin.PRIMITIVE,
         included_offsets=ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    node("UV", ue.MaterialExpressionTextureCoordinate)
    node("DepthCm", ue.MaterialExpressionPixelDepth)
    node("NWS", ue.MaterialExpressionPixelNormalWS)
    node("VWS", ue.MaterialExpressionCameraVectorWS)
    for key, tex in (("Threads", bands), ("Ice", plates)):
        node(key, ue.MaterialExpressionTextureObject, texture=tex,
             sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    for i, key in enumerate(("SunX", "SunY", "SunZ", "CloudRadius", "MetresPerUnit")):
        node(key, ue.MaterialExpressionScalarParameter, parameter_name=key,
             use_custom_primitive_data=True, primitive_data_index=i)
    node("Intensity", ue.MaterialExpressionScalarParameter, parameter_name="Intensity", default_value=1.42)
    shader = make_custom(mat, SHADER, list(sources), ue.CustomMaterialOutputType.CMOT_FLOAT4, -580, 0)
    for key, expr in sources.items():
        assert mel.connect_material_expressions(expr, "", shader, key), key
    for i, (prop, code, result) in enumerate((
        (mp.MP_EMISSIVE_COLOR, "return rgba.rgb;", ue.CustomMaterialOutputType.CMOT_FLOAT3),
        (mp.MP_OPACITY, "return rgba.a;", ue.CustomMaterialOutputType.CMOT_FLOAT1),
    )):
        output = make_custom(mat, code, ["rgba"], result, -270, i * 240)
        assert mel.connect_material_expressions(shader, "", output, "rgba")
        assert mel.connect_material_property(output, "", prop)
    save_material(mat, name)


if __name__ == "__main__":
    build()
