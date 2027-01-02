"""Populate or update /Game/Battle/Maps/Lvl_Orbital with Outliner-editable planets, ring, skybox, lights, and post-process."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

MAP_PATH = "/Game/Battle/Maps/Lvl_Orbital"
MAP_FILE = PROJECT_ROOT / "Content/Battle/Maps/Lvl_Orbital.umap"


def _set_directional_light(
    actor: ue.DirectionalLight,
    label: str,
    rot_pyr: tuple[float, float, float],
    intensity: float,
    color_lin: tuple[float, float, float],
    cast_shadows: bool,
    priority: int,
) -> None:
    actor.set_actor_label(label)
    actor.set_actor_rotation(ue.Rotator(pitch=rot_pyr[0], yaw=rot_pyr[1], roll=rot_pyr[2]), False)
    lc = actor.light_component
    lc.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
    lc.set_editor_property("intensity", intensity)
    lc.set_light_color(ue.LinearColor(color_lin[0], color_lin[1], color_lin[2], 1.0))
    lc.set_editor_property("cast_shadows", cast_shadows)
    lc.set_editor_property("atmosphere_sun_light", False)
    lc.set_editor_property("forward_shading_priority", priority)


def ensure_sky_and_lighting(actor_sub: ue.EditorActorSubsystem) -> None:
    """Keep user-placed planets/ring/PlayerStart intact; ensure Outliner Skybox, Sun lights, and PostProcess exist."""
    existing = list(actor_sub.get_all_level_actors())
    managed_labels = {"Orbital_Skybox", "Orbital_KeySun", "Orbital_FillLight", "Orbital_PostProcess"}
    for actor in existing:
        lbl = actor.get_actor_label()
        # Replace stock starter DirectionalLight and recreate managed sky/light actors idempotently
        if lbl in managed_labels or (isinstance(actor, ue.DirectionalLight) and lbl == "DirectionalLight"):
            actor_sub.destroy_actor(actor)

    sky = actor_sub.spawn_actor_from_class(
        ue.OrbitalSkyboxActor, ue.Vector(0.0, 0.0, 0.0), ue.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
    )
    assert sky
    sky.set_actor_label("Orbital_Skybox")
    sky.set_editor_property("sky_radius", 300000.0)
    sky.set_editor_property("emissive_scale", 1.0)
    sky.set_editor_property("star_brightness", 1.0)
    sky.set_editor_property("star_density", 1.0)

    key_sun = actor_sub.spawn_actor_from_class(
        ue.DirectionalLight, ue.Vector(0.0, 0.0, 2000.0), ue.Rotator(pitch=-31.0, yaw=-36.0, roll=0.0)
    )
    assert key_sun
    _set_directional_light(key_sun, "Orbital_KeySun", (-31.0, -36.0, 0.0), 6.4, (1.0, 0.92, 0.78), True, 1)

    fill_sun = actor_sub.spawn_actor_from_class(
        ue.DirectionalLight, ue.Vector(0.0, 0.0, 2000.0), ue.Rotator(pitch=28.0, yaw=155.0, roll=0.0)
    )
    assert fill_sun
    _set_directional_light(fill_sun, "Orbital_FillLight", (28.0, 155.0, 0.0), 1.85, (0.4, 0.64, 1.0), False, 0)

    pp = actor_sub.spawn_actor_from_class(
        ue.PostProcessVolume, ue.Vector(0.0, 0.0, 0.0), ue.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
    )
    assert pp
    pp.set_actor_label("Orbital_PostProcess")
    pp.set_editor_property("unbound", True)
    settings = pp.get_editor_property("settings")
    settings.set_editor_property("override_auto_exposure_min_brightness", True)
    settings.set_editor_property("auto_exposure_min_brightness", 0.25)
    settings.set_editor_property("override_auto_exposure_max_brightness", True)
    settings.set_editor_property("auto_exposure_max_brightness", 1.4)
    settings.set_editor_property("override_bloom_intensity", True)
    settings.set_editor_property("bloom_intensity", 0.55)
    pp.set_editor_property("settings", settings)


def main():
    if MAP_FILE.exists():
        MAP_FILE.chmod(MAP_FILE.stat().st_mode | stat.S_IWRITE)

    world = ue.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    assert world, f"Failed to load {MAP_PATH}"

    actor_sub = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    sky_only = "-OrbitalSkyOnly" in ue.SystemLibrary.get_command_line()

    if not sky_only:
        for actor in list(actor_sub.get_all_level_actors()):
            if isinstance(actor, (ue.OrbitalPlanetActor, ue.OrbitalCentrifugeActor)):
                actor_sub.destroy_actor(actor)

        glacier = actor_sub.spawn_actor_from_class(
            ue.OrbitalPlanetActor, ue.Vector(11800.0, -11200.0, 3600.0), ue.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
        )
        assert glacier
        glacier.set_actor_label("Planet_Glacier")
        glacier.set_editor_property("planet_label", "冰川星")
        glacier.set_editor_property("height_file", "glacier.u16")
        glacier.set_editor_property("ice_world", True)
        glacier.set_editor_property("surface_radius", 9900.0)
        glacier.set_editor_property("gravity_outer_radius", 18000.0)
        glacier.set_editor_property("glacier_ring_inner_radius", 900.0)
        glacier.set_editor_property("glacier_ring_outer_radius", 1800.0)
        glacier.set_editor_property("relief", 552.0)
        glacier.set_editor_property("mesh_steps", 128)
        glacier.set_editor_property("gravity_scale", 1.15)
        glacier.set_editor_property("gravity_priority", 3)
        glacier.set_editor_property("accent_color", ue.LinearColor(0.14, 0.80, 1.0, 1.0))
        glacier.set_editor_property("has_dust_ring", True)
        glacier.set_editor_property("dust_ring_rotation", ue.Rotator(pitch=17.0, yaw=-15.0, roll=32.0))
        glacier.set_editor_property("observatory_count", 2)

        caldera = actor_sub.spawn_actor_from_class(
            ue.OrbitalPlanetActor, ue.Vector(16400.0, 4600.0, 6200.0), ue.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
        )
        assert caldera
        caldera.set_actor_label("Planet_Caldera")
        caldera.set_editor_property("planet_label", "赤砾星")
        caldera.set_editor_property("height_file", "caldera.u16")
        caldera.set_editor_property("ice_world", False)
        caldera.set_editor_property("surface_radius", 2940.0)
        caldera.set_editor_property("gravity_outer_radius", 6450.0)
        caldera.set_editor_property("relief", 396.0)
        caldera.set_editor_property("mesh_steps", 72)
        caldera.set_editor_property("gravity_scale", 0.48)
        caldera.set_editor_property("gravity_priority", 4)
        caldera.set_editor_property("accent_color", ue.LinearColor(1.0, 0.48, 0.09, 1.0))
        caldera.set_editor_property("has_dust_ring", False)
        caldera.set_editor_property("observatory_count", 1)

        ring = actor_sub.spawn_actor_from_class(
            ue.OrbitalCentrifugeActor, ue.Vector(5800.0, 10600.0, 1600.0), ue.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
        )
        assert ring
        ring.set_actor_label("Centrifuge_Ring")
        ring.set_editor_property("zone_label", "回廊")
        ring.set_editor_property("ring_radius", 4650.0)
        ring.set_editor_property("ring_half_width", 1240.0)
        ring.set_editor_property("gravity_band_depth", 1650.0)
        ring.set_editor_property("preview_segments", 80)
        ring.set_editor_property("gravity_scale", 0.86)
        ring.set_editor_property("gravity_priority", 5)
        ring.set_editor_property("accent_color", ue.LinearColor(0.19, 0.96, 0.67, 1.0))
        ring.set_editor_property("randomize_in_play", True)

    ensure_sky_and_lighting(actor_sub)

    if MAP_FILE.exists():
        MAP_FILE.chmod(MAP_FILE.stat().st_mode | stat.S_IWRITE)
    level_sub = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    assert level_sub.save_current_level(), f"Failed to save {MAP_PATH}"
    reloaded = ue.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    assert reloaded
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem).get_all_level_actors()
    ue.log(f"[OrbitalSetup] Saved {MAP_PATH} actors={len(actors)} sky_only={sky_only}")
    for a in actors:
        ue.log(f"[OrbitalSetup]   {a.get_actor_label()} ({a.get_class().get_name()}) loc={a.get_actor_location()}")


if __name__ == "__main__":
    main()
