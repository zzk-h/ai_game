"""Build AI Town residential master-plan v3 in the CURRENT Unreal level.

Open /Game/AITown/Maps/L_ToyTown_Residential_v3 first. Data comes from
Design/TownPlan/TownLayout_ResidentialDraft_v3.json. This rebuilds the active
level from scratch; it never saves it implicitly.

v3 = radius 7 (169 cells); approved v2 buildings/homes stay on their cells;
real KayKit hex_road_* tiles replace building_dirt; 24 water cells form one
south-west lake with a single tree islet; farmland grows to 22 crop tiles.
"""

from __future__ import annotations

import json
import math
import random
import unreal


LAYOUT_PATH = "D:/ai_game/Design/TownPlan/TownLayout_ResidentialDraft_v3.json"
ART = "/Game/AITown/Art/KayKit/Hex"
ROW = 173.205080757
rng = random.Random(20261225)

with open(LAYOUT_PATH, "r", encoding="utf-8") as fp:
    layout = json.load(fp)

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def parse(k):
    return tuple(int(v) for v in k.split(","))


def world_of(k):
    q, r = parse(k)
    return (200.0 * q + 100.0 * r, ROW * r)


_mesh_cache = {}


def mesh_of(kind, name):
    cache_key = (kind, name)
    if cache_key in _mesh_cache:
        return _mesh_cache[cache_key]
    candidates = [
        f"{ART}/{kind}/{name}/StaticMeshes/{name}",
        f"{ART}/{kind}/{name}/{name}/StaticMeshes/{name}",
    ]
    if kind == "Tiles" and name.startswith("hex_road_"):
        candidates.insert(0, f"{ART}/Tiles/{name}/{name}/StaticMeshes/{name}")
    for path in candidates:
        asset = unreal.load_asset(path)
        if asset:
            _mesh_cache[cache_key] = asset
            return asset
    raise RuntimeError(f"Missing mesh asset: {kind}/{name}; tried {candidates}")


def spawn_static(kind, name, label, loc, yaw=0.0, scale=1.0, folder="Town"):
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


# Fresh rebuild of the current (new, empty) v3 level.
for old_actor in list(eas.get_all_level_actors()):
    eas.destroy_actor(old_actor)


# ---------------------------------------------------------------------------
# 1) Ground: 131 grass tiles + 24 water tiles + 13 real road tiles + hidden
#    centre foundation hex_road_K = 169 cells. No building_dirt is used.
# ---------------------------------------------------------------------------
road_by_key = {t["key"]: t for t in layout["road_tiles"]}
water_set = set(layout["lake"]["water_cells"])
islet_key = layout["lake"]["islet_cells"][0]
farm_set = set(layout["farmland"]["crop_keys"])
wood_set = set(layout["landscape_zones"]["woodland"]["cells"])
meadow_set = set(layout["landscape_zones"]["meadow"]["cells"])
decor_by_key = {d["key"]: d for d in layout["decorations"]}

cells = []
for r in range(-7, 8):
    for q in range(max(-7, -r - 7), min(7, -r + 7) + 1):
        cells.append((q, r, max(abs(q), abs(r), abs(q + r)), f"{q},{r}"))
assert len(cells) == 169

counts_ground = {"grass": 0, "water": 0, "road": 0, "center_road": 0}
for q, r, ring, k in cells:
    x, y = world_of(k)
    if k in water_set:
        spawn_static("Tiles", "hex_water", f"Pond_{q}_{r}", (x, y, 0), folder="Town/01_Ground/Ponds")
        counts_ground["water"] += 1
    elif k in road_by_key:
        road = road_by_key[k]
        variant = road["variant"]
        steps_ccw = road["rotation_steps_60_ccw"]
        # Unreal's positive yaw turns clockwise in a north-up plan view;
        # the v3 JSON records steps CCW from the raw glTF tile orientation.
        yaw = -60.0 * steps_ccw
        spawn_static("Tiles", variant, f"Road_{variant}_rot{steps_ccw}_{q}_{r}", (x, y, 0), yaw=yaw, folder="Town/01_Ground/Roads")
        counts_ground["road"] += 1
    elif k == "0,0":
        center_tile = layout["center_foundation_tile"]
        yaw = -60.0 * int(center_tile["rotation_steps_60_ccw"])
        spawn_static("Tiles", center_tile["variant"], "CenterFoundation_hex_road_K_rot3", (x, y, 0), yaw=yaw, folder="Town/01_Ground/Roads")
        counts_ground["center_road"] += 1
    else:
        spawn_static("Tiles", "hex_grass", f"Base_Grass_{q}_{r}", (x, y, 0), folder="Town/01_Ground/BaseGrass")
        counts_ground["grass"] += 1
assert counts_ground == {"grass": 131, "water": 24, "road": 13, "center_road": 1}, counts_ground


# ---------------------------------------------------------------------------
# 2) Farmland: 22 grain-field overlays on the contiguous north belt. Keep the
#    rotations in 60-degree family so the overlay footprint follows the hex.
# ---------------------------------------------------------------------------
farm_order = sorted(farm_set, key=lambda k: (world_of(k)[1], world_of(k)[0]))
farm_yaw_cycle = [0, 60, 120, 180, 240, 300]
for idx, k in enumerate(farm_order, 1):
    q, r = parse(k)
    x, y = world_of(k)
    spawn_static(
        "Props", "building_grain", f"FarmPlot_{idx:02d}_{q}_{r}",
        (x, y, 0.15), yaw=farm_yaw_cycle[(idx - 1) % len(farm_yaw_cycle)],
        scale=1.0, folder="Town/03_Farmland",
    )


# ---------------------------------------------------------------------------
# 3) Buildings: exact same coordinates/types as approved v2. Shop sits on the
#    hidden road hub, so its base z is ~0 rather than the old dirt-overlay z.
# ---------------------------------------------------------------------------
spawn_static(
    "Buildings", "building_tavern_red", "Shop_Model2_Unique_Centre",
    (0, 0, 0.35), yaw=-8.0, scale=1.45, folder="Town/04_Buildings/CentreShop",
)

px, py = world_of(layout["police"]["key"])
spawn_static(
    "Buildings", "building_church_red", "PoliceOrKnightOrder_Model3",
    (px, py, 0), yaw=0.0, scale=1.0, folder="Town/04_Buildings/Order",
)

DIRS = [(1, 0), (-1, 0), (0, 1), (0, -1), (1, -1), (-1, 1)]


def facing_road_yaw(home):
    q, r = home["q"], home["r"]
    hx, hy = world_of(f"{q},{r}")
    candidates = []
    for dq, dr in DIRS:
        nk = f"{q + dq},{r + dr}"
        if nk in road_by_key or nk == "0,0":
            nx, ny = world_of(nk)
            candidates.append((nx * nx + ny * ny, nx, ny))
    if not candidates:
        return 0.0
    _, tx, ty = min(candidates)
    return math.degrees(math.atan2(-(tx - hx), ty - hy))


for idx, home in enumerate(layout["homes"], 1):
    hid = home["id"]
    hx, hy = world_of(f"{home['q']},{home['r']}")
    kind = "A" if home["kind"] == "A" else "B"
    asset = "building_home_A_red" if kind == "A" else "building_home_B_red"
    # Deterministic slightly imperfect fronting angle, as in approved v2.
    jitter = ((idx * 37 + 11) % 13 - 6) * 0.9
    yaw = facing_road_yaw(home) + jitter
    spawn_static(
        "Buildings", asset, f"{hid}_Home{kind}",
        (hx, hy, 0), yaw=yaw, scale=1.0, folder=f"Town/04_Buildings/Homes/{hid}",
    )


DECOR_ASSET = {1: "building_market_red", 4: "building_blacksmith_red", 7: "building_windmill_red", 8: "building_well_red"}
DECOR_YAW = {1: 8.0, 4: 26.0, 7: -6.0, 8: 14.0}
for k, d in decor_by_key.items():
    dx, dy = world_of(k)
    num = int(d["list_number"])
    spawn_static(
        "Buildings", DECOR_ASSET[num], f"Decor_{num}_{d['model_role']}",
        (dx, dy, 0), yaw=DECOR_YAW[num], scale=1.0, folder="Town/05_Decorations",
    )


# ---------------------------------------------------------------------------
# 4) North woodland: a mixed conifer backdrop with raised, tree-covered
#    terraces along the outer rim. Rotation/scale are individually varied so
#    repeated kit clusters do not read as a stamped pattern.
# ---------------------------------------------------------------------------
DIR_VEC = {
    "E": (1.0, 0.0), "NE": (0.5, -0.8660254038), "NW": (-0.5, -0.8660254038),
    "W": (-1.0, 0.0), "SW": (-0.5, 0.8660254038), "SE": (0.5, 0.8660254038),
}
DIR_DELTA = {"E": (1, 0), "NE": (1, -1), "NW": (0, -1), "W": (-1, 0), "SW": (-1, 1), "SE": (0, 1)}


def ring_of(k):
    q, r = parse(k)
    return max(abs(q), abs(r), abs(q + r))


wood_ring7 = sorted([k for k in wood_set if ring_of(k) == 7], key=lambda k: world_of(k)[0])
wood_ring6 = sorted([k for k in wood_set if ring_of(k) == 6], key=lambda k: world_of(k)[0])
assert len(wood_ring7) == 22 and len(wood_ring6) == 19

# Outer crest: conifers alternating with raised mossy rock-and-pine terraces.
outer_wood_plan = [
    ("trees_A_large", -8, 1.08), ("hills_C_trees", 12, 1.05), ("trees_A_large", 26, 1.04),
    ("trees_A_medium", -17, 1.08), ("hills_B_trees", -8, 1.12), ("trees_A_large", 38, 1.06),
    ("hills_C_trees", -22, 1.08), ("trees_A_medium", 10, 1.05), ("trees_A_large", -32, 1.08),
    ("hills_C_trees", 20, 1.07), ("hills_B_trees", -12, 1.10), ("trees_A_large", 15, 1.06),
    ("trees_A_medium", -24, 1.08), ("hills_C_trees", 32, 1.06), ("trees_A_large", -10, 1.06),
    ("hills_B_trees", 18, 1.10), ("trees_A_large", -27, 1.06), ("hills_C_trees", -5, 1.08),
    ("trees_A_medium", 24, 1.06), ("hills_C_trees", -16, 1.06), ("trees_A_large", 9, 1.07),
    ("trees_A_large", -21, 1.08),
]
for idx, (k, (asset, yaw, scale)) in enumerate(zip(wood_ring7, outer_wood_plan)):
    x, y = world_of(k)
    spawn_static("Nature", asset, f"Woodland_Crest_{idx:02d}_{k}_{asset}", (x, y, 0), yaw=yaw, scale=scale, folder="Town/06_Woodland")

# Inner canopy: mostly firs, with a few round-crowned deciduous clusters for
# species variety. Smaller clusters leave little sunlit clearings.
inner_wood_cycle = [
    ("trees_A_large", 1.07), ("trees_A_medium", 1.08), ("trees_B_large", 1.06), ("trees_A_medium", 1.04),
    ("trees_A_large", 1.02), ("trees_A_small", 1.15), ("trees_A_medium", 1.08), ("trees_B_medium", 1.08),
]
for idx, k in enumerate(wood_ring6):
    asset, scale = inner_wood_cycle[idx % len(inner_wood_cycle)]
    yaw = ((idx * 47 + 13) % 360) - 180
    x, y = world_of(k)
    spawn_static("Nature", asset, f"Woodland_Canopy_{idx:02d}_{k}_{asset}", (x, y, 0), yaw=yaw, scale=scale, folder="Town/06_Woodland")


# ---------------------------------------------------------------------------
# 4b) Lake: one mini round-tree grove on the islet + lilies inside every water
#     cell + reed clumps leaning toward real shore edges. All aquatic things
#     stay inside the water hexes; tree islet remains the only land in the lake.
# ---------------------------------------------------------------------------
islet_x, islet_y = world_of(islet_key)
spawn_static("Nature", "trees_B_small", "LakeIslet_RoundTreeGrove", (islet_x, islet_y, 0), yaw=22.0, scale=1.10, folder="Town/07_LakeLife")

rng_pond = random.Random(3301)
water_sorted = sorted(water_set, key=lambda k: (world_of(k)[1], world_of(k)[0]))
reed_cycle = ["waterplant_A", "waterplant_B", "waterplant_C", "waterplant_A", "waterplant_B"]
for idx, k in enumerate(water_sorted):
    q, r = parse(k)
    cx, cy = world_of(k)

    # Water-lily communities scattered on each tile; tiny models scaled up so
    # the pads read from the pulled-back hero camera.
    n_lilies = 1 + ((idx * 5 + q * 3 + r * 7) % 3)
    for j in range(n_lilies):
        lily = "waterlily_A" if ((idx + j) % 2 == 0) else "waterlily_B"
        ang = rng_pond.uniform(0, math.tau)
        rad = rng_pond.uniform(14, 52)
        px_ = cx + math.cos(ang) * rad
        py_ = cy + math.sin(ang) * rad
        sc = rng_pond.uniform(1.9, 2.45) if lily == "waterlily_B" else rng_pond.uniform(2.0, 2.55)
        spawn_static("Nature", lily, f"PondLife_Lily_{idx:02d}_{j}_{q}_{r}", (px_, py_, -20.0), yaw=rng_pond.uniform(-180, 180), scale=sc, folder="Town/07_LakeLife")

    shore_dirs = []
    for d in ("E", "NE", "NW", "W", "SW", "SE"):
        dq, dr = DIR_DELTA[d]
        if f"{q + dq},{r + dr}" not in water_set:
            shore_dirs.append(d)
    if shore_dirs:
        # One main reed clump per shoreline tile, biased toward one real edge;
        # reeds sit on the shallow-looking margin near that edge.
        d = shore_dirs[(idx * 3 + q + r) % len(shore_dirs)]
        ux, uy = DIR_VEC[d]
        tx, ty = -uy, ux
        for j in range(2):
            kind = reed_cycle[(idx + j) % len(reed_cycle)]
            side = (-1 if j == 0 else 1) * (10.0 if j else 0.0) + rng_pond.uniform(-5, 5)
            radial = (63.0 if j == 0 else 53.0) + rng_pond.uniform(-4, 4)
            px_ = cx + ux * radial + tx * side
            py_ = cy + uy * radial + ty * side
            sc = rng_pond.uniform(1.75, 2.15)
            spawn_static("Nature", kind, f"PondLife_Reed_{idx:02d}_{j}_{q}_{r}", (px_, py_, -20.0), yaw=rng_pond.uniform(-180, 180), scale=sc, folder="Town/07_LakeLife")


# ---------------------------------------------------------------------------
# 4c) Meadow: bright round-canopy groves along the outer grassy rim, single
#     trees and scattered boulders in the open parkland; two tiny pocket
#     gardens get a small ornamental tree and stones.
# ---------------------------------------------------------------------------
meadow_sorted = sorted(meadow_set, key=lambda k: (world_of(k)[1], world_of(k)[0]))
meadow_ring7 = sorted([k for k in meadow_set if ring_of(k) == 7], key=lambda k: world_of(k)[0])
meadow_ring6 = sorted([k for k in meadow_set if ring_of(k) == 6], key=lambda k: world_of(k)[0])
assert len(meadow_ring7) == 14 and len(meadow_ring6) == 10

# Outer and inner orchard-like groves, deliberately irregular along the rim.
groves = {}
for i, (asset, yaw, sc) in {
    1: ("trees_B_medium", 18, 1.08), 3: ("trees_B_small", -24, 1.15), 6: ("trees_B_large", 32, 1.04),
    8: ("trees_B_medium", -13, 1.05), 10: ("trees_B_large", -30, 1.03), 12: ("trees_B_small", 41, 1.12),
    13: ("trees_B_medium", 12, 1.04),
}.items():
    groves[meadow_ring7[i]] = (asset, yaw, sc)
for i, (asset, yaw, sc) in {
    1: ("trees_B_small", 15, 1.12), 4: ("trees_B_medium", -28, 1.08), 6: ("trees_B_small", 37, 1.12), 8: ("trees_B_large", 8, 1.04),
}.items():
    groves[meadow_ring6[i]] = (asset, yaw, sc)

assert len(groves) == 11
for idx, k in enumerate(meadow_sorted):
    q, r = parse(k)
    ring = ring_of(k)
    cx, cy = world_of(k)
    if k in groves:
        asset, yaw, sc = groves[k]
        spawn_static("Nature", asset, f"Meadow_Grove_{idx:02d}_{q}_{r}_{asset}", (cx, cy, 0), yaw=yaw, scale=sc, folder="Town/08_Meadow")
        continue

    if ring <= 2:
        # Two tiny breathing pockets surrounded by paving / neighbours.
        asset = "tree_single_A" if ring == 1 else "tree_single_B"
        spawn_static("Nature", asset, f"PocketGarden_Tree_{q}_{r}", (cx - 10, cy - 4, 0), yaw=31.0, scale=0.86, folder="Town/08_Meadow")
        spawn_static("Nature", "rock_single_A", f"PocketGarden_RockA_{q}_{r}", (cx + 28, cy + 23, 0), yaw=18.0, scale=1.35, folder="Town/08_Meadow")
        spawn_static("Nature", "rock_single_C", f"PocketGarden_RockC_{q}_{r}", (cx + 11, cy + 32, 0), yaw=-25.0, scale=1.05, folder="Town/08_Meadow")
        continue

    # Open parkland: one small single-tree accent on a loose three-beat rhythm.
    tree_slots = [(-24, 14), (23, -15), (-8, -23), (18, 22), (-28, -10), (8, 8)]
    if (idx * 5 + ring) % 3 != 0:
        ox, oy = tree_slots[idx % len(tree_slots)]
        asset = "tree_single_A" if (idx + ring) % 2 == 0 else "tree_single_B"
        sc = [0.92, 1.02, 1.08, 0.98, 1.12][idx % 5]
        spawn_static("Nature", asset, f"Meadow_SingleTree_{idx:02d}_{q}_{r}", (cx + ox, cy + oy, 0), yaw=(idx * 67 + 9) % 360 - 180, scale=sc, folder="Town/08_Meadow")

    # Wind-worn boulder groups: small, medium or large, varied per plot.
    rock_slots = [(18, -20), (-18, 22), (29, 10), (-5, -30), (-30, -6), (6, 30)]
    n_rocks = 1 + (idx % 3 == 0) + (idx % 5 == 0)
    for j in range(n_rocks):
        ox, oy = rock_slots[(idx + j * 2) % len(rock_slots)]
        if j == 0:
            asset, sc = ("rock_single_E", 1.12 + (idx % 3) * 0.10) if idx % 3 == 0 else ("rock_single_C", 1.15 + (idx % 2) * 0.18)
        else:
            asset = "rock_single_A" if j == 1 else "rock_single_C"
            sc = 1.25 + (idx % 3) * 0.15
        spawn_static("Nature", asset, f"Meadow_Rock_{idx:02d}_{j}_{q}_{r}", (cx + ox + j * 3, cy + oy - j * 2, 0), yaw=(idx * 41 + j * 77) % 360 - 180, scale=sc, folder="Town/08_Meadow")


# Keep the ten small yard trees from the approved v2 town, and lower all the
# shop/farm story props onto the new road surface (roads are z=0 tiles now,
# instead of the old +6.6 cm dirt overlay).
HOME_TREE_SIDE = {
    "H01": ("tree_single_A", 64, -46, 22), "H04": ("tree_single_B", -64, 46, -32),
    "H06": ("tree_single_A", 64, -46, 12), "H07": ("tree_single_B", -64, 46, -18),
    "H09": ("tree_single_A", 64, -46, 35), "H11": ("tree_single_B", -64, 46, -15),
    "H14": ("tree_single_A", 64, -46, 18), "H16": ("tree_single_B", -64, 46, -25),
    "H17": ("tree_single_A", 64, -46, 30), "H19": ("tree_single_B", -64, 46, -12),
}
for home in layout["homes"]:
    hid = home["id"]
    if hid not in HOME_TREE_SIDE:
        continue
    kind_name, ox, oy, yaw = HOME_TREE_SIDE[hid]
    hx, hy = world_of(f"{home['q']},{home['r']}")
    spawn_static("Nature", kind_name, f"{hid}_YardTree", (hx + ox, hy + oy, 0), yaw=yaw, scale=1.0, folder=f"Town/04_Buildings/Homes/{hid}")

GROUND_Z = 0.35
shop_goods = [
    ("crate_A_big", "Props", 90, 118, GROUND_Z, 18, 1.52, "Shop_CrateStack_Base", "Town/09_ShopGoods"),
    ("crate_B_small", "Props", 92, 118, GROUND_Z + 21 * 1.52, -22, 1.42, "Shop_CrateStack_Top", "Town/09_ShopGoods"),
    ("crate_B_big", "Props", 124, 92, GROUND_Z, -12, 1.46, "Shop_CrateSide_Base", "Town/09_ShopGoods"),
    ("crate_A_small", "Props", 125, 92, GROUND_Z + 21 * 1.46, 24, 1.40, "Shop_CrateSide_Top", "Town/09_ShopGoods"),
    ("sack", "Props", -92, 116, GROUND_Z, 22, 1.75, "Shop_GrainSack_1", "Town/09_ShopGoods"),
    ("sack", "Props", -74, 119, GROUND_Z, -38, 1.65, "Shop_GrainSack_2", "Town/09_ShopGoods"),
    ("sack", "Props", -88, 133, GROUND_Z, 68, 1.62, "Shop_GrainSack_3", "Town/09_ShopGoods"),
    ("sack", "Props", -82, 119, GROUND_Z + 6.2 * 1.62, 25, 1.62, "Shop_GrainSack_Top", "Town/09_ShopGoods"),
    ("barrel", "Props", 92, 74, GROUND_Z, 0, 1.55, "Shop_Barrel_1", "Town/09_ShopGoods"),
    ("barrel", "Props", 110, 76, GROUND_Z, 25, 1.45, "Shop_Barrel_2", "Town/09_ShopGoods"),
    ("flag_red", "Props", 118, 126, GROUND_Z, 10, 1.85, "Shop_Flag_Red", "Town/09_ShopGoods"),
    # Farmyard around the retained windmill (cell 0,-4, still inside the grain belt).
    ("wheelbarrow", "Props", -348, -650, 0, 28, 1.55, "Windmill_Wheelbarrow", "Town/09_ShopGoods"),
    ("sack", "Props", -363, -622, 0, 15, 1.72, "Windmill_GrainSack_1", "Town/09_ShopGoods"),
    ("sack", "Props", -376, -616, 0, -36, 1.66, "Windmill_GrainSack_2", "Town/09_ShopGoods"),
    # The retained decorations remain pure decoration and keep their positions.
    ("resource_lumber", "Props", 668, -128, 0, 24, 1.38, "BlacksmithDeco_Lumber", "Town/09_ShopGoods"),
    ("bucket_empty", "Props", 644, -128, 0, 16, 1.72, "BlacksmithDeco_Bucket", "Town/09_ShopGoods"),
    ("bucket_empty", "Props", -160, 680, 0, 16, 1.82, "WellDeco_Bucket", "Town/09_ShopGoods"),
]
for kind_name, category, x, y, z, yaw, scale, label, folder in shop_goods:
    spawn_static(category, kind_name, label, (x, y, z), yaw=yaw, scale=scale, folder=folder)


# ---------------------------------------------------------------------------
# 5) Tabletop, warm afternoon key light, sky fill, grading (same art direction
#    as the approved v2 review scene).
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


def make_camera(label, loc, target, fov):
    dx, dy, dz = (target[i] - loc[i] for i in range(3))
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    cam = spawn_class(unreal.CameraActor, label, loc, (pitch, yaw, 0), "Studio/Cameras")
    cam.camera_component.set_editor_property("field_of_view", fov)
    cam.camera_component.set_editor_property("aspect_ratio", 16.0 / 9.0)
    return cam


make_camera("CAM_Hero_ResidentialV3", (3290.0, 4595.0, 3980.0), (0.0, 10.0, -250.0), 35.5)
make_camera("CAM_CloseUp_CentreV3", (1050.0, 1450.0, 1250.0), (0.0, 20.0, 40.0), 33.0)
make_camera("CAM_Lake_OverviewV3", (1150.0, 2300.0, 1650.0), (-220.0, 820.0, -20.0), 38.0)
make_camera("CAM_Farm_WindmillV3", (1780.0, 1050.0, 1650.0), (300.0, -430.0, 50.0), 37.0)

unreal.EditorLevelLibrary.editor_invalidate_viewports()
unreal.log("AITown Residential v3: base built")
