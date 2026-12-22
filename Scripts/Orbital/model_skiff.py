"""Blender batch build. Metres, +X nose, origin at pilot capsule centre."""
from pathlib import Path
from math import radians, sin, tan
import sys
import bpy

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
import model_meridian as m
from model_meridian import WHITE, PEARL, DARK, IRON, STEEL, TRIM, CELL, CABIN, SIGNAL, STRIP, SIGNS, V

glass = m.materials.pop()


def canopy_rows():
    # Cross-sections shared by the fixed pressure bulkhead, sill and moving glass.
    for x,w,base,top in [(-.69,.728,.099,.91),(-.22,.754,.099,.925),
                         (.25,.754,.099,.875),(.59,.754,.118,.746),
                         (.88,.73,.207,.534),(1.13,.655,.286,.314)]:
        yield [V((x,w*u,base+(top-base)*v)) for u,v in
               [(0,1),(.57,.974),(.82,.81),(.94,.48),(1,0)]]


def box(mat,x,y,z,l,w,h,c=0):
    m.box(mat,0,x,y,z,l,w,h,c)


def beam(mat,a,b,r):
    m.strut(mat,V(a),V(b),r,8)


def shell(mat,sections):
    m.part.loft(mat,[[V((x,y+u,z+v)) for u,v in m.profile(w,h,c)] for x,y,z,w,h,c in sections])


def airframe():
    shell(IRON,[(-3.18,0,-.67,1.05,.34,.12),(-1.5,0,-.71,2.25,.54,.18),
                (.9,0,-.74,1.85,.52,.15),(3.45,0,-.55,.21,.13,.04)])
    shell(IRON,[(.84,0,-.30,1.52,.44,.15),(1.65,0,-.35,1.28,.34,.11),(3.38,0,-.52,.23,.15,.04)])
    shell(DARK,[(1,0,-.092,.61,.12,.03),(2.88,0,-.427,.11,.07,.02)])
    box(SIGNAL,3.35,0,-.55,.13,.25,.045,.01)
    for s in SIGNS:
        # Continuous swept leading edge, sawtooth elevons and a thin tip section.
        spans=[(.08,3.40,.84,-.48,-.61),(.70,2.77,-2.91,-.23,-.74),
               (1.82,1.62,-3.72,-.25,-.76),(2.60,.81,-2.74,-.29,-.72),
               (3.62,-.23,-3.63,-.33,-.64),(4.48,-1.11,-2.82,-.32,-.54),
               (6.6,-3.27,-3.91,-.14,-.24)]
        for k,(a,b) in enumerate(zip(spans,spans[1:])):
            if k==0:  # The nose chine ends ahead of the footwell.
                b=(b[0],b[1],.84,b[3],b[4])
            def rib(row,f,g,dh):
                y,n,t,h,d=row
                def point(u,side):
                    thickness=min(1,.12+u*6.3,.2+(1-u)*3.8)
                    return V((n+(t-n)*u,s*y,(h+d+side*thickness*(h-d))/2+dh))
                return [point(f,1),point(g,1),point(g,-1),point(f,-1)]
            for f,g,mat,h in [(0,.036,PEARL,0),(.036,.14,IRON,0),(.14,.15,DARK,-.007),
                              (.15,.77,IRON,0),(.77,.79,DARK,-.016),(.79,.977,CELL,0),(.977,1,STEEL,0)]:
                m.part.loft(mat,[rib(a,f,g,h),rib(b,f,g,h)])
            for u,v,mat in [(.166,.182,TRIM),(.19,.38,CELL),(.389,.70,DARK)]:
                def tile(row):
                    y,n,t,h,d=row
                    return [V((n+(t-n)*f,s*y,h+z)) for f,z in ((u,-.006),(v,-.006),(v,.009),(u,.009))]
                m.part.loft(mat,[tile(a),tile(b)])
            if k>=2:
                for f in (.20,.4,.6,.8):
                    section=tuple(p+(q-p)*f for p,q in zip(a,b))
                    y,n,t,h,_=section
                    beam(IRON,(n+(t-n)*.41,s*y,h+.009),(n+(t-n)*.69,s*y,h+.009),.009)
        beam(STRIP,(-2.20,s*5.53,-.315),(-3.28,s*6.59,-.186),.018)
        box(SIGNAL,-3.56,s*6.58,-.187,.48,.072,.058,.012)
        # Split nacelles, intake vanes and louvred thrust vectoring nozzles.
        shell(DARK,[(-3.91,s*1.62,-.39,1.03,.46,.12),(-2.7,s*1.55,-.3,1.22,.8,.2),
                    (-1.23,s*1.36,-.24,1.02,.83,.21),(.48,s*1.22,-.28,.80,.45,.12)])
        # Recessed runners for the two panes. Keep the boarding stair open.
        shell(IRON,[(-3.33,s*1.60,-.14,1.09,.34,.12),(-1.36,s*1.39,-.04,1.02,.34,.14),
                    (.32,s*1.23,-.1,.82,.19,.08)])
        for y in (.93,1.72):
            beam(PEARL,(-2.92,s*y,.12),(-.86,s*y,.21),.039)
            beam(DARK,(-2.92,s*y,.156),(-.86,s*y,.246),.023)
            beam(TRIM,(-.86,s*y,.21),(-.42,s*(y-.25),.10),.039)
        box(DARK,-1.90,s*1.33,.148,1.94,.73,.06,.025)
        box(DARK,.49,s*1.22,-.27,.05,.68,.29,.074)
        for j in range(-3,4):
            box(TRIM,.525,s*1.22+j*.076,-.27,.07,.025,.205)
            box(IRON,-3.94,s*1.62+j*.135,-.39,.22,.112,.39,.05)
            box(SIGNAL,-4.055,s*1.62+j*.135,-.39,.018,.102,.14,.03)
        for j in range(7):
            box(IRON,-2.92-j*.088,s*(1.51+j*.014),.112-j*.012,.058,.71,.045,.015)
        for j in range(3):
            box(CABIN,-.4-j*.10,s*1.33,.134+j*.012,.045,.39,.024)
        # Three-point landing gear with articulated lower forks.
        for x,y in [(-2.22,1.53),(1.72,.21)]:
            beam(TRIM,(x-.22,s*y,-.67),(x+.1,s*y,-1.31),.082)
            beam(STEEL,(x+.38,s*y,-.68),(x+.1,s*y,-1.31),.049)
            box(DARK,x,s*y,-1.365,.85,.25,.11,.039)
            box(PEARL,x,s*y,-1.295,.61,.20,.07,.026)


def cockpit():
    # The aft boarding stair fits between the two nozzles.
    for i in range(8):
        x,z=-3.84+i*.37,-1.338+i*.176
        box(IRON,x,0,z,.417,1.05,.15,.04)
        box(CABIN,x-.16,0,z+.08,.049,.80,.018)
        for s in SIGNS:
            beam(TRIM,(x,s*.44,z-.038),(x+.37,s*.44,z+.138),.038)
    # At 1.2 scale the seat is 60 cm wide with a 40 cm drop to the
    # heel plate and a 79 cm cushion-to-eye height.
    box(DARK,0,0,-.51,1.77,1.54,.15,.06)
    box(IRON,-.108,0,-.298,.54,.61,.30,.072)
    box(CELL,-.075,0,-.152,.485,.50,.102,.036)
    for s in SIGNS:
        box(IRON,-.07,s*.28,-.119,.55,.09,.17,.038)
        box(CELL,-.28,s*.255,.193,.16,.105,.59,.046)
        beam(TRIM,(-.28,s*.193,.48),(-.291,s*.186,.038),.026)
        box(STEEL,-.253,s*.19,.317,.028,.075,.057,.01)
        box(IRON,.485,s*.154,-.424,.47,.229,.022,.009)
        beam(TRIM,(.686,s*.154,-.407),(.532,s*.154,-.31),.027)
        shell(DARK,[(.48,s*.154,-.364,.164,.062,.021),(.588,s*.154,-.204,.164,.062,.021)])
        for j in range(4):
            box(STEEL,.455+j*.025,s*.154,-.35+j*.037,.021,.13,.016)
    box(PEARL,-.49,0,.12,.16,.87,1.10,.14)
    box(DARK,-.39,0,.12,.14,.74,1.02,.12)
    box(IRON,-.396,0,.59,.19,.59,.37,.085)
    # Seal the back of the seat to the roll hoop. The rear face carries
    # a recessed carbon panel and a white locator visible from the stairs.
    rows=list(canopy_rows())
    profile=[(p.y,p.z-.018) for p in rows[0]]
    profile+=[(.725,-.27)]
    profile+=[(-y,z) for y,z in reversed(profile[1:])]
    m.part.loft(IRON,[[V((x,y,z)) for y,z in profile] for x in (-.747,-.69)])
    box(DARK,-.758,0,.375,.036,.82,.76,.104)
    box(CELL,-.782,0,.36,.018,.69,.62,.08)
    box(CABIN,-.798,0,.509,.025,.48,.036)
    # Hooded instrument binnacle and three inset multifunction displays.
    shell(IRON,[(.89,0,-.036,1.55,.64,.145),(1.32,0,-.16,1.51,.43,.15)])
    shell(DARK,[(.91,0,.242,1.38,.106,.042),(1.13,0,.193,1.35,.206,.051),
                (1.57,0,-.11,1.11,.14,.06)])
    box(DARK,.852,0,.068,.094,1.46,.424,.09)
    box(PEARL,.91,0,.291,.23,1.22,.032,.011)
    for i in [-1,0,1]:
        box(TRIM,.801,i*.426,.112,.042,.392,.244,.02)
        box(CELL,.775,i*.426,.112,.019,.364,.22,.014)
        for j in range(9):
            y=i*.426+(j-4)*.034
            if i:
                h=.02+.112*(.5+.5*sin(j*.78+i))
                box(CABIN,.758,y,.046+h/2,.018,.017,h)
            else:
                box(STRIP,.758,y,.13,.016,.021,.042 if not j%4 else .014)
            box(IRON,.758,y,.018,.018,.024,.012)
    for s in SIGNS:
        m.part.loft(IRON,[[V((p.x,s*(p.y+dy),z)) for dy,z in
                           [(-.076,-.29),(.045,-.29),(.045,p.z-.049),(.019,p.z-.014),(-.076,p.z-.014)]]
                          for p in (row[-1] for row in rows)])
        for a,b in zip(rows,rows[1:]):
            beam(DARK,(a[-1].x,s*a[-1].y,a[-1].z-.03),
                 (b[-1].x,s*b[-1].y,b[-1].z-.03),.028)
        beam(PEARL,(-.61,s*.67,-.24),(-.72,s*.42,.824),.046)
        beam(TRIM,(-.72,s*.42,.824),(-1.63,s*.85,-.14),.049)
        box(IRON,.18,s*.694,-.139,1.38,.21,.36,.068)
        box(WHITE,.24,s*.701,.04,1.19,.18,.086,.022)
        box(STRIP,.26,s*.694,.09,.85,.025,.015)
        beam(IRON,(.23,s*.415,-.23),(.117,s*.37,.037),.038)
        beam(DARK,(.117,s*.37,.037),(.154,s*.37,.166),.035)
        box(TRIM,.155,s*.37,.165,.094,.089,.061,.021)
        box(CABIN,.129,s*.37,.197,.022,.037,.009)
        for j in range(5):
            box(CABIN if j==2 else TRIM,.30+.073*j,s*.554,-.039,.044,.044,.068,.012)
        for j in range(3):
            box(PEARL,-.5-j*.13,s*.35,-.20,.07,.14,.05)
    beam(PEARL,(-.72,-.42,.824),(-.72,.42,.824),.05)
    box(SIGNAL,-.774,0,.824,.04,.62,.045)
    # Illuminated dorsal chevrons point toward the seat from both wing roots.
    for s in SIGNS:
        for j in range(3):
            for p in SIGNS:
                beam(CABIN,(-.68+p*.18,s*(2.69+.19*j),-.275),
                     (-.68,s*(2.5+.19*j),-.264),.021)


def canopy():
    # +Y in Blender imports as the left pane in UE. No central mullion.
    rows=list(canopy_rows())
    part=m.Assembly('03 | Canopy frame')
    m.part=part
    for a,b in zip(rows,rows[1:]):
        beam(DARK,a[-1],b[-1],.036)
        beam(PEARL,a[-1]+V((0,.019,.014)),b[-1]+V((0,.019,.014)),.021)
    for row in [rows[0],rows[-1]]:
        for a,b in zip(row,row[1:]):
            beam(DARK,a,b,.024)
    for i in range(3):
        box(CABIN,1.107,.46+i*.046,.302,.012,.029,.009)
    for a,b in zip(rows[:2],rows[1:3]):
        beam(IRON,a[2],b[2],.018)
        beam(TRIM,a[2]+V((0,.009,.011)),b[2]+V((0,.009,.011)),.012)
    for x in (-.46,.195):
        box(IRON,x,.755,.102,.26,.104,.096,.028)
        box(CABIN,x,.701,.104,.145,.012,.015)
    part.complete()

    mesh=bpy.data.meshes.new('Laminated glass')
    n=len(rows[0])
    mesh.from_pydata([v for row in rows for v in row],[],
                     [(i,i+n,i+n+1,i+1) for j in range(len(rows)-1)
                      for i in range(j*n,j*n+n-1)])
    mesh.materials.append(glass)
    mesh.update()
    assert not mesh.validate() and all(f.normal.z>0 for f in mesh.polygons)
    uv=mesh.uv_layers.new(name='Glass').data
    for i,loop in enumerate(mesh.loops):
        u,v=divmod(loop.vertex_index,n)
        uv[i].uv=(u/(len(rows)-1),v/(n-1))
    glass.diffuse_color=(.07,.21,.28,.42)
    shader=glass.node_tree.nodes.get('Principled BSDF')
    shader.inputs['Base Color'].default_value=(.07,.21,.28,1)
    shader.inputs['Alpha'].default_value=.42
    obj=bpy.data.objects.new('04 | Laminated glass',mesh)
    m.scene.collection.objects.link(obj)


def check_view():
    graph=bpy.context.evaluated_depsgraph_get()
    for pitch in range(-10,26,5):
        for yaw in range(-44,45,2):
            d=V((1,tan(radians(yaw)),tan(radians(pitch)))).normalized()
            hit,point,_,idx,obj,_=scene.ray_cast(graph,V((-.13,0,.56)),d,distance=7)
            assert hit and obj.data.materials[obj.data.polygons[idx].material_index]==glass, (pitch,yaw,point,obj)
    print('Skiff: 360 cockpit sight rays through glass PASS')


def export(name,objects):
    for obj in scene.objects:
        obj.select_set(obj in objects)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.object.join()
    ship=bpy.context.object
    ship.name=name
    bpy.ops.object.material_slot_remove_unused()
    print(name,list(ship.dimensions),len(ship.data.polygons))
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,object_types={'MESH'},
                             axis_forward='-Y',axis_up='Z',bake_anim=False,use_triangles=True,use_tspace=True,
                             apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',mesh_smooth_type='FACE')


for name,func in [('01 | Flying wing',airframe),('02 | Flight deck',cockpit)]:
    m.part=m.Assembly(name)
    func()
    m.part.complete()

scene=m.scene
hull=list(scene.objects)
canopy()
leaf=[o for o in scene.objects if o not in hull]
for obj in leaf:
    mirror=obj.copy()
    mirror.scale.y=-1
    scene.collection.objects.link(mirror)
check_view()
m.studio()
scene.camera.location=(11,-13,8)
scene.camera.rotation_euler=(V((-.6,0,-.3))-scene.camera.location).to_track_quat('-Z','Y').to_euler()
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':
        area.spaces.active.region_3d.view_distance=16
        area.spaces.active.region_3d.view_rotation=scene.camera.rotation_euler.to_quaternion()
out=PROJECT_ROOT/'Saved/Skiff'
out.mkdir(exist_ok=True,parents=True)
m.ART.mkdir(exist_ok=True,parents=True)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(m.ART/'Skiff.blend'),compress=True)
export('SM_Skiff',hull)
export('SM_SkiffCanopy',leaf)
