"""UE commandlet -AllowCommandletRendering. Import SM_Oasis and bake its radial PCG graph.
Place/regenerate in the level with place_oasis.py (-ExecutePythonScript).
"""
from math import pi, sin, cos, tau, hypot
from pathlib import Path
from random import Random
import sys
import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from import_meridian import FINISHES, PKG as MERIDIAN, import_hull, lib, mel, tools, writable
from oasis_surface import HALF, RADIUS, SECTOR, plant_frame, distance_to_path

PACKAGE = '/Game/Orbital/Oasis'
GRAPH = PACKAGE+'/PCG_Oasis'
MEADOW_NAME = 'M_OasisMeadow'
# The paths are in metres, matched to distance_to_path() in oasis_surface.py.
# Hull-local phase separates the three identical UV islands during spin and orbit.
MEADOW = """
float2 p=(UV-0.5)*float2(1760.,471.238898);
float x=p.x, y=p.y;
float edgeWob=3.2*(Macro.r-.5)+1.6*(DetailGrass.g-.5);
float d=abs(y-62*sin(x*.007)-26*sin(x*.017+.6))-6;
d=min(d,abs(y+115+56*cos(x*.009))-3);
d=min(d,abs(y-135-41*sin(x*.011))-3);
d=min(d,abs(abs(x)-530-33*cos(y*.022))-4);
d=min(d,abs(length(p-float2(0,15))-88)-5);
float pathEdge=d+edgeWob;
float path=1.-smoothstep(-1.1,2.6,pathEdge);
float shoulder=smoothstep(-1.5,0.6,pathEdge)*(1.-smoothstep(0.6,5.2,pathEdge));

// Multi-scale non-repeating turf variation (breaks 1.76 km cylinder tiling + simulates wind waves).
float broad=.5+.26*sin(x*.013+y*.019)+.16*cos(.029*y-.021*x)+.08*sin(.071*x+.043*y);
float windWave=.5+.5*sin(x*.048+y*.022+2.1*sin(y*.015));
float canopyHint=smoothstep(.15,.85,.5+.35*sin(.029*x+.036*y)+.25*cos(.017*x-.056*y));
float3 baseSample=lerp(Grass,DetailGrass,.45);
float3 lushCol=float3(.48,.76,.46);
float3 warmCol=float3(1.18,1.14,.68);
float3 mossCol=float3(.34,.56,.34);
float3 turf=baseSample*lerp(lushCol,warmCol,broad);
turf=lerp(turf,turf*mossCol*1.45,canopyHint*.42);
turf*=.84+.34*Macro.g+.10*(windWave-.5);
turf=lerp(turf,baseSample*float3(.76,.88,.54),shoulder*.38);

// Continuous washes with warped contours. No nearest-cell masks at any distance.
float farAlpha=smoothstep(4500.,20500.,Dist);
float2 q=p+HullPos.yz*.004;
q+=float2(27.*sin(q.y*.019+q.x*.012),18.*cos(q.x*.021-q.y*.013));
float basin=.5+.24*sin(q.x*.015+q.y*.026)+.17*cos(q.y*.043-q.x*.009)
              +.09*sin(q.x*.038+q.y*.067);
float drift=.5+.23*cos(q.y*.093+.8*sin(q.x*.073))+.17*sin(q.x*.058+q.y*.112)
              +.10*cos(q.x*.164-q.y*.081);
float bank=smoothstep(.27,.78,basin+.26*(drift-.5));
float3 farTurf=turf*lerp(float3(.54,.82,.77),float3(1.26,1.11,.71),bank);
// Same strip and species phases as FlowerDriftWeight. Geometry thins out over
// its own flower beds, even when no streaming tiles exist on the facing wall.
float strip=HullPos.z<0. ? 0. : (HullPos.y<0. ? 1. : 2.);
float3 phase=strip*2.13+float3(1.,2.,3.)*1.67;
float3 patches=.5+.28*sin(.055*x+.041*y+phase)+.19*cos(.089*y-.063*x+phase*.7)
                  +.10*sin(.145*x-.118*y-phase*1.2);
float3 blooms=smoothstep(.52,.88,patches+.15*(Macro.g-.5)+.1*(drift-.5));
float3 petals=blooms.x*float3(.56,.57,.42)+blooms.y*float3(.61,.40,.09)+blooms.z*float3(.36,.21,.32);
float weight=dot(blooms,float3(1.,1.,1.));
float coverage=(.18+.17*smoothstep(11000.,37000.,Dist))*(1.-.6*canopyHint);
farTurf=lerp(farTurf,petals/max(.001,weight),coverage*saturate(weight));
farTurf*=.88+.24*drift+.20*(DetailGrass.g-.5);
turf=lerp(turf,farTurf,farAlpha*(1.-path)*(1.-.68*shoulder));

// Organic dirt footpath with gravel variation and grassy shoulders.
float gravel=.82+.32*DetailGrass.r;
float3 stone=Soil*float3(.92,.86,.76)*gravel;
stone=lerp(stone,turf*1.05,(1.-smoothstep(-1.,1.2,pathEdge))*.18);
return lerp(turf,stone,path);
"""

MEADOW_ROUGH = """
float2 p=(UV-0.5)*float2(1760.,471.238898);
float x=p.x, y=p.y;
float edgeWob=3.2*(Macro.r-.5)+1.6*(DetailGrass.g-.5);
float d=abs(y-62*sin(x*.007)-26*sin(x*.017+.6))-6;
d=min(d,abs(y+115+56*cos(x*.009))-3);
d=min(d,abs(y-135-41*sin(x*.011))-3);
d=min(d,abs(abs(x)-530-33*cos(y*.022))-4);
d=min(d,abs(length(p-float2(0,15))-88)-5);
float path=1.-smoothstep(-1.1,2.6,d+edgeWob);
float wave=.5+.5*sin(x*.048+y*.022+2.1*sin(y*.015));
float grassR=lerp(.70,.92,Macro.g*.7+wave*.3);
return lerp(grassR,.94,path);
"""

# Grass & flowers are now streamed at full level-2 LGT_MWAM_Grass density around the camera at runtime by
# UOrbitalMeadowStreamer (Source/EbbingRainbow/Orbital/Oasis/OrbitalMeadowStreamer.cpp), eliminating ~476k static-baked
# instances from PCG_Oasis.uasset / Lvl_Cosmos.umap while jumping local grass & flower density ~20x.
#
# PCG_Oasis owns the persistent macro vegetation across the 2.49M m2 cylinder:
#   - Reduced, performance-friendly total density (~6,150 trees) with uniform 6-species distribution:
#     * ALL 8 Fir tree variants (SM_Fir_Tree_01..08) as the conifer ISM matrix (~1/6)
#     * ALL 5 Megaplant tree species (Cedar, Cypress, Alder, Ginkgo, Yoshino Cherry — 20 leafy variants, ~5/6)
#   - Understory woodland bushes (SM_Bush_01, 03, 06, 08) as static ISM
#   - Flowering Megaplant shrubs (Shrub_Japanese_Knotweed_01 A/D/F/G) in sunlit glades & borders
TREE_SPECIES = ('Fir', 'Cedar', 'Cypress', 'Alder', 'Ginkgo', 'Cherry')

MEGA_SPECIES = [
    dict(key='Cedar', folder='Tree_Himalayan_Cedar', name='Tree_Himalayan_Cedar_01',
         variants=(('A', 4), ('B', 4), ('C', 3), ('D', 2), ('E', 2)),
         scale=(.92, 1.32)),
    dict(key='Cypress', folder='Tree_Japanese_Cypress', name='Tree_Japanese_Cypress_01',
         variants=(('A', 3), ('B', 4), ('C', 4), ('D', 3)),
         scale=(.72, 1.02)),
    dict(key='Alder', folder='Tree_Black_Alder', name='Tree_Black_Alder_01',
         variants=(('A', 4), ('B', 4), ('C', 4), ('D', 4)),
         scale=(.95, 1.30)),
    dict(key='Ginkgo', folder='Tree_Ginkgo', name='Tree_Ginkgo_01',
         variants=(('A', 4), ('B', 4), ('C', 3), ('D', 2)),
         scale=(1.12, 1.58)),
    dict(key='Cherry', folder='Tree_Yoshino_Cherry', name='Tree_Yoshino_Cherry_01',
         variants=(('A', 5), ('B', 4), ('C', 2)),
         scale=(1.42, 2.05)),
]

MEGA_SHRUBS = [
    dict(key='Knotweed', folder='Shrub_Japanese_Knotweed', name='Shrub_Japanese_Knotweed_01',
         variants=(('A', 4), ('D', 3), ('F', 4), ('G', 3)),
         scale=(.90, 1.45)),
]

# Mirror OrbitalOasisLayout::GetPillarSites() so baked trees stay clear of all 12 energy pillars.
PILLAR_SITES = (
    (0, -455.0,  95.0), (0, -165.0, -90.0), (0, 165.0,  90.0), (0, 455.0, -95.0),
    (1, -580.0,  75.0), (1, -160.0, -85.0), (1, 145.0,  70.0), (1, 510.0,  65.0),
    (2, -560.0, -70.0), (2,  -90.0,  95.0), (2, 130.0, 120.0), (2, 530.0,  80.0),
)

# Mirror Strip 0 monumental gate piers & flanking spires from OrbitalOasisRuins.cpp.
STRIP0_MONUMENT_FOOTINGS = (
    (300.0, -92.0, 18.0), (300.0, 92.0, 18.0),
    (-300.0, -94.0, 18.0), (-300.0, 94.0, 18.0),
    (755.0, -148.0, 15.0), (430.0, 168.0, 15.0), (165.0, -162.0, 15.0),
    (-165.0, 164.0, 15.0), (-435.0, -168.0, 15.0),
    (-600.0, -155.0, 15.0), (-600.0, 155.0, 15.0), (-765.0, 152.0, 15.0),
)


def in_spawn_clearing(strip, x, y):
    """Keep the Ruined Landing Pad, Hall footprint, Strip 0 monuments, and pillar sites unobstructed."""
    if strip == 0:
        # Central Ruined Landing Pad (0, 0), +-X ramps, and Skiff wingspan clearance.
        if hypot(x, y) < 38.0:
            return True
        if -44.0 <= x <= 36.0 and abs(y) <= 24.0:
            return True
        # Relocated Hall Base (+600, 0) + flared corners + forecourt approach.
        if 505.0 <= x <= 670.0 and abs(y) <= 68.0:
            return True
        for mx, my, rad in STRIP0_MONUMENT_FOOTINGS:
            if hypot(x - mx, y - my) < rad:
                return True
    for ps, px, py in PILLAR_SITES:
        if ps == strip and hypot(x - px, y - py) < 12.0:
            return True
    return False


def mega_entries(spec):
    """Aliased soft-object paths for the species' Megaplant variants (same form as level 2)."""
    name = spec['name']
    return [('/Game/Megaplant_Library/%s/%s/%s_%s.%s_%s' % (spec['folder'], name, name, suffix, name, suffix), weight)
            for suffix, weight in spec['variants']]


def species_at(strip, x, y, rng):
    """Organic ~70 m domain-warped Latin-square groves: coherent woodland patches with even 6-species balance."""
    wx = x + 22.0 * sin(0.017 * y + strip * 1.7) + 12.0 * cos(0.029 * x - 0.021 * y)
    wy = y + 22.0 * cos(0.015 * x + strip * 2.3) + 12.0 * sin(0.025 * y + 0.013 * x)
    # Soft boundary dither so neighbouring groves mingle naturally instead of hard grid seams.
    wx += rng.uniform(-12.0, 12.0)
    wy += rng.uniform(-12.0, 12.0)
    gx = int((wx + 1200.0) // 70.0)
    gy = int((wy + 400.0) // 70.0)
    row_perm = (0, 2, 4, 1, 3, 5)
    idx = (gx + row_perm[gy % 6] + strip * 2) % 6
    return TREE_SPECIES[idx]


def safe_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as exc:
        ue.log(f'[Oasis] skip optional prop {prop}: {exc}')


def surface_up(strip, x, y):
    """Inward-facing normal of the actual baked terrain surface (central difference of plant_frame)."""
    e = 1.0
    a, b = plant_frame(strip, x+e, y), plant_frame(strip, x-e, y)
    c, d = plant_frame(strip, x, y+e), plant_frame(strip, x, y-e)
    tx = (a[0]-b[0], a[1]-b[1], a[2]-b[2])
    ty = (c[0]-d[0], c[1]-d[1], c[2]-d[2])
    n = (tx[1]*ty[2]-tx[2]*ty[1], tx[2]*ty[0]-tx[0]*ty[2], tx[0]*ty[1]-tx[1]*ty[0])
    length = max((n[0]**2+n[1]**2+n[2]**2)**.5, 1e-9)
    n = (n[0]/length, n[1]/length, n[2]/length)
    px, py, pz = plant_frame(strip, x, y)
    if n[0]*px + n[1]*py + n[2]*pz > 0:
        n = (-n[0], -n[1], -n[2])
    return ue.Vector(n[0], n[1], n[2])


def palette():
    result = {key:ue.load_asset(MERIDIAN+'/'+('M_MeridianWindow' if key=='Glazing' else 'MI_Meridian_'+key))
              for key in FINISHES}
    strip = ue.load_asset(PACKAGE + '/M_OasisStrip')
    result['IceLight'] = result['Beacon'] = strip
    assert all(result.values())
    path = PACKAGE+'/'+MEADOW_NAME
    if '-OasisReuseMaterials' in ue.SystemLibrary.get_command_line():
        result['Meadow'] = ue.load_asset(path)
        assert result['Meadow']
        return result
    writable(path)
    mat = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        MEADOW_NAME, PACKAGE, ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)

    def node(cls, x, y, **settings):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k,v in settings.items():
            expr.set_editor_property(k,v)
        return expr

    def wire(a, b, pin, out=''):
        assert mel.connect_material_expressions(a, out, b, pin)

    def sample(key, y, metres, normal=False):
        tex = ue.load_asset('/Game/MWLandscapeAutoMaterial/Textures/Ground/TEX_MWAM_'+key)
        assert tex
        coords = node(ue.MaterialExpressionTextureCoordinate, -1510,y,
                      u_tiling=2*HALF/metres, v_tiling=RADIUS*SECTOR/metres)
        st = ue.MaterialSamplerType
        sampler = st.SAMPLERTYPE_NORMAL if normal else st.SAMPLERTYPE_COLOR
        if tex.get_editor_property('virtual_texture_streaming'):
            sampler = st.SAMPLERTYPE_VIRTUAL_NORMAL if normal else st.SAMPLERTYPE_VIRTUAL_COLOR
        ts = node(ue.MaterialExpressionTextureSample,-1160,y,texture=tex,sampler_type=sampler)
        wire(coords,ts,'UVs')
        return ts

    inputs = []
    for label in ('UV','Grass','Soil','Macro','DetailGrass','Dist','HullPos'):
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', label)
        inputs.append(pin)
    uv_node = node(ue.MaterialExpressionTextureCoordinate,-1260,-620)
    grass_node = sample('Grass_col',-440,5.2)
    soil_node = sample('SandA_col',-140,4.2)
    macro_node = sample('Grass_col',160,83)
    detail_node = sample('Grass_col',360,19)
    wp_node = node(ue.MaterialExpressionWorldPosition,-1260,620)
    cam_node = node(ue.MaterialExpressionCameraPositionWS,-1260,760)
    dist_node = node(ue.MaterialExpressionDistance,-980,680)
    wire(wp_node, dist_node, 'A')
    wire(cam_node, dist_node, 'B')

    space = ue.MaterialPositionTransformSource
    hull_node = node(ue.MaterialExpressionTransformPosition,-980,890,
                     transform_source_type=space.TRANSFORMPOSSOURCE_WORLD,
                     transform_type=space.TRANSFORMPOSSOURCE_LOCAL)
    wire(wp_node,hull_node,'')
    surface = node(ue.MaterialExpressionCustom,-680,-160,description='Oasis meadow and footpaths',
                   inputs=inputs, output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, code=MEADOW)
    wire(uv_node,surface,'UV')
    wire(grass_node,surface,'Grass','RGB')
    wire(soil_node,surface,'Soil','RGB')
    wire(macro_node,surface,'Macro','RGB')
    wire(detail_node,surface,'DetailGrass','RGB')
    wire(dist_node,surface,'Dist')
    wire(hull_node,surface,'HullPos')

    rough_inputs = []
    for label in ('UV','Macro','DetailGrass'):
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', label)
        rough_inputs.append(pin)
    rough = node(ue.MaterialExpressionCustom,-680,180,description='Meadow roughness variation',
                 inputs=rough_inputs, output_type=ue.CustomMaterialOutputType.CMOT_FLOAT1, code=MEADOW_ROUGH)
    wire(uv_node,rough,'UV')
    wire(macro_node,rough,'Macro','RGB')
    wire(detail_node,rough,'DetailGrass','RGB')

    em = node(ue.MaterialExpressionMultiply,-340,70,const_b=.045)
    wire(surface,em,'A')
    mp = ue.MaterialProperty
    for n,ch,p in [(surface,'',mp.MP_BASE_COLOR), (em,'',mp.MP_EMISSIVE_COLOR),
                   (sample('Grass_nrm',580,5.2,True),'RGB',mp.MP_NORMAL),
                   (rough,'',mp.MP_ROUGHNESS)]:
        assert mel.connect_material_property(n,ch,p)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    result['Meadow'] = mat
    return result


def point(strip, x, y, size, rng, sink=18., up=None, spin=None):
    px, py, pz = plant_frame(strip, x, y)
    if up is None:
        r = hypot(py,pz)
        up = ue.Vector(0, -py/r, -pz/r)
    if spin is None:
        spin = tau*rng.random()
    # Tangent perpendicular to any (possibly terrain-tilted) up: rotate a stable basis vector around it.
    ref = (1., 0., 0.) if abs(up.x) < .9 else (0., 1., 0.)
    d = ref[0]*up.x + ref[1]*up.y + ref[2]*up.z
    t = (ref[0]-up.x*d, ref[1]-up.y*d, ref[2]-up.z*d)
    length = max((t[0]**2+t[1]**2+t[2]**2)**.5, 1e-9)
    t1 = (t[0]/length, t[1]/length, t[2]/length)
    t2 = (up.y*t1[2]-up.z*t1[1], up.z*t1[0]-up.x*t1[2], up.x*t1[1]-up.y*t1[0])
    along = ue.Vector(t1[0]*cos(spin)+t2[0]*sin(spin),
                      t1[1]*cos(spin)+t2[1]*sin(spin),
                      t1[2]*cos(spin)+t2[2]*sin(spin))
    rot = ue.MathLibrary.make_rot_from_zx(up, along)
    loc = ue.Vector(100*px, 100*py, 100*pz) - up*sink
    p = ue.PCGPoint()
    p.set_editor_property('transform', ue.Transform(location=loc, rotation=rot, scale=ue.Vector(size,size,size)))
    p.set_editor_property('seed',rng.randrange(1,2147483647))
    p.set_editor_property('density',1.)
    return p


def tree_points():
    """Yield (species, PCGPoint): lighter ~6,150-tree woodland evenly balanced across Fir + 5 Megaplant species."""
    rng = Random(818)
    ranges = {spec['key']: spec['scale'] for spec in MEGA_SPECIES}
    half_w = RADIUS * SECTOR * 0.5 - 8.0
    for strip in range(3):
        for i in range(-65, 66):
            for j in range(-17, 18):
                x = 13.5 * i + rng.uniform(-5.4, 5.4)
                y = 13.5 * j + rng.uniform(-5.4, 5.4)
                if abs(x) > HALF - 12.0 or abs(y) > half_w or in_spawn_clearing(strip, x, y):
                    continue
                mass = sin(.029*x + .036*y + strip*2) + .69*cos(.017*x - .056*y) + .38*sin(.12*y - .078*x)
                if distance_to_path(x, y) < 6.5 or (mass < -.10 and rng.random() > .055):
                    continue
                species = species_at(strip, x, y, rng)
                # Frame the central spawn vista ring with varied Megaplant specimens.
                if strip == 0 and 18.0 < hypot(x, y - 15.0) < 75.0 and rng.random() < 0.25:
                    species = rng.choice(('Cherry', 'Ginkgo', 'Cedar', 'Alder'))
                if species == 'Fir':
                    size = rng.uniform(1.10, 1.95) * (1.16 if mass > 1 else 1)
                else:
                    size = rng.uniform(*ranges[species]) * (1.12 if mass > 1 else 1)
                yield species, point(strip, x, y, size, rng, 18.)


def bush_points():
    """Woodland understory shrubs (SM_Bush_01/03/06/08) hugging grove edges, clearings and trail margins."""
    rng = Random(919)
    width = RADIUS * SECTOR * .5 - 8.0
    for strip in range(3):
        for i in range(-51, 52):
            for j in range(-13, 14):
                x = 17.0 * i + rng.uniform(-6.8, 6.8)
                y = 17.0 * j + rng.uniform(-6.8, 6.8)
                if abs(x) > HALF - 10 or abs(y) > width or in_spawn_clearing(strip, x, y):
                    continue
                pdist = distance_to_path(x, y)
                if pdist < 2.2:
                    continue
                mass = sin(.029*x + .036*y + strip*2) + .69*cos(.017*x - .056*y) + .38*sin(.12*y - .078*x)
                edge_band = (-0.35 <= mass <= 0.65)
                near_path = (2.2 <= pdist <= 11.0)
                prob = 0.56 if (edge_band and near_path) else (0.32 if edge_band else (0.26 if near_path else 0.07))
                if rng.random() > prob:
                    continue
                up = surface_up(strip, x, y)
                size = rng.uniform(0.80, 1.50)
                yield point(strip, x, y, size, rng, 8., up=up)


def knotweed_points():
    """Flowering Megaplant understory shrubs (Shrub_Japanese_Knotweed_01 A/D/F/G) in natural meadow pockets."""
    rng = Random(947)
    width = RADIUS * SECTOR * .5 - 10.0
    for strip in range(3):
        for i in range(-36, 37):
            for j in range(-9, 10):
                x = 24.0 * i + rng.uniform(-9.0, 9.0)
                y = 24.0 * j + rng.uniform(-9.0, 9.0)
                if abs(x) > HALF - 12 or abs(y) > width or in_spawn_clearing(strip, x, y):
                    continue
                pdist = distance_to_path(x, y)
                if pdist < 3.0:
                    continue
                pocket = sin(.041*x - .027*y + strip*1.7) + .55*cos(.062*y + .033*x)
                if pocket < 0.25 and not (strip == 0 and 16.0 < hypot(x, y - 15.0) < 90.0):
                    continue
                if rng.random() > 0.36:
                    continue
                up = surface_up(strip, x, y)
                size = rng.uniform(0.95, 1.50)
                yield point(strip, x, y, size, rng, 6., up=up)


def make_graph():
    writable(GRAPH)
    graph = ue.load_asset(GRAPH) if lib.does_asset_exist(GRAPH) else tools.create_asset(
        'PCG_Oasis', PACKAGE, ue.PCGGraph, None)
    for n in list(graph.get_editor_property('nodes')):
        graph.remove_node(n)

    def add(cls,x,y):
        node, settings = graph.add_node_of_type(cls)
        node.set_node_position(x,y)
        return node, settings

    def create_points(pts, y):
        source, data = add(ue.PCGCreatePointsSettings,0,y)
        data.set_editor_property('points_to_create',pts)
        del pts
        data.set_editor_property('coordinate_space',ue.PCGCoordinateSpace.ORIGINAL_COMPONENT)
        data.set_editor_property('cull_points_outside_volume',False)
        return source

    def static_branch(pts, y, meshes, shadows, cull, label, wpo_disable=5000):
        count = len(pts)
        source = create_points(pts, y)
        sink, spawn = add(ue.PCGStaticMeshSpawnerSettings,460,y)
        spawn.set_editor_property('synchronous_load',True)
        spawn.set_mesh_selector_type(ue.PCGMeshSelectorWeighted)
        selector = spawn.get_editor_property('mesh_selector_parameters')
        entries = []
        for path, weight in meshes:
            entry = ue.PCGMeshSelectorWeightedEntry()
            desc = ue.PCGSoftISMComponentDescriptor()
            mesh = ue.load_asset(path)
            assert mesh, path
            desc.set_editor_property('static_mesh',mesh)
            desc.set_editor_property('cast_shadow',shadows)
            desc.set_editor_property('world_position_offset_disable_distance',wpo_disable)
            safe_set(desc, 'affect_distance_field_lighting', False)
            safe_set(desc, 'visible_in_ray_tracing', False)
            if cull:
                desc.set_editor_property('instance_start_cull_distance',cull[0])
                desc.set_editor_property('instance_end_cull_distance',cull[1])
            body = desc.get_editor_property('body_instance')
            body.set_editor_property('collision_enabled',ue.CollisionEnabled.NO_COLLISION)
            desc.set_editor_property('body_instance',body)
            safe_set(desc, 'can_ever_affect_navigation', False)
            entry.set_editor_property('descriptor',desc)
            entry.set_editor_property('weight', weight)
            entries.append(entry)
        selector.set_editor_property('mesh_entries',entries)
        assert graph.add_edge(source,'Out',sink,'In')
        ue.log(f'[Oasis] PCG {label}: {count} points projected, {len(entries)} mesh kinds')
        return sink

    def skinned_branch(pts, y, spec, cast_shadow=True, cull=(110000, 165000)):
        """Level-2-style Megaplant branch: MeshPath attribute (weighted variants) -> skinned spawner."""
        source = create_points(pts, y)
        match, info = add(ue.PCGPointMatchAndSetSettings, 230, y)
        info.set_editor_property('set_target_type',ue.PCGMetadataTypes.SOFT_OBJECT_PATH)
        info.set_match_and_set_type(ue.PCGMatchAndSetWeighted)
        target = ue.PCGAttributePropertyOutputSelector()
        target.import_text('PCGBegin(MeshPath)PCGEnd')
        info.set_editor_property('set_target',target)
        weighted = info.get_editor_property('match_and_set_instance')
        entries = []
        for obj_path, weight in mega_entries(spec):
            entry = ue.PCGMatchAndSetWeightedEntry()
            value = ue.PCGMetadataTypesConstantStruct()
            value.set_editor_property('type',ue.PCGMetadataTypes.SOFT_OBJECT_PATH)
            value.set_editor_property('soft_object_path_value',ue.SoftObjectPath(obj_path))
            entry.set_editor_property('value',value)
            entry.set_editor_property('weight',weight)
            entries.append(entry)
        weighted.set_editor_property('entries',entries)
        assert graph.add_edge(source,'Out',match,'In')

        sink, spawn = add(ue.PCGSkinnedMeshSpawnerSettings, 470, y)
        spawn.set_editor_property('synchronous_load',True)
        selector = spawn.get_editor_property('mesh_selector_parameters')
        attr = ue.PCGAttributePropertyInputSelector()
        attr.import_text('PCGBegin(MeshPath)PCGEnd')
        selector.set_editor_property('mesh_attribute',attr)
        template = selector.get_editor_property('template_descriptor')
        template.set_editor_property('cast_shadow', cast_shadow)
        safe_set(template, 'instance_start_cull_distance', cull[0])
        safe_set(template, 'instance_end_cull_distance', cull[1])
        body = template.get_editor_property('body_instance')
        body.set_editor_property('collision_enabled',ue.CollisionEnabled.NO_COLLISION)
        template.set_editor_property('body_instance',body)
        selector.set_editor_property('template_descriptor',template)
        assert graph.add_edge(match,'Out',sink,'In')
        return sink

    buckets = {'Fir': []}
    for spec in MEGA_SPECIES:
        buckets[spec['key']] = []
    for species, p in tree_points():
        buckets[species].append(p)
    ue.log('[Oasis] PCG trees projected: ' + ', '.join('%s=%d' % (k, len(v)) for k, v in buckets.items()))

    # ALL 8 fir variants visible across the entire 1.76 km x 900 m cylinder.
    static_branch(buckets['Fir'], 0,
                  [('/Game/Fishermans_Cabin/Meshes/Foliage/Tree/SM_Fir_Tree_0'+str(i),w)
                   for i,w in ((1,2),(2,2),(3,3),(4,2),(5,3),(6,4),(7,2),(8,2))],
                  True, (220000, 260000), 'fir', wpo_disable=2600)
    y = 440
    for spec in MEGA_SPECIES:
        skinned_branch(buckets[spec['key']], y, spec, cast_shadow=True, cull=(220000, 260000))
        ue.log('[Oasis] PCG %s: %d points projected' % (spec['key'], len(buckets[spec['key']])))
        y += 360

    # Understory woodland bushes (nanite Voxelize static meshes, no shadows/DF/RT/nav).
    bushes = list(bush_points())
    static_branch(bushes, y,
                  [('/Game/Fishermans_Cabin/Meshes/Foliage/Bush/SM_Bush_0'+str(i), w)
                   for i, w in ((1, 3), (3, 3), (6, 2), (8, 3))],
                  False, (50000, 75000), 'bush', wpo_disable=2600)
    y += 360

    # Flowering Megaplant understory shrubs (lighter variants A/D/F/G).
    knotweeds = list(knotweed_points())
    for spec in MEGA_SHRUBS:
        skinned_branch(knotweeds, y, spec, cast_shadow=False, cull=(50000, 75000))
        ue.log('[Oasis] PCG %s: %d points projected' % (spec['key'], len(knotweeds)))
        y += 360

    assert lib.save_loaded_asset(graph, only_if_is_dirty=False)
    ue.log('[Oasis] PCG graph saved (grass & flowers streamed at runtime by UOrbitalMeadowStreamer)')


def import_oasis_mesh(reuse_materials=False):
    existing = ue.load_asset(PACKAGE+'/SM_Oasis') if reuse_materials else None
    materials = {str(slot.material_slot_name): slot.material_interface
                 for slot in existing.get_editor_property('static_materials')} if existing else None
    return import_hull(PACKAGE, 'SM_Oasis', PROJECT_ROOT/'Saved/Oasis/SM_Oasis.fbx',
                       set(FINISHES)|{'Meadow'}, 208750,
                       lambda: materials if materials is not None else palette())


if __name__ == '__main__':
    flags = ue.SystemLibrary.get_command_line()
    if '-OasisMeadowOnly' in flags:
        palette()
        ue.log('[Oasis] M_OasisMeadow rebuilt')
    else:
        if '-OasisGraphOnly' not in flags:
            import_oasis_mesh('-OasisReuseMaterials' in flags)
        if '-OasisMeshOnly' not in flags:
            make_graph()
