"""Rebuild the review scene "Market Day" in the currently open AITown level.

Run inside Unreal Editor's Python environment (for example through the
Unreal MCP PythonScriptingTools.execute_python tool). The script clears the
current level, then rebuilds the tabletop town from the imported KayKit
Style-B assets. Level path: /Game/AITown/Maps/L_ToyTown_MarketDay
"""

import math
import random

import unreal


ROOT = "/Game/AITown/Art/KayKit/Hex"
random.seed(1225)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def static_mesh(kind, name):
    path = f"{ROOT}/{kind}/{name}/StaticMeshes/{name}"
    mesh = unreal.load_asset(path)
    if not mesh:
        raise RuntimeError(f"Missing mesh: {path}")
    return mesh


def spawn_static(kind, name, label, loc, yaw=0.0, scale=1.0, folder="Scene"):
    actor = eas.spawn_actor_from_object(
        static_mesh(kind, name),
        unreal.Vector(float(loc[0]), float(loc[1]), float(loc[2])),
        unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0),
    )
    if not actor:
        raise RuntimeError(f"Could not spawn {name}")
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    if scale != 1.0:
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    return actor


def spawn_class(cls, label, loc=(0, 0, 0), rot=(0, 0, 0), folder="Scene"):
    actor = eas.spawn_actor_from_class(
        cls,
        unreal.Vector(float(loc[0]), float(loc[1]), float(loc[2])),
        unreal.Rotator(pitch=float(rot[0]), yaw=float(rot[1]), roll=float(rot[2])),
    )
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


# Start from a clean level so the script is repeatable during art direction.
for old_actor in list(eas.get_all_level_actors()):
    eas.destroy_actor(old_actor)


# ---------------------------------------------------------------------------
# Hex island: radius-2 board (19 cells), pointy-top arrangement.
# World mapping for axial (q, r): x = 200*q + 100*r, y = 173.205*r (cm).
# ---------------------------------------------------------------------------
ROW = 173.205080757
cells = []
for r in range(-2, 3):
    for q in range(max(-2, -r - 2), min(2, -r + 2) + 1):
        cells.append((q, r, 200.0 * q + 100.0 * r, ROW * r))

water_cells = {(-2, 1), (-2, 2)}

for q, r, x, y in cells:
    if (q, r) in water_cells:
        spawn_static("Tiles", "hex_water", f"Hex_Water_{q}_{r}", (x, y, 0), folder="Town/Tiles/Water")
    else:
        spawn_static("Tiles", "hex_grass", f"Hex_Grass_{q}_{r}", (x, y, 0), folder="Town/Tiles/Grass")

# Warm earthen market square, contiguous across the centre and front-right.
spawn_static("Props", "building_dirt", "Square_Dirt_Centre", (0, 0, 0.2), yaw=0, folder="Town/Ground/Surfaces")
spawn_static("Props", "building_dirt", "Square_Dirt_FrontRight", (100, ROW, 0.2), yaw=0, folder="Town/Ground/Surfaces")

# A little wheat field: low golden accent in the foreground, tied to the wheat story.
spawn_static("Props", "building_grain", "WheatField_Foreground", (0, 2 * ROW, 0.2), yaw=0, folder="Town/Ground/Surfaces")


# ---------------------------------------------------------------------------
# Architecture: one warm red-roof colour family, neutral natural props later.
# Yaw here is a first pass; front facades are oriented toward the plaza/camera.
# ---------------------------------------------------------------------------
buildings = [
    # name, kind, x, y, yaw, label, uniform scale
    ("building_windmill_red", "Buildings", -200, -2 * ROW, 0, "Windmill_BackLeft", 1.0),
    ("building_tavern_red", "Buildings", 0, -2 * ROW, -6, "Tavern_BackCentre", 1.0),
    ("building_church_red", "Buildings", 200, -2 * ROW, 22, "Church_BackRight", 1.0),
    ("building_home_B_red", "Buildings", -100, -ROW, -14, "HomeB_LeftBack", 1.0),
    ("building_blacksmith_red", "Buildings", 300, -ROW, 30, "Blacksmith_RightBack", 1.0),
    ("building_market_red", "Buildings", 200, 0, 30, "Market_Hero", 1.0),
    ("building_home_A_red", "Buildings", -100, ROW, -12, "HomeA_Pondside", 1.0),
]
for name, kind, x, y, yaw, label, scale in buildings:
    spawn_static(kind, name, label, (x, y, 0), yaw=yaw, scale=scale, folder="Town/Buildings")


# ---------------------------------------------------------------------------
# Greenery: frame the island with lush KayKit tree clusters, keep the centre
# of each building tile open for readable silhouettes.
# ---------------------------------------------------------------------------
nature = [
    # name, x, y, z, yaw, scale, label
    ("trees_A_medium", -300, -172, 0, 18, 1.00, "Woodland_LeftBack"),
    ("trees_A_large", -400, 0, 0, -8, 1.00, "Woodland_WestEdge"),
    ("tree_single_A", -226, -24, 0, 22, 1.10, "Orchard_Core"),
    ("tree_single_B", -171, 22, 0, -28, 1.05, "Orchard_Companion"),
    ("trees_A_small", 100, -171, 0, 14, 1.04, "Garden_Back"),
    ("trees_A_medium", 400, 2, 0, -22, 1.00, "Woodland_East"),
    ("trees_A_small", 334, 180, 0, -18, 0.98, "Grove_FrontRight"),
]
for kind_name, x, y, z, yaw, scale, label in nature:
    spawn_static("Nature", kind_name, label, (x, y, z), yaw=yaw, scale=scale, folder="Town/Nature/Trees")

rocks = [
    ("rock_single_A", -336, -135, 0, 12, 1.25, "Rock_LeftBack"),
    ("rock_single_C", -368, 24, 0, 42, 1.35, "Rock_WestEdge"),
    ("rock_single_C", 366, -22, 0, -10, 1.20, "Rock_East"),
    ("rock_single_A", 278, 208, 0, 20, 1.45, "Rock_FrontRight"),
    ("rock_single_A", 248, 366, 0, -24, 1.25, "Rock_Farmyard"),
]
for kind_name, x, y, z, yaw, scale, label in rocks:
    spawn_static("Nature", kind_name, label, (x, y, z), yaw=yaw, scale=scale, folder="Town/Nature/Rocks")


# ---------------------------------------------------------------------------
# Life around the square: tiny props are deliberately clustered and slightly
# oversized so they read at the wide review-camera distance.
# ---------------------------------------------------------------------------
props = [
    # Central plaza: the old well is the small vertical marker in the open dirt.
    ("building_well_red", "Buildings", -18, 8, 6, 14, 1.00, "Well_CentreSquare", "Town/Buildings"),
    ("bucket_empty", "Props", 18, 24, 6, -30, 1.65, "Well_Bucket", "Town/Props/Square"),

    # Market hero: produce boxes and a pile of grain sacks spilling toward the plaza.
    ("crate_A_big", "Props", 128, 104, 0, 18, 1.30, "Market_Crate_StackBase", "Town/Props/Market"),
    ("crate_B_small", "Props", 130, 104, 27, -22, 1.22, "Market_Crate_StackTop", "Town/Props/Market"),
    ("crate_B_big", "Props", 223, 59, 0, -12, 1.25, "Market_Crate_Side", "Town/Props/Market"),
    ("crate_A_small", "Props", 223, 58, 26, 24, 1.18, "Market_Crate_SideTop", "Town/Props/Market"),
    ("sack", "Props", 144, 72, 0, 22, 1.45, "GrainSack_Market_1", "Town/Props/Market"),
    ("sack", "Props", 156, 66, 0, -38, 1.38, "GrainSack_Market_2", "Town/Props/Market"),
    ("sack", "Props", 150, 84, 0, 68, 1.34, "GrainSack_Market_3", "Town/Props/Market"),
    ("sack", "Props", 150, 72, 10, 25, 1.34, "GrainSack_Market_Top", "Town/Props/Market"),
    ("barrel", "Props", 246, 68, 0, 0, 1.35, "Barrel_Market", "Town/Props/Market"),
    ("barrel", "Props", 264, 60, 0, 25, 1.25, "Barrel_Market_2", "Town/Props/Market"),
    ("flag_red", "Props", 262, 84, 0, 10, 1.65, "Flag_Market_Red", "Town/Props/Market"),

    # Front-right dirt yard: wheelbarrow, timber and a little workers' corner.
    ("resource_lumber", "Props", 268, -128, 0, 24, 1.22, "Lumber_Blacksmith", "Town/Props/Yard"),
    ("bucket_empty", "Props", 244, -128, 0, 16, 1.55, "Bucket_Blacksmith", "Town/Props/Yard"),
    ("barrel", "Props", -50, -300, 0, 0, 1.45, "Barrel_Tavern", "Town/Props/Tavern"),
    ("barrel", "Props", -33, -293, 0, 32, 1.35, "Barrel_Tavern_2", "Town/Props/Tavern"),
    ("crate_A_small", "Props", -62, -286, 0, -15, 1.40, "Crate_Tavern", "Town/Props/Tavern"),

    # Farmyard at the front edge.
    ("resource_lumber", "Props", 222, 356, 0, -16, 1.30, "Lumber_Farmyard", "Town/Props/Yard"),
    ("wheelbarrow", "Props", 178, 350, 0, 42, 1.22, "Wheelbarrow_Farmyard", "Town/Props/Yard"),
    ("sack", "Props", 236, 325, 0, 40, 1.58, "GrainSack_Farmyard_1", "Town/Props/Yard"),
    ("sack", "Props", 248, 336, 0, -22, 1.50, "GrainSack_Farmyard_2", "Town/Props/Yard"),
]
for name, kind, x, y, z, yaw, scale, label, folder in props:
    spawn_static(kind, name, label, (x, y, z), yaw=yaw, scale=scale, folder=folder)


# Pond dressing: water lilies and reeds rest on the water surface (z = -20).
water_props = [
    ("waterlily_A", -316, 158, -20.0, 12, 1.35, "Lily_Pond_1"),
    ("waterlily_B", -277, 190, -20.0, -30, 1.30, "Lily_Pond_2"),
    ("waterplant_A", -310, 210, -20.0, 0, 1.45, "Reed_Pond_1"),
    ("waterplant_A", -288, 215, -20.0, 46, 1.30, "Reed_Pond_2"),
    ("waterlily_A", -220, 340, -20.0, -22, 1.55, "Lily_Pond_3"),
    ("waterlily_B", -176, 366, -20.0, 18, 1.35, "Lily_Pond_4"),
    ("waterplant_A", -185, 318, -20.0, -20, 1.50, "Reed_Pond_3"),
    ("waterplant_A", -238, 367, -20.0, 70, 1.30, "Reed_Pond_4"),
]
for kind_name, x, y, z, yaw, scale, label in water_props:
    spawn_static("Nature", kind_name, label, (x, y, z), yaw=yaw, scale=scale, folder="Town/Nature/Pond")


# ---------------------------------------------------------------------------
# Two little residents. Use the FBX originals: unlike the node-split GLB
# import, each FBX becomes ONE complete, skinned SkeletalMesh sharing one
# Skeleton and its own full set of AnimSequences. Do NOT assemble these from
# the per-node GLB assets: those are separate meshes and are not a rig.
# ---------------------------------------------------------------------------
def spawn_complete_figure(who, anim_name, x, y, z, yaw, scale, label, folder):
    base = f"/Game/AITown/Art/KayKit/Characters/{who}FBX/"
    mesh = unreal.load_asset(base + f"SK_{who}_Complete")
    animation = unreal.load_asset(base + anim_name)
    if not mesh or not animation:
        raise RuntimeError(f"Missing complete FBX figure assets for {who}")
    actor = eas.spawn_actor_from_object(
        mesh,
        unreal.Vector(float(x), float(y), float(z)),
        unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0),
    )
    actor.set_actor_label(label)
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    actor.set_folder_path(folder)
    comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
    comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    comp.override_animation_data(animation, True, True, 0.0, 1.0)
    comp.play_animation(animation, True)
    comp.set_update_animation_in_editor(True)
    return actor


spawn_complete_figure(
    "Rogue", "SK_Rogue_CompleteInteract",
    x=96, y=158, z=7.0, yaw=-48, scale=0.36,
    label="Farmer_Rogue", folder="Town/Characters/Farmer_Rogue",
)
spawn_complete_figure(
    "Mage", "SK_Mage_CompleteInteract",
    x=171, y=86, z=0.0, yaw=36, scale=0.36,
    label="Merchant_Mage", folder="Town/Characters/Merchant_Mage",
)


# ---------------------------------------------------------------------------
# Tabletop studio: a huge warm-paper plane receives the town's soft shadow.
# ---------------------------------------------------------------------------
table_material = unreal.load_asset("/Game/AITown/Materials/M_Tabletop")
plane_mesh = unreal.load_asset("/Engine/BasicShapes/Plane")
table = eas.spawn_actor_from_object(plane_mesh, unreal.Vector(0, 0, -100.4), unreal.Rotator())
table.set_actor_label("Tabletop_WarmPaper")
table.set_actor_scale3d(unreal.Vector(120, 120, 1))
table.set_folder_path("Studio/Tabletop")
table_comp = table.static_mesh_component
table_comp.set_material(0, table_material)
table_comp.set_editor_property("cast_shadow", False)


# ---------------------------------------------------------------------------
# Afternoon sun + sky fill. Values are a first lighting pass for review.
# ---------------------------------------------------------------------------
sun = spawn_class(unreal.DirectionalLight, "Sun_WarmAfternoon", (0, 0, 900), (-47, -35, 0), "Studio/Lighting")
sun_comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
sun_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
sun_comp.set_editor_property("intensity", 4.1)
sun_comp.set_editor_property("atmosphere_sun_light", True)
sun_comp.set_editor_property("light_source_angle", 12.0)
sun_comp.set_editor_property("light_color", unreal.Color(r=255, g=231, b=197, a=255))

sky_atmosphere = spawn_class(unreal.SkyAtmosphere, "SkyAtmosphere_Daylight", (0, 0, 200), (0, 0, 0), "Studio/Lighting")
sky_light = spawn_class(unreal.SkyLight, "SkyLight_SoftFill", (0, 0, 500), (0, 0, 0), "Studio/Lighting")
sky_comp = sky_light.get_component_by_class(unreal.SkyLightComponent)
sky_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
sky_comp.set_editor_property("real_time_capture", True)
sky_comp.set_editor_property("intensity", 2.85)

ppv = spawn_class(unreal.PostProcessVolume, "PP_ToyTown_Baseline", (0, 0, 0), (0, 0, 0), "Studio/Lighting")
ppv.set_editor_property("unbound", True)
pp = ppv.get_editor_property("settings")
pp.set_editor_property("override_bloom_intensity", True)
pp.set_editor_property("bloom_intensity", 0.22)
pp.set_editor_property("override_vignette_intensity", True)
pp.set_editor_property("vignette_intensity", 0.16)
pp.set_editor_property("override_auto_exposure_bias", True)
pp.set_editor_property("auto_exposure_bias", 0.25)
pp.set_editor_property("override_auto_exposure_min_brightness", True)
pp.set_editor_property("auto_exposure_min_brightness", 0.85)
pp.set_editor_property("override_auto_exposure_max_brightness", True)
pp.set_editor_property("auto_exposure_max_brightness", 1.1)
pp.set_editor_property("override_color_saturation", True)
pp.set_editor_property("color_saturation", unreal.Vector4(0.84, 0.85, 0.84, 1.0))
ppv.set_editor_property("settings", pp)


# ---------------------------------------------------------------------------
# Named hero camera. A compressed perspective gives a miniature/diorama feel.
# ---------------------------------------------------------------------------
camera_location = (1120.0, 1580.0, 1360.0)
camera_target = (0.0, 15.0, -28.0)
dx, dy, dz = (camera_target[i] - camera_location[i] for i in range(3))
camera_yaw = math.degrees(math.atan2(dy, dx))
camera_pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
camera = spawn_class(
    unreal.CameraActor,
    "CAM_Hero_MarketDay",
    camera_location,
    (camera_pitch, camera_yaw, 0),
    "Studio/Cameras",
)
camera.camera_component.set_editor_property("field_of_view", 38.5)
camera.camera_component.set_editor_property("aspect_ratio", 16.0 / 9.0)
unreal.EditorLevelLibrary.editor_invalidate_viewports()


unreal.log("AITown Market Day: base scene rebuilt.")
