# -*- coding: utf-8 -*-
"""Build AI Town / Fishing raw art assets with Blender (headless).

Run:
    "<blender.exe>" -b --factory-startup --python build_fishing_art.py

Outputs into Art/Created/Production/Fishing:
    FishingAssets.blend  (posed presentation scene, originals in named collections)
    Fish_Normal_Unripe.glb, Fish_Normal_Ripe.glb
    Prop_FishingRod.glb, Prop_FishingRod_Core.glb, Prop_Bobber.glb
    qa/mesh_audit.json    (measured geometry, materials, hashes, gates)
"""
from __future__ import annotations

import sys
import os
import math
import json
import time
import hashlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import fishing_spec as spec
from fishing_meshlib import (
    TAU, Shell, v_add, v_sub, v_mul, v_dot, v_cross, v_len, v_norm,
    revolve, ellipsoid, torus, pillow_fin, tube_along_path, catmull_rom,
)

import bpy
import bmesh
from mathutils import Vector

LOG = []


def log(msg):
    line = f"[fishing] {msg}"
    print(line, flush=True)
    LOG.append(line)


# ===========================================================================
# 1. Palette / materials
# ===========================================================================
def srgb_hex_to_linear(h):
    h = h.lstrip("#")
    vals = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple((v / 12.92) if v <= 0.04045 else (((v + 0.055) / 1.055) ** 2.4) for v in vals)


def all_material_specs():
    out = {}
    for state, table in spec.FISH_MATERIALS.items():
        for slot, data in table.items():
            out[f"M_Fish_{slot}_{state}"] = data
    for table in (spec.ROD_MATERIALS, spec.BOBBER_MATERIALS):
        for name, data in table.items():
            if name in out and out[name] != data:
                raise ValueError(f"conflicting material spec for {name}")
            out[name] = data
    return out


def make_materials():
    mats = {}
    for name, (hexcol, rough, metal, emission) in all_material_specs().items():
        mat = bpy.data.materials.new(name=name)
        mat.use_nodes = True
        bsdf = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf is None:
            raise RuntimeError(f"no Principled BSDF in material {name}")
        lin = srgb_hex_to_linear(hexcol)
        rgba = (lin[0], lin[1], lin[2], 1.0)
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Metallic"].default_value = metal
        bsdf.inputs["Roughness"].default_value = rough
        bsdf.inputs["Alpha"].default_value = 1.0
        if "IOR" in bsdf.inputs:
            bsdf.inputs["IOR"].default_value = 1.45
        if "Coat Weight" in bsdf.inputs and name.startswith("M_Fish_Eye"):
            bsdf.inputs["Coat Weight"].default_value = 0.35
            bsdf.inputs["Coat Roughness"].default_value = 0.08
        if emission is not None:
            ehex, est = emission
            elin = srgb_hex_to_linear(ehex)
            if "Emission Color" in bsdf.inputs:
                bsdf.inputs["Emission Color"].default_value = (elin[0], elin[1], elin[2], 1.0)
                bsdf.inputs["Emission Strength"].default_value = est
        # Opaque, single-sided (closed outward meshes).
        mat.diffuse_color = rgba
        mat.roughness = rough
        mat.metallic = metal
        mat.use_backface_culling = True
        if hasattr(mat, "surface_render_method"):
            mat.surface_render_method = "DITHERED"
        mat["palette_srgb"] = hexcol
        mats[name] = mat
    return mats


# ===========================================================================
# 2. FISH - original toy-figurine "ordinary fish"
#    +X = nose, +Z = dorsal side, Y = lateral. All lengths in source metres.
# ===========================================================================
# (x, half_width_Y, half_height_Z, vertical_centre_Z). Nose -> tail peduncle.
BODY_STATIONS = [
    (0.2110, 0.0060, 0.0070, -0.0040),
    (0.2040, 0.0250, 0.0290, -0.0030),
    (0.1850, 0.0470, 0.0540, 0.0010),
    (0.1530, 0.0650, 0.0740, 0.0040),
    (0.1130, 0.0755, 0.0850, 0.0050),
    (0.0650, 0.0790, 0.0880, 0.0030),
    (0.0150, 0.0760, 0.0850, 0.0000),
    (-0.0350, 0.0655, 0.0735, 0.0010),
    (-0.0820, 0.0490, 0.0540, 0.0030),
    (-0.1200, 0.0335, 0.0365, 0.0040),
    (-0.1480, 0.0240, 0.0265, 0.0030),
    (-0.1660, 0.0195, 0.0220, 0.0015),
]
BODY_SEGS = 16
NOSE_CENTER = (0.2148, 0.0, -0.0040)
TAIL_CAP_CENTER = (-0.1732, 0.0, 0.0015)

# Tail fin silhouette in world XZ before pillow inflation. Root is buried in peduncle.
TAIL_OUTLINE_XZ = [
    (-0.1400, 0.0145), (-0.1550, 0.0360), (-0.1700, 0.0590), (-0.1870, 0.0820),
    (-0.2020, 0.0980), (-0.2170, 0.1050), (-0.2250, 0.0990), (-0.2258, 0.0880),
    (-0.2190, 0.0680), (-0.2100, 0.0470), (-0.2010, 0.0270), (-0.1925, 0.0100),
    (-0.1905, 0.0000), (-0.1925, -0.0100), (-0.2010, -0.0270), (-0.2100, -0.0470),
    (-0.2190, -0.0680), (-0.2258, -0.0880), (-0.2250, -0.0990), (-0.2170, -0.1050),
    (-0.2020, -0.0980), (-0.1870, -0.0820), (-0.1700, -0.0590), (-0.1550, -0.0360),
    (-0.1400, -0.0145), (-0.1330, 0.0000),
]
TAIL_PIVOT_XZ = (-0.1780, 0.0)
TAIL_HALF_THICKNESS = 0.0115

# Dorsal sail silhouette in world XZ. Root points are deliberately buried below back.
DORSAL_OUTLINE_XZ = [
    (0.0770, 0.0700), (0.0720, 0.0920), (0.0640, 0.1100), (0.0520, 0.1260),
    (0.0360, 0.1390), (0.0170, 0.1480), (-0.0040, 0.1540), (-0.0250, 0.1530),
    (-0.0470, 0.1440), (-0.0670, 0.1300), (-0.0830, 0.1170), (-0.0920, 0.1080),
    (-0.0900, 0.0970), (-0.0940, 0.0830), (-0.1010, 0.0690), (-0.1100, 0.0560),
    (-0.1160, 0.0460), (-0.1190, 0.0370), (-0.1120, 0.0270), (-0.0850, 0.0300),
    (-0.0500, 0.0450), (-0.0100, 0.0600), (0.0300, 0.0660), (0.0600, 0.0700),
]
DORSAL_PIVOT_XZ = (-0.0120, 0.1020)
DORSAL_HALF_THICKNESS = 0.0105

# Rounded paddle-wing pectoral fin, local (u along fin, v across fin) relative to
# a midpoint that is also the shrink centre. Leaf curves toward the tail.
PECTORAL_OUTLINE_UV = [
    (-0.0640, 0.0000), (-0.0520, 0.0170), (-0.0280, 0.0280), (0.0000, 0.0330),
    (0.0250, 0.0320), (0.0470, 0.0210), (0.0610, 0.0060), (0.0630, -0.0010),
    (0.0560, -0.0120), (0.0380, -0.0240), (0.0100, -0.0300), (-0.0180, -0.0300),
    (-0.0400, -0.0230), (-0.0580, -0.0110),
]
PECTORAL_HALF_THICKNESS = 0.0075

DEFAULT_FIN_RINGS4 = [(0.962, 0.27), (0.885, 0.56), (0.730, 0.83), (0.460, 0.985)]
PECTORAL_RINGS = [(0.952, 0.32), (0.820, 0.73), (0.450, 0.985)]


def _xz_to_local(points, px, pz):
    return [(x - px, z - pz) for x, z in points]


def fish_body_shell(M):
    N = BODY_SEGS
    verts = []
    for x, w, h, zc in BODY_STATIONS:
        for i in range(N):
            th = TAU * i / N
            verts.append((x, w * math.sin(th), zc + h * math.cos(th)))
    nose = len(verts)
    verts.append(NOSE_CENTER)
    tail = len(verts)
    verts.append(TAIL_CAP_CENTER)
    # zone per angular band (16 faces around): back stripe / light flank / cream belly
    zone = ["Body"] * N
    for i in (2, 3, 4, 11, 12, 13):
        zone[i] = "Flank"
    for i in (5, 6, 7, 8, 9, 10):
        zone[i] = "Belly"
    faces, fm = [], []
    nr = len(BODY_STATIONS)
    for j in range(nr - 1):
        for i in range(N):
            ni = (i + 1) % N
            faces.append((j * N + i, j * N + ni, (j + 1) * N + ni, (j + 1) * N + i))
            fm.append(M(zone[i]))
    for i in range(N):
        ni = (i + 1) % N
        faces.append((nose, ni, i)); fm.append(M("Body"))
        faces.append((tail, (nr - 1) * N + i, (nr - 1) * N + ni)); fm.append(M("Body"))
    return Shell("Body_loft", verts, faces, fm, tag="body")


def build_fish_shells(state):
    global M
    def M(slot):
        return f"M_Fish_{slot}_{state}"
    shells = []
    # --- spindle body ------------------------------------------------------
    shells.append(fish_body_shell(M))
    # --- forked, pillowed caudal fin --------------------------------------
    px, pz = TAIL_PIVOT_XZ
    shells.append(pillow_fin(
        "CaudalFin_Forked", (px, 0.0, pz), (1, 0, 0), (0, 0, 1),
        _xz_to_local(TAIL_OUTLINE_XZ, px, pz), TAIL_HALF_THICKNESS,
        DEFAULT_FIN_RINGS4, M("Fin"), M("FinEdge"), edge_bands=1))
    # --- dorsal sail -------------------------------------------------------
    px, pz = DORSAL_PIVOT_XZ
    shells.append(pillow_fin(
        "DorsalFin_Sail", (px, 0.0, pz), (1, 0, 0), (0, 0, 1),
        _xz_to_local(DORSAL_OUTLINE_XZ, px, pz), DORSAL_HALF_THICKNESS,
        DEFAULT_FIN_RINGS4, M("Fin"), M("FinEdge"), edge_bands=1))
    # --- paired pectoral paddle fins --------------------------------------
    for s, side_name in ((+1, "R"), (-1, "L")):
        u_dir = v_norm((-0.66, s * 0.34, -0.66))
        raw_v = (0.0, s * 0.38, 0.925)
        v_dir = v_norm(v_sub(raw_v, v_mul(u_dir, v_dot(raw_v, u_dir))))
        shoulder = (0.082, s * 0.060, -0.010)
        pivot = v_add(shoulder, v_mul(u_dir, 0.045))
        shells.append(pillow_fin(
            f"PectoralFin_{side_name}", pivot, u_dir, v_dir, PECTORAL_OUTLINE_UV,
            PECTORAL_HALF_THICKNESS, PECTORAL_RINGS, M("Fin"), M("FinEdge"), edge_bands=1))
    # --- eyes: cream sclera oval -> glossy ink bead -> two catchlights ------
    for s, side_name in ((+1, "R"), (-1, "L")):
        shells.append(ellipsoid(
            (0.1320, s * 0.0645, 0.0285), (0.0315, 0.0140, 0.0345), 14, 8, M("Belly"),
            name=f"Sclera_{side_name}", tag="eye"))
        shells.append(ellipsoid(
            (0.1345, s * 0.0755, 0.0280), (0.0240, 0.0115, 0.0280), 14, 8, M("Eye"),
            name=f"Pupil_{side_name}", tag="eye"))
        shells.append(ellipsoid(
            (0.1427, s * 0.0869, 0.0388), (0.0062, 0.0038, 0.0068), 8, 5, M("Glint"),
            name=f"GlintMain_{side_name}", tag="eye"))
        shells.append(ellipsoid(
            (0.1310, s * 0.0870, 0.0200), (0.0028, 0.0024, 0.0029), 8, 5, M("Glint"),
            name=f"GlintSmall_{side_name}", tag="eye"))
    # --- puckered rosy mouth (torus around X, squashed vertically) ----------
    lip_center = (0.2135, 0.0, -0.0105)
    lips = torus(lip_center, 0.0125, 0.0048, "X", 16, 8, M("Blush"), name="Lips_pucker")
    sf = 0.76
    lips.verts = [(x, y, lip_center[2] + (z - lip_center[2]) * sf) for x, y, z in lips.verts]
    shells.append(_refinalize(lips))
    # --- soft blush stamps -------------------------------------------------
    for s, side_name in ((+1, "R"), (-1, "L")):
        shells.append(ellipsoid(
            (0.0790, s * 0.0752, -0.0105), (0.0225, 0.0064, 0.0145), 14, 8, M("Blush"),
            name=f"Blush_{side_name}", tag="blush"))
    return shells


def _refinalize(sh):
    """Re-run orientation/validation after a generator-space deformation."""
    return Shell(sh.name, sh.verts, sh.faces, sh.face_mats, tag=sh.tag)


# ===========================================================================
# 3. WOODEN FISHING ROD + original fly reel (all hand-tuned profiles)
#    +X toward tip, grip palm swell centred at origin, +Z up.
# ===========================================================================
ROD_BASE_X = 0.150
ROD_TIP_X = 0.720
ROD_BOW = 0.048
REEL_CX = 0.118
REEL_CZ = -0.0535

GUIDES = [
    # x, major radius, wire radius, hanger length below rod underside
    (0.2860, 0.0090, 0.0020, 0.0065),
    (0.4180, 0.0081, 0.0019, 0.0060),
    (0.5420, 0.0071, 0.0018, 0.0052),
    (0.6460, 0.0062, 0.0017, 0.0044),
    (0.7140, 0.0052, 0.0016, 0.0034),
]


def blank_t(x):
    return max(0.0, min(1.0, (x - ROD_BASE_X) / (ROD_TIP_X - ROD_BASE_X)))


def blank_z(x):
    return ROD_BOW * (blank_t(x) ** 1.90)


def blank_r(x):
    t = blank_t(x)
    return 0.0035 + (0.0129 - 0.0035) * ((1.0 - t) ** 1.22)


def guide_geometry():
    out = []
    for x, rg, rw, gap in GUIDES:
        zc = blank_z(x)
        r = blank_r(x)
        underside = zc - r
        zg = underside - gap - rg - rw  # outer top of torus = underside - gap
        out.append({"x": x, "zc": zc, "r_rod": r, "underside": underside,
                    "R": rg, "rw": rw, "gap": gap, "z_center": zg})
    return out


def build_blank_shell():
    xs = [0.150, 0.162, 0.178, 0.198, 0.222, 0.250, 0.285, 0.325, 0.368, 0.414,
          0.462, 0.512, 0.562, 0.610, 0.654, 0.691, 0.712, 0.720]
    segs = 10
    verts = []
    for x in xs:
        r = blank_r(x)
        zc = blank_z(x)
        for i in range(segs):
            a = TAU * i / segs
            verts.append((x, r * math.cos(a), zc + r * math.sin(a)))
    c0 = len(verts); verts.append((xs[0], 0.0, blank_z(xs[0])))
    c1 = len(verts); verts.append((xs[-1], 0.0, blank_z(xs[-1])))
    faces, fm = [], []
    for j in range(len(xs) - 1):
        mid = 0.5 * (xs[j] + xs[j + 1])
        mat = "M_Rod_Coral" if mid > 0.699 else "M_Rod_Shaft"
        for i in range(segs):
            ni = (i + 1) % segs
            faces.append((j * segs + i, j * segs + ni, (j + 1) * segs + ni, (j + 1) * segs + i))
            fm.append(mat)
    for i in range(segs):
        ni = (i + 1) % segs
        faces.append((c0, ni, i)); fm.append("M_Rod_Shaft")
        faces.append((c1, (len(xs) - 1) * segs + i, (len(xs) - 1) * segs + ni)); fm.append("M_Rod_Coral")
    return Shell("Blank_tapered_bowed", verts, faces, fm, tag="rod_blank")


def build_rod_core_shells():
    shells = []
    # --- turned walnut pommel ---------------------------------------------
    prof = [(-0.1400, 0.0028), (-0.1388, 0.0081), (-0.1340, 0.0142), (-0.1260, 0.0182),
            (-0.1140, 0.0205), (-0.1010, 0.0207), (-0.0920, 0.0190), (-0.0850, 0.0150)]
    shells.append(revolve("X", prof, 16, "M_Rod_Walnut", name="Pommel_walnut"))
    # --- brass bead between pommel and grip --------------------------------
    prof = [(-0.0960, 0.0178), (-0.0952, 0.0198), (-0.0928, 0.0208), (-0.0890, 0.0210),
            (-0.0855, 0.0204), (-0.0835, 0.0188)]
    shells.append(revolve("X", prof, 16, "M_Tackle_Brass", name="Ferrule_butt_bead"))
    # --- hand-carved honey grip with soft palm swells ----------------------
    prof = [(-0.0840, 0.0155), (-0.0820, 0.0178), (-0.0760, 0.0186), (-0.0650, 0.0198),
            (-0.0500, 0.0208), (-0.0360, 0.0210), (-0.0240, 0.0203), (-0.0140, 0.0192),
            (-0.0060, 0.0190), (0.0040, 0.0198), (0.0160, 0.0207), (0.0260, 0.0204),
            (0.0340, 0.0192), (0.0400, 0.0194), (0.0520, 0.0200), (0.0640, 0.0196),
            (0.0750, 0.0187), (0.0820, 0.0170)]
    shells.append(revolve("X", prof, 16, "M_Rod_Grip", name="Grip_honey_swells"))
    # --- brass winding-check at front of grip ------------------------------
    prof = [(0.0760, 0.0182), (0.0775, 0.0195), (0.0805, 0.0198), (0.0850, 0.0194),
            (0.0890, 0.0179), (0.0920, 0.0172)]
    shells.append(revolve("X", prof, 16, "M_Tackle_Brass", name="Ferrule_winding_check"))
    # --- walnut reel seat ---------------------------------------------------
    prof = [(0.0840, 0.0140), (0.0860, 0.0166), (0.0940, 0.0172), (0.1080, 0.0170),
            (0.1220, 0.0167), (0.1360, 0.0163), (0.1470, 0.0157), (0.1530, 0.0150),
            (0.1560, 0.0140)]
    shells.append(revolve("X", prof, 16, "M_Rod_Walnut", name="ReelSeat_walnut"))
    # --- brass ferrule at foot of the blank --------------------------------
    prof = [(0.1450, 0.0158), (0.1465, 0.0173), (0.1500, 0.0178), (0.1550, 0.0174),
            (0.1580, 0.0163), (0.1610, 0.0142)]
    shells.append(revolve("X", prof, 16, "M_Tackle_Brass", name="Ferrule_blank_foot"))
    # --- bronze saddle collar carrying the reel ----------------------------
    prof = [(0.1040, 0.0169), (0.1055, 0.0180), (0.1090, 0.0187), (0.1180, 0.0190),
            (0.1260, 0.0187), (0.1300, 0.0179), (0.1315, 0.0170)]
    shells.append(revolve("X", prof, 16, "M_Tackle_Bronze", name="Reel_mount_collar"))
    # --- gently bowed tapered wooden blank ---------------------------------
    shells.append(build_blank_shell())
    # --- fly reel -----------------------------------------------------------
    origin = (REEL_CX, 0.0, REEL_CZ)
    # bronze back plate
    prof = [(-0.0300, 0.0360), (-0.0300, 0.0395), (-0.0285, 0.0410), (-0.0240, 0.0415),
            (-0.0170, 0.0415), (-0.0145, 0.0400), (-0.0130, 0.0360)]
    shells.append(revolve("Y", prof, 22, "M_Tackle_Bronze", origin=origin, name="Reel_back_flange"))
    # wound aqua thread drum with soft ribs
    prof = [(-0.0160, 0.0300), (-0.0152, 0.0312), (-0.0125, 0.0319), (-0.0100, 0.0308),
            (-0.0075, 0.0320), (-0.0050, 0.0310), (-0.0020, 0.0322), (0.0010, 0.0311),
            (0.0040, 0.0321), (0.0070, 0.0309), (0.0100, 0.0318), (0.0130, 0.0308),
            (0.0150, 0.0301), (0.0160, 0.0280)]
    shells.append(revolve("Y", prof, 20, "M_Rod_Line", origin=origin, name="Reel_wound_line_drum"))
    # polished brass front rim (torus hole axis = Y)
    shells.append(torus((REEL_CX, 0.0195, REEL_CZ), 0.0342, 0.0078, "Y", 24, 8,
                        "M_Tackle_Brass", name="Reel_front_brass_ring"))
    # four bronze spokes (rounded radial bars)
    for k, deg in enumerate((45.0, 135.0, 225.0, 315.0)):
        a = math.radians(deg)
        ar = (math.cos(a), 0.0, math.sin(a))
        at = (-math.sin(a), 0.0, math.cos(a))
        an = (0.0, 1.0, 0.0)
        cen = (REEL_CX + 0.0185 * math.cos(a), 0.0215, REEL_CZ + 0.0185 * math.sin(a))
        shells.append(ellipsoid(cen, (0.0155, 0.0042, 0.0046), 10, 6, "M_Tackle_Bronze",
                                name=f"Reel_spoke_{k + 1}", axes=(ar, at, an)))
    # hub
    prof = [(0.0160, 0.0095), (0.0180, 0.0115), (0.0230, 0.0128), (0.0290, 0.0125),
            (0.0320, 0.0105), (0.0355, 0.0092), (0.0370, 0.0060)]
    shells.append(revolve("Y", prof, 16, "M_Tackle_Bronze", origin=origin, name="Reel_hub"))
    # brass crank arm, pointing down-right from the camera's side view
    ang = -0.62
    ar = (math.cos(ang), 0.0, math.sin(ang))
    at = (-math.sin(ang), 0.0, math.cos(ang))
    an = (0.0, 1.0, 0.0)
    ccen = (REEL_CX + 0.0175 * ar[0], 0.0320, REEL_CZ + 0.0175 * ar[2])
    shells.append(ellipsoid(ccen, (0.0178, 0.0048, 0.0044), 12, 6, "M_Tackle_Brass",
                            name="Reel_crank_arm", axes=(ar, at, an)))
    # lacquered coral knob
    knob = (REEL_CX + 0.0340 * ar[0], 0.0, REEL_CZ + 0.0340 * ar[2])
    prof = [(0.0315, 0.0038), (0.0325, 0.0058), (0.0350, 0.0074), (0.0390, 0.0086),
            (0.0440, 0.0088), (0.0480, 0.0082), (0.0515, 0.0068), (0.0540, 0.0048),
            (0.0550, 0.0028)]
    shells.append(revolve("Y", prof, 14, "M_Rod_Coral", origin=knob, name="Reel_coral_knob"))
    # --- brass line guides hanging under the bowed blank --------------------
    for k, g in enumerate(guide_geometry(), start=1):
        shells.append(torus((g["x"], 0.0, g["z_center"]), g["R"], g["rw"], "Y", 16, 6,
                            "M_Tackle_Brass", name=f"Guide_{k}_ring"))
        top = g["underside"] + 0.0018
        bottom = g["z_center"] + g["R"] + g["rw"] * 0.25
        rx = g["rw"] * 0.92
        shells.append(ellipsoid(
            (g["x"], 0.0, 0.5 * (top + bottom)), (rx, rx, 0.5 * (top - bottom)), 8, 6,
            "M_Tackle_Brass", name=f"Guide_{k}_hanger"))
    return shells


def build_rod_line_shells():
    shells = []
    gg = guide_geometry()
    # Thread leaves the front of the wound drum, arcs over the brass rim, then
    # runs through every guide eye. Control curve is sampled with Catmull-Rom.
    reel_to_guide = [
        (REEL_CX + 0.0078, 0.0130, REEL_CZ + 0.0215),
        (REEL_CX + 0.0140, 0.0265, REEL_CZ + 0.0250),
        (REEL_CX + 0.0240, 0.0298, REEL_CZ + 0.0320),
        (0.1580, 0.0275, -0.0150),
        (0.1900, 0.0215, -0.0130),
        (0.2350, 0.0120, -0.0180),
        (gg[0]["x"], 0.0, gg[0]["z_center"]),
    ]
    pts = catmull_rom(reel_to_guide, samples_per_segment=4)
    for g in gg[1:]:
        pts.append((g["x"], 0.0, g["z_center"]))
    # Dangling line, light sway, ends in a brass eye. Values in source metres.
    tip = gg[-1]
    dangle_ctrl = [
        (tip["x"], 0.0, tip["z_center"]),
        (0.7185, 0.0, 0.0225),
        (0.7230, 0.0, 0.0040),
        (0.7270, 0.0, -0.0280),
        (0.7300, 0.0, -0.0680),
        (0.7300, 0.0, -0.1080),
        (0.7283, 0.0, -0.1430),
        spec.ROD_LINE_END,
    ]
    dangle = catmull_rom(dangle_ctrl, samples_per_segment=4)
    pts.extend(dangle[1:])
    shells.append(tube_along_path(pts, 0.00145, 6, "M_Rod_Line", name="Line_threaded_and_hanging"))
    shells.append(torus(spec.ROD_LINE_END, 0.0042, 0.00125, "Y", 14, 6,
                        "M_Tackle_Brass", name="Line_end_eye"))
    return shells


# ===========================================================================
# 4. RED / IVORY BOBBER
#    Origin at centre of ball / waterline, +Z up, top eye is a ring in XZ plane.
# ===========================================================================
BOBBER_R = 0.0205


def build_bobber_shells():
    shells = []
    n_ring = 12
    mats_by_band = ["M_Bobber_Ivory"] * (n_ring // 2 - 1) + ["M_Bobber_Red"] * (n_ring - (n_ring // 2 - 1))
    shells.append(ellipsoid((0.0, 0.0, 0.0), (BOBBER_R, BOBBER_R, BOBBER_R), 20, n_ring,
                            "M_Bobber_Red", name="Bobber_ball_red_ivory", mats_by_band=mats_by_band))
    # brass top stem (sits inside the red dome at its foot)
    prof = [(0.0178, 0.0068), (0.0198, 0.0072), (0.0220, 0.0064), (0.0240, 0.0054),
            (0.0280, 0.0047), (0.0320, 0.0044), (0.0340, 0.0038), (0.0352, 0.0028)]
    shells.append(revolve("Z", prof, 14, "M_Tackle_Brass", name="Bobber_top_stem"))
    # top eye: torus symmetry axis Y -> ring stands in XZ plane facing the +Y camera
    shells.append(torus((0.0, 0.0, spec.BOBBER_TOP_EYE_LOCAL_Z), 0.0055, 0.0018, "Y", 16, 6,
                        "M_Tackle_Brass", name="Bobber_top_eye"))
    # weighted bottom keel
    prof = [(-0.0300, 0.0018), (-0.0280, 0.0028), (-0.0240, 0.0028), (-0.0210, 0.0036),
            (-0.0170, 0.0032)]
    shells.append(revolve("Z", prof, 12, "M_Tackle_Brass", name="Bobber_bottom_keel"))
    return shells


# ===========================================================================
# 5. Blender instantiation / export / audit
# ===========================================================================
def bbox_of(verts):
    xs = [v[0] for v in verts]; ys = [v[1] for v in verts]; zs = [v[2] for v in verts]
    return {"min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)],
            "size": [max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)]}


def make_mesh_object(name, shells, material_order, mats, collection, asset_id):
    # material order must contain every used material, no unused slots
    used = []
    for sh in shells:
        for m in sh.face_mats:
            if m not in used:
                used.append(m)
            if m not in material_order:
                raise ValueError(f"{name}: material {m} is not declared in asset slots")
    unused = [m for m in material_order if m not in used]
    if unused:
        raise ValueError(f"{name}: unused material slots would ship: {unused}")
    verts = []
    faces = []
    fm = []
    offset = 0
    for sh in shells:
        verts.extend(sh.verts)
        faces.extend(tuple(i + offset for i in f) for f in sh.faces)
        fm.extend(sh.face_mats)
        offset += len(sh.verts)
    mesh = bpy.data.meshes.new(name + "_Mesh")
    mesh.from_pydata(verts, [], faces)
    mesh.update(calc_edges=True)
    if len(mesh.polygons) != len(faces):
        raise RuntimeError(f"{name}: polygon count mismatch {len(mesh.polygons)} != {len(faces)}")
    slot_index = {m: i for i, m in enumerate(material_order)}
    for m in material_order:
        mesh.materials.append(mats[m])
    for p, mat in zip(mesh.polygons, fm):
        p.material_index = slot_index[mat]
        p.use_smooth = True
    mesh.update()
    mesh["asset_id"] = asset_id
    mesh["author"] = spec.AUTHOR
    mesh["license"] = "Original work created for AI Town; project-owned."
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    obj["asset_id"] = asset_id
    obj["units"] = "metre (source); glTF exported Y-up"
    obj["source_license"] = "Original procedural geometry, no third-party assets"
    # audit from real Blender mesh datablock
    mesh.calc_loop_triangles()
    mat_counts = {}
    for p in mesh.polygons:
        mn = material_order[p.material_index]
        mat_counts[mn] = mat_counts.get(mn, 0) + 1
    bb = bbox_of([v.co[:] for v in mesh.vertices])
    audit = {
        "asset_id": asset_id, "object": name, "mesh": mesh.name,
        "vertices": len(mesh.vertices), "polygons": len(mesh.polygons),
        "triangles": len(mesh.loop_triangles),
        "all_smooth_shaded": all(p.use_smooth for p in mesh.polygons),
        "material_slots_in_order": list(material_order),
        "material_face_counts": mat_counts,
        "triangles_by_material": {},
        "bbox_blender_source_m": bb,
        "bbox_size_cm": [round(v * 100, 2) for v in bb["size"]],
        "shells": [sh.stats for sh in shells],
        "shell_count": len(shells),
        "closed_shells": sum(1 for sh in shells if sh.stats["closed"]),
        "opaque": True,
    }
    for p in mesh.polygons:
        mn = material_order[p.material_index]
        audit["triangles_by_material"].setdefault(mn, 0)
        audit["triangles_by_material"][mn] += len(p.vertices) - 2
    return obj, audit


def export_glb(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.hide_set(False)
    obj.hide_viewport = False
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=str(path), export_format="GLB", use_selection=True,
        export_apply=True, export_yup=True, export_normals=True,
        export_materials="EXPORT", export_cameras=False, export_lights=False,
        export_extras=True, export_animations=False, export_skins=False,
        export_morph=False, check_existing=False,
    )
    obj.select_set(False)
    if not path.exists() or path.stat().st_size < 1000:
        raise RuntimeError(f"GLB export failed: {path}")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.name = "FishingAssets"
    sc.unit_settings.system = "METRIC"
    sc.unit_settings.scale_length = 1.0
    sc.unit_settings.length_unit = "METERS"
    return sc


def main():
    spec.OUT.mkdir(parents=True, exist_ok=True)
    spec.PREVIEWS.mkdir(parents=True, exist_ok=True)
    spec.QA.mkdir(parents=True, exist_ok=True)
    sc = reset_scene()
    mats = make_materials()
    assets_root = bpy.data.collections.new("Fishing_Assets")
    sc.collection.children.link(assets_root)

    def new_col(name):
        c = bpy.data.collections.new(name)
        assets_root.children.link(c)
        return c

    col_map = {
        "Fish_Unripe": new_col("COL_Fish_Unripe"),
        "Fish_Ripe": new_col("COL_Fish_Ripe"),
        "Rod": new_col("COL_Rod"),
        "Rod_Core": new_col("COL_Rod_Core"),
        "Bobber": new_col("COL_Bobber"),
    }

    t0 = time.time()
    log("Building fish shells...")
    shells_unripe = build_fish_shells("Unripe")
    shells_ripe = build_fish_shells("Ripe")
    log(f"Fish Unripe: {len(shells_unripe)} shells; Ripe: {len(shells_ripe)} shells")
    log("Building rod core + line...")
    rod_core = build_rod_core_shells()
    rod_line = build_rod_line_shells()
    bobber = build_bobber_shells()
    log(f"Rod core: {len(rod_core)} shells, line: {len(rod_line)} shells, bobber: {len(bobber)} shells")

    audit = {"pack": spec.PACK_NAME, "version": spec.VERSION, "author": spec.AUTHOR,
             "units": "metres", "blender_version": bpy.app.version_string,
             "coordinate_convention": {"source": "right-handed, +X forward, +Z up",
                                       "gltf": "right-handed, +Y up, +X forward preserved; glTF Z = -Blender Y"},
             "assets": {}, "materials": {}, "overlap_policy": "Deliberate hidden embedding between closed shells at fin roots, eye seats, lips/nose, reel mounts and guide hangers. Each shell itself is closed and outward-oriented.",
             "time_build_seconds": None}
    for name, (hexcol, rough, metal, em) in all_material_specs().items():
        audit["materials"][name] = {"palette_srgb": hexcol, "roughness": rough, "metallic": metal,
                                    "emission": (list(em) if em else None), "alpha": 1.0, "opaque": True}

    built = {}

    def add_asset(key, obj, shells, collection, out_dir=spec.OUT):
        built[key] = obj
        a = audit["assets"].setdefault(key, {})
        a["object"] = obj.name
        a["collection"] = collection.name
        a["triangles"] = obj.data.get("x", len(obj.data.loop_triangles))
        a["shells"] = [sh.stats for sh in shells]
        a["origin"] = spec.ASSETS[key]["origin"]

    obj_u, au = make_mesh_object("GEO_Fish_Normal_Unripe", shells_unripe, spec.ASSETS["Fish_Normal_Unripe"]["materials"], mats, col_map["Fish_Unripe"], "Fish_Normal_Unripe")
    obj_r, ar = make_mesh_object("GEO_Fish_Normal_Ripe", shells_ripe, spec.ASSETS["Fish_Normal_Ripe"]["materials"], mats, col_map["Fish_Ripe"], "Fish_Normal_Ripe")
    obj_rod, arod = make_mesh_object("GEO_Prop_FishingRod", rod_core + rod_line, spec.ASSETS["Prop_FishingRod"]["materials"], mats, col_map["Rod"], "Prop_FishingRod")
    obj_core, acore = make_mesh_object("GEO_Prop_FishingRod_Core", rod_core, spec.ASSETS["Prop_FishingRod_Core"]["materials"], mats, col_map["Rod_Core"], "Prop_FishingRod_Core")
    obj_bob, abob = make_mesh_object("GEO_Prop_Bobber", bobber, spec.ASSETS["Prop_Bobber"]["materials"], mats, col_map["Bobber"], "Prop_Bobber")
    built = {"Fish_Normal_Unripe": (obj_u, au), "Fish_Normal_Ripe": (obj_r, ar),
             "Prop_FishingRod": (obj_rod, arod), "Prop_FishingRod_Core": (obj_core, acore),
             "Prop_Bobber": (obj_bob, abob)}

    # add shell-level detail to audit
    audit["assets"] = {}
    for key, (obj, a) in built.items():
        a["origin"] = spec.ASSETS[key]["origin"]
        a["glb"] = spec.ASSETS[key]["glb"]
        audit["assets"][key] = a

    # ----- export GLBs while every object is still exactly at origin --------
    exported = {}
    for key, (obj, a) in built.items():
        path = spec.OUT / spec.ASSETS[key]["glb"]
        export_glb(obj, path)
        a["glb_sha256"] = sha256_file(path)
    log("Exported GLBs")

    # ----- raw asset-origin blend. Every object is still at identity transform here,
    # so the .blend origins match the exported GLB origins one-to-one.
    # render_fishing_previews.py opens this file, adds a presentation stage and
    # re-saves the staged pack to the same path.
    for obj in (obj_u, obj_r, obj_rod, obj_core, obj_bob):
        assert obj.location.length == 0.0 and obj.rotation_euler[:] == (0.0, 0.0, 0.0)
    bpy.ops.wm.save_as_mainfile(filepath=str(spec.BLEND_PATH))
    # Hash of the raw at-origin build. render_fishing_previews.py --save-stage refreshes
    # mesh_audit.json["blend_sha256"] once the presentation stage has been saved into the blend.
    audit["blend_sha256_raw_save"] = sha256_file(spec.BLEND_PATH)
    audit["blend_sha256"] = audit["blend_sha256_raw_save"]
    audit["blend_staged_presentation"] = False
    audit["time_build_seconds"] = round(time.time() - t0, 2)
    with open(spec.QA / "mesh_audit.json", "w", encoding="utf-8") as f:
        json.dump(audit, f, ensure_ascii=False, indent=2)
    for key, (obj, a) in built.items():
        bb = a["bbox_blender_source_m"]["size"]
        log(f"{key}: {a['triangles']} tris, {a['vertices']} verts, {len(a['shells'])} shells, size(m)=({bb[0]:.4f},{bb[1]:.4f},{bb[2]:.4f}), glb={a['glb_sha256'][:12]}")
    log(f"Saved {spec.BLEND_PATH.name}; total {audit['time_build_seconds']}s")
    print("FISHING_BUILD_OK", flush=True)


if __name__ == "__main__":
    main()
