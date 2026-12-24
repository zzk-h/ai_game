"""Render the approved v3 residential master-plan / implemented ledger for AI Town.

This script writes files only under Design/TownPlan and never touches Unreal.
The plan was approved and built in Unreal as L_ToyTown_Residential_v3.
v3 keeps the approved v1/v2 town core, enlarges the island from
radius 4 to radius 7, gathers all ponds into one lake in the south-west, grows
the farmland belt, and specifies the real KayKit hex_road_* tiles for lanes.
"""

from __future__ import annotations

import json
import math
import random
from collections import Counter
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Design" / "TownPlan"
OUT.mkdir(parents=True, exist_ok=True)

W, H, SS = 2400, 1600, 2

# Warm sketchbook palette ----------------------------------------------------
BG = "#F5EFE3"
PANEL = "#FFFCF5"
PANEL_LINE = "#E3D7BF"
INK = "#3D2C22"
MUTED = "#766253"
RULE = "#DDCFB7"
CARD = "#F6EDDD"
CARD_LINE = "#E5D5BB"

MEADOW_FILL = "#D9E9C2"
MEADOW_LINE = "#A6C596"
WOOD_FILL = "#B2CEB0"
WOOD_LINE = "#7DA091"
WOOD_DARK = "#4C887A"
WOOD_MID = "#5F9786"
WOOD_TRUNK = "#8E846C"
ISLET_FILL = "#CBE3B3"
ISLET_LINE = "#4E937D"

WHEAT_FILL = "#F5DE9A"
FARM_FILL = "#E0E9A0"
FARM_LINE = "#91A358"
FARM_ROW_GREEN = "#9DB55B"
FARM_ROW_WHEAT = "#C3A14D"

ROAD_FILL = "#DFEAAD"
ROAD_LINE = "#9DB174"
ROAD_SAND = "#F5D5A1"
ROAD_EDGE = "#D9AB74"

HOME_A_FILL = "#FFE391"
HOME_A_LINE = "#AC7428"
HOME_B_FILL = "#F8C1A5"
HOME_B_LINE = "#A85744"
SHOP_FILL = "#FFC64F"
SHOP_LINE = "#754016"
POLICE_FILL = "#C9D9F1"
POLICE_LINE = "#456188"
WATER_FILL = "#89D2EC"
WATER_INNER = "#6BC0DD"
WATER_LINE = "#267F9F"
WATER_WAVE = "#2B88AA"
WATER_TEXT = "#155D79"
DECOR_FILL = "#E8DCEB"
DECOR_LINE = "#8B6F97"

GREEN_LABEL = "#3F6D63"


def C(value: str) -> tuple[int, int, int]:
    return tuple(int(value[i : i + 2], 16) for i in (1, 3, 5))


FONT_REGULAR = r"C:\Windows\Fonts\msyh.ttc"
FONT_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"
_fonts: dict[tuple[int, bool], ImageFont.FreeTypeFont] = {}


def fnt(size: float, bold: bool = False) -> ImageFont.FreeTypeFont:
    k = (round(size * SS), bold)
    if k not in _fonts:
        _fonts[k] = ImageFont.truetype(FONT_BOLD if bold else FONT_REGULAR, k[0])
    return _fonts[k]


img = Image.new("RGB", (W * SS, H * SS), BG)
dr = ImageDraw.Draw(img)


def sc(v: float) -> int:
    return int(round(v * SS))


def text(x, y, value, size=24, fill=INK, bold=False, anchor="la"):
    dr.text((sc(x), sc(y)), value, font=fnt(size, bold), fill=C(fill) if isinstance(fill, str) else fill, anchor=anchor)


def text_w(value: str, size: float, bold=False) -> float:
    return dr.textlength(value, font=fnt(size, bold)) / SS


def fitted_size(value: str, size: float, max_width: float, bold=False, min_size=18.5) -> float:
    out = size
    while text_w(value, out, bold) > max_width and out > min_size:
        out -= 0.25
    return out


def rrect(x, y, w, h, radius, fill=None, outline=None, width=1.5):
    dr.rounded_rectangle(
        [sc(x), sc(y), sc(x + w), sc(y + h)],
        radius=sc(radius),
        fill=C(fill) if isinstance(fill, str) else fill,
        outline=C(outline) if isinstance(outline, str) else outline,
        width=max(1, sc(width)),
    )


def ellipse(x, y, w, h, fill, outline=None, width=1.0):
    dr.ellipse(
        [sc(x), sc(y), sc(x + w), sc(y + h)],
        fill=C(fill) if isinstance(fill, str) else fill,
        outline=C(outline) if isinstance(outline, str) else outline,
        width=max(1, sc(width)),
    )


def polygon(points, fill, outline=None, width=2.0):
    p = [(sc(x), sc(y)) for x, y in points]
    dr.polygon(p, fill=C(fill))
    if outline:
        dr.line(p + [p[0]], fill=C(outline), width=max(1, sc(width)), joint="curve")


def line(points, fill, width=2.0):
    dr.line([(sc(x), sc(y)) for x, y in points], fill=C(fill), width=max(1, sc(width)), joint="curve")


def soft_round_line(points, fill, width):
    """A line whose far end is round (used for tiny illustration marks)."""
    line(points, fill, width)
    for x, y in (points[0], points[-1]):
        rr = width / 2
        ellipse(x - rr, y - rr, width, width, fill)


# ---------------------------------------------------------------------------
# Layout data. Axial (q,r), north up. World sketch mapping is the same as the
# implemented v2: x = 200q + 100r, y = 173.205r (cm), one hex = 200 cm across
# flats. The island grows from radius 4 to radius 7: 61 -> 169 cells.
# ---------------------------------------------------------------------------
RADIUS = 7
# v3 road redesign: a five-tile open arc around the shop plus eight clean
# branches. Two of the old v2 road cells (-1,0) and (2,-1) become pocket
# gardens; every one of the 20 homes plus the shop hub stays connected.
ROAD1 = ["0,-1", "1,-1", "1,0", "-1,1", "0,1"]
ROAD_EXTRA = ["0,-2", "2,-2", "2,0", "-3,0", "-2,2", "0,2", "-3,1", "-3,2"]
POLICE = "1,-2"

# The retained windmill (0,-4), blacksmith (4,-1), market stall (0,4) and well
# (-3,4) stay on exactly the same cells as in the approved v1/v2 plans.
DECOR = {
    "0,-4": (7, "风车"),
    "4,-1": (4, "铁匠铺"),
    "0,4": (1, "集市棚"),
    "-3,4": (8, "水井"),
}
HOMES = [
    ("H01", 0, -3, "B"), ("H02", 1, -3, "A"), ("H03", 2, -3, "A"), ("H04", 3, -3, "B"),
    ("H05", -1, -2, "A"), ("H06", 3, -2, "B"), ("H07", -2, -1, "A"), ("H08", -1, -1, "A"),
    ("H09", 3, -1, "B"), ("H10", -2, 0, "A"), ("H11", 3, 0, "A"), ("H12", -2, 1, "B"),
    ("H13", 1, 1, "A"), ("H14", 2, 1, "B"), ("H15", -1, 2, "A"), ("H16", 1, 2, "B"),
    ("H17", -3, 3, "A"), ("H18", -2, 3, "B"), ("H19", -1, 3, "B"), ("H20", 0, 3, "B"),
]

# v3 - ONE clustered water body: a crescent lake in the south-west, 24 water
# cells plus one tree islet (-5,5). The old fragmented ring-4 ponds are gone.
WATER = [
    "-4,2", "-5,3", "-4,3", "-6,4", "-5,4", "-4,4", "-2,4", "-1,4",
    "-7,5", "-6,5", "-4,5", "-3,5", "-2,5", "-1,5",
    "-7,6", "-6,6", "-5,6", "-4,6", "-3,6", "-2,6",
    "-7,7", "-6,7", "-5,7", "-4,7",
]
ISLET = "-5,5"

# v3 - a larger contiguous farm block. All nine v2 crop cells stay, plus the
# whole ring-5 frontier around the northern/ eastern side, 22 crop cells total.
FARM = [
    "1,-5", "2,-5", "3,-5", "4,-5", "5,-5",
    "-1,-4", "1,-4", "2,-4", "3,-4", "4,-4", "5,-4",
    "-2,-3", "-1,-3", "4,-3", "5,-3",
    "-3,-2", "-2,-2", "4,-2", "5,-2",
    "-4,-1", "-3,-1", "-4,0",
]
WINDMILL_KEY = "0,-4"

# The other 82 free landscape cells become a dark north-rim woodland and a
# light open meadow. They are planning zones, not yet individual prop spots.
WOODLAND = [
    "0,-7", "1,-7", "2,-7", "3,-7", "4,-7", "5,-7", "6,-7", "7,-7",
    "-1,-6", "0,-6", "1,-6", "2,-6", "3,-6", "4,-6", "5,-6", "6,-6", "7,-6",
    "-2,-5", "-1,-5", "6,-5", "7,-5",
    "-3,-4", "-2,-4", "6,-4", "7,-4",
    "-4,-3", "-3,-3", "6,-3", "7,-3",
    "-5,-2", "-4,-2", "6,-2", "7,-2",
    "-6,-1", "-5,-1", "6,-1", "7,-1",
    "-7,0", "-6,0", "6,0", "7,0",
]
MEADOW = [
    "0,-5", "5,-1", "-5,0", "4,0", "5,0", "-1,0", "2,-1",
    "-7,1", "-6,1", "-5,1", "-4,1", "3,1", "4,1", "5,1", "6,1",
    "-7,2", "-6,2", "-5,2", "2,2", "3,2", "4,2", "5,2",
    "-7,3", "-6,3", "1,3", "2,3", "3,3", "4,3",
    "-7,4", "1,4", "2,4", "3,4",
    "0,5", "1,5", "2,5",
    "-1,6", "0,6", "1,6",
    "-3,7", "-2,7", "-1,7", "0,7",
]


def key(q: int, r: int) -> str:
    return f"{q},{r}"


def parse(k: str):
    return tuple(int(x) for x in k.split(","))


home_by_key = {key(q, r): (hid, typ) for hid, q, r, typ in HOMES}
road1_set = set(ROAD1)
road_extra_set = set(ROAD_EXTRA)
road_set = road1_set | road_extra_set
water_set, islet_set, farm_set = set(WATER), {ISLET}, set(FARM)
wood_set, meadow_set, decor_set = set(WOODLAND), set(MEADOW), set(DECOR)

cells: list[dict] = []
for r in range(-RADIUS, RADIUS + 1):
    for q in range(max(-RADIUS, -r - RADIUS), min(RADIUS, -r + RADIUS) + 1):
        cells.append({"q": q, "r": r, "ring": max(abs(q), abs(r), abs(q + r)), "key": key(q, r)})

assert len(cells) == 169
all_keys = {c["key"] for c in cells}
assert len(HOMES) == 20 and sum(h[3] == "A" for h in HOMES) == 10
assert len(road_set) == 13 and len(water_set) == 24 and len(farm_set) == 22
assert len(wood_set) == 41 and len(meadow_set) == 42 and len(decor_set) == 4
zones = [road_set, water_set, islet_set, farm_set, wood_set, meadow_set, decor_set, set(home_by_key), {POLICE}, {"0,0"}]
assert sum(len(z) for z in zones) == 169
assert set().union(*zones) == all_keys
for i, a in enumerate(zones):
    for b in zones[i + 1 :]:
        assert a.isdisjoint(b), (a & b)

# ---------------------------------------------------------------------------
# Road tile selection from the real KayKit Medieval Hexagon pack.
# Patterns sampled from hex_road_A..M raw (unrotated) top surfaces. Direction
# names refer to the pointy-top tile's six neighbours; increasing index in
# DIR_ORDER is one 60-degree CCW turn on a north-up drawing.
# ---------------------------------------------------------------------------
DIR_ORDER = ["E", "NE", "NW", "W", "SW", "SE"]
DELTAS = {"E": (1, 0), "NE": (1, -1), "NW": (0, -1), "W": (-1, 0), "SW": (-1, 1), "SE": (0, 1)}
DIR_VEC = {"E": (1, 0), "NE": (0.5, -0.8660254038), "NW": (-0.5, -0.8660254038), "W": (-1, 0), "SW": (-0.5, 0.8660254038), "SE": (0.5, 0.8660254038)}
BASE_PATTERNS = {
    "A": ["E", "W"],
    "B": ["NE", "W"],
    "C": ["NW", "W"],
    "D": ["NE", "W", "SE"],
    "E": ["W", "E", "NE"],
    "F": ["W", "E", "SE"],
    "G": ["NW", "W", "SW"],
    "H": ["E", "NW", "W", "SW"],
    "I": ["NE", "NW", "SW", "SE"],
    "J": ["E", "W", "SW", "SE"],
    "K": ["NE", "NW", "W", "SW", "SE"],
    "L": ["E", "NE", "NW", "W", "SW", "SE"],
    "M": ["W"],
}


def active_dirs(k: str) -> list[str]:
    q, r = parse(k)
    out = []
    for d in DIR_ORDER:
        dq, dr = DELTAS[d]
        nk = key(q + dq, r + dr)
        if nk in road_set or nk == "0,0":
            out.append(d)
    return out


def dir_sig(dirs):
    return ",".join(map(str, sorted(DIR_ORDER.index(d) for d in dirs)))


tile_lookup: dict[str, tuple[str, int]] = {}
for variant_name, pattern in BASE_PATTERNS.items():
    for step in range(6):
        rotated = [DIR_ORDER[(DIR_ORDER.index(d) + step) % 6] for d in pattern]
        tile_lookup.setdefault(dir_sig(rotated), (variant_name, step))

road_tiles: list[dict] = []
road_active: dict[str, list[str]] = {}
for k in ROAD1 + ROAD_EXTRA:
    dirs = active_dirs(k)
    variant_name, step = tile_lookup[dir_sig(dirs)]
    road_active[k] = dirs
    road_tiles.append({"key": k, "variant": f"hex_road_{variant_name}", "rotation_steps_60_ccw": step, "connects": dirs})

tile_use = Counter(t["variant"] for t in road_tiles)
assert sum(tile_use.values()) == 13


# ---------------------------------------------------------------------------
# Drawing geometry and illustration helpers.
# ---------------------------------------------------------------------------
MAP_CX, MAP_CY = 850.0, 860.0
ROAD_WORLD_M = 1.0
S = 0.4763  # px per world cm; hex circumradius (to vertex) is 55 px
HEX_R = 115.47005383792516 * S
ROW = 173.205080757 * S
APOTHEM = HEX_R * math.sqrt(3) / 2


def center(q: int, r: int) -> tuple[float, float]:
    return (MAP_CX + (200 * q + 100 * r) * S, MAP_CY + ROW * r)


def hex_points(cx: float, cy: float, radius: float):
    return [(cx + radius * math.cos(math.radians(-90 + 60 * i)), cy + radius * math.sin(math.radians(-90 + 60 * i))) for i in range(6)]


rng = random.Random(31225)


def draw_pine(cx: float, cy: float, s: float, fill: str):
    """Little three-tier-ish toy fir for the woodland zone."""
    line([(cx, cy + 2.2 * s), (cx, cy + 8.0 * s)], WOOD_TRUNK, 2.0 * s)
    polygon([(cx, cy - 12.5 * s), (cx - 4.8 * s, cy - 0.5 * s), (cx + 4.8 * s, cy - 0.5 * s)], fill)
    polygon([(cx, cy - 6.0 * s), (cx - 6.8 * s, cy + 5.3 * s), (cx + 6.8 * s, cy + 5.3 * s)], fill)


def draw_round_tree(cx: float, cy: float, s: float, canopy: str, trunk: str, highlight: str | None = None):
    rrect(cx - 1.3 * s, cy + 1.0 * s, 2.6 * s, 8.5 * s, 1.0 * s, trunk)
    ellipse(cx - 6.4 * s, cy - 4.5 * s, 12.8 * s, 13.0 * s, canopy)
    ellipse(cx - 4.0 * s, cy - 8.0 * s, 9.5 * s, 10.0 * s, canopy)
    if highlight:
        ellipse(cx - 3.2 * s, cy - 4.5 * s, 4.8 * s, 5.2 * s, highlight)


def draw_flower(cx: float, cy: float, r: float, color: str):
    ellipse(cx - r, cy - r, 2 * r, 2 * r, color)


# Drop-shadow islands under every tile; enough to lift the board off the page.
for cell in cells:
    cx, cy = center(cell["q"], cell["r"])
    polygon(hex_points(cx, cy + 4.6, HEX_R - 1.2), "#E2D7BF")

# Base tile fills.
for cell in cells:
    q, r, k, ring = cell["q"], cell["r"], cell["key"], cell["ring"]
    cx, cy = center(q, r)
    radius = HEX_R - 1.25
    width = 1.25
    if k in water_set:
        fill, stroke, width = WATER_FILL, WATER_INNER, 1.0
    elif k in wood_set:
        fill, stroke = WOOD_FILL, WOOD_LINE
    elif k in meadow_set:
        fill, stroke = MEADOW_FILL, MEADOW_LINE
    elif k in farm_set:
        # Alternating bands make a hand-painted patchwork, not a uniform slab.
        is_wheat = ((q + 2 * r) % 5) in (0, 1, 3)
        fill, stroke = (WHEAT_FILL, "#C7B16A") if is_wheat else (FARM_FILL, FARM_LINE)
    elif k in islet_set:
        fill, stroke = ISLET_FILL, ISLET_LINE
    elif k in road_set or k == "0,0":
        fill, stroke = ROAD_FILL, ROAD_LINE
    elif k in home_by_key:
        typ = home_by_key[k][1]
        fill, stroke = (HOME_A_FILL, HOME_A_LINE) if typ == "A" else (HOME_B_FILL, HOME_B_LINE)
    elif k == POLICE:
        fill, stroke = POLICE_FILL, POLICE_LINE
    elif k in decor_set:
        fill, stroke = DECOR_FILL, DECOR_LINE
    else:
        raise AssertionError(k)
    polygon(hex_points(cx, cy, radius), fill, stroke, width)


# Woodland: deterministic small mix of fir positions per cell.
for cell in cells:
    k = cell["key"]
    if k not in wood_set:
        continue
    cx, cy = center(cell["q"], cell["r"])
    layout_choice = rng.choice([0, 1, 1, 2])
    if layout_choice == 0:
        spots = [(-12, -3, 0.90, WOOD_DARK), (11, 5, 0.78, WOOD_MID)]
    elif layout_choice == 1:
        spots = [(-11, 5, 0.79, WOOD_MID), (10, -5, 0.91, WOOD_DARK)]
    else:
        spots = [(-12, 4, 0.79, WOOD_MID), (1, -9, 0.91, WOOD_DARK), (13, 9, 0.71, WOOD_DARK)]
    for dx, dy, sz, col in spots:
        draw_pine(cx + dx, cy + dy, sz, col)

# Meadow: sparse wildflower specks, grass ticks and a few soft shrubs.
flower_colors = ["#FFF9E8", "#F7D86F", "#F4B49E", "#E5D5F3"]
for cell in cells:
    k = cell["key"]
    if k not in meadow_set:
        continue
    cx, cy = center(cell["q"], cell["r"])
    n = rng.choice([2, 2, 3])
    for _ in range(n):
        fx = cx + rng.uniform(-19, 19)
        fy = cy + rng.uniform(-20, 18)
        col = rng.choice(flower_colors)
        if rng.random() < 0.22:
            # tiny grass tick
            for dx in (-2.1, 0.0, 2.1):
                line([(fx + dx, fy + 2.0), (fx + dx * 0.55, fy - 1.4)], "#8FB88F", 1.15)
        else:
            draw_flower(fx, fy, rng.choice([1.8, 2.0, 2.3]), col)
            if col in ("#F7D86F", "#F4B49E"):
                ellipse(fx - 0.8, fy - 0.8, 1.6, 1.6, "#D88F62")
    if rng.random() < 0.22:
        sx, sy = cx + rng.uniform(-15, 15), cy + rng.uniform(4, 15)
        ellipse(sx - 4.0, sy - 3.0, 8.0, 6.5, "#90B996")
        ellipse(sx - 1.0, sy - 3.6, 5.0, 4.2, "#A6C9A5")


# Farmland: furrow dashes follow each plot's crop colour.
for cell in cells:
    k = cell["key"]
    if k not in farm_set:
        continue
    q, r = cell["q"], cell["r"]
    cx, cy = center(q, r)
    is_wheat = ((q + 2 * r) % 5) in (0, 1, 3)
    row_col = FARM_ROW_WHEAT if is_wheat else FARM_ROW_GREEN
    for dy, half in ((-16.0, 22.0), (-5.4, 29.0), (5.4, 29.0), (16.0, 22.0)):
        start = -half
        while start < half - 0.5:
            end = min(start + 6.0, half)
            soft_round_line([(cx + start, cy + dy), (cx + end, cy + dy)], row_col, 1.85)
            start += 10.5


# Road ribbons: every tile is painted from its actual selected KayKit junction.
# All outlines first, then all fills, so adjoining tiles melt into one path.
for layer in ("edge", "fill"):
    for k in ROAD1 + ROAD_EXTRA:
        cx, cy = center(*parse(k))
        if layer == "edge":
            col, w = ROAD_EDGE, 27.0
        else:
            col, w = ROAD_SAND, 23.0
        r = w / 2
        for d in road_active[k]:
            dx, dy = DIR_VEC[d]
            ex, ey = cx + dx * APOTHEM, cy + dy * APOTHEM
            line([(cx, cy), (ex, ey)], col, w)
            ellipse(cx - r, cy - r, w, w, col)
            ellipse(ex - r, ey - r, w, w, col)


# Cohesive lake outline around the 24-cell water body, plus the islet hole.
WATER_SIDE_DIRS = ["NE", "E", "SE", "SW", "W", "NW"]
for k in WATER:
    cx, cy = center(*parse(k))
    pts = hex_points(cx, cy, HEX_R - 1.25)
    q, r = parse(k)
    for i, d in enumerate(WATER_SIDE_DIRS):
        dq, drow = DELTAS[d]
        if key(q + dq, r + drow) not in water_set:
            line([pts[i], pts[(i + 1) % 6]], WATER_LINE, 2.8)


def wave(cx: float, cy: float, width_px=31.0, amp=1.7, thickness=1.8):
    pts = []
    n = 24
    for i in range(n + 1):
        t = i / n
        pts.append((cx - width_px / 2 + width_px * t, cy + amp * math.sin(t * math.pi * 4)))
    line(pts, WATER_WAVE, thickness)


LAKE_LABEL_KEY = "-4,6"
for k in WATER:
    cx, cy = center(*parse(k))
    if k == LAKE_LABEL_KEY:
        wave(cx, cy - 20, 29, 1.5, 1.8)
        wave(cx, cy - 11, 29, 1.5, 1.8)
    else:
        # two small wave glints, slightly offset for a hand-drawn rhythm
        jx = ((parse(k)[0] * 7 + parse(k)[1] * 11) % 5 - 2) * 1.8
        jy = ((parse(k)[0] * 3 + parse(k)[1] * 5) % 5 - 2) * 1.1
        wave(cx + jx, cy - 9 + jy, 27, 1.55, 1.75)
        wave(cx + jx + 2, cy + 2 + jy, 27, 1.55, 1.75)

lx, ly = center(*parse(LAKE_LABEL_KEY))
text(lx, ly + 9, "月牙湖", 20.5, WATER_TEXT, bold=True, anchor="mm")

# The single tree islet.
ix, iy = center(*parse(ISLET))
ellipse(ix - 8.5, iy + 11.0, 17.0, 4.8, "#A6C89A")
draw_round_tree(ix - 5.5, iy + 1.0, 0.86, "#5A9780", "#8A7D66", "#80B298")
draw_round_tree(ix + 7.0, iy + 4.5, 0.71, "#4F8B77", "#8A7D66", None)
text(ix, iy + 21.0, "树岛", 12.0, "#2F6C5A", bold=True, anchor="mm")


# ---------------------------------------------------------------------------
# Building illustrations and labels.
# ---------------------------------------------------------------------------
def draw_house(cx, cy, typ: str):
    line_color = HOME_A_LINE if typ == "A" else HOME_B_LINE
    icon_fill = "#FFFAEC"
    if typ == "A":
        # Lower, wider cottage.
        polygon([(cx - 15.0, cy - 20.0), (cx, cy - 34.0), (cx + 15.0, cy - 20.0)], line_color)
        rrect(cx - 10.8, cy - 21.0, 21.6, 16.0, 1.7, icon_fill, line_color, 1.8)
        rrect(cx - 2.3, cy - 12.8, 4.6, 7.8, 1.0, line_color)
    else:
        # Taller two-storey house.
        polygon([(cx - 15.0, cy - 24.0), (cx, cy - 38.5), (cx + 15.0, cy - 24.0)], line_color)
        rrect(cx - 10.8, cy - 25.0, 21.6, 20.0, 1.7, icon_fill, line_color, 1.8)
        rrect(cx - 2.6, cy - 11.8, 5.2, 6.8, 1.0, line_color)
        rrect(cx - 6.3, cy - 20.6, 4.3, 4.5, 0.8, line_color)
        rrect(cx + 2.0, cy - 20.6, 4.3, 4.5, 0.8, line_color)


for cell in cells:
    q, r, k = cell["q"], cell["r"], cell["key"]
    cx, cy = center(q, r)
    radius = HEX_R - 1.25
    if k in home_by_key:
        hid, typ = home_by_key[k]
        draw_house(cx, cy, typ)
        text(cx, cy + 15.5, f"{hid}·{typ}", 17.2, INK, bold=True, anchor="mm")
    elif k == POLICE:
        # Tiny sheriff star at the top of the shield-blue cell.
        star = []
        for i in range(10):
            rr = 10.0 if i % 2 == 0 else 4.4
            a = math.radians(-90 + i * 36)
            star.append((cx + rr * math.cos(a), cy - 25.0 + rr * math.sin(a)))
        polygon(star, POLICE_LINE)
        text(cx, cy - 2.0, "3号·警局", 18.2, INK, bold=True, anchor="mm")
        text(cx, cy + 18.0, "或骑士团", 13.0, POLICE_LINE, bold=True, anchor="mm")
    elif k in decor_set:
        number, label = DECOR[k]
        text(cx, cy - 8.0, f"{number}·{label}", 19.0, INK, bold=True, anchor="mm")
        text(cx, cy + 16.0, "仅装饰", 12.5, DECOR_LINE, bold=True, anchor="mm")
        # Quiet dashed inset rim: visually different from functional plots.
        pts = hex_points(cx, cy, radius - 4.0)
        for idx in range(6):
            a, b = pts[idx], pts[(idx + 1) % 6]
            segs = 7
            for j in range(0, segs, 2):
                p1 = (a[0] + (b[0] - a[0]) * j / segs, a[1] + (b[1] - a[1]) * j / segs)
                p2 = (a[0] + (b[0] - a[0]) * (j + 1) / segs, a[1] + (b[1] - a[1]) * (j + 1) / segs)
                line([p1, p2], DECOR_LINE, 1.55)


# Centre shop: deliberately oversized, drawn last so it anchors the town.
cx0, cy0 = center(0, 0)
shop_radius = HEX_R + 4.2
polygon(hex_points(cx0, cy0, shop_radius), SHOP_FILL, SHOP_LINE, 4.2)
text(cx0, cy0 - 10.0, "唯一商店", 20.2, INK, bold=True, anchor="mm")
text(cx0, cy0 + 13.5, "2号 · ≈1.45×", 13.8, "#6E3A12", bold=True, anchor="mm")


# Compass (north up).
comp_x, comp_y = 1548, 354
ellipse(comp_x - 34, comp_y - 34, 68, 68, PANEL, RULE, 2.0)
polygon([(comp_x, comp_y - 25), (comp_x - 10, comp_y + 3), (comp_x, comp_y - 2)], INK)
polygon([(comp_x, comp_y - 25), (comp_x + 10, comp_y + 3), (comp_x, comp_y - 2)], "#B69A73")
line([(comp_x, comp_y - 3), (comp_x, comp_y + 19)], INK, 2.2)
text(comp_x, comp_y + 47, "北", 19, MUTED, bold=True, anchor="mm")


# Header and footer ----------------------------------------------------------
text(70, 52, "AI TOWN  /  RESIDENTIAL MASTERPLAN 03  ·  BUILT", 24, "#A48151", bold=True)
text(66, 90, "AI 小镇 · 居住区规划定稿 v3", 58, INK, bold=True)
text(71, 168, "半径 7 · 169 格 ｜ 月牙湖连片 ｜ 北坡麦田 ｜ 真正 hex_road 路砖 ｜ 已在 UE 落成", 26, MUTED)

footer1 = "v3 已落地：岛由半径4扩到7（61→169格）；池塘集中成西南月牙湖；北坡麦田扩成22格；道路采用真实 hex_road_* 路砖。"
footer2 = "保留：中心商店、H01–H20及A/B、3号位置、1/4/7/8四处装饰原位且仍无功能。本图是实施蓝图，实际着色与植被细节以 UE 实景截图为准。"
text(72, 1510, footer1, fitted_size(footer1, 20.5, 1500), MUTED)
text(72, 1541, footer2, fitted_size(footer2, 20.5, 1500), MUTED)


# Right legend panel ---------------------------------------------------------
PX, PY, PW, PH = 1650, 60, 690, 1485
rrect(PX, PY, PW, PH, 32, PANEL, PANEL_LINE, 2.2)
pad = PX + 44
right = PX + PW - 44
text(pad, PY + 34, "图例 · 数量校验", 36, INK, bold=True)
text(right, PY + 50, "BUILT · v3", 22, "#A48151", bold=True, anchor="ra")
line([(pad, PY + 94), (right, PY + 94)], RULE, 2.0)

icon_size = 44
legend_warnings: list[str] = []


def legend_icon_back(x, y, fill, stroke):
    rrect(x, y + 1, icon_size, icon_size, 9.5, fill, stroke, 2.1)


def icon_shop(x, y):
    legend_icon_back(x, y, SHOP_FILL, SHOP_LINE)
    text(x + icon_size / 2, y + 22.0, "2", 26.5, INK, bold=True, anchor="mm")


def icon_police(x, y):
    legend_icon_back(x, y, POLICE_FILL, POLICE_LINE)
    text(x + icon_size / 2, y + 21.0, "3", 26.5, INK, bold=True, anchor="mm")


def icon_home(x, y, fill, stroke):
    rrect(x, y + 1, 42, 42, 9.5, fill, stroke, 2.1)
    rrect(x + 13, y + 16, 17, 13, 1.6, "#FFFAEC", stroke, 1.7)
    polygon([(x + 10.3, y + 17), (x + 21.5, y + 7.5), (x + 32.7, y + 17)], stroke)


def icon_road(x, y):
    ccx, ccy = x + 23.5, y + 22.5
    pts = hex_points(ccx, ccy, 22.5)
    polygon(pts, ROAD_FILL, ROAD_LINE, 1.8)
    # little painted crossroads/swirls inside the miniature hex
    for dx, dy in [(1, 0), (-1, 0), (0.5, -0.8660254), (-0.5, 0.8660254)]:
        line([(ccx, ccy), (ccx + dx * 13.2, ccy + dy * 13.2)], ROAD_SAND, 6.4)
        ellipse(ccx + dx * 13.2 - 3.2, ccy + dy * 13.2 - 3.2, 6.4, 6.4, ROAD_SAND)
    ellipse(ccx - 3.2, ccy - 3.2, 6.4, 6.4, ROAD_SAND)


def icon_water(x, y):
    legend_icon_back(x, y, WATER_FILL, WATER_LINE)
    for dy in (-8, 4):
        pts = [(x + 8 + i * 2.6, y + 22 + dy + 2.0 * math.sin(i * 0.95)) for i in range(11)]
        line(pts, WATER_WAVE, 2.0)


def icon_farm(x, y):
    legend_icon_back(x, y, WHEAT_FILL, FARM_LINE)
    # a little diagonal field patch across the lower part
    polygon([(x + 7, y + 21), (x + 25, y + 12), (x + 37, y + 27), (x + 18, y + 37)], FARM_FILL)
    for i in range(3):
        line([(x + 12 + i * 6, y + 24 - i * 2), (x + 24 + i * 5, y + 34 - i * 3)], FARM_ROW_GREEN, 1.8)
    for dx, dy in [(10, 11), (18, 8), (27, 10), (32, 17)]:
        ellipse(x + dx - 1.3, y + dy - 1.3, 2.6, 2.6, FARM_ROW_WHEAT)


def icon_wood(x, y):
    legend_icon_back(x, y, WOOD_FILL, WOOD_LINE)
    draw_pine(x + 15.5, y + 23.0, 1.25, WOOD_DARK)
    draw_pine(x + 30.5, y + 27.0, 1.03, WOOD_MID)


def icon_meadow(x, y):
    legend_icon_back(x, y, MEADOW_FILL, MEADOW_LINE)
    for fx, fy, col in [(12, 14, "#FFF9E8"), (25, 11, "#F7D86F"), (32, 21, "#F4B49E"), (15, 29, "#E5D5F3"), (25, 33, "#FFF9E8"), (35, 33, "#F7D86F")]:
        draw_flower(x + fx, y + fy, 2.2, col)
        ellipse(x + fx - 0.8, y + fy - 0.8, 1.6, 1.6, "#9DBF8E")
    for dx in (10, 17, 24):
        line([(x + dx, y + 39), (x + dx + 1.2, y + 33)], "#85AD8A", 1.35)


def icon_decor(x, y):
    rrect(x, y + 1, icon_size, icon_size, 9.5, DECOR_FILL, DECOR_LINE, 2.0)
    # dashed inner rim
    for i in range(4):
        line([(x + 8 + i * 9, y + 9), (x + 12 + i * 9, y + 9)], DECOR_LINE, 1.6)
        line([(x + 8 + i * 9, y + 36), (x + 12 + i * 9, y + 36)], DECOR_LINE, 1.6)


def add_block(title, lines, icon_fn, title_size=26.5, sub_size=20.5, line_h=29.3, gap=17.5):
    global y
    icon_fn(pad, y)
    text(pad + 68, y - 4, title, title_size, INK, bold=True)
    if text_w(title, title_size, True) > right - (pad + 68) + 0.5:
        legend_warnings.append(f"title wide: {title} width={text_w(title, title_size, True):.1f}")
    for i, value in enumerate(lines):
        fs = fitted_size(value, sub_size, right - (pad + 68))
        if fs < sub_size:
            legend_warnings.append(f"sub shrunk {sub_size}->{fs:.2f}: {value}")
        text(pad + 68, y + 36 + i * line_h, value, fs, MUTED)
    y += 38.0 + len(lines) * line_h + gap


y = PY + 124

add_block(
    "2号 · 中心唯一商店",
    ["沿用酒馆模型并放大到 ≈1.45×；仍是全镇唯一商店。"],
    icon_shop,
)

# Two compact home swatches on one line.
icon_home(pad, y, HOME_A_FILL, HOME_A_LINE)
hx1 = pad + 51
text(hx1, y + 3, "A型 · 模型5 · 10户", 22.5, INK, bold=True)
icon_home(pad + 310, y, HOME_B_FILL, HOME_B_LINE)
text(pad + 310 + 51, y + 3, "B型 · 模型6 · 10户", 22.5, INK, bold=True)
y += 51
note = "H01–H20 坐标与户型全部沿用 v2：A/B各10户；编号只是讨论地址。"
text(pad, y, note, fitted_size(note, 20.0, PW - 88), MUTED)
y += 29 + 15

add_block(
    "3号 · 警局或骑士团（二选一）",
    ["位置沿用 v2：仍在商店正北；名称仍待你定。"],
    icon_police,
)
add_block(
    "道路与店前广场 · hex_road_*（13格）",
    [
        "草绿底＋浅沙色路带；弃用陶土色 building_dirt。",
        "5格店前弧路用 E/F/H；8格巷道用 A/B/M；中心垫 K。",
    ],
    icon_road,
)
add_block(
    "月牙湖 · 24格连片水面 + 1格树岛",
    [
        "池塘全部集中到西南，连成一整片；不再绕城分散。",
        "8号井临湖成岬角，1号棚在湖东岸，中央留1格树岛。",
    ],
    icon_water,
)
add_block(
    "金穗农场 · 22格耕地 + 风车地标",
    [
        "原北坡9格全保留，再向外扩13格，连成一整片。",
        "22格耕地＋风车格＝23格连续农区，体量≈湖面24格。",
    ],
    icon_farm,
)
add_block(
    "北坡林丘 · 41格深色背景林带",
    ["沿北侧外圈排开，在农田背后托住整座小镇的轮廓。"],
    icon_wood,
)
add_block(
    "开放草甸 · 42格（含路旁小花园）",
    [
        "东南外缘、镇边空地，加上省出的2格旧路小花园。",
        "留给花、石与疏林；另有1格湖心树岛也按绿地景观处理。",
    ],
    icon_meadow,
)
add_block(
    "装饰建筑 · 4栋原位、无功能",
    [
        "7号风车在田间；8号井临湖成岬角；1号集市棚靠湖东岸。",
        "4号铁匠铺照旧在原位；四栋都只是装饰、无功能。",
    ],
    icon_decor,
    title_size=25.5,
)

# Verification card. Height is computed from wrapped rows so nothing collides.
card_y = y + 5
card_rows = [
    ("总数", ["169格 = 商店1 + 住宅20 + 警/骑1", "+ 道路13 + 水面24 + 耕地22 + 装饰4", "+ 林丘41 + 草甸42 + 湖心树岛1"]),
    ("住宅", ["H01–H20、A型10/B型10：坐标与户型不变"]),
    ("道路", ["13格全部连通；20户均至少临1格路（已换路砖）"]),
    ("水体", ["月牙湖24格连成1片；另有1格湖心树岛"]),
    ("农场", ["22格耕地连片；含风车共23格连续农业区"]),
    ("扩岛", ["半径4→7：新增108格；只把2格旧路改成小花园"]),
]
row_start = 80
yy = row_start
for _, values in card_rows:
    yy += 32 + (len(values) - 1) * 28
card_bottom_pad = yy + 4
card_h = max(300, yy + 28)
rrect(pad, card_y, PW - 88, card_h, 24, CARD, CARD_LINE, 1.8)
text(pad + 28, card_y + 18, "规划自检", 26, INK, bold=True)
text(right - 28, card_y + 22, "169 格全部有归属", 20.5, MUTED, anchor="ra")
line([(pad + 28, card_y + 59), (right - 28, card_y + 59)], "#E1D1B8", 1.6)
yy = card_y + row_start
for tag, values in card_rows:
    rrect(pad + 28, yy + 1, 58, 28, 8, "#EADBC2", None)
    text(pad + 57, yy + 14.5, tag, 17.5, "#725A3F", bold=True, anchor="mm")
    for i, value in enumerate(values):
        fs = fitted_size(value, 19.8, PW - 88 - 28 - 98 + 28)  # up to card's right inset
        if fs < 19.8:
            legend_warnings.append(f"card shrunk 19.8->{fs:.2f}: {value}")
        text(pad + 98, yy + i * 28, value, fs, INK)
    yy += 32 + (len(values) - 1) * 28

small_y = card_y + card_h + 18
small_print = "想调整：报 H 编号、湖区/田区范围，或换一种 hex_road_* 路砖。"
text(pad, small_y, small_print, fitted_size(small_print, 19.0, PW - 88), MUTED)
assert small_y + 26 < PY + PH, (small_y, PY + PH, card_y, card_h)


# Downsample and write deliverables -----------------------------------------
final = img.resize((W, H), Image.Resampling.LANCZOS)
png_path = OUT / "TownLayout_ResidentialDraft_v3.png"
final.save(png_path, optimize=True)

order_keys = {"E": 0, "NE": 1, "NW": 2, "W": 3, "SW": 4, "SE": 5}
counts = {
    "cells_total": 169,
    "shop": 1,
    "homes": 20,
    "homes_A": 10,
    "homes_B": 10,
    "police_or_knight_order": 1,
    "roads_plaza": 13,
    "water_surface": 24,
    "lake_islet": 1,
    "farmland_crop": 22,
    "woodland": 41,
    "meadow": 42,
    "decorations": 4,
}
assert (
    counts["shop"] + counts["homes"] + counts["police_or_knight_order"] + counts["roads_plaza"]
    + counts["water_surface"] + counts["farmland_crop"] + counts["woodland"] + counts["meadow"]
    + counts["decorations"] + counts["lake_islet"]
) == counts["cells_total"] == 169

layout_data = {
    "draft": "residential-layout-v3",
    "status": "approved and implemented in Unreal",
    "ue_scene_modified_for_v3": True,
    "ue_currently_saved_scene": "/Game/AITown/Maps/L_ToyTown_Residential_v3",
    "actual_ue_screenshots_directory": "Art/TownShots/ResidentialV3_*.png",
    "board": {"radius": 7, "cells": 169, "previous_radius": 4, "previous_cells": 61, "new_cells": 108, "axes": "axial q,r; north up (r decreases north); pointy-top hexes"},
    "world_mapping_preview": {"x_cm": "200*q + 100*r", "y_cm": "173.205080757*r", "hex_flat_to_flat_cm": 200},
    "preserved_from_v2": {"shop": True, "homes": "all H01-H20 coordinates and A/B unchanged", "police": True, "decorations": "all four at original cells, non-functional", "town_core_cells": 37},
    "shop": {"model": "building_tavern_red", "original_list_number": 2, "at": [0, 0], "scale_note": "1.45x preview/proposed; unique shop at centre"},
    "police": {"key": POLICE, "model": "building_church_red", "original_list_number": 3, "role_options": ["police", "knight_order"]},
    "roads": ROAD1 + ROAD_EXTRA,
    "shop_arc_ring1": ROAD1,
    "road_render_plan": "Replace all building_dirt road overlays with actual KayKit hex_road_* tiles; no dirt/terracotta road or plaza overlay.",
    "road_tiles": road_tiles,
    "road_tile_summary": dict(sorted(tile_use.items())),
    "center_foundation_tile": {"variant": "hex_road_K", "rotation_steps_60_ccw": 3, "note": "hidden beneath the enlarged centre shop; five arms connect to the five shop-arc road tiles."},
    "homes": [
        {"id": hid, "q": q, "r": r, "kind": typ, "source_model": "building_home_A_red" if typ == "A" else "building_home_B_red", "list_number": 5 if typ == "A" else 6}
        for hid, q, r, typ in HOMES
    ],
    "lake": {
        "name": "月牙湖",
        "water_cells": WATER,
        "water_count": 24,
        "islet_cells": [ISLET],
        "islet_count": 1,
        "lake_zone_cells": 25,
        "layout": "one contiguous water body in the south-west; single tree islet inside; no encircling/moat ponds",
        "retained_shore_landmarks": {"8号水井": "-3,4", "1号集市棚": "0,4"},
    },
    "farmland": {
        "name": "金穗农场",
        "crop_keys": FARM,
        "crop_cell_count": 22,
        "farm_landmark": {"key": WINDMILL_KEY, "list_number": 7, "model": "building_windmill_red", "functional": False},
        "continuous_zone_cells": 23,
        "note": "All nine v2 plots retained plus 13 new outer plots; 22 crop tiles plus windmill cell form one connected 23-cell agricultural zone.",
    },
    "landscape_zones": {
        "woodland": {"name": "北坡林丘", "cells": WOODLAND, "count": 41, "role": "dark north-rim forest backdrop behind farmland"},
        "meadow": {"name": "开放草甸", "cells": MEADOW, "count": 42, "role": "light open meadow, flowers/rocks/sparse trees plus two former road cells now pocket gardens; planning zone only"},
        "islet": {"cell": ISLET, "count": 1, "role": "湖心树岛, visual part of the landscape rather than a building"},
    },
    "decorations": [
        {"key": k, "list_number": v[0], "model_role": v[1], "functional": False, "at_same_cell_as_v2": True} for k, v in DECOR.items()
    ],
    "counts": counts,
    "verification": {
        "all_169_cells_assigned_once": True,
        "water_connected": True,
        "lake_zone_including_islet": 25,
        "farm_zone_including_windmill_connected": 23,
        "home_coordinates_and_models_same_as_v2": True,
        "decorations_same_as_v2": True,
    },
}


def comps(keys):
    todo = set(keys)
    out = []
    while todo:
        st = [next(iter(todo))]
        todo.remove(st[0])
        seen = set(st)
        while st:
            q, r = parse(st.pop())
            for dq, dr in DELTAS.values():
                nk = key(q + dq, r + dr)
                if nk in todo:
                    todo.remove(nk)
                    seen.add(nk)
                    st.append(nk)
        out.append(sorted(seen))
    return out


water_comps = comps(WATER)
farm_zone_comps = comps(FARM + [WINDMILL_KEY])
road_comps = comps(sorted(road_set))
assert len(water_comps) == 1 and len(water_comps[0]) == 24
assert len(farm_zone_comps) == 1 and len(farm_zone_comps[0]) == 23
assert len(road_comps) == 1 and len(road_comps[0]) == 13
for _hid, _q, _r, _typ in HOMES:
    assert any(key(_q + dq, _r + dr) in road_set for dq, dr in DELTAS.values()), _hid
for _rk in ROAD1:
    _q, _r = parse(_rk)
    assert any(key(_q + dq, _r + dr) == "0,0" for dq, dr in DELTAS.values()), _rk
assert all(k not in WATER for k in ISLET)
layout_data["verification"]["roads_one_connected_component"] = True
layout_data["verification"]["every_home_adjacent_to_at_least_one_road"] = True
layout_data["verification"]["shop_touches_all_five_ring1_road_tiles"] = True

(OUT / "TownLayout_ResidentialDraft_v3.json").write_text(json.dumps(layout_data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

print(png_path)
print("cells", len(cells), "water", len(WATER), "islet", len(islet_set), "farm crops", len(FARM), "farm zone", len(farm_zone_comps[0]), "wood", len(WOODLAND), "meadow", len(MEADOW), "decor", len(DECOR))
print("road tiles", dict(sorted(tile_use.items())))
print("legend_end", y, "card_y", card_y, "card_h", card_h, "small_y", small_y, "panel_bottom", PY + PH)
print("legend warnings", legend_warnings)
