"""UE Python commandlet (-AllowCommandletRendering): build Outer Wilds solar system materials & update Lvl_Cosmos."""
import math
from pathlib import Path
import stat
import sys
import time
import traceback
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

_SCRIPT_DIR = Path(__file__).resolve().parent
if str(_SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(_SCRIPT_DIR))
from orbital_lighting_rig import (
    SKY_RADIUS, SKY_CAPTURE_THRESHOLD, SUN_RADII, configure_orbital_lighting,
    save_orbital_level, verify_orbital_lighting,
)
from build_sun_visuals import HALO_SCALARS, build_halo_material, build_sun_material


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def set_orbit_props(orbit_struct, idx, a, ecc, inc, node, arg, m0, period, spin, pitch_tilt, roll_tilt, prograde, att_offset):
    orbit_struct.set_editor_property("orbit_index", idx)
    orbit_struct.set_editor_property("semi_major_axis", a)
    orbit_struct.set_editor_property("eccentricity", ecc)
    orbit_struct.set_editor_property("inclination_deg", inc)
    orbit_struct.set_editor_property("ascending_node_deg", node)
    orbit_struct.set_editor_property("arg_periapsis_deg", arg)
    orbit_struct.set_editor_property("initial_mean_anomaly_deg", m0)
    orbit_struct.set_editor_property("orbital_period_seconds", period)
    orbit_struct.set_editor_property("axial_spin_deg_per_sec", spin)
    orbit_struct.set_editor_property("tilt_pitch_deg", pitch_tilt)
    orbit_struct.set_editor_property("tilt_roll_deg", roll_tilt)
    orbit_struct.set_editor_property("prograde_attitude", prograde)
    orbit_struct.set_editor_property("attitude_offset", att_offset)


def axis_angle_quat(ax, ay, az, rad):
    half = rad * 0.5
    s = math.sin(half)
    return ue.Quat(ax * s, ay * s, az * s, math.cos(half))


def eval_kepler_transform_t0(a, ecc, inc_deg, node_deg, arg_deg, m0_deg, period, pitch_tilt, roll_tilt, prograde, att_offset):
    m = math.radians(m0_deg)
    ea = m + ecc * math.sin(m)
    for _ in range(4):
        err = ea - ecc * math.sin(ea) - m
        deriv = max(0.1, 1.0 - ecc * math.cos(ea))
        ea -= err / deriv
    cos_e, sin_e = math.cos(ea), math.sin(ea)
    sq = math.sqrt(max(0.01, 1.0 - ecc * ecc))
    lx = a * (cos_e - ecc)
    ly = a * sq * sin_e

    mean_motion = math.tau / max(10.0, period)
    edot = mean_motion / max(0.1, 1.0 - ecc * cos_e)
    lvx = -a * sin_e * edot
    lvy = a * sq * cos_e * edot

    q_node = axis_angle_quat(0.0, 0.0, 1.0, math.radians(node_deg))
    q_inc = axis_angle_quat(1.0, 0.0, 0.0, math.radians(inc_deg))
    q_arg = axis_angle_quat(0.0, 0.0, 1.0, math.radians(arg_deg))
    orbit_q = q_node * q_inc * q_arg
    orbit_q.normalize()

    pos = orbit_q.rotate_vector(ue.Vector(lx, ly, 0.0))
    vel = orbit_q.rotate_vector(ue.Vector(lvx, lvy, 0.0))

    if prograde:
        tan = vel.normal()
        up = orbit_q.rotate_vector(ue.Vector(0.0, 0.0, 1.0)).normal()
        base_rot = ue.MathLibrary.make_rot_from_xz(tan, up).quaternion()
        final_q = base_rot * att_offset.quaternion()
        final_q.normalize()
    else:
        tilt_q = ue.Rotator(roll=roll_tilt, pitch=pitch_tilt, yaw=0.0).quaternion()
        final_q = tilt_q * att_offset.quaternion()
        final_q.normalize()

    return pos, final_q.rotator()


def resize_orbital_level(verify_only=False):
    """Apply the expanded system to the existing map without regenerating station contents."""
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors_sub = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
    world = editor.get_editor_world()
    if not world or world.get_path_name() != "/Game/Battle/Maps/Lvl_Cosmos.Lvl_Cosmos":
        assert levels.load_level("/Game/Battle/Maps/Lvl_Cosmos")
        world = editor.get_editor_world()
    actors = list(actors_sub.get_all_level_actors())
    sun, = [actor for actor in actors if isinstance(actor, ue.OrbitalSunActor)]
    oasis, = [actor for actor in actors if isinstance(actor, ue.OrbitalHabitat)]
    meridian, = [actor for actor in actors if "Orbital_Meridian" in [str(tag) for tag in actor.tags]]
    planets = [actor for actor in actors if isinstance(actor, ue.OrbitalPlanetActor)]
    assert len(planets) == 2
    starts = [actor for actor in actors if isinstance(actor, ue.PlayerStart)]
    old_oasis_pos = oasis.get_actor_location()
    center = sun.get_actor_location()

    def update_orbit(actor, owner, axis, period):
        orbit = owner.get_editor_property("orbit")
        if not verify_only:
            orbit.set_editor_property("semi_major_axis", axis)
            orbit.set_editor_property("orbital_period_seconds", period)
            owner.set_editor_property("orbit", orbit)
        assert abs(orbit.semi_major_axis - axis) < 1.0
        assert abs(orbit.orbital_period_seconds - period) < 0.01
        pos, rot = eval_kepler_transform_t0(
            axis, orbit.eccentricity, orbit.inclination_deg, orbit.ascending_node_deg,
            orbit.arg_periapsis_deg, orbit.initial_mean_anomaly_deg, period,
            orbit.tilt_pitch_deg, orbit.tilt_roll_deg, orbit.prograde_attitude, orbit.attitude_offset)
        if not verify_only:
            assert actor.set_actor_location_and_rotation(center + pos, rot, False, True)
        assert (actor.get_actor_location() - (center + pos)).length() < 5.0, actor.get_name()
        ue.log(f"[OrbitalScale] {actor.get_name()} a={axis / 100000:.2f}km period={period:.0f}s")

    for planet in planets:
        axis, period = (2325000.0, 2800.0) if planet.get_editor_property("ice_world") else (800000.0, 800.0)
        update_orbit(planet, planet, axis, period)
    update_orbit(oasis, oasis, 1550000.0, 1700.0)

    meridian_orbit = meridian.get_component_by_class(ue.OrbitalOrbitComponent)
    if meridian_orbit:
        update_orbit(meridian, meridian_orbit, 3425000.0, 4500.0)
    else:
        # The placed Meridian uses the runtime default orbit in OrbitalStation.cpp.
        pos, rot = eval_kepler_transform_t0(
            3425000.0, 0.03, -3.5, 310.0, 270.0, 255.0, 4500.0, 0.0, 0.0,
            True, ue.Rotator(roll=18.0, pitch=14.0, yaw=0.0))
        if not verify_only:
            assert meridian.set_actor_location_and_rotation(center + pos, rot, False, True)
        assert (meridian.get_actor_location() - (center + pos)).length() < 5.0
        ue.log("[OrbitalScale] Meridian a=34.25km period=4500s")

    if not verify_only:
        # The station's new orbit has the same initial attitude. Carry the existing spawn with it.
        delta = oasis.get_actor_location() - old_oasis_pos
        for start in starts:
            assert start.set_actor_location(start.get_actor_location() + delta, False, True)
    for start in starts:
        local = oasis.get_actor_transform().inverse_transform_location(start.get_actor_location())
        assert abs(local.x) < 88000.0 and 41000.0 < math.hypot(local.y, local.z) < 45000.0

    # The editor uses a persistent material instance while PIE overrides the geometry parameters.
    # Update those three parameters without rebuilding the ornamental shader or changing its colors.
    assets = ue.EditorAssetLibrary
    mel = ue.MaterialEditingLibrary
    corona = ue.load_asset("/Game/Orbital/Materials/MI_OrbitalCorona")
    assert corona
    if not verify_only:
        for name in ("SunRadius", "HaloRadius", "HalfSize"):
            assert mel.set_material_instance_scalar_parameter_value(corona, name, HALO_SCALARS[name])
        mel.update_material_instance(corona)
        clear_readonly(PROJECT_ROOT / "Content/Orbital/Materials/MI_OrbitalCorona.uasset")
        assert assets.save_loaded_asset(corona, only_if_is_dirty=False)
        configure_orbital_lighting(actors_sub, world)
    for name in ("SunRadius", "HaloRadius", "HalfSize"):
        assert abs(mel.get_material_instance_scalar_parameter_value(corona, name) - HALO_SCALARS[name]) < 1.0
    sun_meshes = {comp.get_name(): comp for comp in sun.get_components_by_class(ue.StaticMeshComponent)}
    corona_comp = sun_meshes["CoronaMesh"]
    if not verify_only:
        corona_comp.set_material(0, corona)
    assert corona_comp.get_material(0) == corona
    for name, radius in (("PhotosphereMesh", SUN_RADII["sun_radius"]), ("CoronaMesh", SUN_RADII["halo_radius"])):
        scale = sun_meshes[name].get_editor_property("relative_scale3d")
        assert (scale - ue.Vector(radius / 50.0, radius / 50.0, radius / 50.0)).length() < 0.1, name
    verify_orbital_lighting(actors_sub)
    if not verify_only:
        save_orbital_level(levels)
    ue.log("[OrbitalScale] VERIFY PASS: Languen V radii 2.25/6/3/4.5km; orbital axes 8/15.5/23.25/34.25km")


def rebuild_orbital_level() -> None:
    map_pkg = "/Game/Battle/Maps/Lvl_Cosmos"
    map_file = PROJECT_ROOT / "Content" / "Battle" / "Maps" / "Lvl_Cosmos.umap"
    clear_readonly(map_file)

    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors_sub = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(map_pkg), f"Failed to load {map_pkg}"

    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    ws = world.get_world_settings()
    ws.set_editor_property("default_game_mode", ue.OrbitalGameMode)
    ws.set_editor_property("enable_world_bounds_checks", False)
    ws.set_editor_property("kill_z", -5000000.0)

    all_actors = list(actors_sub.get_all_level_actors())

    # The lighting rig is editor-authored only: drop every directional light and legacy centrifuge ring.
    removed_directional = 0
    for actor in all_actors:
        cls = actor.get_class().get_name()
        if cls == "DirectionalLight":
            removed_directional += 1
            actors_sub.destroy_actor(actor)
        elif cls == "OrbitalCentrifugeActor":
            actors_sub.destroy_actor(actor)
    if removed_directional:
        ue.log(f"[Orbital] Removed {removed_directional} legacy directional light actor(s)")

    all_actors = list(actors_sub.get_all_level_actors())

    # Ensure Skybox encompasses all 4 orbits
    for actor in all_actors:
        if actor.get_class().get_name() == "OrbitalSkyboxActor":
            actor.set_editor_property("sky_radius", SKY_RADIUS)
            actor.set_editor_property("follow_camera_in_play", True)
            actor.set_actor_location(ue.Vector(0, 0, 0), False, False)

    # Ensure central Sun Actor at (0, 0, 0)
    suns = [a for a in all_actors if a.get_class().get_name() == "OrbitalSunActor"]
    if suns:
        sun = suns[0]
    else:
        sun = actors_sub.spawn_actor_from_class(ue.OrbitalSunActor, ue.Vector(0, 0, 0))
    sun.set_actor_label("阑宿五 | 恒星")
    sun.set_folder_path("Orbital")
    sun.set_actor_location_and_rotation(ue.Vector(0, 0, 0), ue.Rotator(0, 0, 0), False, False)
    for name, value in SUN_RADII.items():
        sun.set_editor_property(name, value)
    sun.set_editor_property("gravity_scale", 0.38)

    # Ensure subtle cosmic SkyLight for night-side starlight fill
    skylights = [a for a in all_actors if a.get_class().get_name() == "SkyLight"]
    if skylights:
        sky_l = skylights[0]
    else:
        sky_l = actors_sub.spawn_actor_from_class(ue.SkyLight, ue.Vector(0, 0, 0))
    sky_l.set_actor_label("Orbital_CosmicAmbient")
    sky_l.set_folder_path("Orbital")
    slc = sky_l.get_component_by_class(ue.SkyLightComponent)
    if slc:
        slc.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
        slc.set_editor_property("source_type", ue.SkyLightSourceType.SLS_CAPTURED_SCENE)
        slc.set_editor_property("sky_distance_threshold", SKY_CAPTURE_THRESHOLD)
        slc.set_editor_property("lower_hemisphere_is_black", False)
        slc.set_editor_property("lower_hemisphere_color", ue.LinearColor(0.05, 0.08, 0.14, 1.0))
        slc.set_light_color(ue.LinearColor(0.24, 0.36, 0.62, 1.0))
        slc.set_intensity(0.28)
        slc.set_cast_shadows(False)

    # Orbit 1: Planet Caldera
    caldera_actors = [a for a in all_actors if a.get_class().get_name() == "OrbitalPlanetActor" and not a.get_editor_property("ice_world")]
    if caldera_actors:
        caldera = caldera_actors[0]
        caldera.set_editor_property("use_orbit", True)
        orbit1 = caldera.get_editor_property("orbit")
        set_orbit_props(orbit1, 1, 800000.0, 0.05, 4.0, 20.0, 15.0, 42.0, 800.0, 0.85, 8.0, 10.0, False, ue.Rotator(0, 0, 0))
        caldera.set_editor_property("orbit", orbit1)
        pos1, rot1 = eval_kepler_transform_t0(800000.0, 0.05, 4.0, 20.0, 15.0, 42.0, 800.0, 8.0, 10.0, False, ue.Rotator(0, 0, 0))
        caldera.set_actor_location_and_rotation(pos1, rot1, False, False)
        caldera.set_actor_scale3d(ue.Vector(9.0, 9.0, 9.0))
        caldera.set_folder_path("Orbital/Orbit1_Caldera")

    # Orbit 2: Barrel Station Oasis
    oasis_actors = [a for a in all_actors if isinstance(a, ue.OrbitalHabitat)]
    oasis_pos = ue.Vector(1519000.0, 0.0, 0.0)
    oasis_rot = ue.Rotator(0, 0, 0)
    oasis = None
    oasis_root = None
    if oasis_actors:
        oasis = oasis_actors[0]
        oasis.set_editor_property("use_orbit", True)
        orbit2 = oasis.get_editor_property("orbit")
        att2 = ue.Rotator(roll=22.0, pitch=0.0, yaw=0.0)
        set_orbit_props(orbit2, 2, 1550000.0, 0.02, -2.2, 135.0, 85.0, 0.0, 1700.0, 0.45, 0.0, 0.0, True, att2)
        oasis.set_editor_property("orbit", orbit2)
        oasis_pos, oasis_rot = eval_kepler_transform_t0(1550000.0, 0.02, -2.2, 135.0, 85.0, 0.0, 1700.0, 0.0, 0.0, True, att2)
        oasis_root = oasis.get_component_by_class(ue.StaticMeshComponent)
        # Temporarily mark hull static while PCG regenerates woodland cleanly at t=0, then switch everything to Movable.
        for comp in oasis.get_components_by_class(ue.SceneComponent):
            comp.set_editor_property("mobility", ue.ComponentMobility.STATIC)
        oasis.set_actor_location_and_rotation(oasis_pos, oasis_rot, False, False)
        oasis.set_folder_path("Orbital/Orbit2_Oasis")

    # Orbit 3: Planet Glacier
    glacier_actors = [a for a in all_actors if a.get_class().get_name() == "OrbitalPlanetActor" and a.get_editor_property("ice_world")]
    if glacier_actors:
        glacier = glacier_actors[0]
        glacier.set_editor_property("use_orbit", True)
        orbit3 = glacier.get_editor_property("orbit")
        set_orbit_props(orbit3, 3, 2325000.0, 0.06, 5.5, 225.0, 195.0, 115.0, 2800.0, -0.65, -10.0, 12.0, False, ue.Rotator(0, 0, 0))
        glacier.set_editor_property("orbit", orbit3)
        pos3, rot3 = eval_kepler_transform_t0(2325000.0, 0.06, 5.5, 225.0, 195.0, 115.0, 2800.0, -10.0, 12.0, False, ue.Rotator(0, 0, 0))
        glacier.set_actor_location_and_rotation(pos3, rot3, False, False)
        glacier.set_actor_scale3d(ue.Vector(4.5, 4.5, 4.5))
        glacier.set_folder_path("Orbital/Orbit3_Glacier")

    # Orbit 4: Wheel Station Meridian
    meridian_actors = [a for a in all_actors if "Orbital_Meridian" in [str(t) for t in a.tags]]
    if meridian_actors:
        meridian = meridian_actors[0]
        smc = meridian.get_component_by_class(ue.StaticMeshComponent)
        if smc:
            smc.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
        att4 = ue.Rotator(roll=18.0, pitch=14.0, yaw=0.0)
        pos4, rot4 = eval_kepler_transform_t0(3425000.0, 0.03, -3.5, 310.0, 270.0, 255.0, 4500.0, 0.0, 0.0, True, att4)
        meridian.set_actor_location_and_rotation(pos4, rot4, False, False)
        meridian.set_folder_path("Orbital/Orbit4_Meridian")

    # Place PlayerStart cleanly inside Oasis at t=0
    starts = [a for a in all_actors if a.get_class().get_name() == "PlayerStart"]
    if starts:
        ps = starts[0]
        oasis_t = ue.Transform(location=oasis_pos, rotation=oasis_rot)
        spawn_world = oasis_t.transform_location(ue.Vector(0.0, 1468.0, -44760.0))
        ps.set_actor_location_and_rotation(spawn_world, oasis_rot, False, False)

    configure_orbital_lighting(actors_sub, world)
    verify_orbital_lighting(actors_sub)

    def finalize_save():
        if oasis:
            for comp in oasis.get_components_by_class(ue.SceneComponent):
                comp.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
            t_actor = oasis.get_actor_transform()
            for ism in oasis.get_components_by_class(ue.InstancedStaticMeshComponent):
                if ism.get_instance_count() > 0:
                    w = ism.get_instance_transform(0, True).translation
                    loc = t_actor.inverse_transform_location(w)
                    r = math.hypot(loc.y, loc.z)
                    ue.log(f"[Orbital] Oasis {ism.get_name()} n={ism.get_instance_count()} r0={r:.1f} parent={ism.get_attach_parent().get_name() if ism.get_attach_parent() else None}")
                    assert 43800.0 <= r <= 45100.0, f"Unexpected PCG radius {r} on {ism.get_name()}"
        clear_readonly(map_file)
        assert levels.save_current_level() and map_file.exists(), "Failed to save Lvl_Cosmos"
        ue.log("[Orbital] Saved refactored solar-system level: /Game/Battle/Maps/Lvl_Cosmos")

    if oasis:
        pcg = oasis.get_component_by_class(ue.PCGComponent)
        graph = ue.load_asset("/Game/Orbital/Oasis/PCG_Oasis")
        if pcg and graph:
            pcg.set_editor_property("generation_trigger", ue.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
            pcg.set_graph(graph)
            started = time.monotonic()
            ready = [0]
            handle_box = [None]

            def finish(delta):
                try:
                    assert time.monotonic() - started < 180, "Oasis PCG regeneration timed out"
                    if not pcg.get_editor_property("generated"):
                        return
                    ready[0] += 1
                    if ready[0] < 6:
                        return
                    finalize_save()
                except Exception:
                    ue.log_error(traceback.format_exc())
                ue.unregister_slate_post_tick_callback(handle_box[0])
                ue.EditorPythonScripting.set_keep_python_script_alive(False)

            ue.log("[Orbital] Regenerating Oasis PCG woodland at Orbit 2 t=0")
            oasis.grow_woodland()
            handle_box[0] = ue.register_slate_post_tick_callback(finish)
            ue.EditorPythonScripting.set_keep_python_script_alive(True)
            return

    finalize_save()


def main() -> None:
    cmd = ue.SystemLibrary.get_command_line()
    if "-OrbitalResizeVerifyOnly" in cmd:
        resize_orbital_level(verify_only=True)
        return
    if "-OrbitalResizeOnly" in cmd:
        resize_orbital_level()
        return
    if "-SkipMaterials" not in cmd:
        build_sun_material()
        build_halo_material()
    rebuild_orbital_level()


if __name__ == "__main__":
    main()
