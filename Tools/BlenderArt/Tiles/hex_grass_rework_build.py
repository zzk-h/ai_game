# P12 Art rework pilot: original soft toy-figurine "hex_grass" tile. Raw KayKit tile stays untouched; footprint locked to
# flat-to-flat 200 cm x point-to-point 230.94 cm, top plateau z=0, outer chamfer edge at z=-5.2 cm, skirt down to -1 m.
# Adds rounded clay lip, hand-painted meadow top material, embossed stitch line, mini grass relief tufts, daisies, clover,
# pebbles, a tiny mushroom & fallen leaf. Blender 5.2.3 LTS lookdev source only (not yet UE-ready / not baked textures).
# Run: blender.exe -b --factory-startup --python Tools/BlenderArt/Tiles/hex_grass_rework_build.py
import bpy, bmesh, os, math, json, random
from mathutils import Vector

ROOT = r"D:\ai_game"
OUT = os.path.join(ROOT, "Saved", "Review", "TileRework", "HexGrass_Rework")
os.makedirs(OUT, exist_ok=True)
RAW = os.path.join(ROOT, "Art", "KayKit", "MedievalHexagon", "addons", "kaykit_medieval_hexagon_pack", "Assets", "gltf", "tiles", "base", "hex_grass.gltf")
FARMER_BLEND = os.path.join(ROOT, "Saved", "Review", "CharacterRework", "Farmer_Rework", "Farmer_Figurine_v1.blend")
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
sc.unit_settings.scale_length = 1.0
TILE_COL = bpy.data.collections.new("TILE_HexGrass_Rework_v1")
sc.collection.children.link(TILE_COL)
STUDIO_COL = bpy.data.collections.new("STUDIO_RenderRig")
sc.collection.children.link(STUDIO_COL)

# ---------------------------------------------------------------- palette / materials
def srgb(hexstr, a=1.0):
    h = hexstr.lstrip("#"); out = []
    for i in (0, 2, 4):
        c = int(h[i:i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return (*out, a)


def make_mat(name, hexcol, rough=0.55, metal=0.0, spec=0.35, emis=None, emis_strength=1.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = srgb(hexcol)
    b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal
    if "Specular IOR Level" in b.inputs: b.inputs["Specular IOR Level"].default_value = spec
    if "Coat Weight" in b.inputs: b.inputs["Coat Weight"].default_value = 0.0
    if emis and "Emission Color" in b.inputs:
        b.inputs["Emission Color"].default_value = srgb(emis); b.inputs["Emission Strength"].default_value = emis_strength
    return m


def make_gradient_mat(name, stops, scale=7.0, rough=0.5, bump_scale=120.0, bump_strength=0.16, coords="Object"):
    """ColorRamp gradient driven by noise (x,y,z) -> hand-painted clay feel. stops: [(pos,hex),...]."""
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; bs = nt.nodes.get("Principled BSDF")
    bs.inputs["Roughness"].default_value = rough
    tc = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise"); noise.noise_dimensions = '3D'
    noise.inputs["Scale"].default_value = scale; noise.inputs["Detail"].default_value = 3.0; noise.inputs["Roughness"].default_value = 0.55
    nt.links.new(tc.outputs[coords], noise.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    el = ramp.color_ramp.elements
    el[0].position = stops[0][0]; el[0].color = srgb(stops[0][1])
    el[1].position = stops[-1][0]; el[1].color = srgb(stops[-1][1])
    for pos, hx in stops[1:-1]:
        e = el.new(pos); e.color = srgb(hx)
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bs.inputs["Base Color"])
    if bump_scale > 0:
        n2 = nt.nodes.new("ShaderNodeTexNoise"); n2.inputs["Scale"].default_value = bump_scale; n2.inputs["Detail"].default_value = 2.0
        nt.links.new(tc.outputs[coords], n2.inputs["Vector"])
        bp = nt.nodes.new("ShaderNodeBump"); bp.inputs["Strength"].default_value = bump_strength; bp.inputs["Distance"].default_value = 0.006
        nt.links.new(n2.outputs["Fac"], bp.inputs["Height"]); nt.links.new(bp.outputs["Normal"], bs.inputs["Normal"])
    return m


M = {}
M["top"] = make_gradient_mat("HexGrass_Top_HandPaintedMeadow", [(0.24, "#4F8349"), (0.43, "#72A552"), (0.60, "#91BD5D"), (0.80, "#B4D36A")], scale=1.9, rough=0.48, bump_scale=150.0, bump_strength=0.18)
M["lip"] = make_mat("HexGrass_Lip_PaleLimeClay", "#CFE094", rough=0.40, spec=0.45)
M["chamfer"] = make_gradient_mat("HexGrass_Chamfer_MossClay", [(0.30, "#4A7442"), (0.52, "#66934D"), (0.78, "#86AF5B")], scale=5.5, rough=0.48, bump_scale=90.0, bump_strength=0.12)
M["earth_top"] = make_mat("HexGrass_Skirt_MossShadow", "#3F5B35", rough=0.62)
M["earth"] = make_gradient_mat("HexGrass_Skirt_WarmEarth", [(0.28, "#3D2A1D"), (0.55, "#5B3E2A"), (0.78, "#7B583B")], scale=6.0, rough=0.72, bump_scale=70.0, bump_strength=0.22)
M["seam"] = make_mat("HexGrass_EmbossedStitch_PaleLime", "#DDE9A3", rough=0.52)
M["blade_a"] = make_mat("TileTuft_Leaf_FreshLime", "#9CCB56", rough=0.48, spec=0.42)
M["blade_b"] = make_mat("TileTuft_Leaf_DeepGreen", "#4F8F47", rough=0.5, spec=0.36)
M["blade_c"] = make_mat("TileTuft_Leaf_MossOlive", "#769F4D", rough=0.5, spec=0.38)
M["blade_d"] = make_mat("TileTuft_Leaf_GoldenTip", "#C9D96A", rough=0.48, spec=0.42)
M["stem"] = make_mat("TileDetail_StemGreen", "#4F7D3F", rough=0.55)
M["petal"] = make_mat("TileDetail_DaisyPetalIvory", "#FFF7E8", rough=0.45, spec=0.4)
M["petal_y"] = make_mat("TileDetail_YellowPetal", "#F6D85C", rough=0.45)
M["center_y"] = make_mat("TileDetail_PollenGold", "#E9AE3B", rough=0.42)
M["clover"] = make_mat("TileDetail_CloverGreen", "#5FA057", rough=0.48, spec=0.4)
M["clover_light"] = make_mat("TileDetail_CloverLightMark", "#A6CF82", rough=0.5)
M["pebble_a"] = make_mat("TileDetail_PebbleWarmGrey", "#B9AEA6", rough=0.62)
M["pebble_b"] = make_mat("TileDetail_PebbleRoseGrey", "#BFA79D", rough=0.6)
M["pebble_c"] = make_mat("TileDetail_PebbleBlueGrey", "#98A3A5", rough=0.58)
M["mush_stem"] = make_mat("TileDetail_MushroomStem", "#F1E2C4", rough=0.55)
M["mush_cap"] = make_mat("TileDetail_MushroomCapCoral", "#D86550", rough=0.42, spec=0.42)
M["mush_dot"] = make_mat("TileDetail_MushroomDot", "#FFF4DC", rough=0.45)
M["leaf_fallen"] = make_mat("TileDetail_FallenLeafOchre", "#D7A046", rough=0.55)
M["leaf_fallen_dark"] = make_mat("TileDetail_FallenLeafVein", "#A97530", rough=0.58)

# ---------------------------------------------------------------- tile base geometry (closed manifold hex plate)
SEG = 48
HEX_CHAMFER_DEPTH = 0.052
# rings: (inradius, z, material band for the band reaching this ring)
RINGS = [
    (0.14, 0.0), (0.34, 0.0), (0.55, 0.0), (0.72, 0.0), (0.84, 0.0), (0.895, 0.0),
    # raised soft clay lip (starts at the edge of the safe flat plateau r_in 0.895 -> 10.5 cm from boundary)
    (0.903, 0.0030), (0.911, 0.0058), (0.919, 0.0068), (0.927, 0.0056), (0.935, 0.0028), (0.942, 0.0002),
]
# convex quarter-round chamfer from lip foot r=0.944 out to the exact original hex boundary r=1.0 at z=-0.052
for a in (12, 24, 36, 48, 60, 72, 84, 90):
    ar = math.radians(a)
    RINGS.append((0.944 + 0.056 * math.sin(ar), -HEX_CHAMFER_DEPTH * (1.0 - math.cos(ar))))
# outer skirt, slightly tapering below the visible edge, down to the original -1.0 m bottom
# straight vertical skirt at the exact original inradius 1.0 (so mixed raw/reworked tiles still meet flush), soft rounded bottom edge
RINGS += [(1.0, -0.064), (1.0, -0.085), (1.0, -0.14), (1.0, -0.22), (1.0, -0.45), (1.0, -0.72), (1.0, -0.93), (0.990, -0.982), (0.955, -0.998), (0.88, -1.0), (0.58, -1.0), (0.30, -1.0)]
LIP_START_BAND = 5          # bands [0..4] are plateau, band index reaching ring i -> see builder
CHAMFER_START_BAND = 11     # ring index 11 is r_in=0.942 foot; band 11->12 starts chamfer
SIDE_START_BAND = 20        # band reaching ring 20 is first outer skirt ring


def hex_ring_xy(r_in, j):
    th = 2.0 * math.pi * j / SEG
    # snap to hex perimeter: radius along ray for hex with given inradius
    a = ((th + math.pi / 6.0) % (math.pi / 3.0)) - math.pi / 6.0
    rad = r_in / math.cos(a)
    return rad * math.cos(th), rad * math.sin(th)


def build_hex_plate():
    verts = []; faces = []; mats = []
    center_top = len(verts); verts.append((0.0, 0.0, 0.0))
    ring_start = []
    for (r, z) in RINGS:
        ring_start.append(len(verts))
        for j in range(SEG):
            x, y = hex_ring_xy(r, j); verts.append((x, y, z))
    center_bottom = len(verts); verts.append((0.0, 0.0, -1.0))
    n = len(RINGS)
    # center fan top
    for j in range(SEG):
        faces.append((center_top, ring_start[0] + j, ring_start[0] + (j + 1) % SEG)); mats.append(0)
    for i in range(n - 1):
        # material band: plateau 0, lip 1, chamfer 2, upper skirt 3, deep earth 4
        if i < LIP_START_BAND: mi = 0
        elif i < CHAMFER_START_BAND: mi = 1
        elif i < SIDE_START_BAND: mi = 2
        elif i < SIDE_START_BAND + 2: mi = 3
        else: mi = 4
        for j in range(SEG):
            a = ring_start[i] + j; b = ring_start[i] + (j + 1) % SEG
            c = ring_start[i + 1] + (j + 1) % SEG; d = ring_start[i + 1] + j
            faces.append((a, b, c, d)); mats.append(mi)
    # center fan bottom (dark earth)
    for j in range(SEG):
        faces.append((center_bottom, ring_start[-1] + (j + 1) % SEG, ring_start[-1] + j)); mats.append(4)
    me = bpy.data.meshes.new("SM_HexGrass_Rework_v1_mesh"); me.from_pydata(verts, [], faces); me.update()
    ob = bpy.data.objects.new("SM_HexGrass_Rework_v1", me); TILE_COL.objects.link(ob)
    for key in ("top", "lip", "chamfer", "earth_top", "earth"):
        me.materials.append(M[key])
    for p, mi in zip(me.polygons, mats):
        p.material_index = mi; p.use_smooth = True
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    return ob


ROOT_EMPTY = bpy.data.objects.new("HEXRework_Root", None); TILE_COL.objects.link(ROOT_EMPTY)
ROOT_EMPTY.empty_display_size = 0.15
plate = build_hex_plate(); plate.parent = ROOT_EMPTY


# ---------------------------------------------------------------- generic detail builders
def link_tile(o):
    for c in list(o.users_collection): c.objects.unlink(o)
    TILE_COL.objects.link(o); o.parent = ROOT_EMPTY; return o


def ell(name, loc, scale, mat, rot=(0, 0, 0), seg=24, rings=14, smooth=True):
    # keep the small relief props light: softly simplified spheres (still smooth-shaded)
    seg = max(6, int(round(seg * 0.62))); rings = max(4, int(round(rings * 0.62)))
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=rings, radius=1.0, location=loc)
    o = bpy.context.object; o.name = name; o.scale = scale; o.rotation_euler = [math.radians(a) for a in rot]
    o.data.materials.append(mat)
    if smooth:
        for p in o.data.polygons: p.use_smooth = True
    link_tile(o); return o


def torus(name, loc, major, minor, mat, rot=(0, 0, 0), scale=(1, 1, 1), mseg=48, nseg=10):
    bpy.ops.mesh.primitive_torus_add(major_radius=major, minor_radius=minor, major_segments=mseg, minor_segments=nseg, location=loc)
    o = bpy.context.object; o.name = name; o.rotation_euler = [math.radians(a) for a in rot]; o.scale = scale
    o.data.materials.append(mat)
    for p in o.data.polygons: p.use_smooth = True
    link_tile(o); return o


def cyl(name, p0, p1, r0, mat, r1=None, seg=12):
    p0 = Vector(p0); p1 = Vector(p1); d = p1 - p0; mid = (p0 + p1) * 0.5
    bpy.ops.mesh.primitive_cone_add(vertices=seg, radius1=r0, radius2=r0 if r1 is None else r1, depth=d.length, location=mid)
    o = bpy.context.object; o.name = name; o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = d.to_track_quat('Z', 'Y')
    o.data.materials.append(mat)
    for p in o.data.polygons: p.use_smooth = True
    link_tile(o); return o


def catmull(pts, samples=8):
    pts = [Vector(p) for p in pts]; n = len(pts); res = []
    for i in range(n - 1):
        p0 = pts[max(i - 1, 0)]; p1 = pts[i]; p2 = pts[i + 1]; p3 = pts[min(i + 2, n - 1)]
        for k in range(samples):
            t = k / samples; t2 = t * t; t3 = t2 * t
            res.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    res.append(pts[-1]); return res


def sweep(name, path, halfw, halft, normals, mat, sides=6, close=False, link=True):
    n = len(path); verts = []; faces = []
    for i in range(n):
        p = Vector(path[i])
        if close: tan = Vector(path[(i + 1) % n]) - Vector(path[(i - 1) % n])
        elif i == 0: tan = Vector(path[1]) - p
        elif i == n - 1: tan = p - Vector(path[n - 2])
        else: tan = Vector(path[i + 1]) - Vector(path[i - 1])
        if tan.length < 1e-9: tan = Vector((0, 0, 1))
        tan.normalize()
        nm = Vector(normals[i]) if isinstance(normals, list) else Vector(normals)
        nm = nm - tan * nm.dot(tan)
        if nm.length < 1e-6: nm = Vector((0, 0, 1)) - tan * tan.z
        nm.normalize(); side = tan.cross(nm).normalized()
        w = halfw[i] if isinstance(halfw, (list, tuple)) else halfw; t = halft[i] if isinstance(halft, (list, tuple)) else halft
        for j in range(sides):
            a = 2.0 * math.pi * j / sides
            verts.append(tuple(p + side * (max(w, 1e-5) * math.cos(a)) + nm * (max(t, 1e-5) * math.sin(a))))
    segs = n if close else n - 1
    for i in range(segs):
        i2 = (i + 1) % n
        for j in range(sides):
            a = i * sides + j; b = i * sides + (j + 1) % sides; c = i2 * sides + (j + 1) % sides; d = i2 * sides + j
            faces.append((a, b, c, d))
    if not close:
        faces.append(tuple(reversed(range(sides)))); faces.append(tuple((n - 1) * sides + j for j in range(sides)))
    me = bpy.data.meshes.new(name + "_mesh"); me.from_pydata(verts, [], faces); me.update()
    o = bpy.data.objects.new(name, me)
    if link:
        TILE_COL.objects.link(o); o.parent = ROOT_EMPTY
    o.data.materials.append(mat)
    for p in me.polygons: p.use_smooth = True
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    return o


def hex_xy(theta_deg, r_in):
    th = math.radians(theta_deg); a = ((th + math.pi / 6.0) % (math.pi / 3.0)) - math.pi / 6.0
    rad = r_in / math.cos(a); return Vector((rad * math.cos(th), rad * math.sin(th), 0.0))


# embossed hand-stitched hex outline just inside the lip
seam_pts = []
for j in range(144):
    th = 2 * math.pi * j / 144
    a = ((th + math.pi / 6.0) % (math.pi / 3.0)) - math.pi / 6.0
    rad = 0.872 / math.cos(a)
    seam_pts.append(Vector((rad * math.cos(th), rad * math.sin(th), 0.0016)))
sweep("HexGrass_EmbossedStitchLine", seam_pts, [0.0034] * len(seam_pts), [0.0024] * len(seam_pts), [Vector((0, 0, 1))] * len(seam_pts), M["seam"], sides=5, close=True)
# small stitch "dashes" (little seed-stitch dots) along the seam every 15deg — tactile detail
for k in range(24):
    p = hex_xy(k * 15.0 + 7.0, 0.872)
    ell("HexGrass_StitchDash_%02d" % k, (p.x, p.y, 0.0024), (0.0075, 0.0040, 0.0019), M["seam"], rot=(0, 0, k * 15.0 + 7.0 + 90), seg=12, rings=8)

# ---------------------------------------------------------------- mini relief meadow plants along the rim
rng = random.Random(20261226)


def add_relief_tuft(name, theta, r_in, scale=1.0, blades=None, seed=0, hue_shift=0):
    r = random.Random(seed)
    base = hex_xy(theta, r_in); blades = blades or r.randint(4, 6)
    mats = [M["blade_a"], M["blade_b"], M["blade_c"], M["blade_d"]]
    for b in range(blades):
        az = r.uniform(0, 2 * math.pi); length = r.uniform(0.024, 0.046) * scale
        spread = r.uniform(0.016, 0.036) * scale
        bx = base.x + math.cos(az) * r.uniform(0.002, 0.008) * scale; by = base.y + math.sin(az) * r.uniform(0.002, 0.008) * scale
        dx = math.cos(az) * spread; dy = math.sin(az) * spread
        lean = r.uniform(-0.012, 0.012) * scale
        pts = catmull([Vector((bx, by, 0.0005)), Vector((bx + dx * 0.25, by + dy * 0.25, length * 0.48)), Vector((bx + dx * 0.72 + lean, by + dy * 0.72, length * 0.86)), Vector((bx + dx * 1.12 + lean * 1.5, by + dy * 1.12, length))], 3)
        hw = [0.0078 * scale * (1 - 0.90 * (i / (len(pts) - 1)) ** 1.25) for i in range(len(pts))]
        ht = [0.0028 * scale * (1 - 0.65 * (i / (len(pts) - 1))) for i in range(len(pts))]
        nm = [Vector((dx, dy, max(0.01, dx * dx + dy * dy))).normalized()] * len(pts)
        mat = mats[(b + hue_shift) % 3 if b != blades - 1 else 3]
        sweep("%s_Blade%d" % (name, b), pts, hw, ht, nm, mat, sides=5)


tuft_specs = [(18, 0.825, 1.0), (52, 0.795, 0.82), (86, 0.84, 1.08), (118, 0.805, 0.9), (150, 0.85, 1.02), (184, 0.81, 0.86),
              (218, 0.83, 1.04), (252, 0.80, 0.82), (286, 0.84, 1.06), (322, 0.805, 0.9), (346, 0.85, 0.8), (68, 0.74, 0.62), (202, 0.735, 0.66), (300, 0.73, 0.6)]
for i, (th, rr, ss) in enumerate(tuft_specs):
    add_relief_tuft("HexGrass_MiniTuft_%02d" % i, th, rr, ss, seed=100 + i, hue_shift=i % 3)


def add_daisy(name, theta, r_in, size=1.0, petals=7, tilt=18.0, petal_mat=None, center_mat=None, stem_h=None, petal_scale=1.0, center_scale=1.0):
    base = hex_xy(theta, r_in); r = random.Random(int(theta * 13 + r_in * 1000))
    petal_mat = petal_mat or M["petal"]; center_mat = center_mat or M["center_y"]
    h = (0.030 if stem_h is None else stem_h) * size
    # tiny curved stem
    top = Vector((base.x + 0.006 * size, base.y - 0.004 * size, h))
    stem_pts = catmull([Vector((base.x, base.y, 0.0)), Vector((base.x + 0.002 * size, base.y - 0.001 * size, h * 0.55)), top], 3)
    sweep(name + "_Stem", stem_pts, [0.0026 * size] * len(stem_pts), [0.0024 * size] * len(stem_pts), [Vector((0, 0, 1))] * len(stem_pts), M["stem"], sides=5)
    # one small leaf
    ell(name + "_Leaf", (base.x + 0.010 * size, base.y + 0.002 * size, h * 0.32), (0.0055 * size, 0.0028 * size, 0.014 * size), M["stem"], rot=(10, 48, 20), seg=12, rings=8)
    # flower head facing mostly up, tilted toward camera (front = -Y)
    cx, cy, cz = top.x, top.y, top.z + 0.003 * size
    tilt_r = math.radians(tilt)
    normal = Vector((0.15, -math.sin(tilt_r), math.cos(tilt_r))).normalized()
    up = Vector((0, 1, 0)); right = up.cross(normal).normalized(); up2 = normal.cross(right).normalized()
    for k in range(petals):
        a = 2 * math.pi * k / petals + 0.2
        p = Vector((cx, cy, cz)) + (right * math.cos(a) + up2 * math.sin(a)) * (0.014 * size * petal_scale)
        # flatten via rotation: approximate by ellipsoid oriented radially in head plane
        o = ell("%s_Petal%d" % (name, k), tuple(p), (0.0085 * size * petal_scale, 0.0030 * size * petal_scale, 0.0052 * size * petal_scale), petal_mat, seg=16, rings=10)
        # orientation: local Z -> normal, local X -> radial direction
        xaxis = (right * math.cos(a) + up2 * math.sin(a)).normalized()
        zaxis = normal; yaxis = zaxis.cross(xaxis).normalized()
        mat3 = [[xaxis.x, yaxis.x, zaxis.x], [xaxis.y, yaxis.y, zaxis.y], [xaxis.z, yaxis.z, zaxis.z]]
        o.rotation_euler = __import__("mathutils").Matrix(mat3).to_euler()
        o.scale = (0.0115 * size * petal_scale, 0.0052 * size * petal_scale, 0.0034 * size * petal_scale)
    ell(name + "_Center", tuple(Vector((cx, cy, cz)) + normal * (0.0025 * size)), (0.0062 * size * center_scale, 0.0062 * size * center_scale, 0.0038 * size * center_scale), center_mat, seg=18, rings=10)


# daisies concentrated near the front rim (front = -Y, theta around 240..330 deg) + a couple elsewhere
add_daisy("HexGrass_Daisy_FrontA", 287, 0.835, size=1.0, petals=8, tilt=20)
add_daisy("HexGrass_Daisy_FrontB", 255, 0.805, size=0.78, petals=7, tilt=24, petal_mat=M["petal_y"], center_mat=M["center_y"], petal_scale=0.9)
add_daisy("HexGrass_Daisy_Right", 324, 0.82, size=0.82, petals=7, tilt=22)
add_daisy("HexGrass_Daisy_Back", 92, 0.835, size=0.95, petals=8, tilt=0, stem_h=0.038)
add_daisy("HexGrass_Daisy_Left", 166, 0.82, size=0.8, petals=7, tilt=18)
add_daisy("HexGrass_Daisy_Inner", 25, 0.77, size=0.72, petals=6, tilt=20)
# tiny extra blooms (dot flowers) around rim
for i, (th, rr, col_p, col_c) in enumerate(((238, 0.868, "petal", "center_y"), (310, 0.855, "petal_y", "center_y"), (15, 0.858, "petal", "center_y"), (132, 0.862, "petal", "center_y"), (330, 0.865, "petal", "center_y"), (68, 0.852, "petal", "center_y"))):
    add_daisy("HexGrass_DotBloom_%d" % i, th, rr, size=0.42, petals=5, tilt=16, petal_mat=M[col_p], center_mat=M[col_c], stem_h=0.032, petal_scale=1.0, center_scale=1.1)


def add_clover(name, theta, r_in, size=1.0, rot0=0.0):
    base = hex_xy(theta, r_in)
    for k in range(3):
        a = math.radians(rot0 + k * 120)
        c = base + Vector((math.cos(a), math.sin(a), 0)) * (0.011 * size) + Vector((0, 0, 0.005 * size))
        o = ell("%s_Leaf%d" % (name, k), tuple(c), (0.011 * size, 0.013 * size, 0.0028 * size), M["clover"], seg=20, rings=12)
        # tilted leaflet: rise toward centre a bit
        o.rotation_euler = (math.radians(-18) * math.sin(a), math.radians(18) * math.cos(a), a + math.pi / 2)
        # tiny light chevron mark
        ell("%s_Mark%d" % (name, k), tuple(c + Vector((0, 0, 0.0026 * size))), (0.0038 * size, 0.0062 * size, 0.0010 * size), M["clover_light"], rot=(0, 0, math.degrees(a) + 90), seg=12, rings=6)
    cyl(name + "_Stem", (base.x, base.y, 0.0), (base.x, base.y, 0.007 * size), 0.0018 * size, M["stem"], seg=8)


add_clover("HexGrass_Clover_FrontL", 262, 0.858, 1.0, 10)
add_clover("HexGrass_Clover_FrontR", 318, 0.80, 0.85, 35)
add_clover("HexGrass_Clover_Left", 154, 0.86, 0.9, 22)

# pebbles (smooth clay pebbles)
for i, (th, rr, sx, sy, sz, mat, rz) in enumerate(((247, 0.882, 0.024, 0.019, 0.013, "pebble_a", 22), (270, 0.892, 0.017, 0.016, 0.010, "pebble_c", -12), (302, 0.878, 0.029, 0.022, 0.014, "pebble_b", 48), (334, 0.886, 0.019, 0.017, 0.011, "pebble_a", -25), (84, 0.884, 0.026, 0.021, 0.013, "pebble_c", 62), (178, 0.884, 0.021, 0.017, 0.011, "pebble_b", -40))):
    p = hex_xy(th, rr)
    ell("HexGrass_Pebble_%d" % i, (p.x, p.y, 0.002 + sz * 0.35), (sx, sy, sz), M[mat], rot=(6, 4, rz), seg=24, rings=14)
    # a small companion pebble for natural clustering
    a = math.radians(rz + 60); p2 = p + Vector((math.cos(a), math.sin(a), 0)) * (sx * 1.25)
    ell("HexGrass_Pebble_%dB" % i, (p2.x, p2.y, 0.001 + sz * 0.18), (sx * 0.42, sy * 0.48, sz * 0.52), M[mat], rot=(0, 0, rz * 0.5), seg=18, rings=10)

# tiny storybook mushroom near the front rim (between daisy & pebbles)
mb = hex_xy(274.0, 0.868)
cyl("HexGrass_Mushroom_Stem", (mb.x, mb.y, 0.0), (mb.x + 0.002, mb.y, 0.026), 0.0072, M["mush_stem"], r1=0.0052, seg=16)
ell("HexGrass_Mushroom_Cap", (mb.x + 0.002, mb.y, 0.027), (0.027, 0.025, 0.016), M["mush_cap"], seg=28, rings=16)
ell("HexGrass_Mushroom_CapUnder", (mb.x + 0.002, mb.y, 0.0205), (0.0235, 0.0215, 0.0035), M["mush_stem"], seg=24, rings=10)
for k, (dx, dy, r) in enumerate(((-0.012, -0.012, 0.0036), (0.007, -0.017, 0.0030), (0.015, -0.004, 0.0032), (-0.003, -0.004, 0.0040), (-0.019, -0.001, 0.0026), (0.004, 0.011, 0.0031))):
    nx = mb.x + 0.002 + dx; ny = mb.y + dy
    q = max(0.1, 1.0 - (dx / 0.027) ** 2 - (dy / 0.025) ** 2)
    nz = 0.027 + 0.016 * math.sqrt(q) - 0.0003
    ell("HexGrass_Mushroom_Dot_%d" % k, (nx, ny, nz), (r * 1.25, r * 1.25, r * 0.55), M["mush_dot"], seg=14, rings=8)

# one small fallen ochre leaf near the back-left rim
lb = hex_xy(132.0, 0.874)
ell("HexGrass_FallenLeaf", (lb.x, lb.y, 0.0022), (0.024, 0.011, 0.0024), M["leaf_fallen"], rot=(4, 6, 32), seg=20, rings=10)
sweep("HexGrass_FallenLeafVein", [Vector((lb.x - 0.016, lb.y - 0.010, 0.0042)), Vector((lb.x, lb.y, 0.0048)), Vector((lb.x + 0.016, lb.y + 0.010, 0.0042))], [0.0014, 0.0019, 0.0010], [0.0012, 0.0016, 0.0009], [Vector((0, 0, 1))] * 3, M["leaf_fallen_dark"], sides=6)

# ---------------------------------------------------------------- studio & render helpers
# ground plane at the outer chamfer edge, so the tile reads as installed in the map (raw tile style also buried below z=-0.052)
bpy.ops.mesh.primitive_plane_add(size=40.0, location=(0, 0, -HEX_CHAMFER_DEPTH - 0.0015))
ground = bpy.context.object; ground.name = "STUDIO_TileBackdrop"
for c in list(ground.users_collection): c.objects.unlink(ground)
STUDIO_COL.objects.link(ground)
gm = make_mat("Studio_TileBackdropMint", "#A9B6A5", rough=0.9, spec=0.2); ground.data.materials.append(gm)
w = bpy.data.worlds.new("STUDIO_TileWorld"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = srgb("#DAE1DA"); w.node_tree.nodes["Background"].inputs[1].default_value = 0.35


def area_light(name, loc, energy, color, size, target):
    bpy.ops.object.light_add(type='AREA', location=loc); l = bpy.context.object; l.name = name
    l.data.energy = energy; l.data.color = color; l.data.shape = 'DISK'; l.data.size = size
    l.rotation_euler = (Vector(target) - l.location).to_track_quat('-Z', 'Y').to_euler()
    for c in list(l.users_collection): c.objects.unlink(l)
    STUDIO_COL.objects.link(l); return l


area_light("STUDIO_Key", (-2.4, -3.2, 3.6), 300.0, (1.0, 0.92, 0.80), 3.2, target=(0, 0, 0))
area_light("STUDIO_Fill", (3.2, -1.8, 2.2), 105.0, (0.80, 0.88, 1.0), 3.6, target=(0, 0, 0))
area_light("STUDIO_Rim", (1.2, 3.4, 2.6), 180.0, (1.0, 0.90, 0.74), 2.6, target=(0, 0, 0))
area_light("STUDIO_Front", (0.0, -4.0, 1.2), 42.0, (1.0, 0.97, 0.92), 4.0, target=(0, 0, 0))
bpy.ops.object.camera_add(location=(-0.9, -3.2, 2.4)); cam = bpy.context.object; cam.name = "STUDIO_TileCamera"
for c in list(cam.users_collection): c.objects.unlink(cam)
STUDIO_COL.objects.link(cam); sc.camera = cam
sc.render.engine = 'BLENDER_EEVEE'
sc.render.image_settings.file_format = 'PNG'
sc.render.film_transparent = False
sc.view_settings.view_transform = 'Standard'; sc.view_settings.look = 'None'; sc.view_settings.exposure = -0.55


def shot(name, loc, look, ortho=None, lens=None, res=(1200, 900), up_axis='Y'):
    sc.render.resolution_x, sc.render.resolution_y = res
    cam.location = loc
    d = Vector(look) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', up_axis).to_euler()
    cam.data.type = 'ORTHO' if ortho is not None else 'PERSP'
    if ortho is not None: cam.data.ortho_scale = ortho
    else: cam.data.lens = lens or 50.0
    sc.render.filepath = os.path.join(OUT, name)
    bpy.ops.render.render(write_still=True)


# views of the tile (front = -Y side)
shot("01_hero_3q.png", (-1.25, -2.65, 2.15), (0.0, 0.02, -0.01), ortho=2.95, res=(1200, 960))
# straight top view: camera above, looking -Z with +Y up; rotate camera about Z so front (-Y) is at the bottom
sc.render.resolution_x, sc.render.resolution_y = 1000, 1000
cam.location = (0, -0.001, 5.0); cam.rotation_euler = (0, 0, 0); cam.data.type = 'ORTHO'; cam.data.ortho_scale = 2.55
sc.render.filepath = os.path.join(OUT, "02_top_view.png"); bpy.ops.render.render(write_still=True)
shot("03_front_rim_detail.png", (0.82, -2.05, 0.78), (0.14, -0.74, 0.015), lens=62, res=(1200, 900))
shot("04_low_angle.png", (0.35, -2.9, 0.98), (0.0, 0.0, -0.02), ortho=2.9, res=(1200, 760))

# save clean tile + studio blend BEFORE adding temporary comparison/Farmer staging
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "HexGrass_Rework_v1.blend"))

# ---------------------------------------------------------------- multi-angle QA pass (back 3/4, full elevations, underside, clay)
_bg = w.node_tree.nodes["Background"]
_old_bg_col = tuple(_bg.inputs[0].default_value); _old_bg_str = _bg.inputs[1].default_value; _old_exp = sc.view_settings.exposure
back_light = area_light("STUDIO_BackSoft", (1.9, 3.0, 2.8), 230.0, (1.0, 0.92, 0.80), 3.0, target=(0, 0, 0))
shot("09_back_3q.png", (1.20, 2.80, 1.95), (0.0, 0.0, -0.01), ortho=2.95, res=(1200, 960))
bpy.data.objects.remove(back_light, do_unlink=True)
# full depth views without the installed-mode backdrop (shows skirt to z=-1m and the closed underside)
ground.hide_render = True
_bg.inputs[0].default_value = srgb("#E4E7E1"); _bg.inputs[1].default_value = 0.80; sc.view_settings.exposure = -0.78
below_light = area_light("STUDIO_Below", (0.7, -2.0, -2.3), 300.0, (0.88, 0.93, 1.0), 3.0, target=(0, 0, -0.40))
shot("10_front_elevation_full.png", (0.0, -5.0, -0.28), (0.0, 0.0, -0.47), ortho=2.68, res=(1100, 900))
shot("11_right_elevation_full.png", (5.0, 0.0, -0.28), (0.0, 0.0, -0.47), ortho=2.68, res=(1100, 900))
shot("12_left_elevation_full.png", (-5.0, 0.0, -0.28), (0.0, 0.0, -0.47), ortho=2.68, res=(1100, 900))
shot("13_underside_3q.png", (1.25, -2.3, -2.0), (0.0, 0.0, -0.43), ortho=3.0, res=(1100, 880))
bpy.data.objects.remove(below_light, do_unlink=True)
ground.hide_render = False
_bg.inputs[0].default_value = _old_bg_col; _bg.inputs[1].default_value = _old_bg_str; sc.view_settings.exposure = _old_exp
# gray clay pass to judge volumes, lip continuity, silhouette & detail rhythm without color/texture
clay = make_mat("STUDIO_ClayGray", "#8A949A", rough=0.58, spec=0.25)
view_layer = bpy.context.view_layer
view_layer.material_override = clay
sc.view_settings.exposure = -0.90
shot("14_clay_front_3q.png", (-1.25, -2.65, 2.15), (0.0, 0.02, -0.01), ortho=2.95, res=(1200, 960))
shot("15_clay_back_3q.png", (1.20, 2.80, 1.95), (0.0, 0.0, -0.01), ortho=2.95, res=(1200, 960))
sc.render.resolution_x = sc.render.resolution_y = 1000
cam.location = (0, -0.001, 5.0); cam.rotation_euler = (0, 0, 0); cam.data.type = 'ORTHO'; cam.data.ortho_scale = 2.55
sc.render.filepath = os.path.join(OUT, "16_clay_top.png"); bpy.ops.render.render(write_still=True)
view_layer.material_override = None
sc.view_settings.exposure = _old_exp

# stats & footprint verification
deps = bpy.context.evaluated_depsgraph_get(); tile_meshes = [o for o in TILE_COL.objects if o.type == 'MESH']
tri = 0; vv = 0; mn = [1e9] * 3; mx = [-1e9] * 3
for o in tile_meshes:
    eo = o.evaluated_get(deps); me = eo.to_mesh(); me.calc_loop_triangles(); tri += len(me.loop_triangles); vv += len(me.vertices)
    for v in me.vertices:
        wv = eo.matrix_world @ v.co
        for k in range(3): mn[k] = min(mn[k], wv[k]); mx[k] = max(mx[k], wv[k])
    eo.to_mesh_clear()
base_bm = bmesh.new(); base_bm.from_mesh(plate.data); base_tris = sum(max(1, len(f.verts) - 2) for f in base_bm.faces); base_verts = len(base_bm.verts); base_edges = len(base_bm.edges)
nonman = sum(1 for e in base_bm.edges if not e.is_manifold); base_bm.free()
stats = {"tile": "SM_HexGrass_Rework_v1", "footprintInradiusCm": 100.0, "footprintCircumradiusCm": round(100.0 / math.cos(math.radians(30)), 2),
         "topPlateauZ": 0.0, "lipTopZ": 0.0072, "outerChamferEdgeZ": -HEX_CHAMFER_DEPTH, "skirtBottomZ": -1.0,
         "basePlateVerts": base_verts, "basePlateTris": base_tris, "basePlateNonManifoldEdges": nonman,
         "allTileObjects": len(tile_meshes), "allTileVertsEvaluated": vv, "allTileTrisEvaluated": tri,
         "boundsMin": [round(v, 4) for v in mn], "boundsMax": [round(v, 4) for v in mx],
         "note": "Lookdev source pilot; front = -Y. Raw KayKit tile untouched. Top plateau flat at z=0 inside inradius 0.895 for existing HISM/characters/path logic; lip/rim starts at 10.5cm inset."}
with open(os.path.join(OUT, "hex_grass_rework_stats.json"), "w", encoding="utf-8") as fp: json.dump(stats, fp, indent=1)
print("HEX_BASE_AUDIT", "verts", base_verts, "tris", base_tris, "nonManifold", nonman, "allTris", tri)

# ---------------------------------------------------------------- before/after: raw KayKit hex_grass vs reworked tile
# Move our tile root +1.45 in X, import the raw tile and place it at -1.45
ROOT_EMPTY.location.x = 1.45
before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=RAW)
raw_objs = [o for o in bpy.data.objects if o not in before]
raw_tint = make_mat("STUDIO_RawKayKit_GameGrassApproxTint", "#A8C263", rough=0.64, spec=0.25)
for o in raw_objs:
    if o.parent is None: o.location.x += -1.45
    for c in list(o.users_collection): c.objects.unlink(o)
    STUDIO_COL.objects.link(o)
    if o.type == 'MESH':
        # raw glTF texture is an untinted yellow-green ramp; the game tints it green by material instance.
        # For a readable before/after we show the raw geometry with that approximate in-game tint (render-only override).
        o.data.materials.clear(); o.data.materials.append(raw_tint)
        for _p in o.data.polygons: _p.material_index = 0
raw_mesh_bounds = []
for o in raw_objs:
    if o.type == 'MESH':
        pts = [o.matrix_world @ Vector(c) for c in o.bound_box]
        raw_mesh_bounds.append(([round(min(p[k] for p in pts), 4) for k in range(3)], [round(max(p[k] for p in pts), 4) for k in range(3)]))
stats["rawKayKit"] = {"file": RAW, "rawObjects": [o.name for o in raw_objs], "worldBounds": raw_mesh_bounds, "tris": 36,
                      "note": "raw glTF UVs/bounds measured; for before/after render only, its material was overridden with an approximate green grass tint matching the in-game MI look."}
with open(os.path.join(OUT, "hex_grass_rework_stats.json"), "w", encoding="utf-8") as fp: json.dump(stats, fp, indent=1)
# wide comparison shot (raw left, ours right)
shot("05_before_after_raw.png", (0.0, -7.2, 4.2), (0.0, 0.0, -0.03), ortho=6.4, res=(2000, 860))
# close top-3q comparison for detail reading
shot("06_before_after_closeup.png", (0.0, -4.6, 2.75), (0.0, 0.0, -0.02), ortho=4.95, res=(1800, 860))
# cleanup raw imports & restore root
for o in raw_objs:
    bpy.data.objects.remove(o, do_unlink=True)
ROOT_EMPTY.location.x = 0.0

# ---------------------------------------------------------------- staged photo: Farmer figurine standing on the reworked tile
if os.path.isfile(FARMER_BLEND):
    with bpy.data.libraries.load(FARMER_BLEND, link=False) as (src, dst):
        dst.collections = ["CHR_Farmer_Figurine_v1"]
    if dst.collections and dst.collections[0]:
        fc = dst.collections[0]; sc.collection.children.link(fc)
        for _o in list(fc.objects):
            if _o.name.startswith("STUDIO_"):
                bpy.data.objects.remove(_o, do_unlink=True)   # drop the Farmer display plinth that lives in its source collection
        shot("07_with_Farmer_v9.png", (-1.45, -4.55, 1.55), (-0.03, -0.02, 0.62), ortho=2.88, res=(1000, 1150))
        # closeup of boots-on-tile & mini meadow details
        shot("08_Farmer_boots_detail.png", (0.9, -2.1, 0.62), (0.15, -0.60, 0.03), lens=58, res=(1200, 900))
    else:
        print("FARMER_APPEND_FAILED")
else:
    print("FARMER_BLEND_MISSING", FARMER_BLEND)

print("HEX_GRASS_REWORK_DONE", OUT)
