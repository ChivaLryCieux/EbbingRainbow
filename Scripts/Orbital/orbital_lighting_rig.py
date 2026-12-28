"""Author the physical lighting rig of Lvl_Cosmos as persistent Editor Actors.

The runtime PIE builder only binds these actors.  It never creates lights, a SkyLight or a
PostProcessVolume.  Run ``optimize_orbital_lighting.py`` through a UE Python commandlet after
changing this file; the build_orbital_solar_system.py rebuild uses the same helpers.
"""
from __future__ import annotations

import sys
from pathlib import Path

import unreal as ue

_COMMON = Path(__file__).resolve().parents[1] / "Common"
if str(_COMMON) not in sys.path:
    sys.path.insert(0, str(_COMMON))
from _project_paths import PROJECT_ROOT  # noqa: E402

# Solar-system distances are compressed (Oasis orbits at 15.5 km).  Keep the legacy exposure
# calibration at Oasis (~9.36 lx) while using true inverse-square falloff and candela units.
SOLAR_KEY_CANDELAS = 2_250_000_000.0
SOLAR_KEY_ATTENUATION = 25_000_000.0
SOLAR_KEY_SOURCE_RADIUS = 60_000.0
SOLAR_KEY_TEMPERATURE = 5_778.0
SUN_RADII = {
    "sun_radius": 225_000.0,
    "halo_radius": 600_000.0,
    "heat_hazard_radius": 300_000.0,
    "gravity_outer_radius": 450_000.0,
}
SKY_RADIUS = 10_000_000.0
SKY_CAPTURE_THRESHOLD = 5_000_000.0
HABITAT_AXIAL_CANDELAS = 30_000.0
HABITAT_AXIAL_ATTENUATION = 85_000.0
HABITAT_AXIAL_TEMPERATURE = 6_800.0
HABITAT_AXIAL_LENGTH = 28_000.0
# Space frames are mostly black. A low EV floor (e.g. -1.5) lets histogram auto-exposure
# over-brighten the few lit pixels, clip white plaster/ice and erase the terminator.
# Match the existing Lvl_Cosmos exposure when rebuilding the rig.
EXPOSURE_MIN_EV100 = 2.0
EXPOSURE_MAX_EV100 = 4.0

SOLAR_LIGHT_LABEL = "阑宿五 | 恒星主点光源（物理）"
SOLAR_KEY_FOLDER = "Orbital/Lighting"


def _log(message: str) -> None:
    ue.log(f"[OrbitalLighting] {message}")


def _configure_point_light(
    comp,
    *,
    candelas: float,
    attenuation_radius: float,
    temperature_kelvin: float,
    source_radius: float,
    cast_shadows: bool = False,
) -> None:
    """Set a UPointLightComponent to a physically based inverse-square emitter."""
    comp.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
    comp.set_editor_property("use_inverse_squared_falloff", True)
    comp.set_editor_property("intensity_units", ue.LightUnits.CANDELAS)
    comp.set_editor_property("intensity", float(candelas))
    comp.set_editor_property("attenuation_radius", float(attenuation_radius))
    comp.set_editor_property("source_radius", float(source_radius))
    comp.set_editor_property("soft_source_radius", 0.0)
    comp.set_editor_property("use_temperature", True)
    comp.set_editor_property("temperature", float(temperature_kelvin))
    comp.set_light_color(ue.LinearColor(1.0, 1.0, 1.0, 1.0))
    comp.set_editor_property("cast_shadows", bool(cast_shadows))
    comp.set_editor_property("cast_dynamic_shadows", bool(cast_shadows))
    comp.set_editor_property("specular_scale", 1.0)
    comp.set_editor_property("diffuse_scale", 1.0)
    comp.set_editor_property("indirect_lighting_intensity", 1.0)


def _actors(actors_sub):
    return list(actors_sub.get_all_level_actors())


def _by_class(actors, class_name: str):
    return [a for a in actors if a.get_class().get_name() == class_name]


def ensure_solar_key_light(actors_sub, sun):
    """Ensure the physical key light is a real APointLight Actor parented to Languen V (阑宿五)."""
    lights = [a for a in _actors(actors_sub) if isinstance(a, ue.OrbitalSolarPointLight)]
    for extra in lights[1:]:
        actors_sub.destroy_actor(extra)
    if lights:
        light = lights[0]
    else:
        light = actors_sub.spawn_actor_from_class(
            ue.OrbitalSolarPointLight, ue.Vector(0.0, 0.0, 0.0), ue.Rotator(0.0, 0.0, 0.0)
        )
    if not light:
        raise RuntimeError("Could not spawn OrbitalSolarPointLight")
    light.set_actor_label(SOLAR_LIGHT_LABEL)
    light.set_folder_path(SOLAR_KEY_FOLDER)
    parent = light.get_attach_parent_actor()
    if parent != sun:
        attached = light.attach_to_actor(
            sun,
            "",
            ue.AttachmentRule.KEEP_WORLD,
            ue.AttachmentRule.KEEP_WORLD,
            ue.AttachmentRule.KEEP_WORLD,
            False,
        )
        if not attached:
            raise RuntimeError(f"Failed to attach {SOLAR_LIGHT_LABEL} to {sun.get_actor_label()}")
    light.set_actor_location_and_rotation(ue.Vector(0.0, 0.0, 0.0), ue.Rotator(0.0, 0.0, 0.0), False, False)

    comp = light.get_component_by_class(ue.PointLightComponent)
    if not comp:
        raise RuntimeError(f"{SOLAR_LIGHT_LABEL} has no UPointLightComponent")
    _configure_point_light(
        comp,
        candelas=SOLAR_KEY_CANDELAS,
        attenuation_radius=SOLAR_KEY_ATTENUATION,
        temperature_kelvin=SOLAR_KEY_TEMPERATURE,
        source_radius=SOLAR_KEY_SOURCE_RADIUS,
        cast_shadows=True,
    )
    return light


def configure_orbital_lighting(actors_sub, world) -> None:
    """Make the saved level the single source of truth for Orbital lighting."""
    removed = []
    for actor in _actors(actors_sub):
        if isinstance(actor, ue.DirectionalLight):
            removed.append(actor.get_actor_label())
            actors_sub.destroy_actor(actor)
    if removed:
        _log("Removed DirectionalLight actors: " + ", ".join(removed))

    actors = _actors(actors_sub)
    suns = _by_class(actors, "OrbitalSunActor")
    if len(suns) != 1:
        raise RuntimeError(f"Expected exactly one editor-authored OrbitalSunActor, got {len(suns)}")
    sun = suns[0]
    sun.set_actor_label("阑宿五 | 恒星")
    sun.set_folder_path("Orbital")
    sun.set_actor_location_and_rotation(ue.Vector(0.0, 0.0, 0.0), ue.Rotator(0.0, 0.0, 0.0), False, False)
    for prop, value in SUN_RADII.items():
        sun.set_editor_property(prop, value)
    sun.set_editor_property("gravity_scale", 0.38)

    ensure_solar_key_light(actors_sub, sun)

    actors = _actors(actors_sub)
    skyboxes = _by_class(actors, "OrbitalSkyboxActor")
    if not skyboxes:
        raise RuntimeError("Lvl_Cosmos is missing OrbitalSkyboxActor; lighting must be editor-authored")
    for skybox in skyboxes:
        skybox.set_editor_property("sky_radius", SKY_RADIUS)
        skybox.set_editor_property("follow_camera_in_play", True)
        skybox.set_actor_location(ue.Vector(0.0, 0.0, 0.0), False, False)

    skylights = _by_class(actors, "SkyLight")
    if not skylights:
        raise RuntimeError("Lvl_Cosmos is missing SkyLight; lighting must be editor-authored")
    sky_l = skylights[0]
    slc = sky_l.get_component_by_class(ue.SkyLightComponent)
    if not slc:
        raise RuntimeError("Orbital_CosmicAmbient has no SkyLightComponent")
    slc.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
    slc.set_editor_property("source_type", ue.SkyLightSourceType.SLS_CAPTURED_SCENE)
    slc.set_editor_property("sky_distance_threshold", SKY_CAPTURE_THRESHOLD)
    slc.set_editor_property("lower_hemisphere_is_black", False)
    slc.set_editor_property("lower_hemisphere_color", ue.LinearColor(0.05, 0.08, 0.14, 1.0))
    slc.set_light_color(ue.LinearColor(0.24, 0.36, 0.62, 1.0))
    slc.set_intensity(0.28)
    slc.set_cast_shadows(False)

    post_volumes = [a for a in _by_class(actors, "PostProcessVolume") if a.get_editor_property("unbound")]
    if not post_volumes:
        raise RuntimeError("Lvl_Cosmos is missing its unbound PostProcessVolume")
    pp = post_volumes[0]
    settings = pp.get_editor_property("settings")
    settings.set_editor_property("override_auto_exposure_min_brightness", True)
    settings.set_editor_property("auto_exposure_min_brightness", EXPOSURE_MIN_EV100)
    settings.set_editor_property("override_auto_exposure_max_brightness", True)
    settings.set_editor_property("auto_exposure_max_brightness", EXPOSURE_MAX_EV100)
    pp.set_editor_property("settings", settings)

    habitats = _by_class(actors, "OrbitalHabitat")
    if not habitats:
        raise RuntimeError("Lvl_Cosmos is missing AOrbitalHabitat")
    axial_total = 0
    for habitat in habitats:
        power = float(habitat.get_editor_property("axial_strip_brightness"))
        for comp in habitat.get_components_by_class(ue.PointLightComponent):
            if not comp.get_name().startswith("AxialLight"):
                continue
            axial_total += 1
            _configure_point_light(
                comp,
                candelas=HABITAT_AXIAL_CANDELAS * power,
                attenuation_radius=HABITAT_AXIAL_ATTENUATION,
                temperature_kelvin=HABITAT_AXIAL_TEMPERATURE,
                source_radius=360.0,
                cast_shadows=True,
            )
            comp.set_editor_property("source_length", HABITAT_AXIAL_LENGTH)
            comp.set_editor_property("relative_rotation", ue.Rotator(pitch=-90.))
            comp.set_editor_property("specular_scale", 0.25)
    if axial_total < 5:
        raise RuntimeError(f"Expected at least 5 habitat AxialLight components, got {axial_total}")
    _log(
        "Configured editor rig: SolarPointLight=%.0f cd / %.0fK / src %.0fcm, "
        "habitat axial lights=%d x %.0f cd at 1x, exposure=%.1f..%.1f EV100"
        % (
            SOLAR_KEY_CANDELAS,
            SOLAR_KEY_TEMPERATURE,
            SOLAR_KEY_SOURCE_RADIUS,
            axial_total,
            HABITAT_AXIAL_CANDELAS,
            EXPOSURE_MIN_EV100,
            EXPOSURE_MAX_EV100,
        )
    )


def verify_orbital_lighting(actors_sub) -> dict:
    """Assert the saved level contains the complete editor-authored physical light rig."""
    actors = _actors(actors_sub)
    report = {}

    directionals = _by_class(actors, "DirectionalLight")
    if directionals:
        raise AssertionError(f"DirectionalLight actors remain: {[a.get_actor_label() for a in directionals]}")
    report["directional_lights"] = 0

    suns = _by_class(actors, "OrbitalSunActor")
    if len(suns) != 1:
        raise AssertionError(f"Expected one OrbitalSunActor, got {len(suns)}")
    sun = suns[0]
    for prop, value in SUN_RADII.items():
        if abs(sun.get_editor_property(prop) - value) > 1.0:
            raise AssertionError(f"Solar geometry mismatch: {prop}")
    if sun.get_components_by_class(ue.PointLightComponent):
        raise AssertionError("OrbitalSunActor must not own a point light; the light is a separate Editor Actor")

    lights = _actors(actors_sub)
    solar_lights = [a for a in lights if isinstance(a, ue.OrbitalSolarPointLight)]
    if len(solar_lights) != 1:
        raise AssertionError(f"Expected one OrbitalSolarPointLight Actor, got {len(solar_lights)}")
    light = solar_lights[0]
    if light.get_attach_parent_actor() != sun:
        raise AssertionError("OrbitalSolarPointLight is not parented to the central star")
    if (light.get_actor_location() - sun.get_actor_location()).length() > 1.0:
        raise AssertionError("OrbitalSolarPointLight is not at the star center")
    comp = light.get_component_by_class(ue.PointLightComponent)
    if not comp:
        raise AssertionError("OrbitalSolarPointLight has no PointLightComponent")
    if not comp.get_editor_property("use_inverse_squared_falloff"):
        raise AssertionError("Solar key light must use inverse-square falloff")
    if comp.get_editor_property("intensity_units") != ue.LightUnits.CANDELAS:
        raise AssertionError("Solar key light must use candela units")
    if abs(float(comp.get_editor_property("intensity")) - SOLAR_KEY_CANDELAS) > SOLAR_KEY_CANDELAS * 1e-6:
        raise AssertionError("Solar key light candela value is not calibrated")
    if not comp.get_editor_property("use_temperature"):
        raise AssertionError("Solar key light must use a blackbody temperature")
    if abs(float(comp.get_editor_property("temperature")) - SOLAR_KEY_TEMPERATURE) > 0.1:
        raise AssertionError("Solar key light temperature is not 5778 K")
    if abs(float(comp.get_editor_property("attenuation_radius")) - SOLAR_KEY_ATTENUATION) > 1.0:
        raise AssertionError("Solar key light attenuation radius is not calibrated")
    if abs(float(comp.get_editor_property("source_radius")) - SOLAR_KEY_SOURCE_RADIUS) > 1.0:
        raise AssertionError("Solar key effective emitter radius is not calibrated")
    if (not comp.get_editor_property("cast_shadows") or not comp.get_editor_property("cast_dynamic_shadows")
            or comp.get_editor_property("mobility") != ue.ComponentMobility.MOVABLE):
        raise AssertionError("Solar key must be movable and cast dynamic shadows")
    report["solar_key"] = {
        "actor": light.get_actor_label(),
        "parent": sun.get_actor_label(),
        "intensity_candelas": float(comp.get_editor_property("intensity")),
        "temperature_kelvin": float(comp.get_editor_property("temperature")),
        "attenuation_radius": float(comp.get_editor_property("attenuation_radius")),
        "source_radius": float(comp.get_editor_property("source_radius")),
        "inverse_squared": bool(comp.get_editor_property("use_inverse_squared_falloff")),
        "dynamic_shadows": bool(comp.get_editor_property("cast_dynamic_shadows")),
        "units": str(comp.get_editor_property("intensity_units")),
    }

    sun_meshes = {c.get_name(): c for c in sun.get_components_by_class(ue.StaticMeshComponent)}
    for mesh_name in ("PhotosphereMesh", "CoronaMesh"):
        mesh_comp = sun_meshes.get(mesh_name)
        if not mesh_comp:
            raise AssertionError(f"Sun visuals must be persistent editor components, got {sorted(sun_meshes)}")
        if not mesh_comp.get_editor_property("static_mesh"):
            raise AssertionError(f"Persistent sun component {mesh_name} lost its static mesh")
    report["sun_visual_components"] = sorted(sun_meshes)

    skyboxes = _by_class(actors, "OrbitalSkyboxActor")
    if not skyboxes:
        raise AssertionError("Missing editor-authored OrbitalSkyboxActor")
    for skybox in skyboxes:
        if abs(skybox.get_editor_property("sky_radius") - SKY_RADIUS) > 1.0:
            raise AssertionError("Skybox radius mismatch")
    skylights = _by_class(actors, "SkyLight")
    if not skylights:
        raise AssertionError("Missing editor-authored SkyLight")
    sky_fill = skylights[0].get_component_by_class(ue.SkyLightComponent)
    if not sky_fill or abs(sky_fill.get_editor_property("sky_distance_threshold") - SKY_CAPTURE_THRESHOLD) > 1.0:
        raise AssertionError("SkyLight capture threshold mismatch")

    pps = [a for a in _by_class(actors, "PostProcessVolume") if a.get_editor_property("unbound")]
    if not pps:
        raise AssertionError("Missing editor-authored unbound PostProcessVolume")
    pp = pps[0]
    settings = pp.get_editor_property("settings")
    if not settings.get_editor_property("override_auto_exposure_min_brightness"):
        raise AssertionError("PostProcessVolume does not override min exposure EV100")
    if not settings.get_editor_property("override_auto_exposure_max_brightness"):
        raise AssertionError("PostProcessVolume does not override max exposure EV100")
    if abs(float(settings.get_editor_property("auto_exposure_min_brightness")) - EXPOSURE_MIN_EV100) > 0.01:
        raise AssertionError("PostProcessVolume min EV100 mismatch")
    if abs(float(settings.get_editor_property("auto_exposure_max_brightness")) - EXPOSURE_MAX_EV100) > 0.01:
        raise AssertionError("PostProcessVolume max EV100 mismatch")
    report["postprocess_ev100"] = [EXPOSURE_MIN_EV100, EXPOSURE_MAX_EV100]

    habitats = _by_class(actors, "OrbitalHabitat")
    axial = []
    for habitat in habitats:
        power = float(habitat.get_editor_property("axial_strip_brightness"))
        for c in habitat.get_components_by_class(ue.PointLightComponent):
            if not c.get_name().startswith("AxialLight"):
                continue
            if not c.get_editor_property("use_inverse_squared_falloff"):
                raise AssertionError(f"{habitat.get_actor_label()}/{c.get_name()} is not inverse-square")
            if c.get_editor_property("intensity_units") != ue.LightUnits.CANDELAS:
                raise AssertionError(f"{habitat.get_actor_label()}/{c.get_name()} is not in candelas")
            if abs(float(c.get_editor_property("intensity")) - HABITAT_AXIAL_CANDELAS * power) > 1.0:
                raise AssertionError(f"{habitat.get_actor_label()}/{c.get_name()} candela value mismatch")
            if abs(float(c.get_editor_property("source_length")) - HABITAT_AXIAL_LENGTH) > 1.0:
                raise AssertionError(f"{habitat.get_actor_label()}/{c.get_name()} strip length mismatch")
            if float(c.get_editor_property("intensity")) >= SOLAR_KEY_CANDELAS * 0.001:
                raise AssertionError("Habitat fill light must remain a secondary source")
            axial.append(c.get_name())
    if len(axial) < 5:
        raise AssertionError(f"Expected 5 editor-authored axial fill lights, got {len(axial)}")
    report["habitat_axial_lights"] = len(axial)
    report["actor_count"] = len(actors)
    _log("VERIFY PASS: " + str(report))
    return report


def save_orbital_level(levels) -> None:
    map_file = PROJECT_ROOT / "Content" / "Battle" / "Maps" / "Lvl_Cosmos.umap"
    if map_file.exists():
        map_file.chmod(map_file.stat().st_mode | 0o200)
    if not levels.save_current_level() or not map_file.exists():
        raise RuntimeError("Failed to save Lvl_Cosmos")
