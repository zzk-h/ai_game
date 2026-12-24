"""Build the approved AI Town residential layout v2 in the CURRENT Unreal level.

Prerequisites:
  * Open /Game/AITown/Maps/L_ToyTown_Residential_v2 in Unreal Editor 5.9.
  * Keep Design/TownPlan/TownLayout_ResidentialDraft_v2.json as the single
    source of truth for homes / roads / water / farmland / decorations.

The level is cleared first. This script does NOT replace or save the active
level on its own; save the level explicitly after a successful run.
"""

from __future__ import annotations

import json
import math
import random
import unreal


LAYOUT_PATH = "D:/ai_game/Design/TownPlan/TownLayout_ResidentialDraft_v2.json"
ART = "/Game/AITown/Art/KayKit/Hex"
ROW = 173.205080757
rng = random.Random(20261225)

with open(LAYOUT_PATH, "r", encoding="utf-8") as fp:
    layout = json.load(fp)

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world_of(key: str):
    q, r = (int(v) for v in key.split(","))
    return (200.0 * q + 100.0 * r, ROW * r)


def mesh_of(kind: str, name: str):
    asset = unreal.load_asset(f"{ART}/{kind}/{name}/StaticMeshes/{name}")
    if not asset:
        raise RuntimeError(f"Missing mesh asset: {kind}/{name}")
    return asset


def spawn_static(kind: str, name: str, label: str, loc, yaw=0.0, scale=1.0, folder="Town"):
    actor = eas.spawn_actor_from_object(
        mesh_of(kind, name),
        unreal.Vector(float(loc[0]), float(loc[1]), float(loc[2])),
        unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0),
    )
    if not actor:
        raise RuntimeError(f"Could not spawn {kind}/{name}")
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    if isinstance(scale, (tuple, list)):
        actor.set_actor_scale3d(unreal.Vector(scale[0], scale[1], scale[2]))
    elif scale != 1.0:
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


# Fresh rebuild of the currently open level.
for old_actor in list(eas.get_all_level_actors()):
    eas.destroy_actor(old_actor)


# ---------------------------------------------------------------------------
# 1) All 61 ground cells (radius 4). Water cells use the blue hex tile;
#    every other cell uses the grass tile as its base. Overlay assets are
#    added above grass where needed.
# ---------------------------------------------------------------------------
road_set = set(layout["roads"])
plaza_set = set(layout["plaza_apron"])
water_set = set(layout["water"])
farm_set = set(layout["farmland"]["crop_keys"])
decor_by_key = {d["key"]: d for d in layout["decorations"]}

cells = []
for r in range(-4, 5):
    for q in range(max(-4, -r - 4), min(4, -r + 4) + 1):
        ring = max(abs(q), abs(r), abs(q + r))
        cells.append((q, r, ring, f"{q},{r}"))

assert len(cells) == 61
for q, r, ring, k in cells:
    if k in water_set:
        continue
    x, y = world_of(k)
    spawn_static("Tiles", "hex_grass", f"Base_Grass_{q}_{r}", (x, y, 0), folder="Town/01_Ground/BaseGrass")

for q, r, ring, k in cells:
    x, y = world_of(k)
    if k in water_set:
        spawn_static("Tiles", "hex_water", f"Pond_{q}_{r}", (x, y, 0), folder="Town/01_Ground/Ponds")


# ---------------------------------------------------------------------------
# 2) Road tiles: warm earthen hex pavement. The six ring-1 tiles are the
#    shop apron/plaza; the other nine are lanes. All 15 connect.
# ---------------------------------------------------------------------------
road_index = 0
for k in layout["roads"]:
    road_index += 1
    q, r = (int(v) for v in k.split(","))
    x, y = world_of(k)
    is_plaza = k in plaza_set
    # Keep rotation subtle and deterministic so repeated paving feels hand laid.
    yaw = [0, 60, 120, 180, 240, 300][(q * 5 + r * 7 + 60) % 6]
    spawn_static(
        "Props", "building_dirt", f"{'Plaza' if is_plaza else 'Lane'}_{road_index:02d}_{q}_{r}",
        (x, y, 0.15), yaw=yaw, scale=1.0, folder="Town/02_Roads",
    )


# ---------------------------------------------------------------------------
# 3) Farmland: nine contiguous plots in the north / north-east outer belt.
#    Use the KayKit grain-field overlay on the approved cells. Rotations are
#    multiples of 60 degrees so the hex footprint keeps fitting the base tile.
# ---------------------------------------------------------------------------
farm_order = sorted(farm_set, key=lambda k: (world_of(k)[1], world_of(k)[0]))
farm_yaw_cycle = [0, 60, 120, 180, 240, 300, 60, 180, 300]
for idx, k in enumerate(farm_order, 1):
    q, r = (int(v) for v in k.split(","))
    x, y = world_of(k)
    spawn_static(
        "Props", "building_grain", f"FarmPlot_{idx:02d}_{q}_{r}",
        (x, y, 0.15), yaw=farm_yaw_cycle[(idx - 1) % len(farm_yaw_cycle)],
        scale=1.0, folder="Town/03_Farmland",
    )


# ---------------------------------------------------------------------------
# 4) Buildings: one enlarged shop at dead centre, 20 homes around it, the
#    police/knight-order option north of centre, and 4 retained decorations.
# ---------------------------------------------------------------------------
spawn_static(
    "Buildings", "building_tavern_red", "Shop_Model2_Unique_Centre",
    (0, 0, 6.5), yaw=-8.0, scale=1.45, folder="Town/04_Buildings/CentreShop",
)

px, py = world_of(layout["police"]["key"])
spawn_static(
    "Buildings", "building_church_red", "PoliceOrKnightOrder_Model3",
    (px, py, 0), yaw=0.0, scale=1.0, folder="Town/04_Buildings/Order",
)


DIRS = [(1, 0), (-1, 0), (0, 1), (0, -1), (1, -1), (-1, 1)]


def facing_road_yaw(home):
    """Face the closest-to-centre adjacent road tile; front of homes is +Y at yaw 0."""
    q, r = home["q"], home["r"]
    hx, hy = world_of(f"{q},{r}")
    candidates = []
    for dq, dr in DIRS:
        nk = f"{q + dq},{r + dr}"
        if nk in road_set:
            nx, ny = world_of(nk)
            candidates.append((nx * nx + ny * ny, nx, ny))
    if not candidates:
        return 0.0
    _, tx, ty = min(candidates)
    return math.degrees(math.atan2(-(tx - hx), ty - hy))


home_rotations = {}
for idx, home in enumerate(layout["homes"], 1):
    hid = home["id"]
    hx, hy = world_of(f"{home['q']},{home['r']}")
    kind = "A" if home["kind"] == "A" else "B"
    asset = "building_home_A_red" if kind == "A" else "building_home_B_red"
    # Small deterministic jitter keeps the ring from looking ruler-straight.
    jitter = ((idx * 37 + 11) % 13 - 6) * 0.9
    yaw = facing_road_yaw(home) + jitter
    home_rotations[hid] = round(yaw, 2)
    spawn_static(
        "Buildings", asset, f"{hid}_Home{kind}",
        (hx, hy, 0), yaw=yaw, scale=1.0, folder=f"Town/04_Buildings/Homes/{hid}",
    )


DECOR_ASSET = {1: "building_market_red", 4: "building_blacksmith_red", 7: "building_windmill_red", 8: "building_well_red"}
# Rotations chosen for the retained landmarks; do not change their cells.
DECOR_YAW = {1: 8.0, 4: 26.0, 7: -6.0, 8: 14.0}
for k, d in decor_by_key.items():
    dx, dy = world_of(k)
    num = int(d["list_number"])
    spawn_static(
        "Buildings", DECOR_ASSET[num], f"Decor_{num}_{d['model_role']}",
        (dx, dy, 0), yaw=DECOR_YAW[num], scale=1.0, folder="Town/05_Decorations",
    )


# ---------------------------------------------------------------------------
# 5) Pond life. Water top is at z=-20 cm. Small clusters make the three pond
#    arcs read as garden ponds rather than empty blue tiles.
# ---------------------------------------------------------------------------
pond_life = [
    # kind, x, y, yaw, scale, label
    ("waterlily_A", 790, 12, 10, 2.0, "Lily_East_1"),
    ("waterplant_A", 823, -18, 25, 1.9, "Reed_East_1"),
    ("waterlily_B", 680, 160, -20, 1.9, "Lily_East_2"),
    ("waterlily_A", 718, 190, 30, 1.8, "Lily_East_3"),
    ("waterplant_A", 573, 333, 15, 1.9, "Reed_East_2"),
    ("waterlily_B", 620, 365, 40, 1.9, "Lily_East_4"),
    ("waterlily_A", 518, 505, 12, 2.0, "Lily_East_5"),
    ("waterplant_A", 478, 543, -20, 1.8, "Reed_East_3"),
    ("waterplant_A", 228, 707, 25, 1.9, "Reed_South_1"),
    ("waterlily_B", 176, 674, -15, 1.9, "Lily_South_1"),
    ("waterlily_A", 18, 706, 20, 2.0, "Lily_South_2"),
    ("waterlily_B", -24, 678, 25, 1.8, "Lily_South_3"),
    ("waterplant_A", -378, 670, 25, 1.9, "Reed_West_1"),
    ("waterlily_A", -430, 720, 15, 1.9, "Lily_West_1"),
    ("waterlily_B", -482, 508, -15, 1.9, "Lily_West_2"),
    ("waterlily_A", -522, 545, 22, 1.8, "Lily_West_3"),
    ("waterplant_A", -572, 332, 15, 1.9, "Reed_West_2"),
    ("waterlily_B", -622, 362, 40, 1.9, "Lily_West_4"),
    ("waterlily_A", -682, 190, 10, 1.9, "Lily_West_5"),
    ("waterplant_A", -730, 152, -25, 1.9, "Reed_West_3"),
    ("waterlily_A", -790, -8, 12, 2.0, "Lily_West_6"),
    ("waterplant_A", -825, 20, 35, 1.9, "Reed_West_4"),
]
for kind_name, x, y, yaw, scale, label in pond_life:
    spawn_static("Nature", kind_name, label, (x, y, -20.0), yaw=yaw, scale=scale, folder="Town/06_PondLife")


# ---------------------------------------------------------------------------
# 6) Hand placed story dressing: grain sacks and crates around the enlarged
#    shop, a farm cart at the windmill, tools by the retained decorations.
#    Road overlay top is z~6.7cm; grass top is z~0.
# ---------------------------------------------------------------------------
PLAZA_Z = 7.0
shop_goods = [
    ("crate_A_big", "Props", 90, 118, PLAZA_Z, 18, 1.35, "Shop_CrateStack_Base", "Town/07_ShopGoods"),
    ("crate_B_small", "Props", 92, 118, PLAZA_Z + 21 * 1.35, -22, 1.25, "Shop_CrateStack_Top", "Town/07_ShopGoods"),
    ("crate_B_big", "Props", 124, 92, PLAZA_Z, -12, 1.28, "Shop_CrateSide_Base", "Town/07_ShopGoods"),
    ("crate_A_small", "Props", 125, 92, PLAZA_Z + 21 * 1.28, 24, 1.22, "Shop_CrateSide_Top", "Town/07_ShopGoods"),
    ("sack", "Props", -92, 116, PLAZA_Z, 22, 1.55, "Shop_GrainSack_1", "Town/07_ShopGoods"),
    ("sack", "Props", -74, 119, PLAZA_Z, -38, 1.45, "Shop_GrainSack_2", "Town/07_ShopGoods"),
    ("sack", "Props", -88, 133, PLAZA_Z, 68, 1.42, "Shop_GrainSack_3", "Town/07_ShopGoods"),
    ("sack", "Props", -82, 119, PLAZA_Z + 6.2 * 1.42, 25, 1.42, "Shop_GrainSack_Top", "Town/07_ShopGoods"),
    ("barrel", "Props", 92, 74, PLAZA_Z, 0, 1.35, "Shop_Barrel_1", "Town/07_ShopGoods"),
    ("barrel", "Props", 110, 76, PLAZA_Z, 25, 1.25, "Shop_Barrel_2", "Town/07_ShopGoods"),
    ("flag_red", "Props", 118, 126, PLAZA_Z, 10, 1.65, "Shop_Flag_Red", "Town/07_ShopGoods"),
    # Farmyard around the retained windmill (cell 0,-4).
    ("wheelbarrow", "Props", -348, -650, 0, 28, 1.35, "Windmill_Wheelbarrow", "Town/07_ShopGoods"),
    ("sack", "Props", -363, -622, 0, 15, 1.55, "Windmill_GrainSack_1", "Town/07_ShopGoods"),
    ("sack", "Props", -376, -616, 0, -36, 1.48, "Windmill_GrainSack_2", "Town/07_ShopGoods"),
    # Look after the retained decorations without changing their cells.
    ("resource_lumber", "Props", 668, -128, 0, 24, 1.22, "BlacksmithDeco_Lumber", "Town/07_ShopGoods"),
    ("bucket_empty", "Props", 644, -128, 0, 16, 1.55, "BlacksmithDeco_Bucket", "Town/07_ShopGoods"),
    ("bucket_empty", "Props", -160, 680, 0, 16, 1.65, "WellDeco_Bucket", "Town/07_ShopGoods"),
]
for kind_name, category, x, y, z, yaw, scale, label, folder in shop_goods:
    spawn_static(category, kind_name, label, (x, y, z), yaw=yaw, scale=scale, folder=folder)


# ---------------------------------------------------------------------------
# 7) A handful of single trees on alternating home plots. They sit to the
#    screen side of each house, inside that home's own hex, and add greenery
#    without turning the dense residential ring into a forest.
# ---------------------------------------------------------------------------
HOME_TREE_SIDE = {
    "H01": ("tree_single_A", 64, -46, 22),
    "H04": ("tree_single_B", -64, 46, -32),
    "H06": ("tree_single_A", 64, -46, 12),
    "H07": ("tree_single_B", -64, 46, -18),
    "H09": ("tree_single_A", 64, -46, 35),
    "H11": ("tree_single_B", -64, 46, -15),
    "H14": ("tree_single_A", 64, -46, 18),
    "H16": ("tree_single_B", -64, 46, -25),
    "H17": ("tree_single_A", 64, -46, 30),
    "H19": ("tree_single_B", -64, 46, -12),
}
for home in layout["homes"]:
    hid = home["id"]
    if hid not in HOME_TREE_SIDE:
        continue
    kind_name, ox, oy, yaw = HOME_TREE_SIDE[hid]
    hx, hy = world_of(f"{home['q']},{home['r']}")
    spawn_static(
        "Nature", kind_name, f"{hid}_YardTree", (hx + ox, hy + oy, 0),
        yaw=yaw, scale=1.0, folder=f"Town/04_Buildings/Homes/{hid}",
    )


# ---------------------------------------------------------------------------
# 8) Tabletop, warm afternoon key light, sky fill, grading.
# ---------------------------------------------------------------------------
table_material = unreal.load_asset("/Game/AITown/Materials/M_Tabletop")
plane_mesh = unreal.load_asset("/Engine/BasicShapes/Plane")
table = eas.spawn_actor_from_object(plane_mesh, unreal.Vector(0, 0, -100.4), unreal.Rotator())
table.set_actor_label("Tabletop_WarmPaper")
table.set_actor_scale3d(unreal.Vector(180, 180, 1))
table.set_folder_path("Studio/Tabletop")
table_comp = table.static_mesh_component
table_comp.set_material(0, table_material)
table_comp.set_editor_property("cast_shadow", False)

sun = spawn_class(unreal.DirectionalLight, "Sun_WarmAfternoon", (0, 0, 900), (-47, -35, 0), "Studio/Lighting")
sun_comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
sun_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
sun_comp.set_editor_property("intensity", 4.1)
sun_comp.set_editor_property("atmosphere_sun_light", True)
sun_comp.set_editor_property("light_source_angle", 12.0)
sun_comp.set_editor_property("light_color", unreal.Color(r=255, g=231, b=197, a=255))

spawn_class(unreal.SkyAtmosphere, "SkyAtmosphere_Daylight", (0, 0, 200), (0, 0, 0), "Studio/Lighting")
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
# 6) Hero camera. Same warm 3/4 angle as the first review scene, pulled back
#    for the radius-4 island. Look-at variables are saved in the label meta
#    below for later Python tweaks.
# ---------------------------------------------------------------------------
camera_location = (2100.0, 2940.0, 2520.0)
camera_target = (0.0, 10.0, -90.0)
dx, dy, dz = (camera_target[i] - camera_location[i] for i in range(3))
camera_yaw = math.degrees(math.atan2(dy, dx))
camera_pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
camera = spawn_class(
    unreal.CameraActor, "CAM_Hero_ResidentialV2", camera_location,
    (camera_pitch, camera_yaw, 0), "Studio/Cameras",
)
camera.camera_component.set_editor_property("field_of_view", 35.5)
camera.camera_component.set_editor_property("aspect_ratio", 16.0 / 9.0)

# A second, closer camera for checking the shop, police/order building and homes.
close_location = (1050.0, 1450.0, 1250.0)
close_target = (0.0, 20.0, 40.0)
dx, dy, dz = (close_target[i] - close_location[i] for i in range(3))
close_yaw = math.degrees(math.atan2(dy, dx))
close_pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
close_camera = spawn_class(
    unreal.CameraActor, "CAM_CloseUp_Centre", close_location,
    (close_pitch, close_yaw, 0), "Studio/Cameras",
)
close_camera.camera_component.set_editor_property("field_of_view", 33.0)
close_camera.camera_component.set_editor_property("aspect_ratio", 16.0 / 9.0)

unreal.EditorLevelLibrary.editor_invalidate_viewports()
unreal.log(f"AITown Residential v2: base built, hero yaw={camera_yaw:.3f}, pitch={camera_pitch:.3f}")
