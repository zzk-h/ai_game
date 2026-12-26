"""
AI Town - player-grown rice (unripe + mature), original procedural low-poly art.

Run (headless, Blender 5.2.3 LTS verified):
  blender -b --factory-startup -P Tools/BlenderArt/Rice/rice_build.py

Outputs (only inside Art/Created/Production/Rice):
  Rice.blend                       editable source (both stages + studio)
  SM_Rice_Unripe_Paddy.glb         primary export, includes the little paddy base
  SM_Rice_Mature_Paddy.glb
  SM_Rice_Unripe_Clump.glb         optional plant-only export (base removed, feet at Z=0)
  SM_Rice_Mature_Clump.glb
  Rice_BuildStats.json             measured geometry numbers written by this build

Conventions: metres, +Z up, front = -Y (hero camera sits on -Y looking +Y),
origin = centre of the paddy footprint at ground level Z=0. No external assets.
"""
import bpy
import bmesh
import math
import random
import os
import sys
import json
from mathutils import Vector, Quaternion

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(REPO, "Art", "Created", "Production", "Rice")
BLEND = os.path.join(OUT, "Rice.blend")
STATS = os.path.join(OUT, "Rice_BuildStats.json")

SHOWCASE_X = 0.27          # saved .blend lays the two stages side by side at +/- SHOWCASE_X
Z = Vector((0.0, 0.0, 1.0))

# ---------------------------------------------------------------------------
# Palette (sRGB hex; converted to linear for Principled). Flat material colours only.
# ---------------------------------------------------------------------------
PALETTE = {
    # paddy base (shared by both stages)
    "paddy_side":   ("#8A5837", 0.78),
    "paddy_rim":    ("#B77D4B", 0.72),
    "paddy_bowl":   ("#6B4429", 0.86),
    "paddy_mud":    ("#6E472B", 0.74),
    "paddy_mudtop": ("#8D5D39", 0.72),
    "water":        ("#25B4C6", 0.10),
    "ripple":       ("#BFF2EE", 0.22),
    "pad":          ("#62C586", 0.46),
    # unripe
    "unripe_deep":  ("#1B9557", 0.56),
    "unripe_fresh": ("#35BF58", 0.54),
    "unripe_lime":  ("#98DA55", 0.52),
    "unripe_stem":  ("#79CB68", 0.52),
    # mature foliage
    "ripe_fresh":   ("#2FB454", 0.55),
    "ripe_fresh2":  ("#1E9D62", 0.55),
    "ripe_lime":    ("#8FD052", 0.52),
    "ripe_deep":    ("#178F54", 0.56),
    "ripe_olive":   ("#C4AE43", 0.56),
    "ripe_stem":    ("#86C25B", 0.52),
    # panicle / grain
    "ripe_straw":   ("#E8BB4C", 0.48),
    "ripe_gold":    ("#FDC03A", 0.36),
    "ripe_amber":   ("#E99624", 0.38),
    "ripe_light":   ("#FFD765", 0.34),
}

MAT = {}


def srgb_to_linear(v):
    v = v / 255.0
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def hex_rgba(h):
    h = h.lstrip("#")
    return (srgb_to_linear(int(h[0:2], 16)), srgb_to_linear(int(h[2:4], 16)),
            srgb_to_linear(int(h[4:6], 16)), 1.0)


def make_material(key, hexcol, roughness):
    name = "MAT_Rice_" + "".join(p.capitalize() for p in key.split("_"))
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    rgba = hex_rgba(hexcol)
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["Specular IOR Level"].default_value = 0.5
    m.diffuse_color = rgba
    m["rice_palette_srgb"] = hexcol
    m["rice_roughness"] = roughness
    MAT[key] = m
    return m


# ---------------------------------------------------------------------------
# Mesh plumbing
# ---------------------------------------------------------------------------
def new_obj(name, verts, faces, mats, face_mats, col, root):
    mesh = bpy.data.meshes.new(name + "_mesh")
    mesh.from_pydata([tuple(v) for v in verts], [], [tuple(f) for f in faces])
    mesh.update()
    for m in mats:
        mesh.materials.append(m)
    for poly, mi in zip(mesh.polygons, face_mats):
        poly.material_index = mi
        poly.use_smooth = False
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    col.objects.link(obj)
    if root is not None:
        obj.parent = root
    return obj


def quad_bezier(p0, p1, p2, t):
    mt = 1.0 - t
    return p0 * (mt * mt) + p1 * (2.0 * mt * t) + p2 * (t * t)


def tube_into(verts, faces, fmats, points, radii, sides, mat_index, cap_start=True,
              apex_end=False, apex_len=None, apex_start=False, twist=0.0):
    """Sweep a closed polygonal tube along points. radii: scalar or (rx, ry) per point."""
    pts = [Vector(p) for p in points]
    n = len(pts)
    tans = []
    for i in range(n):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == n - 1:
            t = pts[-1] - pts[-2]
        else:
            t = pts[i + 1] - pts[i - 1]
        tans.append(t.normalized())
    ref = Vector((1, 0, 0)) if abs(tans[0].x) < 0.9 else Vector((0, 1, 0))
    nrm = (ref - tans[0] * ref.dot(tans[0])).normalized()
    norms = [nrm]
    for i in range(1, n):
        q = tans[i - 1].rotation_difference(tans[i])
        nn = q @ norms[-1]
        nn = (nn - tans[i] * nn.dot(tans[i])).normalized()
        norms.append(nn)
    base = len(verts)
    for i in range(n):
        t, nn = tans[i], norms[i]
        bb = t.cross(nn)
        rr = radii[i]
        rx, ry = (rr if isinstance(rr, (tuple, list)) else (rr, rr))
        for s in range(sides):
            a = 2.0 * math.pi * s / sides + twist * i
            p = pts[i] + nn * (math.cos(a) * rx) + bb * (math.sin(a) * ry)
            verts.append(tuple(p))
    mi = lambda i: mat_index if isinstance(mat_index, int) else mat_index[min(i, len(mat_index) - 1)]
    for i in range(n - 1):
        for s in range(sides):
            a = base + i * sides + s
            b = base + i * sides + (s + 1) % sides
            c = base + (i + 1) * sides + (s + 1) % sides
            d = base + (i + 1) * sides + s
            faces.append((a, b, c, d))
            fmats.append(mi(i))
    if apex_start:
        al = apex_len if apex_len is not None else (radii[0][0] if isinstance(radii[0], tuple) else radii[0]) * 1.2
        tip = len(verts)
        verts.append(tuple(pts[0] - tans[0] * al))
        for s in range(sides):
            faces.append((base + (s + 1) % sides, base + s, tip))
            fmats.append(mi(0))
    elif cap_start:
        faces.append(tuple(base + s for s in reversed(range(sides))))
        fmats.append(mi(0))
    if apex_end:
        al = apex_len if apex_len is not None else (radii[-1][0] if isinstance(radii[-1], tuple) else radii[-1]) * 1.4
        tip = len(verts)
        verts.append(tuple(pts[-1] + tans[-1] * al))
        last = base + (n - 1) * sides
        for s in range(sides):
            faces.append((last + s, last + (s + 1) % sides, tip))
            fmats.append(mi(n - 2))
    else:
        last = base + (n - 1) * sides
        faces.append(tuple(last + s for s in range(sides)))
        fmats.append(mi(n - 2))


# ---------------------------------------------------------------------------
# Leaf blade (folded, tapering, closed low-poly ribbon)
# ---------------------------------------------------------------------------
LEAF_TS = [0.0, 0.07, 0.16, 0.28, 0.42, 0.56, 0.70, 0.82, 0.91, 0.960, 0.988]
LEAF_WN = [0.22, 0.40, 0.74, 0.93, 1.00, 0.97, 0.86, 0.66, 0.40, 0.20, 0.055]


def leaf_geo(base, az_deg, L, hw, a0_deg, a1_deg, bend_p=1.6, twist_deg=0.0, edge_k=0.24):
    base = Vector(base)
    N = 120
    az = math.radians(az_deg)
    a0, a1, tw = math.radians(a0_deg), math.radians(a1_deg), math.radians(twist_deg)
    cum = [Vector((0, 0, 0))]
    for i in range(N):
        t = (i + 0.5) / N
        ang = a0 + (a1 - a0) * (t ** bend_p)
        h = az + tw * t
        vel = Vector((math.cos(ang) * math.cos(h), math.cos(ang) * math.sin(h), math.sin(ang)))
        cum.append(cum[-1] + vel * (L / N))

    def center(t):
        x = max(0.0, min(1.0, t)) * N
        i = min(int(x), N - 1)
        return base + cum[i].lerp(cum[i + 1], x - i)

    def tangent(t):
        ang = a0 + (a1 - a0) * (t ** bend_p)
        h = az + tw * t
        return Vector((math.cos(ang) * math.cos(h), math.cos(ang) * math.sin(h), math.sin(ang))).normalized()

    verts, faces = [], []
    for t, wn in zip(LEAF_TS, LEAF_WN):
        T = tangent(t)
        h = az + tw * t
        S = Vector((-math.sin(h), math.cos(h), 0.0))
        Nv = T.cross(S).normalized()
        C = center(t)
        w = max(hw * wn, 0.0003)
        r_sh = 0.12 * w + 0.0005
        r_c = 0.06 * w + 0.0005
        ed = edge_k * w * (0.55 + 0.45 * t)
        th = 0.16 * w + 0.0008
        offs = [(-w, -ed), (-0.52 * w, r_sh), (0.0, r_sh + r_c), (0.52 * w, r_sh), (w, -ed),
                (0.58 * w, -ed * 0.86 - th * 0.55), (0.0, -ed - th * 0.62), (-0.58 * w, -ed * 0.86 - th * 0.55)]
        for s, n in offs:
            verts.append(tuple(C + S * s + Nv * n))
    nr = len(LEAF_TS)
    for i in range(nr - 1):
        for j in range(8):
            faces.append((i * 8 + j, i * 8 + (j + 1) % 8, (i + 1) * 8 + (j + 1) % 8, (i + 1) * 8 + j))
    tip = len(verts)
    verts.append(tuple(center(1.0) + tangent(1.0) * 0.0025))
    last = (nr - 1) * 8
    for j in range(8):
        faces.append((last + j, last + (j + 1) % 8, tip))
    faces.append(tuple(reversed(range(8))))
    info = {"tip_z": center(1.0).z, "tip_xy": (center(1.0).x, center(1.0).y), "peak_z": max(c.z for c in cum) + base.z}
    return verts, faces, info


# ---------------------------------------------------------------------------
# Paddy base (shared geometry for both stages)
# ---------------------------------------------------------------------------
R0 = 0.218
NB = 18
WATER_Z = 0.0200


def rvar(th):
    return 1.0 + 0.035 * math.sin(3.0 * th + 0.8) + 0.018 * math.sin(5.0 * th + 0.2)


def base_radius(f, th):
    return R0 * f * rvar(th)


SOIL_RINGS = [(0.955, 0.0000), (1.000, 0.0045), (0.978, 0.0118), (0.918, 0.0188), (0.848, 0.0242),
              (0.775, 0.0252), (0.742, 0.0220), (0.732, 0.0165), (0.500, 0.0140), (0.200, 0.0135)]
SOIL_BANDS = [0, 0, 0, 1, 1, 1, 2, 2, 2]   # SoilSide, SoilRim, SoilBowl
MUD_RINGS = [(0.335, 0.0175), (0.305, 0.0225), (0.250, 0.0280), (0.175, 0.0318), (0.085, 0.0342), (0.028, 0.0347)]
MUD_TOP_Z = 0.0350
WATER_PROFILE = [(0.20, 0.0188), (0.55, 0.0189), (0.735, 0.0194), (0.755, 0.0200), (0.735, 0.0205),
                 (0.55, 0.0210), (0.33, 0.0213), (0.12, 0.02145)]


def water_top_z(f):
    pts = [(0.12, 0.02145), (0.33, 0.0213), (0.55, 0.0210), (0.735, 0.0205), (0.755, 0.0200)]
    if f <= pts[0][0]:
        return pts[0][1]
    if f >= pts[-1][0]:
        return pts[-1][1]
    for (f0, z0), (f1, z1) in zip(pts, pts[1:]):
        if f0 <= f <= f1:
            return z0 + (z1 - z0) * (f - f0) / (f1 - f0)
    return pts[-1][1]


def build_paddy(stage, col, root):
    objs = []
    # --- soil bank / rim / bowl (closed lathe-like mesh) ---
    verts, faces, fm = [], [], []
    for f, z in SOIL_RINGS:
        for j in range(NB):
            th = 2.0 * math.pi * j / NB
            verts.append((base_radius(f, th) * math.cos(th), base_radius(f, th) * math.sin(th), z))
    for i in range(len(SOIL_RINGS) - 1):
        for j in range(NB):
            faces.append((i * NB + j, i * NB + (j + 1) % NB, (i + 1) * NB + (j + 1) % NB, (i + 1) * NB + j))
            fm.append(SOIL_BANDS[i])
    faces.append(tuple(reversed(range(NB))))
    fm.append(0)
    last = (len(SOIL_RINGS) - 1) * NB
    faces.append(tuple(last + j for j in range(NB)))
    fm.append(2)
    objs.append(new_obj(f"GEO_Rice_{stage}_Paddy_Bank", verts, faces,
                        [MAT["paddy_side"], MAT["paddy_rim"], MAT["paddy_bowl"]], fm, col, root))
    # --- water lens ---
    verts, faces, fm = [], [], []
    for f, z in WATER_PROFILE:
        for j in range(NB):
            th = 2.0 * math.pi * j / NB
            verts.append((base_radius(f, th) * math.cos(th), base_radius(f, th) * math.sin(th), z))
    for i in range(len(WATER_PROFILE) - 1):
        for j in range(NB):
            faces.append((i * NB + j, i * NB + (j + 1) % NB, (i + 1) * NB + (j + 1) % NB, (i + 1) * NB + j))
            fm.append(0)
    bot = len(verts)
    verts.append((0.0, 0.0, 0.0182))
    top = len(verts)
    verts.append((0.0, 0.0, 0.02155))
    for j in range(NB):
        faces.append((bot, (j + 1) % NB, j))
        fm.append(0)
        a = (len(WATER_PROFILE) - 1) * NB
        faces.append((top, a + j, a + (j + 1) % NB))
        fm.append(0)
    objs.append(new_obj(f"GEO_Rice_{stage}_Paddy_Water", verts, faces, [MAT["water"]], fm, col, root))
    # --- central mud mound ---
    verts, faces, fm = [], [], []
    for f, z in MUD_RINGS:
        for j in range(NB):
            th = 2.0 * math.pi * j / NB
            verts.append((base_radius(f, th) * math.cos(th), base_radius(f, th) * math.sin(th), z))
    for i in range(len(MUD_RINGS) - 1):
        for j in range(NB):
            faces.append((i * NB + j, i * NB + (j + 1) % NB, (i + 1) * NB + (j + 1) % NB, (i + 1) * NB + j))
            fm.append(0 if i == 0 else 1)
    faces.append(tuple(reversed(range(NB))))
    fm.append(0)
    top = len(verts)
    verts.append((0.0, 0.0, MUD_TOP_Z))
    last = (len(MUD_RINGS) - 1) * NB
    for j in range(NB):
        faces.append((last + j, last + (j + 1) % NB, top))
        fm.append(1)
    objs.append(new_obj(f"GEO_Rice_{stage}_Paddy_Mound", verts, faces,
                        [MAT["paddy_mud"], MAT["paddy_mudtop"]], fm, col, root))
    # --- ripple rings on the water surface (tiny raised tubes) ---
    ripples = [(0.088, 20, 100), (0.112, 118, 172), (0.126, -62, 4), (0.094, 196, 252)]
    taper = [0.25, 0.62, 0.90, 1.0, 1.0, 0.96, 0.84, 0.58, 0.25]
    for ri, (rr, d0, d1) in enumerate(ripples):
        verts, faces, fm = [], [], []
        pts, radii = [], []
        for k in range(len(taper)):
            th = math.radians(d0 + (d1 - d0) * k / (len(taper) - 1))
            f_eff = rr / (R0 * rvar(th))
            z = water_top_z(f_eff) + 0.00035
            pts.append(Vector((rr * math.cos(th), rr * math.sin(th), z)))
            radii.append(0.00105 * taper[k])
        tube_into(verts, faces, fm, pts, radii, 4, 0, cap_start=True, apex_end=False)
        objs.append(new_obj(f"GEO_Rice_{stage}_Paddy_Ripple_{ri + 1:02d}", verts, faces, [MAT["ripple"]], fm, col, root))
    # --- three tiny floating pads (duckweed / miniature lily-like leaves) ---
    pads = [(0.116, 228, 0.0170, 0.55), (0.134, 330, 0.0120, -0.45), (0.108, 72, 0.0092, 0.2)]
    for pi, (rp, angd, size, rot) in enumerate(pads):
        th0 = math.radians(angd)
        cx, cy = rp * math.cos(th0), rp * math.sin(th0)
        f_eff = rp / (R0 * rvar(th0))
        zb = water_top_z(f_eff) + 0.00015
        K = 8
        verts, faces, fm = [], [], []
        outline = []
        for k in range(K):
            a = 2.0 * math.pi * k / K + rot
            rr = 1.0 + 0.10 * math.sin(3 * a + pi)
            outline.append((cx + math.cos(a) * size * 1.08 * rr, cy + math.sin(a) * size * 0.84 * rr))
        for j, (x, y) in enumerate(outline):
            verts.append((x, y, zb))
        for j, (x, y) in enumerate(outline):
            verts.append((cx + (x - cx) * 0.94, cy + (y - cy) * 0.94, zb + 0.0015))
        for j, (x, y) in enumerate(outline):
            verts.append((cx + (x - cx) * 0.55, cy + (y - cy) * 0.55, zb + 0.0029))
        top = len(verts)
        verts.append((cx, cy, zb + 0.0036))
        for j in range(K):
            k2 = (j + 1) % K
            faces.append((j, k2, K + k2, K + j))
            fm.append(0)
            faces.append((K + j, K + k2, 2 * K + k2, 2 * K + j))
            fm.append(0)
            faces.append((2 * K + j, 2 * K + k2, top))
            fm.append(0)
        faces.append(tuple(reversed(range(K))))
        fm.append(0)
        objs.append(new_obj(f"GEO_Rice_{stage}_Paddy_Pad_{pi + 1:02d}", verts, faces, [MAT["pad"]], fm, col, root))
    return objs


# ---------------------------------------------------------------------------
# Tiller stems
# ---------------------------------------------------------------------------
Z_BASE = 0.0302          # stem feet sit inside the mound
STEM_US = [0.0, 0.08, 0.18, 0.30, 0.43, 0.56, 0.69, 0.81, 0.91, 0.97, 1.0]


class Tiller:
    def __init__(self, idx, base_xy, top, r_base, r_top, stem_mat_key):
        self.idx = idx
        self.tag = f"{idx:02d}"
        self.p0 = Vector((base_xy[0], base_xy[1], Z_BASE))
        self.p2 = Vector(top)
        dx, dy = self.p2.x - self.p0.x, self.p2.y - self.p0.y
        rho = math.hypot(dx, dy)
        if rho < 1e-6:
            hdir = Vector((1, 0, 0))
        else:
            hdir = Vector((dx / rho, dy / rho, 0))
        self.p1 = self.p0 + hdir * (rho * 0.18) + Z * ((self.p2.z - self.p0.z) * 0.58)
        self.r_base = r_base
        self.r_top = r_top
        self.stem_mat_key = stem_mat_key

    def point(self, u):
        return quad_bezier(self.p0, self.p1, self.p2, u)

    def tangent(self, u):
        return ((self.p1 - self.p0) * (2 * (1 - u)) + (self.p2 - self.p1) * (2 * u)).normalized()

    def radius(self, u):
        return self.r_base * (1 - u) + self.r_top * u

    def build(self, col, root, stage):
        verts, faces, fm = [], [], []
        pts = [self.point(u) for u in STEM_US]
        radii = [self.radius(u) for u in STEM_US]
        tube_into(verts, faces, fm, pts, radii, 6, 0, cap_start=True, apex_end=True, apex_len=self.r_top * 1.25)
        name = f"GEO_Rice_{stage}_Stem_{self.tag}"
        return new_obj(name, verts, faces, [MAT[self.stem_mat_key]], fm, col, root)


# Leaf parameter rows: (tiller_idx, u_attach, az_deg, L, halfwidth, a0_deg, a1_deg, bend_p, twist_deg, mat_key, role)
UNRIPE_TILLERS = [
    # idx, base_xy, top_xyz, r_base, r_top, mat
    (1, (0.000, 0.006), (0.006, 0.022, 0.288), 0.0074, 0.0033, "unripe_stem"),
    (2, (-0.007, -0.006), (-0.060, -0.048, 0.255), 0.0069, 0.0030, "unripe_stem"),
    (3, (0.008, -0.006), (0.070, -0.042, 0.268), 0.0071, 0.0031, "unripe_stem"),
    (4, (0.010, 0.004), (0.090, 0.058, 0.262), 0.0067, 0.0030, "unripe_stem"),
    (5, (-0.010, 0.003), (-0.082, 0.036, 0.244), 0.0065, 0.0029, "unripe_stem"),
    (6, (0.003, -0.008), (0.016, -0.070, 0.196), 0.0054, 0.0025, "unripe_stem"),
]
UNRIPE_LEAVES = [
    (1, 0.82, 118, 0.190, 0.0150, 85, -10, 1.90, -10, "unripe_lime", "flag"),
    (1, 0.64, 5, 0.250, 0.0185, 78, -42, 1.55, 16, "unripe_fresh", "mid"),
    (1, 0.46, 205, 0.268, 0.0200, 68, -58, 1.55, -12, "unripe_fresh", "mid"),
    (2, 0.74, 232, 0.205, 0.0140, 84, -16, 1.80, 8, "unripe_lime", "flag"),
    (2, 0.52, 178, 0.245, 0.0190, 74, -48, 1.55, -14, "unripe_deep", "mid"),
    (2, 0.30, 282, 0.285, 0.0205, 54, -72, 1.45, 10, "unripe_deep", "low"),
    (3, 0.74, 322, 0.210, 0.0140, 84, -16, 1.80, -8, "unripe_lime", "flag"),
    (3, 0.50, 38, 0.238, 0.0185, 76, -45, 1.55, 12, "unripe_fresh", "mid"),
    (3, 0.28, 338, 0.300, 0.0210, 52, -70, 1.45, -16, "unripe_deep", "low"),
    (4, 0.58, 310, 0.235, 0.0195, 72, -52, 1.55, 14, "unripe_fresh", "mid"),
    (4, 0.34, 85, 0.262, 0.0205, 56, -64, 1.50, -10, "unripe_deep", "low"),
    (4, 0.75, 52, 0.185, 0.0130, 84, -14, 1.80, 6, "unripe_lime", "flag"),
    (5, 0.58, 210, 0.238, 0.0195, 73, -52, 1.55, -14, "unripe_fresh", "mid"),
    (5, 0.32, 130, 0.262, 0.0205, 55, -66, 1.50, 12, "unripe_deep", "low"),
    (5, 0.75, 150, 0.185, 0.0130, 84, -16, 1.80, -6, "unripe_lime", "flag"),
    (6, 0.70, 262, 0.165, 0.0125, 83, -25, 1.70, 8, "unripe_lime", "young"),
    (6, 0.48, 320, 0.155, 0.0125, 72, -45, 1.60, -10, "unripe_lime", "young"),
    # one spear straight out of the crown: growth bud
    (1, 0.34, 318, 0.168, 0.0105, 88, -18, 1.75, 14, "unripe_lime", "bud"),
]


def build_unripe(col, root):
    rng = random.Random(20261226)
    objs = []
    tillers = {}
    for idx, bxy, top, rb, rt, mk in UNRIPE_TILLERS:
        t = Tiller(idx, bxy, top, rb, rt, mk)
        tillers[idx] = t
        objs.append(t.build(col, root, "Unripe"))
    infos = []
    for li, (ti, u, az, L, hw, a0, a1, bp, tw, mk, role) in enumerate(UNRIPE_LEAVES):
        t = tillers[ti]
        az_r = math.radians(az)
        # tiny deterministic organic jitter
        L2 = L * (1.0 + rng.uniform(-0.025, 0.025))
        az2 = az + rng.uniform(-4, 4)
        tw2 = tw + rng.uniform(-4, 4)
        a0_2 = a0 + rng.uniform(-2.0, 2.0)
        a1_2 = a1 + rng.uniform(-4.0, 4.0)
        if role == "bud":
            base = Vector((0.004, -0.004, 0.0338))
        else:
            d = Vector((math.cos(az_r), math.sin(az_r), 0.0))
            base = t.point(u) + d * (t.radius(u) * 0.35)
        verts, faces, info = leaf_geo(base, az2, L2, hw, a0_2, a1_2, bp, tw2)
        name = f"GEO_Rice_Unripe_Leaf_{li + 1:02d}_{role.capitalize()}"
        objs.append(new_obj(name, verts, faces, [MAT[mk]], [0] * len(faces), col, root))
        info.update(name=name, role=role, mat=mk, az=round(az2, 2), L=round(L2, 4), a0=round(a0_2, 1), a1=round(a1_2, 1))
        infos.append(info)
    return objs, tillers, infos


# ---------------------------------------------------------------------------
# Mature plant: foliage + panicles
# ---------------------------------------------------------------------------
MATURE_TILLERS = [
    (1, (0.000, 0.006), (0.004, 0.026, 0.432), 0.0078, 0.0040, "ripe_stem"),
    (2, (0.007, -0.006), (0.082, -0.040, 0.410), 0.0074, 0.0038, "ripe_stem"),
    (3, (-0.007, -0.005), (-0.082, -0.034, 0.400), 0.0074, 0.0038, "ripe_stem"),
    (4, (0.009, 0.004), (0.086, 0.068, 0.398), 0.0070, 0.0036, "ripe_stem"),
    (5, (-0.009, 0.003), (-0.092, 0.058, 0.385), 0.0070, 0.0036, "ripe_stem"),
    (6, (0.002, -0.008), (0.010, -0.078, 0.352), 0.0062, 0.0032, "ripe_stem"),
]
MATURE_LEAVES = [
    (1, 0.80, 130, 0.238, 0.0175, 86, -18, 1.80, -12, "ripe_fresh", "flag"),
    (1, 0.62, 0, 0.235, 0.0185, 78, -45, 1.55, 18, "ripe_fresh2", "mid"),
    (1, 0.36, 212, 0.270, 0.0205, 60, -62, 1.50, -14, "ripe_olive", "low"),
    (2, 0.80, 325, 0.225, 0.0165, 85, -20, 1.80, 10, "ripe_lime", "flag"),
    (2, 0.60, 95, 0.215, 0.0170, 80, -32, 1.60, -12, "ripe_fresh", "mid"),
    (2, 0.30, 332, 0.275, 0.0200, 54, -70, 1.45, 14, "ripe_fresh2", "low"),
    (3, 0.80, 215, 0.225, 0.0165, 85, -20, 1.80, -10, "ripe_lime", "flag"),
    (3, 0.60, 100, 0.215, 0.0170, 80, -32, 1.60, 12, "ripe_fresh", "mid"),
    (3, 0.30, 208, 0.285, 0.0205, 54, -70, 1.45, -14, "ripe_deep", "low"),
    (4, 0.62, 15, 0.225, 0.0180, 72, -48, 1.55, 12, "ripe_fresh2", "mid"),
    (4, 0.34, 58, 0.245, 0.0195, 58, -60, 1.50, -10, "ripe_olive", "low"),
    (4, 0.78, 145, 0.210, 0.0160, 84, -18, 1.80, -8, "ripe_fresh", "flag"),
    (5, 0.62, 165, 0.225, 0.0180, 72, -50, 1.55, -12, "ripe_fresh2", "mid"),
    (5, 0.34, 130, 0.240, 0.0195, 58, -62, 1.50, 10, "ripe_olive", "low"),
    (5, 0.78, 20, 0.205, 0.0158, 84, -18, 1.80, 8, "ripe_fresh", "flag"),
    (6, 0.76, 270, 0.190, 0.0145, 83, -28, 1.75, 8, "ripe_lime", "flag"),
    (6, 0.42, 235, 0.205, 0.0165, 68, -52, 1.60, -12, "ripe_fresh", "low"),
]
# Panicle rows: (tiller, theta_deg, Lr, e0, e1, p_e, twist_deg, n_branches, Lmax, b_start, b_end, grain_len, grain_rad)
MATURE_PANICLES = [
    (1, 32, 0.285, 78, -108, 1.00, 22, 10, 0.088, 0.33, 0.975, 0.0272, 0.0086),
    (2, -14, 0.300, 76, -110, 1.00, -15, 11, 0.094, 0.33, 0.975, 0.0278, 0.0088),
    (3, 196, 0.300, 76, -110, 1.00, 15, 11, 0.092, 0.33, 0.975, 0.0276, 0.0087),
    (4, 70, 0.275, 76, -102, 1.00, 12, 9, 0.080, 0.36, 0.97, 0.0260, 0.0081),
    (5, 150, 0.280, 76, -104, 1.00, -12, 9, 0.082, 0.36, 0.97, 0.0260, 0.0081),
    (6, 243, 0.235, 74, -112, 1.00, 10, 8, 0.070, 0.38, 0.97, 0.0252, 0.0078),
]


def grain_into(verts, faces, fmats, origin, axis, length, radius, material_index, roll=0.0, sides=6):
    a = Vector(axis).normalized()
    ref = Vector((1, 0, 0)) if abs(a.x) < 0.85 else Vector((0, 1, 0))
    u = ref.cross(a).normalized()
    v = a.cross(u)
    base = len(verts)
    prof_v = [0.055, 0.20, 0.44, 0.68, 0.875]
    prof_r = [0.50, 0.86, 1.0, 0.86, 0.50]
    for pv, pr in zip(prof_v, prof_r):
        c = Vector(origin) + a * (pv * length)
        for s in range(sides):
            ang = 2 * math.pi * s / sides + roll
            # slightly flattened on two opposite sides for a rice-husk cross-section
            rr = radius * pr * (1.0 + 0.06 * math.cos(2 * ang))
            verts.append(tuple(c + u * (math.cos(ang) * rr) + v * (math.sin(ang) * rr)))
    bottom = len(verts)
    verts.append(tuple(Vector(origin) - a * (0.025 * length)))
    top = len(verts)
    verts.append(tuple(Vector(origin) + a * (1.035 * length)))
    for i in range(len(prof_v) - 1):
        for s in range(sides):
            faces.append((base + i * sides + s, base + i * sides + (s + 1) % sides,
                          base + (i + 1) * sides + (s + 1) % sides, base + (i + 1) * sides + s))
            fmats.append(material_index)
    last = base + (len(prof_v) - 1) * sides
    for s in range(sides):
        faces.append((bottom, base + (s + 1) % sides, base + s))
        fmats.append(material_index)
        faces.append((last + s, last + (s + 1) % sides, top))
        fmats.append(material_index)


def build_panicle(ti, pid, tiller, prm, col, root, rng, grain_counter):
    (ti_r, theta_d, Lr, e0, e1, pe, tw, nb, Lmax, b0, b1, glen, grad) = prm
    P0 = tiller.p2.copy()
    theta0 = math.radians(theta_d)
    twr = math.radians(tw)
    e0r, e1r = math.radians(e0), math.radians(e1)
    N = 160
    cum = [Vector((0, 0, 0))]
    rachis_rings = 14
    for i in range(N):
        t = (i + 0.5) / N
        ang = e0r + (e1r - e0r) * (t ** pe)
        h = theta0 + twr * t
        vel = Vector((math.cos(ang) * math.cos(h), math.cos(ang) * math.sin(h), math.sin(ang)))
        cum.append(cum[-1] + vel * (Lr / N))

    def rpos(t):
        x = max(0.0, min(1.0, t)) * N
        i = min(int(x), N - 1)
        return P0 + cum[i].lerp(cum[i + 1], x - i)

    def rtan(t):
        ang = e0r + (e1r - e0r) * (t ** pe)
        h = theta0 + twr * t
        return Vector((math.cos(ang) * math.cos(h), math.cos(ang) * math.sin(h), math.sin(ang))).normalized()

    # --- rachis tube ---
    stalk_verts, stalk_faces, stalk_fm = [], [], []
    rus = [0.0, 0.055, 0.12, 0.20, 0.29, 0.39, 0.49, 0.59, 0.69, 0.78, 0.86, 0.93, 0.98, 1.0]
    rpts = [rpos(u) for u in rus]
    rr0, rr1 = 0.0054, 0.0024
    rrad = [rr0 + (rr1 - rr0) * (u ** 0.85) for u in rus]
    tube_into(stalk_verts, stalk_faces, stalk_fm, rpts, rrad, 6, 0, cap_start=True, apex_end=True, apex_len=0.0040)
    # --- branches + grains ---
    grain_verts, grain_faces, grain_fm = [], [], []
    k_lat = Vector((-math.sin(theta0), math.cos(theta0), 0.0))
    n_branch = nb
    for bi in range(n_branch):
        q = (bi + 0.5) / n_branch
        u = b0 + (b1 - b0) * q
        side = 1.0 if bi % 2 == 0 else -1.0
        Lb = Lmax * (0.40 + 0.60 * (math.sin(math.pi * (q ** 0.86)) ** 0.85))
        Lb *= rng.uniform(0.95, 1.05)
        B0 = rpos(u)
        Tr = rtan(u)
        D0 = (Tr * 0.62 + k_lat * (side * 0.95) + Z * (-0.12)).normalized()
        B1 = B0 + D0 * (Lb * 0.50)
        B2 = B0 + D0 * (Lb * 0.60) + Z * (-Lb * 0.46)
        bts = [0.0, 0.20, 0.42, 0.64, 0.83, 1.0]
        bpts = [quad_bezier(B0, B1, B2, t) for t in bts]
        brad = [0.0029 + (0.0013 - 0.0029) * t for t in bts]
        tube_into(stalk_verts, stalk_faces, stalk_fm, bpts, brad, 4, 0, cap_start=True, apex_end=False)

        def bpoint(t):
            return quad_bezier(B0, B1, B2, t)

        def btan(t):
            return (((B1 - B0) * (2 * (1 - t)) + (B2 - B1) * (2 * t))).normalized()

        if Lb >= 0.072:
            attaches = [(0.40, "lat"), (0.69, "lat"), (0.985, "term")]
        elif Lb >= 0.048:
            attaches = [(0.56, "lat"), (0.985, "term")]
        else:
            attaches = [(0.985, "term")]
        for gi, (bt, kind) in enumerate(attaches):
            Tb = btan(bt)
            sv = Tb.cross(Z)
            if sv.length < 1e-4:
                sv = k_lat.copy()
            sv.normalize()
            gsign = side if (gi % 2 == 0) else -side
            if kind == "term":
                axis = (Tb * 0.72 + Z * (-0.38) + sv * (gsign * 0.16)).normalized()
            else:
                axis = (Tb * 0.58 + sv * (gsign * 0.66) + Z * (-0.30)).normalized()
            gl = glen * rng.uniform(0.93, 1.07) * (1.04 if kind == "term" else 1.0)
            gr = grad * rng.uniform(0.93, 1.06)
            origin = bpoint(bt) - axis * (0.10 * gl)
            # colour: terminals pop lighter, laterals alternate gold / amber / light
            if kind == "term":
                mi = 2 if (bi + pid) % 3 == 0 else 0
            else:
                pat = (bi * 2 + gi + pid) % 5
                mi = 0 if pat in (0, 3) else (1 if pat in (1, 4) else 2)
            grain_into(grain_verts, grain_faces, grain_fm, origin, axis, gl, gr, mi, roll=rng.uniform(-0.28, 0.28))
            grain_counter["n"] += 1
    mat_stalk = [MAT["ripe_straw"]]
    mat_grains = [MAT["ripe_gold"], MAT["ripe_amber"], MAT["ripe_light"]]
    o1 = new_obj(f"GEO_Rice_Mature_Panicle_{pid:02d}_Stalk", stalk_verts, stalk_faces, mat_stalk, stalk_fm, col, root)
    o2 = new_obj(f"GEO_Rice_Mature_Panicle_{pid:02d}_Grains", grain_verts, grain_faces, mat_grains, grain_fm, col, root)
    # measurements
    peak = max(p.z for p in cum) + P0.z
    tip = rpos(1.0)
    return [o1, o2], {"id": pid, "tiller": ti, "peak_z": peak, "tip": tuple(tip), "Lr": Lr, "theta": theta_d}


def build_mature(col, root):
    rng = random.Random(20261227)
    objs = []
    tillers = {}
    for idx, bxy, top, rb, rt, mk in MATURE_TILLERS:
        t = Tiller(idx, bxy, top, rb, rt, mk)
        tillers[idx] = t
        objs.append(t.build(col, root, "Mature"))
    infos = []
    for li, (ti, u, az, L, hw, a0, a1, bp, tw, mk, role) in enumerate(MATURE_LEAVES):
        t = tillers[ti]
        az_r = math.radians(az)
        L2 = L * (1.0 + rng.uniform(-0.025, 0.025))
        az2 = az + rng.uniform(-4, 4)
        tw2 = tw + rng.uniform(-4, 4)
        a0_2 = a0 + rng.uniform(-2.0, 2.0)
        a1_2 = a1 + rng.uniform(-4.0, 4.0)
        d = Vector((math.cos(az_r), math.sin(az_r), 0.0))
        base = t.point(u) + d * (t.radius(u) * 0.35)
        verts, faces, info = leaf_geo(base, az2, L2, hw, a0_2, a1_2, bp, tw2)
        name = f"GEO_Rice_Mature_Leaf_{li + 1:02d}_{role.capitalize()}"
        objs.append(new_obj(name, verts, faces, [MAT[mk]], [0] * len(faces), col, root))
        info.update(name=name, role=role, mat=mk, az=round(az2, 2), L=round(L2, 4), a0=round(a0_2, 1), a1=round(a1_2, 1))
        infos.append(info)
    pinfos = []
    gc = {"n": 0}
    for pid, prm in enumerate(MATURE_PANICLES, start=1):
        ti = prm[0]
        pobjs, pinfo = build_panicle(ti, pid, tillers[ti], prm, col, root, rng, gc)
        objs.extend(pobjs)
        pinfos.append(pinfo)
    return objs, tillers, infos, pinfos, gc["n"]


# ---------------------------------------------------------------------------
# Studio (kept in .blend for reproducible preview renders; never exported to GLB)
# ---------------------------------------------------------------------------
STUDIO = {}


def make_studio_material(name, hexcol, roughness, emission_strength=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    rgba = hex_rgba(hexcol)
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Specular IOR Level"].default_value = 0.2
    if emission_strength > 0:
        bsdf.inputs["Emission Color"].default_value = rgba
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    return m


def look_at(obj, target):
    d = Vector(target) - obj.location
    obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def build_studio(scene):
    col = bpy.data.collections.new("STUDIO")
    scene.collection.children.link(col)
    # world: soft warm ambient
    world = bpy.data.worlds.new("WORLD_Rice_Studio")
    world.use_nodes = True
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.88, 0.84, 0.78, 1.0)
    bg.inputs["Strength"].default_value = 0.26
    STUDIO["world"] = world
    # seamless cyclorama (floor sweeping up to a back wall)
    mat_cyc = make_studio_material("MAT_Studio_Cyc_WarmSand", "#D8B79D", 0.82)
    prof = []
    prof.append((-4.0, 0.0))
    prof.append((0.85, 0.0))
    R = 0.85
    for i in range(1, 13):
        a = math.pi / 2 * i / 12
        prof.append((0.85 + R * math.sin(a), R * (1 - math.cos(a))))
    prof.append((0.85 + R, 4.0))
    verts, faces = [], []
    W = 5.0
    for y, z in prof:
        verts.append((-W, y, z))
        verts.append((W, y, z))
    for i in range(len(prof) - 1):
        faces.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    cyc = new_obj("STUDIO_Cyclorama", verts, faces, [mat_cyc], [0] * len(faces), col, None)
    for p in cyc.data.polygons:
        p.use_smooth = True
    STUDIO["cyc"] = cyc
    # camera
    cam_data = bpy.data.cameras.new("STUDIO_Camera")
    cam_data.lens = 75.0
    cam_data.sensor_width = 36.0
    cam_data.clip_start = 0.05
    cam_data.clip_end = 50.0
    cam = bpy.data.objects.new("STUDIO_Camera", cam_data)
    col.objects.link(cam)
    cam.location = (0.55, -1.42, 0.66)
    look_at(cam, (0.0, 0.0, 0.235))
    scene.camera = cam
    STUDIO["camera"] = cam
    # key sun (warm, crisp-ish shadow)
    ld = bpy.data.lights.new("STUDIO_Key_Sun", "SUN")
    ld.energy = 2.25
    ld.angle = math.radians(4.5)
    ld.color = (1.0, 0.93, 0.84)
    lo = bpy.data.objects.new("STUDIO_Key_Sun", ld)
    col.objects.link(lo)
    lo.location = (-1.2, -1.6, 2.0)
    look_at(lo, (0.06, 0.02, 0.20))
    STUDIO["sun"] = lo
    # large warm bounce from the left-front, low energy
    ld2 = bpy.data.lights.new("STUDIO_Fill_Area", "AREA")
    ld2.shape = "DISK"
    ld2.size = 1.6
    ld2.energy = 17.0
    ld2.color = (1.0, 0.90, 0.80)
    lo2 = bpy.data.objects.new("STUDIO_Fill_Area", ld2)
    col.objects.link(lo2)
    lo2.location = (1.4, -1.3, 0.85)
    look_at(lo2, (0.0, 0.0, 0.24))
    STUDIO["fill"] = lo2
    # cool-ish rim from behind right
    ld3 = bpy.data.lights.new("STUDIO_Rim_Area", "AREA")
    ld3.shape = "DISK"
    ld3.size = 0.8
    ld3.energy = 42.0
    ld3.color = (1.0, 0.95, 0.84)
    lo3 = bpy.data.objects.new("STUDIO_Rim_Area", ld3)
    col.objects.link(lo3)
    lo3.location = (0.9, 1.05, 0.95)
    look_at(lo3, (0.0, 0.0, 0.27))
    STUDIO["rim"] = lo3
    # render settings
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 256
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.012
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPTIX"
    except Exception:
        pass
    scene.cycles.max_bounces = 8
    scene.cycles.glossy_bounces = 4
    scene.cycles.transmission_bounces = 2
    scene.render.resolution_x = 2400
    scene.render.resolution_y = 2400
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "Standard"
    try:
        scene.view_settings.look = "None"
    except Exception as e:
        print("look not set:", e)
    scene.view_settings.exposure = -0.40
    return col


# ---------------------------------------------------------------------------
# Export helpers
# ---------------------------------------------------------------------------
def build_export_copy(root, name, include_base, export_col, z_shift=0.0):
    verts, faces, fmats, mats = [], [], [], []
    mat_idx = {}
    for o in sorted(root.children, key=lambda c: c.name):
        if o.type != "MESH":
            continue
        is_base = "_Paddy_" in o.name
        if is_base and not include_base:
            continue
        base = len(verts)
        mw = o.matrix_world
        for v in o.data.vertices:
            p = mw @ v.co
            verts.append((p.x, p.y, p.z + z_shift))
        slots = [s.material for s in o.material_slots]
        local_remap = []
        for m in slots:
            if m.name not in mat_idx:
                mat_idx[m.name] = len(mats)
                mats.append(m)
            local_remap.append(mat_idx[m.name])
        for p in o.data.polygons:
            faces.append(tuple(base + i for i in p.vertices))
            fmats.append(local_remap[p.material_index])
    mesh = bpy.data.meshes.new(name + "_mesh")
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    for m in mats:
        mesh.materials.append(m)
    for p, mi in zip(mesh.polygons, fmats):
        p.material_index = mi
        p.use_smooth = False
    obj = bpy.data.objects.new(name, mesh)
    export_col.objects.link(obj)
    return obj


def export_glb(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=path, export_format="GLB", use_selection=True, export_apply=True,
        export_yup=True, export_animations=False, export_cameras=False, export_lights=False,
        export_materials="EXPORT", export_texcoords=False, export_normals=True,
        export_extras=False, export_attributes=False, export_tangents=False,
    )


def mesh_stats(objs):
    verts = tris = 0
    mats = set()
    bbmin = [1e9] * 3
    bbmax = [-1e9] * 3
    for o in objs:
        me = o.data
        me.calc_loop_triangles()
        verts += len(me.vertices)
        tris += len(me.loop_triangles)
        for s in o.material_slots:
            if s.material:
                mats.add(s.material.name)
        for v in me.vertices:
            p = o.matrix_world @ v.co
            for k in range(3):
                bbmin[k] = min(bbmin[k], p[k])
                bbmax[k] = max(bbmax[k], p[k])
    return {"verts": verts, "tris": tris, "materials": sorted(mats),
            "bbox_min": [round(x, 5) for x in bbmin], "bbox_max": [round(x, 5) for x in bbmax],
            "size": [round(bbmax[k] - bbmin[k], 5) for k in range(3)]}


def object_stats(o):
    me = o.data
    me.calc_loop_triangles()
    return {"name": o.name, "verts": len(me.vertices), "tris": len(me.loop_triangles),
            "materials": [s.material.name for s in o.material_slots if s.material]}


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = "Rice_Studio"
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    scene.unit_settings.length_unit = "METERS"
    os.makedirs(OUT, exist_ok=True)
    for key, (hx, rough) in PALETTE.items():
        make_material(key, hx, rough)
    col_u = bpy.data.collections.new("RICE_Unripe")
    col_m = bpy.data.collections.new("RICE_Mature")
    col_x = bpy.data.collections.new("EXPORT_TEMP")
    for c in (col_u, col_m, col_x):
        scene.collection.children.link(c)
    root_u = bpy.data.objects.new("RICE_Unripe_Root", None)
    root_u.empty_display_type = "PLAIN_AXES"
    root_u.empty_display_size = 0.07
    col_u.objects.link(root_u)
    root_m = bpy.data.objects.new("RICE_Mature_Root", None)
    root_m.empty_display_type = "PLAIN_AXES"
    root_m.empty_display_size = 0.07
    col_m.objects.link(root_m)
    root_u.location = (-SHOWCASE_X, 0.0, 0.0)
    root_m.location = (SHOWCASE_X, 0.0, 0.0)

    base_u = build_paddy("Unripe", col_u, root_u)
    base_m = build_paddy("Mature", col_m, root_m)
    u_objs, u_till, u_infos = build_unripe(col_u, root_u)
    m_objs, m_till, m_infos, p_infos, grain_count = build_mature(col_m, root_m)
    bpy.context.view_layer.update()
    studio = build_studio(scene)
    bpy.context.view_layer.update()

    report = {"blender": bpy.app.version_string, "palette": {k: {"srgb": v[0], "roughness": v[1]} for k, v in PALETTE.items()},
              "unripe": {"leaf_tips": u_infos}, "mature": {"leaf_tips": m_infos, "panicles": p_infos, "grain_count": grain_count},
              "exports": {}, "parts": {}}
    # per-part canonical stats (roots at showcase offset -> use local coords for bbox)
    def stage_report(root, objs, all_objs):
        loc = root.location.copy()
        root.location = (0, 0, 0)
        bpy.context.view_layer.update()
        st = mesh_stats(all_objs)
        parts = [object_stats(o) for o in all_objs]
        root.location = loc
        bpy.context.view_layer.update()
        return st, parts

    all_u = base_u + u_objs
    all_m = base_m + m_objs
    st_u, pr_u = stage_report(root_u, u_objs, all_u)
    st_m, pr_m = stage_report(root_m, m_objs, all_m)
    report["parts"]["Unripe"] = pr_u
    report["parts"]["Mature"] = pr_m
    report["exports"]["Unripe"] = {}
    report["exports"]["Mature"] = {}

    for stage, root, plant_objs, all_objs, st in (
            ("Unripe", root_u, u_objs, all_u, st_u), ("Mature", root_m, m_objs, all_m, st_m)):
        saved = root.location.copy()
        root.location = (0, 0, 0)
        bpy.context.view_layer.update()
        # paddy variant
        name_p = f"SM_Rice_{stage}_Paddy"
        obj_p = build_export_copy(root, name_p, True, col_x)
        export_glb(obj_p, os.path.join(OUT, name_p + ".glb"))
        sp = mesh_stats([obj_p])
        report["exports"][stage]["paddy"] = sp
        # clump-only variant: drop lowest plant vertex to Z=0
        zmin = min((o.matrix_world @ v.co).z for o in plant_objs for v in o.data.vertices)
        name_c = f"SM_Rice_{stage}_Clump"
        obj_c = build_export_copy(root, name_c, False, col_x, z_shift=-zmin)
        export_glb(obj_c, os.path.join(OUT, name_c + ".glb"))
        sc = mesh_stats([obj_c])
        sc["z_shift_applied"] = round(-zmin, 5)
        report["exports"][stage]["clump"] = sc
        for o in (obj_p, obj_c):
            me = o.data
            bpy.data.objects.remove(o, do_unlink=True)
            bpy.data.meshes.remove(me)
        root.location = saved
        bpy.context.view_layer.update()

    # concise console summary
    for stage, st in (("Unripe", st_u), ("Mature", st_m)):
        print(f"[RICE] {stage} source: verts={st['verts']} tris={st['tris']} bbox={st['bbox_min']}..{st['bbox_max']} size={st['size']}")
        for var in ("paddy", "clump"):
            e = report["exports"][stage][var]
            print(f"[RICE] {stage} {var}: verts={e['verts']} tris={e['tris']} bbox={e['bbox_min']}..{e['bbox_max']} size={e['size']}")
    print(f"[RICE] mature grain count = {grain_count}")
    for st, infos in (("Unripe", u_infos), ("Mature", m_infos)):
        print(f"[RICE] {st} leaves:")
        for i in infos:
            print(f"   {i['name']}: tip_z={i['tip_z']:.4f} tip_xy=({i['tip_xy'][0]:.3f},{i['tip_xy'][1]:.3f}) peak_z={i['peak_z']:.4f} a0={i['a0']} a1={i['a1']} L={i['L']}")
    for p in p_infos:
        print(f"[RICE] panicle {p['id']}: peak_z={p['peak_z']:.4f} tip=({p['tip'][0]:.3f},{p['tip'][1]:.3f},{p['tip'][2]:.3f})")

    # embed a short readme inside the .blend
    txt = bpy.data.texts.new("README_RICE")
    txt.write(
        "AI Town - player-grown rice art (original, CC0)\n"
        "Collections: RICE_Unripe, RICE_Mature (roots offset +/-0.27 m only for side-by-side viewing), STUDIO.\n"
        "Each RICE_*_Root parent owns the editable parts in canonical coordinates (origin = ground centre).\n"
        "Regenerate: Tools/BlenderArt/Rice/rice_build.py (geometry + GLB export), rice_render.py (previews).\n"
        "Units: metres, +Z up, front = -Y. Flat material colours only, no textures.\n"
    )
    os.makedirs(OUT, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=BLEND, compress=True)
    with open(STATS, "w", encoding="utf-8") as f:
        json.dump(report, f, ensure_ascii=False, indent=2)
    print("[RICE] saved", BLEND)
    print("[RICE] stats", STATS)


if __name__ == "__main__":
    main()
