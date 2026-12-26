# AI Town tile rework family v1 (lookdev source): roads A/B/E/F/H/M/K + hex_water + building_grain farmland.
# Style follows accepted SM_HexGrass_Rework_v1 (rounded soft-clay hex base, hand-painted mottled colours, toy micro-relief).
# Reads road path footprints extracted from the raw KayKit road meshes (data/road_path_footprints_from_raw_kaykit.json);
# raw KayKit assets are NEVER modified. Blender 5.2.3 LTS EEVEE lookdev only; not baked/exported/UE-imported.
# Usage: blender -b --factory-startup --python other_tiles_rework_build.py -- road hex_road_A | water | grain | lineup
import bpy, bmesh, os, sys, math, json, random
from mathutils import Vector
from collections import Counter, defaultdict

ROOT = r"D:\ai_game"
OUT = os.path.join(ROOT, "Saved", "Review", "TileRework", "OtherTiles")
DATA = os.path.join(ROOT, "Tools", "BlenderArt", "Tiles", "data", "road_path_footprints_from_raw_kaykit.json")
PATH_TRIS = json.load(open(DATA, encoding="utf-8"))
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["lineup"]
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
sc.unit_settings.scale_length = 1.0
STUDIO = bpy.data.collections.new("STUDIO_RenderRig"); sc.collection.children.link(STUDIO)

# ============================================================ materials
def srgb(h, a=1.0):
    h = h.lstrip("#"); o = []
    for i in (0, 2, 4):
        c = int(h[i:i + 2], 16) / 255.0
        o.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return (*o, a)


def make_mat(name, hexcol, rough=0.55, metal=0.0, spec=0.35, emis=None, es=1.0):
    m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = srgb(hexcol); b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal
    if "Specular IOR Level" in b.inputs: b.inputs["Specular IOR Level"].default_value = spec
    if "Coat Weight" in b.inputs: b.inputs["Coat Weight"].default_value = 0.0
    if emis and "Emission Color" in b.inputs:
        b.inputs["Emission Color"].default_value = srgb(emis); b.inputs["Emission Strength"].default_value = es
    return m


def make_ramp_mat(name, stops, scale=6.0, rough=0.5, bump_scale=120.0, bump_strength=0.12, spec=0.35):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; bs = nt.nodes.get("Principled BSDF")
    bs.inputs["Roughness"].default_value = rough
    if "Specular IOR Level" in bs.inputs: bs.inputs["Specular IOR Level"].default_value = spec
    tc = nt.nodes.new("ShaderNodeTexCoord"); noise = nt.nodes.new("ShaderNodeTexNoise"); noise.noise_dimensions = '3D'
    noise.inputs["Scale"].default_value = scale; noise.inputs["Detail"].default_value = 3.0; noise.inputs["Roughness"].default_value = 0.55
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB"); el = ramp.color_ramp.elements
    el[0].position = stops[0][0]; el[0].color = srgb(stops[0][1]); el[-1].position = stops[-1][0]; el[-1].color = srgb(stops[-1][1])
    for pos, hx in stops[1:-1]:
        e = el.new(pos); e.color = srgb(hx)
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"]); nt.links.new(ramp.outputs["Color"], bs.inputs["Base Color"])
    if bump_scale > 0:
        n2 = nt.nodes.new("ShaderNodeTexNoise"); n2.inputs["Scale"].default_value = bump_scale; n2.inputs["Detail"].default_value = 2.0
        nt.links.new(tc.outputs["Object"], n2.inputs["Vector"])
        bp = nt.nodes.new("ShaderNodeBump"); bp.inputs["Strength"].default_value = bump_strength; bp.inputs["Distance"].default_value = 0.006
        nt.links.new(n2.outputs["Fac"], bp.inputs["Height"]); nt.links.new(bp.outputs["Normal"], bs.inputs["Normal"])
    return m


M = {}
# --- shared hex_grass family tokens (identical colours to accepted SM_HexGrass_Rework_v1)
M["top"] = make_ramp_mat("Tiles_Top_Meadow", [(0.24, "#4F8349"), (0.43, "#72A552"), (0.60, "#91BD5D"), (0.80, "#B4D36A")], scale=1.9, rough=0.48, bump_scale=150.0, bump_strength=0.18)
M["lip"] = make_mat("Tiles_Lip_PaleLimeClay", "#CFE094", rough=0.40, spec=0.45)
M["chamfer"] = make_ramp_mat("Tiles_Chamfer_MossClay", [(0.30, "#4A7442"), (0.52, "#66934D"), (0.78, "#86AF5B")], scale=5.5, rough=0.48, bump_scale=90.0, bump_strength=0.12)
M["earth_top"] = make_mat("Tiles_Skirt_MossShadow", "#3F5B35", rough=0.62)
M["earth"] = make_ramp_mat("Tiles_Skirt_WarmEarth", [(0.28, "#3D2A1D"), (0.55, "#5B3E2A"), (0.78, "#7B583B")], scale=6.0, rough=0.72, bump_scale=70.0, bump_strength=0.22)
# --- micro-relief props palette (same as accepted grass tile)
M["blade_a"] = make_mat("TilesTuft_Leaf_FreshLime", "#9CCB56", rough=0.48, spec=0.42)
M["blade_b"] = make_mat("TilesTuft_Leaf_DeepGreen", "#4F8F47", rough=0.5, spec=0.36)
M["blade_c"] = make_mat("TilesTuft_Leaf_MossOlive", "#769F4D", rough=0.5, spec=0.38)
M["blade_d"] = make_mat("TilesTuft_Leaf_GoldenTip", "#C9D96A", rough=0.48, spec=0.42)
M["stem"] = make_mat("TilesDetail_StemGreen", "#4F7D3F", rough=0.55)
M["petal"] = make_mat("TilesDetail_DaisyPetalIvory", "#FFF7E8", rough=0.45, spec=0.4)
M["petal_y"] = make_mat("TilesDetail_YellowPetal", "#F6D85C", rough=0.45)
M["center_y"] = make_mat("TilesDetail_PollenGold", "#E9AE3B", rough=0.42)
M["clover"] = make_mat("TilesDetail_CloverGreen", "#5FA057", rough=0.48, spec=0.4)
M["clover_light"] = make_mat("TilesDetail_CloverLightMark", "#A6CF82", rough=0.5)
M["pebble_a"] = make_mat("TilesDetail_PebbleWarmGrey", "#B9AEA6", rough=0.62)
M["pebble_b"] = make_mat("TilesDetail_PebbleRoseGrey", "#BFA79D", rough=0.6)
M["pebble_c"] = make_mat("TilesDetail_PebbleBlueGrey", "#98A3A5", rough=0.58)
M["leaf_fallen"] = make_mat("TilesDetail_FallenLeafOchre", "#D7A046", rough=0.55)
# --- road palette (honey biscuit clay, echoes straw hat / boots / sand)
M["path"] = make_ramp_mat("TilesRoad_Path_HoneyBiscuit", [(0.24, "#C79662"), (0.47, "#DDB580"), (0.66, "#EAC99A"), (0.84, "#F0D6AE")], scale=6.5, rough=0.58, bump_scale=150.0, bump_strength=0.16)
M["path_edge"] = make_mat("TilesRoad_Piping_ToastedCaramel", "#B98958", rough=0.55)
M["path_edge_hi"] = make_mat("TilesRoad_PipingHighlight", "#E3C092", rough=0.52)
M["path_pebble_a"] = make_mat("TilesRoad_Pebble_Warm", "#D2B18B", rough=0.58)
M["path_pebble_b"] = make_mat("TilesRoad_Pebble_Truffle", "#A98664", rough=0.6)
M["path_pebble_c"] = make_mat("TilesRoad_Pebble_Cream", "#EDD5B0", rough=0.54)
M["emblem_a"] = make_mat("TilesRoad_CenterInlay_ClayGold", "#D2A56B", rough=0.46, spec=0.42)
M["emblem_b"] = make_mat("TilesRoad_CenterInlay_DeepHoney", "#AC7C4D", rough=0.5)
M["emblem_c"] = make_mat("TilesRoad_CenterInlay_Cream", "#F1DBB0", rough=0.46)
# --- water palette (soft resin teal, warm-free; complements green family)
M["water"] = make_ramp_mat("TilesWater_Resin_TealLagoon", [(0.22, "#0E5E78"), (0.45, "#167F92"), (0.64, "#259DA1"), (0.82, "#45B9B1")], scale=2.6, rough=0.30, bump_scale=90.0, bump_strength=0.12, spec=0.34)
M["water_hi"] = make_mat("TilesWater_RippleHighlight", "#7BDBD0", rough=0.24, spec=0.5)
M["water_spark"] = make_mat("TilesWater_Catchlight", "#D9FBF2", rough=0.15, emis="#C9F8EF", es=0.6)
M["water_side_top"] = make_mat("TilesWater_Side_AquaRim", "#1F8493", rough=0.32, spec=0.45)
M["water_side"] = make_ramp_mat("TilesWater_Side_DeepLagoon", [(0.28, "#16455D"), (0.55, "#1D5F76"), (0.80, "#267C8B")], scale=4.5, rough=0.48, bump_scale=80.0, bump_strength=0.14)
M["water_bottom"] = make_mat("TilesWater_Bottom_Deep", "#123B50", rough=0.6)
# --- farmland palette (cocoa soil + baked honey ridges + wheat gold + fresh shoots)
M["soil"] = make_ramp_mat("TilesFarm_Soil_Cocoa", [(0.24, "#5C3928"), (0.46, "#7B4E33"), (0.66, "#95613F"), (0.84, "#AC774D")], scale=5.5, rough=0.72, bump_scale=140.0, bump_strength=0.28)
M["soil_top"] = make_ramp_mat("TilesFarm_SoilTop_WarmCocoa", [(0.25, "#6B422C"), (0.5, "#8A5839"), (0.72, "#A26B45"), (0.86, "#B78055")], scale=7.0, rough=0.7, bump_scale=110.0, bump_strength=0.22)
M["furrow"] = make_ramp_mat("TilesFarm_FurrowRidge_BakedCaramel", [(0.24, "#A7724A"), (0.46, "#C79765"), (0.68, "#DFB782"), (0.86, "#EBD0A1")], scale=8.0, rough=0.62, bump_scale=150.0, bump_strength=0.24)
M["wheat_stem"] = make_mat("TilesFarm_Wheat_StemOlive", "#9C9A47", rough=0.55)
M["wheat_gold"] = make_mat("TilesFarm_Wheat_GrainGold", "#E9C15B", rough=0.5, spec=0.38)
M["wheat_light"] = make_mat("TilesFarm_Wheat_GrainSunlit", "#F6DB86", rough=0.48, spec=0.4)
M["wheat_shadow"] = make_mat("TilesFarm_Wheat_GrainAmber", "#C99A41", rough=0.54)
M["shoot"] = make_mat("TilesFarm_Shoot_FreshGreen", "#8FBD57", rough=0.5, spec=0.38)
M["shoot_dark"] = make_mat("TilesFarm_Shoot_LeafGreen", "#5C9648", rough=0.52)
M["twine"] = make_mat("TilesFarm_Twine_Hemp", "#DCC28F", rough=0.68)
M["stake"] = make_ramp_mat("TilesFarm_Stake_WarmWood", [(0.3, "#7F593A"), (0.55, "#A27A50"), (0.8, "#C79E69")], scale=25.0, rough=0.58, bump_scale=160.0, bump_strength=0.2)
M["brass"] = make_mat("TilesFarm_BrassTack", "#D7A653", rough=0.32, metal=0.72)

# ============================================================ geometry helpers
SEG = 48
HEX_CHAMFER_DEPTH = 0.052
RINGS = [(0.14, 0.0), (0.34, 0.0), (0.55, 0.0), (0.72, 0.0), (0.84, 0.0), (0.895, 0.0),
         (0.903, 0.0030), (0.911, 0.0058), (0.919, 0.0068), (0.927, 0.0056), (0.935, 0.0028), (0.942, 0.0002)]
for a in (12, 24, 36, 48, 60, 72, 84, 90):
    ar = math.radians(a); RINGS.append((0.944 + 0.056 * math.sin(ar), -HEX_CHAMFER_DEPTH * (1.0 - math.cos(ar))))
RINGS += [(1.0, -0.064), (1.0, -0.085), (1.0, -0.14), (1.0, -0.22), (1.0, -0.45), (1.0, -0.72), (1.0, -0.93), (0.990, -0.982), (0.955, -0.998), (0.88, -1.0), (0.58, -1.0), (0.30, -1.0)]
LIP_START = 5; CHAMFER_START = 11; SIDE_START = 20


def hex_ring_xy(r_in, j, seg=SEG):
    th = 2.0 * math.pi * j / seg
    a = ((th + math.pi / 6.0) % (math.pi / 3.0)) - math.pi / 6.0
    rad = r_in / math.cos(a); return rad * math.cos(th), rad * math.sin(th)


def hex_margin(x, y):
    """1 - max dot with hex side normals (0 at boundary, positive inside); valid for pointy-top hex with inradius 1."""
    return 1.0 - max(abs(x * math.cos(math.radians(k * 60))) + abs(y * math.sin(math.radians(k * 60))) for k in range(3))


def new_col(name):
    col = bpy.data.collections.new(name); sc.collection.children.link(col)
    root = bpy.data.objects.new(name + "_Root", None); col.objects.link(root); root.empty_display_size = 0.15
    return col, root


def adopt(o, col, root, link=True):
    for c in list(o.users_collection): c.objects.unlink(o)
    if link: col.objects.link(o)
    if root is not None: o.parent = root
    return o


def ell(name, loc, scale, mat, rot=(0, 0, 0), seg=24, rings=14, col=None, root=None, lod=0.62):
    seg = max(6, int(round(seg * lod))); rings = max(4, int(round(rings * lod)))
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=rings, radius=1.0, location=loc)
    o = bpy.context.object; o.name = name; o.scale = scale; o.rotation_euler = [math.radians(a) for a in rot]
    o.data.materials.append(mat)
    for p in o.data.polygons: p.use_smooth = True
    if col is not None: adopt(o, col, root, True)
    return o


def cyl(name, p0, p1, r0, mat, r1=None, seg=12, col=None, root=None):
    p0 = Vector(p0); p1 = Vector(p1); d = p1 - p0; mid = (p0 + p1) * 0.5
    bpy.ops.mesh.primitive_cone_add(vertices=seg, radius1=r0, radius2=r0 if r1 is None else r1, depth=d.length, location=mid)
    o = bpy.context.object; o.name = name; o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = d.to_track_quat('Z', 'Y')
    o.data.materials.append(mat)
    for p in o.data.polygons: p.use_smooth = True
    if col is not None: adopt(o, col, root, True)
    return o


def catmull(pts, samples=4):
    pts = [Vector(p) for p in pts]; n = len(pts); res = []
    for i in range(n - 1):
        p0 = pts[max(i - 1, 0)]; p1 = pts[i]; p2 = pts[i + 1]; p3 = pts[min(i + 2, n - 1)]
        for k in range(samples):
            t = k / samples; t2 = t * t; t3 = t2 * t
            res.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    res.append(pts[-1]); return res


def sweep(name, path, halfw, halft, normals, mat, sides=6, close=False, col=None, root=None):
    n = len(path); verts = []; faces = []
    for i in range(n):
        p = Vector(path[i])
        if close: tan = Vector(path[(i + 1) % n]) - Vector(path[(i - 1) % n])
        elif i == 0: tan = Vector(path[1]) - p
        elif i == n - 1: tan = p - Vector(path[n - 2])
        else: tan = Vector(path[i + 1]) - Vector(path[i - 1])
        if tan.length < 1e-9: tan = Vector((0, 0, 1))
        tan.normalize(); nm = Vector(normals[i]) if isinstance(normals, list) else Vector(normals)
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
    if col is not None:
        col.objects.link(o); o.parent = root
    o.data.materials.append(mat)
    for p in me.polygons: p.use_smooth = True
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    return o


def build_plate(col, root, prefix="HexBase"):
    verts = []; faces = []; mats = []
    ct = len(verts); verts.append((0.0, 0.0, 0.0)); rs = []
    for (r, z) in RINGS:
        rs.append(len(verts))
        for j in range(SEG):
            x, y = hex_ring_xy(r, j); verts.append((x, y, z))
    cb = len(verts); verts.append((0.0, 0.0, -1.0)); n = len(RINGS)
    for j in range(SEG): faces.append((ct, rs[0] + j, rs[0] + (j + 1) % SEG)); mats.append(0)
    for i in range(n - 1):
        if i < LIP_START: mi = 0
        elif i < CHAMFER_START: mi = 1
        elif i < SIDE_START: mi = 2
        elif i < SIDE_START + 2: mi = 3
        else: mi = 4
        for j in range(SEG):
            a = rs[i] + j; b = rs[i] + (j + 1) % SEG; c = rs[i + 1] + (j + 1) % SEG; d = rs[i + 1] + j
            faces.append((a, b, c, d)); mats.append(mi)
    for j in range(SEG): faces.append((cb, rs[-1] + (j + 1) % SEG, rs[-1] + j)); mats.append(4)
    me = bpy.data.meshes.new(prefix + "_mesh"); me.from_pydata(verts, [], faces); me.update()
    ob = bpy.data.objects.new(prefix, me); col.objects.link(ob); ob.parent = root
    for k in ("top", "lip", "chamfer", "earth_top", "earth"): me.materials.append(M[k])
    for p, mi in zip(me.polygons, mats): p.material_index = mi; p.use_smooth = True
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    return ob


# ============================================================ small relief prop builders (shared family tokens)
def add_tuft(col, root, name, base, scale=1.0, seed=0, blades=None, hue=0):
    r = random.Random(seed); blades = blades or r.randint(4, 6); mats = [M["blade_a"], M["blade_b"], M["blade_c"], M["blade_d"]]
    for b in range(blades):
        az = r.uniform(0, 2 * math.pi); length = r.uniform(0.024, 0.046) * scale; spread = r.uniform(0.016, 0.036) * scale
        bx = base[0] + math.cos(az) * r.uniform(0.002, 0.008) * scale; by = base[1] + math.sin(az) * r.uniform(0.002, 0.008) * scale
        dx = math.cos(az) * spread; dy = math.sin(az) * spread; lean = r.uniform(-0.012, 0.012) * scale
        pts = catmull([Vector((bx, by, 0.0005)), Vector((bx + dx * 0.25, by + dy * 0.25, length * 0.48)), Vector((bx + dx * 0.72 + lean, by + dy * 0.72, length * 0.86)), Vector((bx + dx * 1.12 + lean * 1.5, by + dy * 1.12, length))], 3)
        hw = [0.0078 * scale * (1 - 0.90 * (i / (len(pts) - 1)) ** 1.25) for i in range(len(pts))]; ht = [0.0028 * scale * (1 - 0.65 * (i / (len(pts) - 1))) for i in range(len(pts))]
        mat = mats[((b + hue) % 3) if b != blades - 1 else 3]
        sweep("%s_Blade%d" % (name, b), pts, hw, ht, [Vector((dx, dy, max(0.01, dx * dx + dy * dy))).normalized()] * len(pts), mat, sides=5, col=col, root=root)


def add_bloom(col, root, name, base_xy, z=0.0, size=1.0, petals=7, tilt=18.0, petal_mat=None, center_mat=None, stem_h=0.030, petal_scale=1.0, center_scale=1.0, seed=0):
    r = random.Random(seed); bx, by = base_xy; pm = petal_mat or M["petal"]; cm = center_mat or M["center_y"]; h = stem_h * size
    top = Vector((bx + 0.006 * size, by - 0.004 * size, z + h))
    pts = [Vector((bx, by, z)), Vector((bx + 0.002 * size, by - 0.001 * size, z + h * 0.55)), top]
    sweep(name + "_Stem", pts, [0.0026 * size] * 3, [0.0024 * size] * 3, [Vector((0, 0, 1))] * 3, M["stem"], sides=5, col=col, root=root)
    ell(name + "_Leaf", (bx + 0.010 * size, by + 0.002 * size, z + h * 0.32), (0.0055 * size, 0.0028 * size, 0.014 * size), M["stem"], rot=(10, 48, 20), seg=12, rings=8, col=col, root=root)
    cx, cy, cz = top.x, top.y, top.z + 0.003 * size; normal = Vector((0.15, -math.sin(math.radians(tilt)), math.cos(math.radians(tilt)))).normalized()
    up = Vector((0, 1, 0)); right = up.cross(normal).normalized(); up2 = normal.cross(right).normalized()
    from mathutils import Matrix
    for k in range(petals):
        a = 2 * math.pi * k / petals + 0.2; radial = right * math.cos(a) + up2 * math.sin(a)
        p = Vector((cx, cy, cz)) + radial * (0.014 * size * petal_scale)
        o = ell("%s_Petal%d" % (name, k), tuple(p), (0.0115 * size * petal_scale, 0.0052 * size * petal_scale, 0.0034 * size * petal_scale), pm, seg=16, rings=10, col=col, root=root)
        zaxis = normal; xaxis = radial.normalized(); yaxis = zaxis.cross(xaxis).normalized()
        o.rotation_euler = Matrix([[xaxis.x, yaxis.x, zaxis.x], [xaxis.y, yaxis.y, zaxis.y], [xaxis.z, yaxis.z, zaxis.z]]).to_euler()
    ell(name + "_Center", tuple(Vector((cx, cy, cz)) + normal * (0.0025 * size)), (0.0062 * size * center_scale, 0.0062 * size * center_scale, 0.0038 * size * center_scale), cm, seg=18, rings=10, col=col, root=root)


def add_clover(col, root, name, base, z=0.0, size=1.0, rot0=0.0):
    bx, by = base
    for k in range(3):
        a = math.radians(rot0 + k * 120); c = Vector((bx, by, z)) + Vector((math.cos(a), math.sin(a), 0)) * (0.011 * size) + Vector((0, 0, 0.005 * size))
        o = ell("%s_Leaf%d" % (name, k), tuple(c), (0.011 * size, 0.013 * size, 0.0028 * size), M["clover"], seg=20, rings=12, col=col, root=root)
        o.rotation_euler = (math.radians(-18) * math.sin(a), math.radians(18) * math.cos(a), a + math.pi / 2)
        ell("%s_Mark%d" % (name, k), tuple(c + Vector((0, 0, 0.0026 * size))), (0.0038 * size, 0.0062 * size, 0.0010 * size), M["clover_light"], rot=(0, 0, math.degrees(a) + 90), seg=12, rings=6, col=col, root=root)


def add_pebble(col, root, name, xy, sx, sy, sz, mat, rz=0.0, z=0.0, seg=24, rings=14):
    return ell(name, (xy[0], xy[1], z + sz * 0.38), (sx, sy, sz), mat, rot=(6, 4, rz), seg=seg, rings=rings, col=col, root=root)


# ============================================================ ROAD TILES
# raw road path floor sits recessed at z=-0.05 on a 5cm grass bank; we keep the same construction depth so road tiles join
# their neighbours exactly at the hex boundary (path floor flush with the chamfer edge at z=-0.052). Grass banks stay at z=0.
PATH_Z = -0.052


def hex_margin_xy(p): return hex_margin(p[0], p[1])


def tri_area(t):
    return 0.5 * abs((t[1][0] - t[0][0]) * (t[2][1] - t[0][1]) - (t[1][1] - t[0][1]) * (t[2][0] - t[0][0]))


def boundary_edges(tris):
    cnt = Counter()
    for t in tris:
        p = [tuple(t[i]) for i in range(3)]
        for i in range(3):
            a, b = p[i], p[(i + 1) % 3]
            cnt[tuple(sorted((a, b)))] += 1
    return [e for e, c in cnt.items() if c == 1]


def chain_edges(edges):
    adj = defaultdict(list)
    for a, b in edges: adj[a].append(b); adj[b].append(a)
    used = set(); chains = []
    for s in list(adj):
        if len(adj[s]) == 1:
            e = tuple(sorted((s, adj[s][0])))
            if e in used: continue
            chain = [s]; cur = adj[s][0]; prev = s; used.add(e)
            while True:
                chain.append(cur)
                nxts = [n for n in adj[cur] if n != prev and tuple(sorted((cur, n))) not in used]
                if not nxts: break
                nx = nxts[0]; used.add(tuple(sorted((cur, nx)))); prev, cur = cur, nx
            chains.append((chain, False))
    for s in list(adj):
        if all(tuple(sorted((s, n))) in used for n in adj[s]): continue
        n0 = adj[s][0]; e = tuple(sorted((s, n0)))
        if e in used: continue
        chain = [s]; prev = s; cur = n0; used.add(e)
        while cur != s:
            chain.append(cur)
            nxts = [n for n in adj[cur] if n != prev and tuple(sorted((cur, n))) not in used]
            if not nxts: break
            nx = nxts[0]; used.add(tuple(sorted((cur, nx)))); prev, cur = cur, nx
        chains.append((chain, True))
    return chains


def build_road(variant, col=None, root=None, render=True):
    short = variant.replace("hex_road_", "")
    col_name = "TILE_Rework_" + variant
    if col is None: col, root = new_col(col_name)
    plate = build_plate(col, root, "SM_" + variant + "_Rework_Base")
    tris = PATH_TRIS[variant]; rng = random.Random(8700 + sum(ord(c) for c in variant))
    # --- carve the path channel into the rounded clay plate with a welded prism boolean (exact solver); the channel floor
    #     replaces the removed top so the raw path ribbon footprint is kept 1:1 while banks get the clay lip look.
    pts = sorted(set(tuple(round(c, 5) for c in p) for t in tris for p in t)); pidx = {p: i for i, p in enumerate(pts)}
    cverts = [(x, y, 0.30) for x, y in pts] + [(x, y, -0.085) for x, y in pts]; cfaces = []; np = len(pts)
    for t in tris:
        a, b, c = [pidx[tuple(round(x, 5) for x in p)] for p in t]
        cfaces.append((a, b, c)); cfaces.append((c + np, b + np, a + np))
    for a, b in boundary_edges(tris):
        ia, ib = pidx[a], pidx[b]; cfaces.append((ia, ib, ib + np, ia + np))
    cme = bpy.data.meshes.new("Cutter_" + variant); cme.from_pydata(cverts, [], cfaces); cme.update()
    cbm = bmesh.new(); cbm.from_mesh(cme); bmesh.ops.recalc_face_normals(cbm, faces=cbm.faces); cbm.to_mesh(cme); cbm.free()
    cutter = bpy.data.objects.new("Cutter_" + variant, cme); col.objects.link(cutter)
    bpy.context.view_layer.objects.active = plate
    bmod = plate.modifiers.new("CarvePathChannel", 'BOOLEAN'); bmod.operation = 'DIFFERENCE'; bmod.solver = 'EXACT'; bmod.object = cutter
    bpy.ops.object.modifier_apply(modifier=bmod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)
    # --- path floor mesh (exact raw ribbon footprint, at the recessed clay floor level z=-0.052)
    verts = []; faces = []
    for t in tris:
        tri = [Vector((p[0], p[1])) for p in t]
        cross = (tri[1].x - tri[0].x) * (tri[2].y - tri[0].y) - (tri[1].y - tri[0].y) * (tri[2].x - tri[0].x)
        if cross < 0: tri = [tri[0], tri[2], tri[1]]
        base = len(verts)
        verts += [(tri[0].x, tri[0].y, PATH_Z), (tri[1].x, tri[1].y, PATH_Z), (tri[2].x, tri[2].y, PATH_Z)]; faces.append((base, base + 1, base + 2))
    me = bpy.data.meshes.new("SM_" + variant + "_Rework_Path_mesh"); me.from_pydata(verts, [], faces); me.update()
    po = bpy.data.objects.new("SM_" + variant + "_Rework_PathInlay", me); col.objects.link(po); po.parent = root; me.materials.append(M["path"])
    mod = po.modifiers.new("PathFloorThickness", 'SOLIDIFY'); mod.thickness = 0.006; mod.offset = -1.0; mod.use_rim = True
    bpy.context.view_layer.objects.active = po; bpy.ops.object.modifier_apply(modifier=mod.name)
    for p in po.data.polygons: p.use_smooth = False
    # --- piping along boundary edges (skip hex-boundary cut edges so road tiles join without a bar across the path)
    bedges = boundary_edges(tris); filtered = []
    for a, b in bedges:
        # only skip edges that actually RUN ALONG the outer hex boundary (both ends AND midpoint on boundary).
        # A ribbon boundary edge may start and end on the boundary while crossing the tile interior - must keep those.
        if hex_margin(a[0], a[1]) < 0.012 and hex_margin(b[0], b[1]) < 0.012 and hex_margin((a[0] + b[0]) / 2, (a[1] + b[1]) / 2) < 0.012: continue
        filtered.append((a, b))
    chains = chain_edges(filtered); chain_xy = []
    for chain, is_closed in chains:
        if len(chain) < 2: continue
        cpts = [Vector((p[0], p[1], 0.0)) for p in chain]
        if not is_closed and len(cpts) >= 2:
            # do not let the piping tubes protrude past the hex boundary at path exits; stop them just inside
            if hex_margin(cpts[0].x, cpts[0].y) < 0.02:
                d0 = (cpts[1] - cpts[0]); d0.z = 0
                if d0.length > 1e-5: cpts[0] = cpts[0] + d0.normalized() * min(.018, d0.length * .4)
            if hex_margin(cpts[-1].x, cpts[-1].y) < 0.02:
                d1 = (cpts[-2] - cpts[-1]); d1.z = 0
                if d1.length > 1e-5: cpts[-1] = cpts[-1] + d1.normalized() * min(.018, d1.length * .4)
        path = [Vector((p.x, p.y, 0.0014)) for p in cpts]
        rr = [0.0072] * len(path)
        if not is_closed: rr[0] = rr[-1] = 0.0036
        sweep("SM_%s_PathPiping" % variant, path, rr, [r * 0.74 for r in rr], [Vector((0, 0, 1))] * len(path), M["path_edge"], sides=6, close=is_closed, col=col, root=root)
        chain_xy.append(([(p.x, p.y) for p in cpts], is_closed, path))
    # --- subtle sunlit centre polyline on the ribbon? (thin highlight glaze tube; clipped to inside so no seam lines)
    # --- scattered tiny path pebbles (inside triangles)
    areas = [tri_area(t) for t in tris]; total = sum(areas); placed = []
    big = [i for i, a in enumerate(areas) if a > 0.012]
    for k in range(3 if big else 0):
        idx = rng.choices(big, weights=[areas[i] for i in big], k=1)[0]; a, b, c = [Vector(p) for p in tris[idx]]
        u = rng.uniform(.26, .74); v = rng.uniform(.18, .82 - u); pt = a + (b - a) * u + (c - a) * v
        if hex_margin(pt.x, pt.y) < 0.08: continue
        if any((pt - q).length < 0.09 for q in placed): continue
        placed.append(pt); sz = rng.uniform(.011, .018)
        add_pebble(col, root, "SM_%s_PathPebble_%d" % (variant, k), (pt.x, pt.y), sz, sz * rng.uniform(.75, 1.0), sz * .48, [M["path_pebble_a"], M["path_pebble_b"], M["path_pebble_c"]][k % 3], rz=rng.uniform(0, 180), z=PATH_Z - .0012, seg=20, rings=12)
    # --- tiny clay glints / polished worn spots on path
    for k, idx in enumerate(sorted(big, key=lambda i: -areas[i])[:3]):
        a, b, c = [Vector(p) for p in tris[idx]]; cen = (a + b + c) / 3
        if hex_margin(cen.x, cen.y) < 0.1: continue
        ell("SM_%s_PathGlaze_%d" % (variant, k), (cen.x + rng.uniform(-.04, .04), cen.y + rng.uniform(-.03, .03), PATH_Z + .0006), (rng.uniform(.045, .085), rng.uniform(.028, .045), .0016), M["path_pebble_c"], rot=(0, 0, rng.uniform(0, 180)), seg=24, rings=10, col=col, root=root)
    # --- edge-of-path tiny meadow relief (sits on grass, outside path, inside clay plateau)
    all_cent = [(Vector((t[0][0], t[0][1], 0)) + Vector((t[1][0], t[1][1], 0)) + Vector((t[2][0], t[2][1], 0))) / 3 for t in tris]
    cand = []
    for chain, is_closed, path in chain_xy:
        segs = list(range(len(chain) - 1)) + ([len(chain) - 1] if is_closed else [])
        for si in segs:
            a = Vector((chain[si][0], chain[si][1], 0)); b = Vector((chain[(si + 1) % len(chain)][0], chain[(si + 1) % len(chain)][1], 0))
            seglen = (b - a).length
            if seglen < 1e-4: continue
            ns = max(2, min(9, int(seglen / 0.12)))
            for k in range(ns):
                t = (k + 0.5) / ns; p = a.lerp(b, t)
                if hex_margin(p.x, p.y) < 0.055: continue
                ci = min(range(len(all_cent)), key=lambda k: (all_cent[k] - p).length)
                out = (p - all_cent[ci])
                if out.length < 1e-4: continue
                out.normalize(); cand.append((p, out))
    rng.shuffle(cand); n_t = n_b = n_p = 0
    for (p, out) in cand:
        off = rng.uniform(.030, .052); q = p + out * off
        if hex_margin(q.x, q.y) < 0.07: continue
        q2 = Vector((q.x, q.y))
        if any((q2 - Vector((c.x, c.y))).length < 0.11 for c in placed): continue
        # don't put props right on the piping
        placed.append(q2)
        if n_t < 5 and rng.random() < .72:
            add_tuft(col, root, "SM_%s_PathTuft_%d" % (variant, n_t), (q.x, q.y), rng.uniform(.55, .76), seed=300 + n_t + len(variant), blades=rng.randint(3, 4), hue=n_t % 3); n_t += 1
        elif n_b < 3 and rng.random() < .62:
            add_bloom(col, root, "SM_%s_PathBloom_%d" % (variant, n_b), (q.x, q.y), size=rng.uniform(.50, .64), petals=7 if n_b % 2 == 0 else 5, tilt=rng.uniform(14, 24), petal_mat=(M["petal"] if n_b % 2 == 0 else M["petal_y"]), stem_h=.032, seed=600 + n_b)
            n_b += 1
        elif n_p < 3:
            sz = rng.uniform(.012, .020)
            add_pebble(col, root, "SM_%s_EdgePebble_%d" % (variant, n_p), (q.x, q.y), sz, sz * .8, sz * .56, [M["pebble_a"], M["pebble_c"], M["pebble_b"]][n_p % 3], rz=rng.uniform(0, 180), z=0.0, seg=22, rings=12); n_p += 1
    if len(cand) > 0 and n_t < 2:
        add_tuft(col, root, "SM_%s_PathTuftExtra" % variant, (0.0, 0.0), .5, seed=999, blades=3) if False else None
    # ---- special centre foundation inlay: clay coin / sunburst rosette
    if short == "K":
        ez = PATH_Z + 0.0010
        ell("Center_Emblem_Disc", (0, 0, ez), (.188, .188, .0065), M["emblem_a"], seg=48, rings=12, lod=1.0, col=col, root=root)
        ell("Center_Emblem_OuterRing", (0, 0, ez + .0032), (.170, .170, .0048), M["emblem_b"], seg=48, rings=10, lod=1.0, col=col, root=root)
        ell("Center_Emblem_Field", (0, 0, ez + .0050), (.150, .150, .0040), M["emblem_c"], seg=48, rings=10, lod=1.0, col=col, root=root)
        for k in range(8):
            a = math.radians(k * 45 + 22.5); rr = .092
            petal = ell("Center_Emblem_Petal_%d" % k, (rr * math.cos(a), rr * math.sin(a), ez + .0072), (.047, .026, .0038), M["emblem_a"], rot=(0, 0, k * 45 + 22.5), seg=24, rings=10, col=col, root=root)
        ell("Center_Emblem_Seed", (0, 0, ez + .0100), (.042, .042, .0080), M["emblem_b"], seg=32, rings=12, col=col, root=root)
        ell("Center_Emblem_SeedHighlight", (-.011, -.012, ez + .0165), (.016, .012, .0030), M["emblem_c"], seg=20, rings=8, rot=(0, 0, 25), col=col, root=root)
    return col, root, {"variant": variant, "pathTriangles": len(tris), "pathFootprintAreaM2": round(sum(areas), 4), "tufts": n_t, "blooms": n_b, "edgePebbles": n_p, "pathPebbles": len(placed[:3])}


# ============================================================ WATER TILE
def build_water(col=None, root=None):
    if col is None: col, root = new_col("TILE_Rework_hex_water")
    SEGW = 72; RINGS_T = [0.0, .07, .14, .21, .28, .35, .42, .48, .54, .60, .66, .72, .78, .84, .89, .93, .96, .98, 1.0]
    def wz(x, y, t):
        # soft resin ripple waves, fading to exactly z=-0.20 at the tile boundary for seamless pond tiling
        r1 = math.hypot(x - .22, y + .10); r2 = math.hypot(x + .34, y - .32)
        z = 0.0068 * math.sin(38.0 * r1) * math.exp(-(r1 / .48) ** 2) + 0.0048 * math.sin(31.0 * r2 + 1.3) * math.exp(-(r2 / .38) ** 2) + 0.0032 * math.sin(5.0 * x + .5) * math.sin(4.2 * y + .8)
        fall = (1.0 - t ** 7)
        return max(0.0, z) * fall if t < 1.0 else 0.0
    verts = [(0.0, 0.0, -0.20 + wz(0, 0, 0))]; faces = []; rs = []
    for t in RINGS_T:
        rs.append(len(verts))
        for j in range(SEGW):
            x, y = hex_ring_xy(t, j, SEGW); verts.append((x, y, -0.20 + wz(x, y, t)))
    for j in range(SEGW): faces.append((0, rs[0] + j, rs[0] + (j + 1) % SEGW))
    for i in range(len(RINGS_T) - 1):
        for j in range(SEGW):
            a = rs[i] + j; b = rs[i] + (j + 1) % SEGW; c = rs[i + 1] + (j + 1) % SEGW; d = rs[i + 1] + j; faces.append((a, b, c, d))
    # side walls: outer ring at t=1 (z=-.20) is shared; continue downward with new rings
    side = [(-.204, .999), (-.215, 1.0), (-.24, 1.0), (-.36, 1.0), (-.52, 1.0), (-.70, 1.0), (-.88, 1.0), (-.97, .998), (-.995, .978), (-1.0, .93), (-1.0, .80)]
    srs = []
    for z, r in side:
        srs.append(len(verts))
        for j in range(SEGW):
            x, y = hex_ring_xy(r, j, SEGW); verts.append((x, y, z))
    last_top = rs[-1]; top_idx = 0
    for k in range(len(side)):
        rr = last_top if k == 0 else srs[k - 1]; nn = srs[k]
        for j in range(SEGW):
            a = rr + j; b = rr + (j + 1) % SEGW; c = nn + (j + 1) % SEGW; d = nn + j; faces.append((a, b, c, d))
    cb = len(verts); verts.append((0, 0, -1.0))
    for j in range(SEGW): faces.append((cb, srs[-1] + (j + 1) % SEGW, srs[-1] + j))
    me = bpy.data.meshes.new("SM_hex_water_Rework_mesh"); me.from_pydata(verts, [], faces); me.update()
    ob = bpy.data.objects.new("SM_hex_water_Rework", me); col.objects.link(ob); ob.parent = root
    for k in ("water", "water_side_top", "water_side", "water_bottom"): me.materials.append(M[k])
    nt = len(RINGS_T) - 1
    for p in me.polygons:
        if p.index < SEGW: mi = 0
        else:
            band = (p.index - SEGW) // SEGW
            if band < nt: mi = 0
            else:
                sb = band - nt
                mi = 1 if sb < 2 else (3 if sb >= len(side) - 3 else 2)
        p.material_index = mi; p.use_smooth = True
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    # sculpted lighter ripple rings + tiny glossy bubbles/catchlights (resin pond toy detail, low contrast, center-weighted)
    def surf_z(x, y):
        # polar inside hex -> t approx via hex radial fraction
        r_in = max(abs(x * math.cos(math.radians(k * 60))) + abs(y * math.sin(math.radians(k * 60))) for k in range(3))
        return -0.20 + wz(x, y, min(1.0, r_in))
    for ri, (cx, cy, rad, mat, tube) in enumerate(((0.18, -0.08, .205, "water_hi", .0042), (0.18, -0.08, .315, "water_hi", .0034), (-0.34, 0.33, .145, "water_hi", .0038), (-0.34, 0.33, .235, "water_hi", .0030))):
        pts = []
        for j in range(56):
            a = 2 * math.pi * j / 56; x = cx + rad * math.cos(a); y = cy + rad * math.sin(a); pts.append(Vector((x, y, surf_z(x, y) + .0012)))
        rr = [tube * (0.65 + 0.35 * math.sin(math.pi * j / 55)) for j in range(56)]
        sweep("SM_hex_water_RippleRing_%d" % ri, pts, rr, [r * .72 for r in rr], [Vector((0, 0, 1))] * 56, M[mat], sides=6, close=True, col=col, root=root)
    for k, (bx, by, sz) in enumerate(((0.085, -0.035, .017), (0.205, -0.145, .011), (-0.286, 0.298, .012), (-0.40, 0.36, .008), (0.33, 0.11, .009), (-0.52, -0.33, .010))):
        ell("SM_hex_water_Catchlight_%d" % k, (bx, by, surf_z(bx, by) + .0025), (sz, sz * .52, .0030), M["water_spark"], rot=(0, 0, -24 + k * 19), seg=18, rings=8, col=col, root=root)
        if k in (0, 2):
            ell("SM_hex_water_Bubble_%d" % k, (bx + sz * 2.1, by + sz * .45, surf_z(bx + sz * 2.1, by + sz * .45) + .0020), (sz * .42, sz * .42, .0026), M["water_spark"], seg=14, rings=8, col=col, root=root)
    return col, root, {"asset": "SM_hex_water_Rework", "rawTopZ": -0.20, "topBoundaryZ": -0.20, "maxRippleZ": round(max(-.20 + wz(*[hex_ring_xy(t, 0, 1)[0], hex_ring_xy(t, 0, 1)[1], t]) for t in RINGS_T[1:-1]), 4)}


# ============================================================ FARMLAND OVERLAY (building_grain)
def build_grain(col=None, root=None):
    if col is None: col, root = new_col("TILE_Rework_building_grain")
    # --- rounded soft clay soil mound (closed manifold), footprint inset inside the hex_grass flat plateau
    SR = 64; BASE_IN = .84
    prof = []
    # side bulge: (inradius fraction of BASE_IN, z)
    prof.extend(((.86, .0), (.95, .0), (1.0, .006), (1.035, .018), (1.045, .034), (1.03, .050), (0.995, .064), (.94, .075), (.86, .083), (.74, .089), (.58, .093), (.38, .096), (.18, .098)))
    verts = []; faces = []; mats = []; rs = []
    for r, z in prof:
        rs.append(len(verts))
        for j in range(SR):
            x, y = hex_ring_xy(BASE_IN * r, j, SR); verts.append((x, y, z))
    cb = len(verts); verts.append((0, 0, 0.0))
    for j in range(SR): faces.append((cb, rs[0] + (j + 1) % SR, rs[0] + j)); mats.append(0)
    for i in range(len(prof) - 1):
        # top surface soil_top, side soil
        mi = 0 if i < 8 else 1
        for j in range(SR):
            a = rs[i] + j; b = rs[i] + (j + 1) % SR; c = rs[i + 1] + (j + 1) % SR; d = rs[i + 1] + j; faces.append((a, b, c, d)); mats.append(mi)
    ct = len(verts); verts.append((0, 0, .099))
    for j in range(SR): faces.append((ct, rs[-1] + j, rs[-1] + (j + 1) % SR)); mats.append(0)
    me = bpy.data.meshes.new("SM_building_grain_Rework_mesh"); me.from_pydata(verts, [], faces); me.update()
    ob = bpy.data.objects.new("SM_building_grain_Rework", me); col.objects.link(ob); ob.parent = root
    me.materials.append(M["soil_top"]); me.materials.append(M["soil"])
    for p, mi in zip(me.polygons, mats): p.material_index = mi; p.use_smooth = True
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()

    def ztop(x, y):
        return .097 - .021 * ((x * x + y * y) / (.83 ** 2)) ** 1.15

    def half_width(y, inr):
        R = inr / math.cos(math.radians(30))
        if abs(y) <= R / 2: return inr
        return max(0.0, 2 * inr * (1 - abs(y) / R))

    # --- tilled soil ridges (5 parallel soft beds along X, hand-shaped, tapered ends)
    rows = [-.62, -.31, 0.0, .31, .62]
    ridge_top_info = []
    for ri, y in enumerate(rows):
        xmax = half_width(y, .80) - .055
        if xmax < .14: continue
        n = 7 if abs(y) < .5 else 5
        xs = [-xmax + 2 * xmax * k / (n - 1) for k in range(n)]
        path = []; hw = []; hh = []
        for k, x in enumerate(xs):
            tt = k / (n - 1); taper = min(1.0, math.sin(math.pi * (0.10 + 0.80 * tt)) ** .32)
            path.append(Vector((x, y + .035 * math.sin(math.pi * tt * 2 + ri * 1.3), ztop(x, y) + .016)))
            hw.append(.095 * taper); hh.append(.047 * taper)
        # normals upward so halfw spans across the ridge in Y
        sweep("SM_grain_FurrowRidge_%d" % ri, path, hw, hh, [Vector((0, 0, 1))] * n, M["furrow"], sides=10, col=col, root=root)
        ridge_top_info.append((ri, y, xmax, xs))
        # darker shallow furrow trough strips between rows (soft flattened clay ribbons, subtle)
    for ti, y in enumerate((-.465, -.155, .155, .465)):
        xmax = half_width(y, .78) - .045
        pts = []; hw = []
        for k in range(5):
            x = -xmax + 2 * xmax * k / 4; tt = k / 4; pts.append(Vector((x, y + .02 * math.sin(tt * 5 + ti), ztop(x, y) + .0015))); hw.append(.018 * min(1.0, math.sin(math.pi * (.12 + .76 * tt)) ** .4))
        sweep("SM_grain_TroughShade_%d" % ti, pts, hw, [.0022] * 5, [Vector((0, 0, 1))] * 5, M["soil"], sides=6, col=col, root=root)

    # --- wheat clumps planted along each ridge (stylised clay wheat: curved stems, plump alternating grains, tips, awns + green shoots)
    rng = random.Random(4242); cluster_n = 0
    for ri, y, xmax, xs in ridge_top_info:
        for ci, x in enumerate(xs):
            if abs(x) > xmax - .06: continue
            if (ri + ci) % 2 == 1 and abs(y) > .5: continue
            base = Vector((x + rng.uniform(-.03, .03), y + .035 * math.sin(math.pi * ((x + xmax) / (2 * xmax)) * 2 + ri * 1.3) + rng.uniform(-.020, .020), ztop(x, y) + .050))
            nstalk = 2 if (ci + ri) % 3 else 3
            for s in range(nstalk):
                az = rng.uniform(-.55, .55) + (s - (nstalk - 1) / 2) * .34
                h = rng.uniform(.088, .128) - (0.018 if abs(y) > .55 else 0)
                leanx = math.sin(az) * .055; leany = rng.uniform(-.022, .022)
                top = base + Vector((leanx + (s - 1) * .018, leany + (s - 1) * .012, h))
                ctrl = [base, base + Vector((leanx * .35, leany * .35, h * .42)), base + Vector((leanx * .82 + .012 * math.sin(s * 2.1), leany * .82, h * .80)), top]
                stp = catmull(ctrl, 3); n = len(stp)
                rr = [.0043 - .0020 * (i / (n - 1)) for i in range(n)]
                sweep("SM_grain_Stalk_%d_%d" % (cluster_n, s), stp, rr, rr, [Vector((1, 0, 0))] * n, M["wheat_stem"], sides=6, col=col, root=root)
                # wheat ear along last ~17cm of the stalk (use sampled points from near top)
                ear = []
                for k in range(4):
                    t = .64 + .36 * k / 3; idx = min(n - 1, int(t * (n - 1)))
                    p = stp[idx]; dirk = (stp[min(n - 1, idx + 1)] - stp[max(0, idx - 1)]).normalized()
                    side = dirk.cross(Vector((0.2, 1, 0))).normalized()
                    if k == 0: ear.append((p, dirk, side, .95, 0))
                    else:
                        for sidek in (-1, 1):
                            pp = p + side * sidek * (.009 + .003 * k / 3) + dirk * (k * .0105)
                            ear.append((pp, dirk, side, 1.0 - .07 * k, sidek))
                # soft ear core behind the grain lobes so each ear reads as one sculpted wheat spike (not loose beads)
                ci0 = int(.80 * (n - 1)); pc = stp[ci0].copy(); dk = (stp[-1] - stp[max(0, n - 4)]).normalized(); pc += dk * .024
                core = ell("SM_grain_EarCore_%d_%d" % (cluster_n, s), tuple(pc), (.015, .0135, .054), M["wheat_shadow"], seg=18, rings=10, col=col, root=root)
                core.rotation_mode = 'QUATERNION'; core.rotation_quaternion = dk.to_track_quat('Z', 'Y')
                for ei, (pp, dirk, side, sc, sk) in enumerate(ear):
                    # grain lobe: ellipsoid elongated along the ear axis, tilted outward
                    mat = M["wheat_gold"] if (ei + s) % 3 else M["wheat_light"]
                    if sk == 0: mat = M["wheat_light"]; sz = (.0115, .0105, .0205)
                    else: sz = (.0110 * sc, .0092 * sc, .0175 * sc)
                    rotq = dirk.to_track_quat('Z', 'Y')
                    o = ell("SM_grain_Grain_%d_%d_%d" % (cluster_n, s, ei), tuple(pp), sz, mat, seg=16, rings=10, col=col, root=root)
                    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = rotq
                # two golden awns (thin bristles) from ear tip
                tip = stp[-1]
                for awn in (-1, 1):
                    ap = [tip, tip + Vector((leanx * .10 + .008 * awn, leany * .15, .024)), tip + Vector((leanx * .18 + .018 * awn, leany * .2, .045))]
                    sweep("SM_grain_Awn_%d_%d_%d" % (cluster_n, s, awn), ap, [.0022, .0017, .0008], [.0020, .0015, .0007], [Vector((1, 0, 0))] * 3, M["wheat_light"], sides=5, col=col, root=root)
                # one fresh green shoot beside each stalk
                if s == 0:
                    bx = base.x + rng.uniform(-.04, .04); by = base.y + rng.uniform(-.035, .035); az2 = rng.uniform(-1.2, 1.2); ln = rng.uniform(.045, .068)
                    pts2 = catmull([Vector((bx, by, base.z - .025)), Vector((bx + math.sin(az2) * .014, by + .010, base.z + ln * .55)), Vector((bx + math.sin(az2) * .045, by + .025, base.z + ln))], 3)
                    hw2 = [.010 * (1 - .9 * (i / (len(pts2) - 1)) ** 1.25) for i in range(len(pts2))]
                    sweep("SM_grain_Shoot_%d_%d" % (cluster_n, s), pts2, hw2, [h * .32 for h in hw2], [Vector((.3 * math.sin(az2), -1, .25)).normalized()] * len(pts2), M["shoot"] if s == 0 else M["shoot_dark"], sides=6, col=col, root=root)
            cluster_n += 1
    # --- few soil crumbs & clover on dark trenches, and one little twine-tied wooden plant label at the front edge
    rng2 = random.Random(117)
    for k in range(7):
        x = rng2.uniform(-.55, .55); y = rng2.choice([-.47, -.16, .16, .47]) + rng2.uniform(-.02, .02)
        if abs(x) > half_width(y, .78) - .09: x = max(-.35, min(.35, x))
        sz = rng2.uniform(.014, .026); ell("SM_grain_SoilCrumb_%d" % k, (x, y, ztop(x, y) + .008), (sz, sz * .8, sz * .55), M["soil"] if k % 2 else M["furrow"], rot=(0, 0, rng2.uniform(0, 180)), seg=18, rings=10, col=col, root=root)
    add_clover(col, root, "SM_grain_CloverA", (-.61, -.47), z=ztop(-.61, -.47) + .001, size=.9, rot0=15)
    add_clover(col, root, "SM_grain_CloverB", (.58, .465), z=ztop(.58, .465) + .001, size=.8, rot0=40)
    # little wooden field label stake (front-left) with twine & brass tack — hand-crafted farm marker
    sx, sy = -.625, -.585; sz0 = ztop(sx, sy) + .004
    cyl("SM_grain_Stake", (sx, sy, sz0), (sx - .012, sy - .024, sz0 + .180), .014, M["stake"], r1=.011, seg=12, col=col, root=root)
    o = ell("SM_grain_StakeBoard", (sx - .018, sy - .060, sz0 + .165), (.076, .016, .052), M["stake"], rot=(-18, 10, 16), seg=24, rings=12, col=col, root=root)
    ell("SM_grain_StakeTack", (sx - .018, sy - .077, sz0 + .171), (.011, .006, .011), M["brass"], rot=(-18, 10, 16), seg=16, rings=10, col=col, root=root)
    for k in range(2):
        torus = None
        # twine wrap as flat sweep ring around stake
        zz = sz0 + .035 + k * .012; pts = [Vector((sx - .003 * k + .016 * math.cos(a), sy - .004 * k + .016 * math.sin(a), zz)) for a in [i * 2 * math.pi / 20 for i in range(20)]]
        sweep("SM_grain_Twine_%d" % k, pts, [.0042] * 20, [.0042] * 20, [Vector((0, 0, 1))] * 20, M["twine"], sides=5, close=True, col=col, root=root)
    return col, root, {"asset": "SM_building_grain_Rework", "footprintInradiusM": BASE_IN, "rawBounds": {"min": [-0.937, -1.047, 0.0], "max": [0.937, 1.047, 0.394]}, "wheatClusters": cluster_n, "ridgeRows": len(rows)}


# ============================================================ studio / renders
def setup_studio(backdrop_z=-0.0535, bg="#A9B6A5"):
    bpy.ops.mesh.primitive_plane_add(size=40.0, location=(0, 0, backdrop_z)); g = bpy.context.object; g.name = "STUDIO_Backdrop"
    for c in list(g.users_collection): c.objects.unlink(g)
    STUDIO.objects.link(g); g.data.materials.append(make_mat("STUDIO_Ground_" + bg, bg, rough=0.9, spec=0.2))
    w = bpy.data.worlds.new("STUDIO_World"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = srgb("#DAE1DA"); w.node_tree.nodes["Background"].inputs[1].default_value = .35
    def area(name, loc, en, col, sz, target=(0, 0, 0)):
        bpy.ops.object.light_add(type='AREA', location=loc); l = bpy.context.object; l.name = name; l.data.energy = en; l.data.color = col; l.data.shape = 'DISK'; l.data.size = sz
        l.rotation_euler = (Vector(target) - l.location).to_track_quat('-Z', 'Y').to_euler()
        for c in list(l.users_collection): c.objects.unlink(l)
        STUDIO.objects.link(l); return l
    area("STUDIO_Key", (-2.4, -3.2, 3.6), 300.0, (1.0, .92, .80), 3.2); area("STUDIO_Fill", (3.2, -1.8, 2.2), 105.0, (.8, .88, 1.0), 3.6)
    area("STUDIO_Rim", (1.2, 3.4, 2.6), 180.0, (1.0, .9, .74), 2.6); area("STUDIO_Front", (0, -4, 1.2), 42.0, (1, .97, .92), 4.0)
    bpy.ops.object.camera_add(location=(-1.25, -2.65, 2.15)); cam = bpy.context.object; cam.name = "STUDIO_Camera"; STUDIO.objects.link(cam)
    for c in list(cam.users_collection):
        if c != STUDIO: c.objects.unlink(cam)
    sc.camera = cam; sc.render.engine = 'BLENDER_EEVEE'; sc.render.image_settings.file_format = 'PNG'; sc.render.film_transparent = False
    sc.view_settings.view_transform = 'Standard'; sc.view_settings.look = 'None'; sc.view_settings.exposure = -0.55
    def shot(name, loc, look, ortho=2.95, res=(1000, 800)):
        sc.render.resolution_x, sc.render.resolution_y = res; cam.location = loc
        cam.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); cam.data.type = 'ORTHO'; cam.data.ortho_scale = ortho
        sc.render.filepath = name if os.path.isabs(name) else os.path.join(OUT, name); bpy.ops.render.render(write_still=True)
    return w, g, cam, area, shot


def audit_roots(roots_cols, label):
    vl = bpy.context.view_layer; deps = bpy.context.evaluated_depsgraph_get(); tri = vv = 0; mn = [1e9] * 3; mx = [-1e9] * 3; objs = 0
    for col in roots_cols:
        for o in col.objects:
            if o.type != 'MESH': continue
            objs += 1; eo = o.evaluated_get(deps); m = eo.to_mesh(); m.calc_loop_triangles(); tri += len(m.loop_triangles); vv += len(m.vertices)
            for v in m.vertices:
                w = eo.matrix_world @ v.co
                for k in range(3): mn[k] = min(mn[k], w[k]); mx[k] = max(mx[k], w[k])
            eo.to_mesh_clear()
    return {"label": label, "meshObjects": objs, "trisEvaluated": tri, "vertsEvaluated": vv, "boundsMin": [round(v, 4) for v in mn], "boundsMax": [round(v, 4) for v in mx]}


# ============================================================ main modes
if len(ARGS) >= 2 and ARGS[0] == "road":
    variant = ARGS[1]; short = variant.replace("hex_road_", ""); sub = os.path.join(OUT, "Roads", "HexRoad_" + short); os.makedirs(sub, exist_ok=True)
    col, root, info = build_road(variant)
    w, g, cam, area, shot = setup_studio(backdrop_z=-.0535)
    # installed-mode beauty renders
    shot(os.path.join(sub, "01_top.png"), (0, -.001, 5.0), (0, 0, 0), ortho=2.55, res=(900, 900))
    shot(os.path.join(sub, "02_hero_3q.png"), (-1.25, -2.65, 2.15), (0, .02, -.01), ortho=2.95, res=(1000, 800))
    shot(os.path.join(sub, "03_back_3q.png"), (1.20, 2.80, 1.95), (0, 0, -.01), ortho=2.95, res=(1000, 800))
    # QA turntable lower-res 6 yaws (fixed elevation), full-depth & clay & underside
    R = 5.0; e = math.radians(50); yy = 2.0
    for k, yaw in enumerate((0, 90, 180, 270)):
        a = math.radians(yaw); loc = (R * math.sin(a) * math.cos(e), -R * math.cos(a) * math.cos(e) + .3, .05 + R * math.sin(e))
        shot(os.path.join(sub, "qa_yaw_%03d.png" % yaw), loc, (0, .3, -.02), ortho=2.9, res=(640, 500))
    # clay (temporarily hide backdrop & use gray override) - installed angle
    gray = make_mat("STUDIO_Clay", "#8A949A", rough=.58, spec=.25); vl = bpy.context.view_layer; vl.material_override = gray; sc.view_settings.exposure = -.90; g.hide_render = True; oldbg = tuple(w.node_tree.nodes["Background"].inputs[0].default_value); w.node_tree.nodes["Background"].inputs[0].default_value = srgb("#C9D1CF"); w.node_tree.nodes["Background"].inputs[1].default_value = .8
    shot(os.path.join(sub, "qa_clay_top.png"), (0, -.001, 5.0), (0, 0, 0), ortho=2.55, res=(700, 700))
    shot(os.path.join(sub, "qa_clay_3q.png"), (-1.25, -2.65, 2.15), (0, .02, -.01), ortho=2.95, res=(760, 610))
    # full-depth front elevation & underside with backdrop hidden
    bl = area("STUDIO_Below", (.6, -2.0, -2.3), 260.0, (.88, .93, 1.0), 3.0, target=(0, 0, -.4))
    shot(os.path.join(sub, "qa_elevation_full.png"), (0, -5.0, -.28), (0, 0, -.47), ortho=2.68, res=(760, 620))
    shot(os.path.join(sub, "qa_underside_3q.png"), (1.25, -2.3, -2.0), (0, 0, -.43), ortho=3.0, res=(760, 610))
    bpy.data.objects.remove(bl, do_unlink=True); vl.material_override = None; sc.view_settings.exposure = -.55; g.hide_render = False; w.node_tree.nodes["Background"].inputs[0].default_value = oldbg; w.node_tree.nodes["Background"].inputs[1].default_value = .35
    info["stats"] = audit_roots([col], "hex_road_" + short + " rework"); json.dump(info, open(os.path.join(sub, "stats.json"), "w", encoding="utf-8"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(sub, "HexRoad_" + short + "_Rework_v1.blend")); print("TILE_DONE", variant, info["stats"])

elif len(ARGS) >= 1 and ARGS[0] == "water":
    sub = os.path.join(OUT, "Water"); os.makedirs(sub, exist_ok=True); col, root, info = build_water()
    w, g, cam, area, shot = setup_studio(backdrop_z=-.203, bg="#A4B5AE")
    shot(os.path.join(sub, "01_top.png"), (0, -.001, 5.0), (0, 0, 0), ortho=2.55, res=(900, 900))
    shot(os.path.join(sub, "02_hero_3q.png"), (-1.25, -2.65, 2.15), (0, .02, -.10), ortho=2.95, res=(1000, 800))
    shot(os.path.join(sub, "03_back_3q.png"), (1.20, 2.80, 1.95), (0, 0, -.10), ortho=2.95, res=(1000, 800))
    R = 5.0; e = math.radians(50)
    for yaw in (0, 90, 180, 270):
        a = math.radians(yaw); loc = (R * math.sin(a) * math.cos(e), -R * math.cos(a) * math.cos(e) + .3, .05 + R * math.sin(e))
        shot(os.path.join(sub, "qa_yaw_%03d.png" % yaw), loc, (0, .3, -.10), ortho=2.9, res=(640, 500))
    gray = make_mat("STUDIO_Clay", "#8A949A", rough=.58, spec=.25); vl = bpy.context.view_layer; vl.material_override = gray; sc.view_settings.exposure = -.90; g.hide_render = True; oldbg = tuple(w.node_tree.nodes["Background"].inputs[0].default_value); w.node_tree.nodes["Background"].inputs[0].default_value = srgb("#C9D1CF"); w.node_tree.nodes["Background"].inputs[1].default_value = .8
    shot(os.path.join(sub, "qa_clay_top.png"), (0, -.001, 5.0), (0, 0, 0), ortho=2.55, res=(700, 700))
    shot(os.path.join(sub, "qa_clay_3q.png"), (-1.25, -2.65, 2.15), (0, .02, -.10), ortho=2.95, res=(760, 610))
    bl = area("STUDIO_Below", (.6, -2.0, -2.6), 260.0, (.88, .93, 1.0), 3.0, target=(0, 0, -.5))
    shot(os.path.join(sub, "qa_elevation_full.png"), (0, -5.0, -.38), (0, 0, -.60), ortho=2.68, res=(760, 620))
    shot(os.path.join(sub, "qa_underside_3q.png"), (1.25, -2.3, -2.4), (0, 0, -.58), ortho=3.0, res=(760, 610))
    bpy.data.objects.remove(bl, do_unlink=True); vl.material_override = None; sc.view_settings.exposure = -.55; g.hide_render = False; w.node_tree.nodes["Background"].inputs[0].default_value = oldbg; w.node_tree.nodes["Background"].inputs[1].default_value = .35
    info["stats"] = audit_roots([col], "hex_water rework"); json.dump(info, open(os.path.join(sub, "stats.json"), "w", encoding="utf-8"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(sub, "HexWater_Rework_v1.blend")); print("TILE_DONE water", info["stats"])

elif len(ARGS) >= 1 and ARGS[0] == "grain":
    sub = os.path.join(OUT, "Grain"); os.makedirs(sub, exist_ok=True); col, root, info = build_grain()
    w, g, cam, area, shot = setup_studio(backdrop_z=-.001, bg="#A9B6A5")
    shot(os.path.join(sub, "01_top.png"), (0, -.001, 5.0), (0, 0, .06), ortho=2.35, res=(900, 900))
    shot(os.path.join(sub, "02_hero_3q.png"), (-1.25, -2.65, 2.15), (0, .02, .07), ortho=2.85, res=(1000, 800))
    shot(os.path.join(sub, "03_back_3q.png"), (1.20, 2.80, 1.95), (0, 0, .07), ortho=2.85, res=(1000, 800))
    shot(os.path.join(sub, "04_wheat_detail.png"), (0.35, -1.7, .78), (-.05, -.08, .23), ortho=.95, res=(1000, 800))
    R = 5.0; e = math.radians(50)
    for yaw in (0, 90, 180, 270):
        a = math.radians(yaw); loc = (R * math.sin(a) * math.cos(e), -R * math.cos(a) * math.cos(e) + .3, .12 + R * math.sin(e))
        shot(os.path.join(sub, "qa_yaw_%03d.png" % yaw), loc, (0, .3, .08), ortho=2.9, res=(640, 500))
    gray = make_mat("STUDIO_Clay", "#8A949A", rough=.58, spec=.25); vl = bpy.context.view_layer; vl.material_override = gray; sc.view_settings.exposure = -.90; g.hide_render = True; oldbg = tuple(w.node_tree.nodes["Background"].inputs[0].default_value); w.node_tree.nodes["Background"].inputs[0].default_value = srgb("#C9D1CF"); w.node_tree.nodes["Background"].inputs[1].default_value = .8
    shot(os.path.join(sub, "qa_clay_top.png"), (0, -.001, 5.0), (0, 0, .06), ortho=2.35, res=(700, 700))
    shot(os.path.join(sub, "qa_clay_3q.png"), (-1.25, -2.65, 2.15), (0, .02, .07), ortho=2.85, res=(760, 610))
    bl = area("STUDIO_Below", (.6, -2.0, -2.3), 260.0, (.88, .93, 1.0), 3.0, target=(0, 0, .1))
    shot(os.path.join(sub, "qa_elevation_full.png"), (0, -5.0, .12), (0, 0, .175), ortho=2.48, res=(760, 620))
    shot(os.path.join(sub, "qa_underside_3q.png"), (1.25, -2.3, -2.0), (0, 0, .0), ortho=2.9, res=(760, 610))
    bpy.data.objects.remove(bl, do_unlink=True); vl.material_override = None; sc.view_settings.exposure = -.55; g.hide_render = False; w.node_tree.nodes["Background"].inputs[0].default_value = oldbg; w.node_tree.nodes["Background"].inputs[1].default_value = .35
    info["stats"] = audit_roots([col], "building_grain rework"); json.dump(info, open(os.path.join(sub, "stats.json"), "w", encoding="utf-8"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(sub, "GrainField_Rework_v1.blend")); print("TILE_DONE grain", info["stats"])

elif len(ARGS) >= 1 and ARGS[0] == "lineup":
    sub = OUT; cols = []
    # append accepted hex_grass tile (source blend untouched)
    gb = os.path.join(ROOT, "Saved", "Review", "TileRework", "HexGrass_Rework", "HexGrass_Rework_v1.blend")
    with bpy.data.libraries.load(gb, link=False) as (src, dst):
        dst.collections = ["TILE_HexGrass_Rework_v1"]
    gc = dst.collections[0]; sc.collection.children.link(gc); cols.append(("grass", gc, None))
    for v in ("hex_road_A", "hex_road_B", "hex_road_E", "hex_road_F", "hex_road_H", "hex_road_M", "hex_road_K"):
        c, r, _ = build_road(v, render=False); cols.append((v, c, r))
    cw, rw, _ = build_water(); cols.append(("water", cw, rw))
    cg, rg, _ = build_grain(); cols.append(("grain", cg, rg))
    # arrange 2 rows x 5, alternating family members (grass, H, water, grain, K / A, B, E, F, M)
    order = [("grass", -5.1, 1.36), ("hex_road_H", -2.55, 1.36), ("hex_road_K", 0.0, 1.36), ("water", 2.55, 1.36), ("grain", 5.1, 1.36),
             ("hex_road_A", -5.1, -1.36), ("hex_road_B", -2.55, -1.36), ("hex_road_E", 0.0, -1.36), ("hex_road_F", 2.55, -1.36), ("hex_road_M", 5.1, -1.36)]
    cmap = {n: (c, r) for n, c, r in cols}
    for n, x, y in order:
        c, r = cmap[n]
        if n == "grass":
            root = bpy.data.objects.get("HEXRework_Root")
        else: root = r
        root.location.x = x; root.location.y = y
    w, g, cam, area, shot = setup_studio(backdrop_z=-.205, bg="#B7C1B2")
    sc.view_settings.exposure = -.42
    shot(os.path.join(sub, "Family_Lineup_all_tiles.png"), (-3.6, -16.0, 10.8), (0, 0, -.05), ortho=14.2, res=(2200, 1180))
    shot(os.path.join(sub, "Family_Lineup_front_top.png"), (0, -7.0, 12.0), (0, 0, 0), ortho=13.4, res=(2200, 1180))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(sub, "AllTiles_Family_Lineup_v1.blend")); print("TILE_DONE lineup")
else:
    print("UNKNOWN_ARGS", ARGS)
