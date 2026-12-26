# -*- coding: utf-8 -*-
"""P12 original grass / ground-cover asset pack - frozen contract + shared data.

Only files below Art/Created/Production/Grass and Tools/BlenderArt/Grass are written.
All geometry is generated procedurally from the recipes in grass_build.py (no imported
meshes, no video frames, no third-party models/textures).
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(REPO, "Art", "Created", "Production", "Grass")
CLEAN = os.path.join(OUT, "Previews_Clean")
BLEND_NAME = "Grass_Atlas.blend"
QA_NAME = "Grass_QA.json"
MANIFEST_NAME = "manifest.md"

# ---------------------------------------------------------------------------
# Frozen asset contract (names, material slots, triangle budgets, target height)
# ---------------------------------------------------------------------------
ASSETS = [
    dict(id="SM_Grass_Short_A", species="Short grass", cn="晨露短丛", slots=["Grass_Blade"], budget=[80, 180], h_target=0.250, batch=1),
    dict(id="SM_Grass_Short_B", species="Short grass", cn="星芒矮丛", slots=["Grass_Blade"], budget=[80, 180], h_target=0.215, batch=1),
    dict(id="SM_Grass_Short_C", species="Short grass", cn="风斜短丛", slots=["Grass_Blade"], budget=[80, 180], h_target=0.300, batch=1),
    dict(id="SM_Grass_Lush_A", species="Lush grass", cn="阳光草甸", slots=["Grass_Blade"], budget=[180, 420], h_target=0.360, batch=1),
    dict(id="SM_Grass_Lush_B", species="Lush grass", cn="林荫丰丛", slots=["Grass_Blade"], budget=[180, 420], h_target=0.455, batch=1),
    dict(id="SM_Grass_Dry_A", species="Dry grass", cn="暖金稻草丛", slots=["Grass_Blade"], budget=[100, 300], h_target=0.315, batch=1),
    dict(id="SM_Grass_Dry_B", species="Dry grass", cn="长芒野燕麦", slots=["Grass_Blade"], budget=[100, 300], h_target=0.435, batch=1),
    dict(id="SM_Flower_White_A", species="Wildflower", cn="星白雏菊", slots=["Flower_Petal", "Flower_Heart", "Flower_Foliage"], budget=[60, 180], h_target=0.265, batch=2),
    dict(id="SM_Flower_Pink_A", species="Wildflower", cn="桃粉野花", slots=["Flower_Petal", "Flower_Heart", "Flower_Foliage"], budget=[60, 180], h_target=0.278, batch=2),
    dict(id="SM_Flower_Yellow_A", species="Wildflower", cn="暖黄毛茛", slots=["Flower_Petal", "Flower_Heart", "Flower_Foliage"], budget=[60, 180], h_target=0.208, batch=2),
    dict(id="SM_Reed_A", species="Reed / cattail", cn="香蒲·烛穗", slots=["Reed_Foliage", "Reed_Spike"], budget=[100, 300], h_target=0.780, batch=2),
    dict(id="SM_Reed_B", species="Reed / cattail", cn="芦苇·垂穗", slots=["Reed_Foliage", "Reed_Spike"], budget=[100, 300], h_target=0.820, batch=2),
]
ASSET_BY_ID = {a["id"]: a for a in ASSETS}

# Neutral gray placeholder materials (linear RGB). Final colour is NOT baked; UE drives it.
# All are double sided (use_backface_culling=False -> glTF doubleSided=true).
SRC_MATERIALS = {
    "Grass_Blade":    dict(gray=0.50, roughness=0.62),
    "Reed_Foliage":   dict(gray=0.46, roughness=0.58),
    "Reed_Spike":     dict(gray=0.38, roughness=0.70),
    "Flower_Petal":   dict(gray=0.72, roughness=0.52),
    "Flower_Heart":   dict(gray=0.34, roughness=0.60),
    "Flower_Foliage": dict(gray=0.42, roughness=0.58),
}

# ---------------------------------------------------------------------------
# Channel contract
# ---------------------------------------------------------------------------
CHANNELS = {
    "uv0": "u = local root->tip parameter 0..1 (per blade/leaf/stem/petal); v = wind weight",
    "uv0_v": "Grass blades + reed leaves: pow(u, p), p in [1.35,1.6]. Grass/reed stalks: W_TOP*pow(u,p) (W_TOP=1.0 grass, 0.93 reed). Flower stems/leaves: 0.90*pow(u,p). Petals: w_attach+(1-w_attach)*pow(u,1.4) with w_attach=0.90; flower heart = 0.90. Reed spike = 0.93+0.07*smooth(t) along spike.",
    "color0": "LINEAR FLOAT RGBA per corner: R = global normalised height (z-zmin)/(zmax-zmin); G = wind weight == UV0.v; B = per-element random 0.05..0.95 constant across one blade/leaf/stem/petal/grain/heart; A = 1.0",
    "axes": "Blender: metres, +Z up, origin at ground root-crown centre, zmin=0, identity transform. GLB: glTF +Y up (Blender Z -> glTF Y), identity node. FBX: Y-up, identity node.",
    "double_sided": "All materials use_backface_culling=False -> GLB doubleSided=true. Thin folded open ribbons, no alpha, no textures.",
}

# ---------------------------------------------------------------------------
# Preview palettes (sRGB hex stops, root -> tip). Used ONLY by grass_render.py to
# visualise the attribute-driven gradient; never written into exported raw assets.
# ---------------------------------------------------------------------------
PALETTES = {
    "meadow": dict(
        main=[(0.00, "#123A23"), (0.26, "#1D5A2D"), (0.55, "#3F8F36"), (0.82, "#8ABD44"), (1.00, "#DCD868")],
        alt=[(0.00, "#194526"), (0.28, "#2E6E2F"), (0.58, "#69A83B"), (0.84, "#B5CC53"), (1.00, "#F0DE7E")],
    ),
    "forest": dict(
        main=[(0.00, "#072120"), (0.28, "#0D3832"), (0.58, "#19584A"), (0.83, "#2F8267"), (1.00, "#6DBB8C")],
        alt=[(0.00, "#0A2421"), (0.30, "#10403A"), (0.60, "#1F6058"), (0.85, "#3A897E"), (1.00, "#8DCBB8")],
    ),
    "dry": dict(
        main=[(0.00, "#5E3718"), (0.26, "#986226"), (0.54, "#D09C48"), (0.81, "#F2CE6B"), (1.00, "#FFF0B8")],
        alt=[(0.00, "#70411D"), (0.29, "#AD712C"), (0.57, "#DDA349"), (0.82, "#F7C864"), (1.00, "#FFF3BD")],
    ),
    "reed_foliage": dict(
        main=[(0.00, "#1C3B29"), (0.30, "#315E31"), (0.60, "#5A893C"), (0.85, "#97A84C"), (1.00, "#D9C97A")],
        alt=[(0.00, "#18382B"), (0.32, "#2B5A38"), (0.62, "#4D7F43"), (0.86, "#8FA653"), (1.00, "#D2C885")],
    ),
    "reed_spike": dict(
        main=[(0.00, "#482212"), (0.35, "#6F3A1D"), (0.70, "#96572B"), (1.00, "#C98F50")],
        alt=[(0.00, "#542816"), (0.40, "#824420"), (0.75, "#AB6C33"), (1.00, "#D9A15F")],
    ),
    "petal_white": dict(
        main=[(0.00, "#F5D9A6"), (0.32, "#FFEAC9"), (0.70, "#FFF7E9"), (1.00, "#FFFFFF")],
        alt=[(0.00, "#F3D6C0"), (0.36, "#FFE4D5"), (0.74, "#FFF5EE"), (1.00, "#FFFFFF")],
    ),
    "petal_pink": dict(
        main=[(0.00, "#FFF0E0"), (0.28, "#FFD2D0"), (0.64, "#F692AC"), (1.00, "#E65783")],
        alt=[(0.00, "#FFF0E8"), (0.28, "#FFD7C6"), (0.64, "#F89AA0"), (1.00, "#DF6172")],
    ),
    "petal_yellow": dict(
        main=[(0.00, "#CE7810"), (0.30, "#FFB11B"), (0.68, "#FFDA40"), (1.00, "#FFF08E")],
        alt=[(0.00, "#D88412"), (0.34, "#FFC12A"), (0.72, "#FFE055"), (1.00, "#FFF5AC")],
    ),
    "heart": dict(
        main=[(0.00, "#8A4A0E"), (0.35, "#D87B12"), (0.75, "#FFB326"), (1.00, "#FFE169")],
        alt=[(0.00, "#7A4B13"), (0.40, "#CA871C"), (0.80, "#F5BA2D"), (1.00, "#FFE68D")],
    ),
}
