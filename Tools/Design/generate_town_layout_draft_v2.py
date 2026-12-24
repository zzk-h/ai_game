"""Render v2 of the residential layout discussion draft for AI Town.

Planning only: this script writes files under Design/TownPlan and never touches
the Unreal project. v2 keeps every building, home and road from v1 and only
reallocates the outer ring's former green buffer into encircling ponds and a
continuous farming belt. Run with the bundled Python (Pillow required).
"""

from __future__ import annotations

import json
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Design" / "TownPlan"
OUT.mkdir(parents=True, exist_ok=True)

W, H, SS = 2400, 1600, 2

# Palette — warm sketchbook colours.
BG = "#F5EFE3"
PANEL = "#FFFCF5"
PANEL_LINE = "#E3D7BF"
INK = "#3D2C22"
MUTED = "#7A6555"
RULE = "#DDCFB7"

GREEN_FILL = "#DDEACD"
GREEN_LINE = "#A8C096"
GREEN_MARK = "#B7D0A6"
TREE_TRUNK = "#C4B08E"

WHEAT_FILL = "#F1E1A4"
FARM_FILL = "#DCE7AA"
FARM_LINE = "#8DA052"
FARM_ROW = "#9AB262"

ROAD_FILL = "#F3E4C6"
ROAD_LINE = "#BFA77C"
ROAD_TEXT = "#8B744F"
PLAZA_FILL = "#F1D38C"
PLAZA_LINE = "#B58A3F"

HOME_A_FILL = "#FFE391"
HOME_A_LINE = "#AC7428"
HOME_B_FILL = "#F8C1A5"
HOME_B_LINE = "#A85744"

SHOP_FILL = "#FFC64F"
SHOP_LINE = "#754016"

POLICE_FILL = "#C9D9F1"
POLICE_LINE = "#456188"

WATER_FILL = "#8AD3EC"
WATER_LINE = "#2F82A7"

DECOR_FILL = "#E7DBEA"
DECOR_LINE = "#8B6F97"


def C(value: str) -> tuple[int, int, int]:
    return tuple(int(value[i : i + 2], 16) for i in (1, 3, 5))


FONT_REGULAR = r"C:\Windows\Fonts\msyh.ttc"
FONT_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"
_fonts: dict[tuple[int, bool], ImageFont.FreeTypeFont] = {}


def fnt(size: float, bold: bool = False) -> ImageFont.FreeTypeFont:
    key = (round(size * SS), bold)
    if key not in _fonts:
        _fonts[key] = ImageFont.truetype(FONT_BOLD if bold else FONT_REGULAR, key[0])
    return _fonts[key]


img = Image.new("RGB", (W * SS, H * SS), BG)
dr = ImageDraw.Draw(img)


def sc(v: float) -> int:
    return int(round(v * SS))


def text(x, y, value, size=24, fill=INK, bold=False, anchor="la"):
    dr.text((sc(x), sc(y)), value, font=fnt(size, bold), fill=C(fill) if isinstance(fill, str) else fill, anchor=anchor)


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


# ---------------------------------------------------------------------------
# Layout data (axial coordinates; north is up, r decreases northward).
# ---------------------------------------------------------------------------
ROAD1 = ["0,-1", "1,-1", "-1,0", "1,0", "-1,1", "0,1"]
ROAD_EXTRA = ["2,-2", "2,-1", "-2,2", "-3,1", "-3,2", "2,0", "0,2", "0,-2", "-3,0"]
POLICE = "1,-2"
# v2: keep the west pond, turn the other southern/eastern green cells into ponds.
WATER = ["4,0", "3,1", "2,2", "1,3", "-1,4", "-2,4", "-4,4", "-4,3", "-4,2", "-4,1", "-4,0"]
# v2: one continuous farming crescent on the north / north-east outer arc.
# The retained windmill cell (0,-4) sits inside it as the farm landmark.
FARM = ["-3,-1", "-2,-2", "-1,-3", "1,-4", "2,-4", "3,-4", "4,-4", "4,-3", "4,-2"]
FARM_AS_WHEAT = {"1,-4", "3,-4", "4,-4", "4,-2", "-1,-3"}
DECOR = {
    "0,-4": (7, "风车"),
    "4,-1": (4, "铁匠铺"),
    "0,4": (1, "集市棚"),
    "-3,4": (8, "水井"),
}
HOMES = [
    # id, q, r, model type (A = model 5 HomeA, B = model 6 HomeB)
    ("H01", 0, -3, "B"),
    ("H02", 1, -3, "A"),
    ("H03", 2, -3, "A"),
    ("H04", 3, -3, "B"),
    ("H05", -1, -2, "A"),
    ("H06", 3, -2, "B"),
    ("H07", -2, -1, "A"),
    ("H08", -1, -1, "A"),
    ("H09", 3, -1, "B"),
    ("H10", -2, 0, "A"),
    ("H11", 3, 0, "A"),
    ("H12", -2, 1, "B"),
    ("H13", 1, 1, "A"),
    ("H14", 2, 1, "B"),
    ("H15", -1, 2, "A"),
    ("H16", 1, 2, "B"),
    ("H17", -3, 3, "A"),
    ("H18", -2, 3, "B"),
    ("H19", -1, 3, "B"),
    ("H20", 0, 3, "B"),
]


def key(q: int, r: int) -> str:
    return f"{q},{r}"


home_by_key = {key(q, r): (hid, typ) for hid, q, r, typ in HOMES}
road1_set = set(ROAD1)
road_extra_set = set(ROAD_EXTRA)
road_set = road1_set | road_extra_set

cells = []
for r in range(-4, 5):
    for q in range(max(-4, -r - 4), min(4, -r + 4) + 1):
        ring = max(abs(q), abs(r), abs(q + r))
        cells.append({"q": q, "r": r, "ring": ring})

assert len(cells) == 61
assert len(HOMES) == 20
assert sum(1 for h in HOMES if h[3] == "A") == 10
assert len(road_set) == 15
assert set(DECOR).isdisjoint(set(road_set) | set(WATER) | set(FARM) | set(home_by_key))


# ---------------------------------------------------------------------------
# Map
# ---------------------------------------------------------------------------
MAP_CX, MAP_CY = 850, 875
S = 0.77
HEX_R = 115.47005383792516 * S
ROW = 173.205080757 * S


def center(q: int, r: int) -> tuple[float, float]:
    return (MAP_CX + (200 * q + 100 * r) * S, MAP_CY + ROW * r)


def hex_points(cx: float, cy: float, radius: float):
    return [
        (cx + radius * math.cos(math.radians(-90 + 60 * k)), cy + radius * math.sin(math.radians(-90 + 60 * k)))
        for k in range(6)
    ]


def cell_color(k: str, cell: dict) -> tuple[str, str, str]:
    if k in road1_set:
        return PLAZA_FILL, PLAZA_LINE, "#806737"
    if k in road_extra_set:
        return ROAD_FILL, ROAD_LINE, ROAD_TEXT
    if k in home_by_key:
        typ = home_by_key[k][1]
        return (HOME_A_FILL, HOME_A_LINE, HOME_A_LINE) if typ == "A" else (HOME_B_FILL, HOME_B_LINE, HOME_B_LINE)
    if k == POLICE:
        return POLICE_FILL, POLICE_LINE, POLICE_LINE
    if k in WATER:
        return WATER_FILL, WATER_LINE, WATER_LINE
    if k in FARM:
        return (WHEAT_FILL if k in FARM_AS_WHEAT else FARM_FILL), FARM_LINE, FARM_LINE
    if k in DECOR:
        return DECOR_FILL, DECOR_LINE, DECOR_LINE
    if cell["ring"] == 4:
        return GREEN_FILL, GREEN_LINE, GREEN_LINE
    return "#F5E4C2", "#D1B278", "#8B744F"  # only the centre remains


# Soft offset paper shadow for the whole island.
for cell in cells:
    cx, cy = center(cell["q"], cell["r"])
    polygon(hex_points(cx, cy + 6.0, HEX_R - 1.3), "#E5D9C2")


def draw_tree(cx: float, cy: float, s: float, canopy: str, trunk: str):
    # A tiny toy-tree marker; purely a hint that the green cells are landscape.
    dr.rectangle([sc(cx - 1.8 * s), sc(cy + 1 * s), sc(cx + 1.8 * s), sc(cy + 9 * s)], fill=C(trunk))
    ellipse(cx - 7.8 * s, cy - 6.5 * s, 15.6 * s, 14 * s, canopy)
    ellipse(cx - 5.3 * s, cy - 10 * s, 10.6 * s, 12 * s, canopy)


rng = random.Random(1225)
for cell in cells:
    q, r = cell["q"], cell["r"]
    k = key(q, r)
    cx, cy = center(q, r)
    fill, stroke, stroke_text = cell_color(k, cell)
    radius = HEX_R - 2.0
    polygon(hex_points(cx, cy, radius), fill)
    width = 1.6 if cell["ring"] == 4 else 2.4
    if k == "0,0":
        width = 5.0
        radius = HEX_R + 2.5
        polygon(hex_points(cx, cy, radius), SHOP_FILL, SHOP_LINE, width)
    else:
        polygon(hex_points(cx, cy, radius), fill, stroke, width)

    if k in road1_set:
        text(cx, cy, "广场", 18, stroke_text, bold=True, anchor="mm")
    elif k in road_extra_set:
        text(cx, cy, "路", 23, stroke_text, bold=True, anchor="mm")
    elif k in home_by_key:
        hid, typ = home_by_key[k]
        line_color = stroke_text
        icon_fill = "#FFFAEC"
        if typ == "A":
            # Lower, wider cottage.
            polygon([(cx - 20, cy - 32), (cx, cy - 49), (cx + 20, cy - 32)], line_color)
            rrect(cx - 14, cy - 33, 28, 21, 2, icon_fill, line_color, 2.0)
            # little door
            rrect(cx - 3, cy - 22, 6, 10, 1.2, line_color)
        else:
            # Taller two-storey townhouse.
            polygon([(cx - 20, cy - 36), (cx, cy - 54), (cx + 20, cy - 36)], line_color)
            rrect(cx - 14, cy - 37, 28, 26, 2, icon_fill, line_color, 2.0)
            rrect(cx - 3.5, cy - 13, 7, 11, 1.2, line_color)
            rrect(cx - 8, cy - 29, 5, 6, 1, line_color)
            rrect(cx + 3, cy - 29, 5, 6, 1, line_color)
        text(cx, cy + 16, hid, 25, INK, bold=True, anchor="mm")
        text(cx, cy + 42, typ + "型", 17, stroke_text, bold=True, anchor="mm")
    elif k == POLICE:
        # A small shield-star marker above the label.
        star = []
        for i in range(10):
            rr = 16 if i % 2 == 0 else 7
            a = math.radians(-90 + i * 36)
            star.append((cx + rr * math.cos(a), cy - 39 + rr * math.sin(a)))
        polygon(star, stroke_text)
        text(cx, cy + 7, "3号 · 警局", 25, INK, bold=True, anchor="mm")
        text(cx, cy + 35, "或骑士团（二选一）", 15.5, stroke_text, bold=True, anchor="mm")
    elif k in FARM:
        # Cultivated rows: short, soft dashes inside the planted plot.
        for dy, half in ((-27, 37), (-9, 48), (9, 48), (27, 37)):
            for start in range(-half, half, 15):
                end = min(start + 9, half)
                line([(cx + start, cy + dy), (cx + end, cy + dy)], FARM_ROW, 2.4)
    elif k in WATER:
        for dy in (-23, -8):
            pts = []
            for i in range(-12, 13):
                x = cx + i * 2.3
                y = cy + dy + 3.0 * math.sin(i * 0.9)
                pts.append((x, y))
            line(pts, "#236F8D", 2.1)
        text(cx, cy + 25, "池塘", 20, "#1F617B", bold=True, anchor="mm")
    elif k in DECOR:
        number, label = DECOR[k]
        text(cx, cy - 17, f"{number} · {label}", 24, INK, bold=True, anchor="mm")
        text(cx, cy + 15, "装饰 · 无功能", 16, stroke_text, bold=True, anchor="mm")
        # A quiet dashed rim makes these visibly different from functional plots.
        pts = hex_points(cx, cy, radius - 5)
        for idx in range(6):
            a, b = pts[idx], pts[(idx + 1) % 6]
            segs = 5
            for j in range(0, segs, 2):
                p1 = (a[0] + (b[0] - a[0]) * j / segs, a[1] + (b[1] - a[1]) * j / segs)
                p2 = (a[0] + (b[0] - a[0]) * (j + 1) / segs, a[1] + (b[1] - a[1]) * (j + 1) / segs)
                line([p1, p2], DECOR_LINE, 2.0)
    elif cell["ring"] == 4:  # green landscape reserve
        # Tiny, low-contrast landscape markers: not committed placements.
        n_trees = rng.choice([1, 2, 2, 3])
        angles = rng.sample([-2.3, -1.7, -1.2, -0.6, 0.2, 1.0, 1.8, 2.5], n_trees)
        for a in angles:
            rr = rng.uniform(25, 43)
            tx, ty = cx + math.cos(a) * rr, cy + math.sin(a) * rr * 0.82
            draw_tree(tx, ty, rng.uniform(0.72, 0.95), GREEN_MARK, TREE_TRUNK)

# Centre shop is drawn last so it clearly dominates.
cx0, cy0 = center(0, 0)
text(cx0, cy0 - 19, "2号 · 唯一商店", 25, INK, bold=True, anchor="mm")
text(cx0, cy0 + 17, "放大到 ≈1.4×", 19, "#6E3A12", bold=True, anchor="mm")


# Compass (north is up in this draft).
comp_x, comp_y = 1437, 340
ellipse(comp_x - 39, comp_y - 39, 78, 78, PANEL, RULE, 2.0)
polygon([(comp_x, comp_y - 29), (comp_x - 12, comp_y + 3), (comp_x, comp_y - 3)], INK)
polygon([(comp_x, comp_y - 29), (comp_x + 12, comp_y + 3), (comp_x, comp_y - 3)], "#B69A73")
line([(comp_x, comp_y - 3), (comp_x, comp_y + 21)], INK, 2.4)
text(comp_x, comp_y + 52, "北", 21, MUTED, bold=True, anchor="mm")


# ---------------------------------------------------------------------------
# Header and footer
# ---------------------------------------------------------------------------
text(70, 54, "AI TOWN  /  RESIDENTIAL LAYOUT DRAFT 02", 24, "#A48151", bold=True)
text(66, 93, "AI 小镇 · 居住区布局草稿 v2", 58, INK, bold=True)
text(71, 172, "围城池塘 11 格 ｜ 连续农田带 9 格 + 风车 ｜ 仅规划讨论，没有修改 UE", 27, MUTED)

text(
    72, 1521,
    "v2：H01–H20、道路、3号与四处装饰的位置/类型全部沿用 v1；只重新分配原外圈17格绿化。",
    21, MUTED,
)
text(72, 1552, "原西侧3格水景保留，另8格绿化改为池塘；原风车纳入北侧连续农田带。未修改 UE。", 21, MUTED)


# ---------------------------------------------------------------------------
# Right: legend + verification summary
# ---------------------------------------------------------------------------
PX, PY, PW, PH = 1650, 60, 690, 1485
rrect(PX, PY, PW, PH, 32, PANEL, PANEL_LINE, 2.2)
pad = PX + 44
right = PX + PW - 44
text(pad, PY + 34, "图例 · 数量校验", 36, INK, bold=True)
text(right, PY + 50, "DRAFT v2", 22, "#A48151", bold=True, anchor="ra")
line([(pad, PY + 94), (right, PY + 94)], RULE, 2.0)

# Shop
y = PY + 118
rrect(pad, y, 52, 52, 11, SHOP_FILL, SHOP_LINE, 2.6)
text(pad + 26, y + 25, "2", 31, INK, bold=True, anchor="mm")
text(pad + 72, y - 4, "唯一商店 · 模型2", 30, INK, bold=True)
text(pad + 72, y + 38, "正中心，放大到约 1.4–1.5×", 22, MUTED)
text(pad + 72, y + 69, "周围 6 格全部留作商店广场通道", 22, MUTED)

# Homes
y = PY + 250
rrect(pad, y + 2, 48, 48, 10, HOME_A_FILL, HOME_A_LINE, 2.4)
rrect(pad + 14, y + 25, 20, 15, 2, "#FFFAEC", HOME_A_LINE, 1.8)
text(pad + 72, y, "A 型住宅 · 模型5 × 10户", 27, INK, bold=True)
rrect(pad, y + 58, 48, 48, 10, HOME_B_FILL, HOME_B_LINE, 2.4)
rrect(pad + 14, y + 77, 20, 18, 2, "#FFFAEC", HOME_B_LINE, 1.8)
text(pad + 72, y + 56, "B 型住宅 · 模型6 × 10户", 27, INK, bold=True)
text(pad, y + 122, "H01–H20 随机混排 A/B 各 10 户。", 21, MUTED)
text(pad, y + 151, "编号只是讨论地址，不代表 NPC 身份。", 21, MUTED)

# Police / knight order
y = PY + 456
rrect(pad, y, 48, 48, 10, POLICE_FILL, POLICE_LINE, 2.4)
text(pad + 24, y + 23, "3", 28, INK, bold=True, anchor="mm")
text(pad + 72, y - 2, "警局 / 骑士团 · 二选一", 27, INK, bold=True)
text(pad + 72, y + 35, "放在商店北侧，沿用3号模型；名称待定。", 21, MUTED)

# Roads
y = PY + 555
rrect(pad, y, 48, 48, 10, ROAD_FILL, ROAD_LINE, 2.4)
rrect(pad + 8, y + 8, 32, 32, 6, PLAZA_FILL, PLAZA_LINE, 1.8)
text(pad + 24, y + 23, "路", 23, INK, bold=True, anchor="mm")
text(pad + 72, y - 2, "道路 / 广场路 · 共15格", 27, INK, bold=True)
text(pad + 72, y + 35, "中心6格广场路 + 9格巷道。", 21, MUTED)
text(pad + 72, y + 63, "全部连通；20户都至少临1格通道。", 21, MUTED)

# Water
y = PY + 660
rrect(pad, y, 48, 48, 10, WATER_FILL, WATER_LINE, 2.4)
line([(pad + 8, y + 25), (pad + 16, y + 20), (pad + 24, y + 25), (pad + 32, y + 20), (pad + 40, y + 25)], WATER_LINE, 2.2)
text(pad + 72, y - 2, "环城池塘带 · 11格", 27, INK, bold=True)
text(pad + 72, y + 35, "原西侧3格保留，另8格由绿化改池塘。", 21, MUTED)
text(pad + 72, y + 67, "东南 → 南 → 西南 → 西；被1号、8号装饰小岛分为3段。", 20, MUTED)

# Decor
y = PY + 775
rrect(pad, y, 48, 48, 10, DECOR_FILL, DECOR_LINE, 2.4)
text(pad + 72, y - 2, "装饰建筑 · 4栋（均无功能）", 27, INK, bold=True)
text(pad + 72, y + 36, "可随机换位、删除，不占住宅/道路格。", 21, MUTED)

decor_lines = [
    (pad, y + 80, "1  集市棚 · 外圈东南"),
    (pad + 295, y + 80, "4  铁匠铺 · 外圈东"),
    (pad, y + 112, "7  风车 · 外圈北缘"),
    (pad + 295, y + 112, "8  水井 · 外圈西南"),
]
for xx, yy, label in decor_lines:
    ellipse(xx + 2, yy + 9, 9, 9, DECOR_LINE)
    text(xx + 19, yy, label, 21, INK)

# Farmland
y = PY + 984
rrect(pad, y, 48, 48, 10, FARM_FILL, FARM_LINE, 2.4)
for dy, half in ((-11, 13), (0, 18), (11, 13)):
    for start in range(-half, half, 7):
        line([(pad + 24 + start, y + 24 + dy), (pad + 24 + min(start + 4, half), y + 24 + dy)], FARM_ROW, 2.0)
text(pad + 72, y - 2, "种植区 · 连续农业带", 27, INK, bold=True)
text(pad + 72, y + 35, "9格耕地 + 7号风车 = 10格连续田带（北→东北）。", 21, MUTED)
text(pad + 72, y + 64, "与11格水景规模相近；风车是田带地标、仍然无功能。", 21, MUTED)

# Verification card
y = PY + 1110
card_h = 300
rrect(pad, y, PW - 88, card_h, 24, "#F6EDDD", "#E5D5BB", 1.8)
text(pad + 28, y + 20, "草稿自检", 26, INK, bold=True)
text(right - 28, y + 24, "61 格全部有归属", 21, MUTED, anchor="ra")
line([(pad + 28, y + 61), (right - 28, y + 61)], "#E1D1B8", 1.6)
rows = [
    ("总数", ["61格 = 商店1 + 住宅20 + 警/骑1", "+ 道路15 + 水景11 + 耕地9 + 装饰4"]),
    ("住宅", ["北4 · 东6 · 南5 · 西5 ｜ A型10 / B型10"]),
    ("可达", ["15/15 路连通 ｜ 20/20 户至少临1路"]),
    ("景观", ["池塘11格 ≈ 农业带10格（9耕地 + 风车）"]),
    ("约定", ["#3二选一；其他4栋装饰的位置/造型沿用 v1"]),
]
yy = y + 80
for tag, values in rows:
    rrect(pad + 28, yy + 1, 58, 30, 8, "#EADBC2", None)
    text(pad + 57, yy + 15, tag, 18, "#725A3F", bold=True, anchor="mm")
    for i, value in enumerate(values):
        text(pad + 98, yy + i * 30, value, 20, INK)
    yy += 32 + (len(values) - 1) * 28


# Small print at the end of the panel.
text(pad, PY + 1430, "想调整：直接报 H 编号、位置或“颜色+方向”。", 19, MUTED)


# Downsample for clean anti-aliasing.
final = img.resize((W, H), Image.Resampling.LANCZOS)
png_path = OUT / "TownLayout_ResidentialDraft_v2.png"
final.save(png_path, optimize=True)

# Also keep a vector-ish SVG hand-off of the same geometry? PNG is the review
# artifact; JSON below is the machine-readable version used to update UE later.
layout_data = {
    "draft": "residential-layout-v2",
    "modified_ue": False,
    "board": {"radius": 4, "cells": 61, "axes": "axial q,r; north up (r decreases north)"},
    "shop": {"model": "building_tavern_red", "original_list_number": 2, "at": [0, 0], "scale_note": "1.4-1.5x preview only"},
    "police": {"key": POLICE, "model": "building_church_red", "original_list_number": 3, "role_options": ["police", "knight_order"]},
    "roads": ROAD1 + ROAD_EXTRA,
    "plaza_apron": ROAD1,
    "homes": [
        {"id": hid, "q": q, "r": r, "kind": typ, "source_model": "building_home_A_red" if typ == "A" else "building_home_B_red", "list_number": 5 if typ == "A" else 6}
        for hid, q, r, typ in HOMES
    ],
    "water": WATER,
    "farmland": {
        "crop_keys": FARM,
        "crop_cell_count": len(FARM),
        "wheat_plot_keys": sorted(FARM_AS_WHEAT),
        "farm_landmark": {"key": "0,-4", "list_number": 7, "model": "building_windmill_red", "functional": False},
        "continuous_zone_cells": len(FARM) + 1,
        "note": "North-to-north-east belt: 9 crop cells plus the retained windmill cell, continuous around the windmill landmark."
    },
    "decorations": [
        {"key": k, "list_number": v[0], "model_role": v[1], "functional": False} for k, v in DECOR.items()
    ],
    "previous_v1_green_cells_reassigned": sorted((set(FARM) | set(WATER)) - {"-4,0", "-4,1", "-4,2"}),
    "landscape_reserve": [
        key(c["q"], c["r"]) for c in cells
        if key(c["q"], c["r"]) not in (road_set | set(home_by_key) | {POLICE} | set(WATER) | set(FARM) | set(DECOR) | {"0,0"})
    ],
}
(OUT / "TownLayout_ResidentialDraft_v2.json").write_text(json.dumps(layout_data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

print(png_path)
print("cells", len(cells), "homes", len(HOMES), "roads", len(road_set), "water", len(WATER), "farm", len(FARM), "decor", len(DECOR), "reserve", len(layout_data["landscape_reserve"]))
