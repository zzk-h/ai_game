# Game-ready conversion for the UE slice: merge all tile parts -> optional decimate -> author per-corner vertex colours from
# the lookdev procedural palette -> one shared vertex-colour material -> export GLB (COLOR_0) per tile variant.
# Does NOT touch raw KayKit or existing lookdev .blend files. Run:
#   blender.exe -b --factory-startup --python Tools/BlenderArt/Tiles/convert_tiles_game_ready.py
import bpy, bmesh, os, json, math, hashlib
from mathutils import Vector, noise as mnoise

ROOT = r"D:\ai_game"
OUT = os.path.join(ROOT, "Saved", "Review", "TileRework", "UE_Slice", "GameReadyGLB")
os.makedirs(OUT, exist_ok=True)
OTH = os.path.join(ROOT, "Saved", "Review", "TileRework", "OtherTiles")
GR = os.path.join(ROOT, "Saved", "Review", "TileRework", "HexGrass_Rework")
ITEMS = [
    ("SM_TileRework_Grass", os.path.join(GR, "HexGrass_Rework_v1.blend"), "TILE_HexGrass_Rework_v1", 0.42, "dry"),
    ("SM_TileRework_RoadA", os.path.join(OTH, "Roads", "HexRoad_A", "HexRoad_A_Rework_v1.blend"), "TILE_Rework_hex_road_A", 0.70, "dry"),
    ("SM_TileRework_RoadB", os.path.join(OTH, "Roads", "HexRoad_B", "HexRoad_B_Rework_v1.blend"), "TILE_Rework_hex_road_B", 0.70, "dry"),
    ("SM_TileRework_RoadE", os.path.join(OTH, "Roads", "HexRoad_E", "HexRoad_E_Rework_v1.blend"), "TILE_Rework_hex_road_E", 0.70, "dry"),
    ("SM_TileRework_RoadF", os.path.join(OTH, "Roads", "HexRoad_F", "HexRoad_F_Rework_v1.blend"), "TILE_Rework_hex_road_F", 0.70, "dry"),
    ("SM_TileRework_RoadH", os.path.join(OTH, "Roads", "HexRoad_H", "HexRoad_H_Rework_v1.blend"), "TILE_Rework_hex_road_H", 0.70, "dry"),
    ("SM_TileRework_RoadM", os.path.join(OTH, "Roads", "HexRoad_M", "HexRoad_M_Rework_v1.blend"), "TILE_Rework_hex_road_M", 0.70, "dry"),
    ("SM_TileRework_RoadK", os.path.join(OTH, "Roads", "HexRoad_K", "HexRoad_K_rework_v1.blend"), "TILE_Rework_hex_road_K", 0.76, "dry"),
    ("SM_TileRework_Water", os.path.join(OTH, "Water", "HexWater_Rework_v1.blend"), "TILE_Rework_hex_water", 0.58, "water"),
]
# typo-safe locate K blend (filesystem is case-insensitive on Windows, exact file name below)
for i, it in enumerate(ITEMS):
    if not os.path.isfile(it[1]):
        alt = os.path.join(os.path.dirname(it[1]), "HexRoad_K_Rework_v1.blend")
        ITEMS[i] = (it[0], alt, it[2], it[3], it[4])
REPORT = {"outputs": [], "note": "Game-ready slice conversion: merged mesh + decimation + per-corner vertex colours derived from the lookdev palette; no bake/UV atlas yet."}
PATH_POLYS = json.load(open(os.path.join(ROOT, "Tools", "BlenderArt", "Tiles", "data", "road_path_footprints_from_raw_kaykit.json"), encoding="utf-8"))


def r_in_hex(x, y):
    return max(abs(x * math.cos(math.radians(k * 60))) + abs(y * math.sin(math.radians(k * 60))) for k in range(3))


def dist_seg(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay; l2 = dx * dx + dy * dy
    t = 0.0 if l2 < 1e-12 else clamp(((px - ax) * dx + (py - ay) * dy) / l2)
    return math.hypot(px - (ax + dx * t), py - (ay + dy * t))


def dist_path(px, py, tris, tol=0.022):
    for a, b, c in tris:
        d1 = (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])
        d2 = (c[0] - b[0]) * (py - b[1]) - (c[1] - b[1]) * (px - b[0])
        d3 = (a[0] - c[0]) * (py - c[1]) - (a[1] - c[1]) * (px - c[0])
        if (d1 >= -1e-9 and d2 >= -1e-9 and d3 >= -1e-9) or (d1 <= 1e-9 and d2 <= 1e-9 and d3 <= 1e-9):
            return 0.0
        if min(dist_seg(px, py, a[0], a[1], b[0], b[1]), dist_seg(px, py, b[0], b[1], c[0], c[1]), dist_seg(px, py, c[0], c[1], a[0], a[1])) < tol:
            return 0.0
    return 1.0


SEAM_GRASS = (0.2747, 0.5089, 0.1096)   # linear of sRGB #8FBD5D
SEAM_WATER = (0.0110, 0.2462, 0.3050)   # linear of sRGB #1B8896


def clean_base(matname):
    return matname.split(".")[0]


def clamp(x, a=0.0, b=1.0): return max(a, min(b, x))


def srgb_to_lin(c): return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def get_sampler(mat):
    """Return (kind, data): 'const' -> linear rgb; 'ramp' -> (stops, noise_scale, offset)."""
    nt = mat.node_tree
    if not nt: return ("const", (0.5, 0.5, 0.5))
    bs = None
    for n in nt.nodes:
        if n.type == 'BSDF_PRINCIPLED': bs = n; break
    if not bs: return ("const", (0.5, 0.5, 0.5))
    inp = bs.inputs.get("Base Color")
    if inp is not None and inp.is_linked:
        # walk upstream to find a ColorRamp
        ramp = None; scale = 2.0; visited = set()
        def walk(node, depth=0):
            nonlocal ramp, scale
            if node is None or node.name in visited or depth > 8: return
            visited.add(node.name)
            if node.type == 'VALTORGB' and ramp is None:
                ramp = node
            if node.type == 'TEX_NOISE' and "Scale" in node.inputs:
                try: scale = float(node.inputs["Scale"].default_value)
                except Exception: pass
            for si in node.inputs:
                for l in si.links: walk(l.from_node, depth + 1)
        walk(inp.links[0].from_node)
        if ramp is not None:
            stops = [(float(e.position), tuple(e.color[:3])) for e in ramp.color_ramp.elements]
            stops.sort(key=lambda x: x[0])
            name = clean_base(mat.name)
            # stable per-material offset in noise domain so different materials do not line up
            h = hashlib.md5(name.encode()).digest(); off = Vector((h[0] / 255.0 * 13.0, h[1] / 255.0 * 13.0, h[2] / 255.0 * 13.0))
            return ("ramp", (stops, max(0.3, scale), off))
        return ("const", tuple(inp.default_value[:3]) if False else tuple(bs.inputs["Base Color"].default_value[:3]))
    bc = inp.default_value if inp is not None else (0.5, 0.5, 0.5, 1.0)
    return ("const", (float(bc[0]), float(bc[1]), float(bc[2])))


def eval_ramp(t, stops):
    if t <= stops[0][0]: return stops[0][1]
    for i in range(len(stops) - 1):
        a, b = stops[i], stops[i + 1]
        if t <= b[0]:
            f = (t - a[0]) / max(1e-6, b[0] - a[0]); return tuple(a[1][k] + (b[1][k] - a[1][k]) * f for k in range(3))
    return stops[-1][1]


def sample(kind, data, co):
    if kind == "const": return data
    stops, scale, off = data
    p = Vector((co.x * scale, co.y * scale, co.z * scale)) + off
    # two-octave Perlin, roughly remapped to Blender noise Fac distribution
    v = mnoise.noise(p) + 0.32 * mnoise.noise(p * 2.07 + Vector((7.1, 3.3, 5.7)))
    t = clamp(0.5 + 0.62 * v, 0.0, 1.0)
    return eval_ramp(t, stops)


def make_vertex_material(name, roughness, specular):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree
    bs = nt.nodes.get("Principled BSDF"); bs.inputs["Roughness"].default_value = roughness; bs.inputs["Base Color"].default_value = (0.8, 0.8, 0.8, 1.0)
    if "Specular IOR Level" in bs.inputs: bs.inputs["Specular IOR Level"].default_value = specular
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.layer_name = "Col"
    nt.links.new(vc.outputs["Color"], bs.inputs["Base Color"])
    return m


def tri_count(mesh):
    mesh.calc_loop_triangles(); return len(mesh.loop_triangles)


for asset, blend, collname, ratio, kind in ITEMS:
    bpy.ops.wm.open_mainfile(filepath=blend)
    coll = bpy.data.collections.get(collname)
    if coll is None:
        # fallback: any collection starting with TILE_ that contains meshes
        cands = [c for c in bpy.data.collections if c.name.startswith("TILE_") and any(o.type == 'MESH' for o in c.objects)]
        coll = cands[0] if cands else None
    if coll is None:
        print("CONVERT_MISSING_COLLECTION", asset, collname); continue
    meshes = [o for o in coll.objects if o.type == 'MESH']
    if not meshes: print("CONVERT_NO_MESH", asset); continue
    # ---- SEAMLESS FIX (v2): flatten the lookdev clay rim/chamfer on the base plate so neighbouring tops meet flush at z=0.
    # Only the base plate object is edited in this ephemeral conversion session (lookdev .blend files are never saved/edited).
    base_plate = next((o for o in meshes if o.name == "SM_HexGrass_Rework_v1" or o.name.endswith("_Rework_Base")), None)
    if base_plate is not None and kind != "water":
        tris_for_path = PATH_POLYS.get("hex_road_" + asset[-1]) if "Road" in asset else None
        n_flat = 0
        for v in base_plate.data.vertices:
            x, y, z = v.co
            if -0.070 < z < 0.020 and r_in_hex(x, y) > 0.0:
                if tris_for_path is None or dist_path(x, y, tris_for_path) > 0.0:
                    v.co.z = 0.0; n_flat += 1
        base_plate.data.update()
        print("SEAM_FLATTEN", asset, n_flat)
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in meshes: o.select_set(True)
    base = next((o for o in meshes if "Base" in o.name or "Water_Rework" in o.name or o == meshes[0]), meshes[0])
    bpy.context.view_layer.objects.active = base
    before_tris = sum(tri_count(o.data) for o in meshes); before_objs = len(meshes)
    bpy.ops.object.join(); obj = bpy.context.object; obj.name = asset; obj.data.name = asset + "_mesh"
    # clear parent transform safely: apply world transform into mesh data and reset object transform
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if ratio < 0.995:
        mod = obj.modifiers.new("GameReadyDecimate", 'DECIMATE'); mod.decimate_type = 'COLLAPSE'; mod.ratio = ratio; mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)
    mesh = obj.data; mesh.update()
    after_tris = tri_count(mesh)
    # vertex colours per corner from original material slots
    samplers = {}; roles = {}
    top_name = ("HexGrass_Top_HandPaintedMeadow" if asset.endswith("Grass") else "Tiles_Top_Meadow")
    top_slot = next((s for s in mesh.materials if s is not None and top_name in s.name), None)
    top_sampler = get_sampler(top_slot) if top_slot is not None else ("const", (0.5, 0.5, 0.5))
    for i, slot in enumerate(mesh.materials):
        if slot is None: samplers[i] = ("const", (0.5, 0.5, 0.5)); roles[i] = "plain"; continue
        nm = slot.name
        if kind != "water" and ("Lip" in nm or "Chamfer" in nm) and top_slot is not None:
            samplers[i] = top_sampler; roles[i] = "grass_border"
        elif ("_Top_" in nm and kind != "water") and top_slot is not None:
            samplers[i] = top_sampler; roles[i] = "grass_border"
        elif kind == "water" and "Resin" in nm:
            samplers[i] = get_sampler(slot); roles[i] = "water_border"
        else:
            samplers[i] = get_sampler(slot); roles[i] = "plain"
    attr = mesh.color_attributes.get("Col")
    if attr is None: attr = mesh.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    matw = obj.matrix_world
    verts = mesh.vertices; loops = mesh.loops
    cache = {}
    for poly in mesh.polygons:
        mi = poly.material_index; smp = samplers.get(mi, ("const", (0.5, 0.5, 0.5)))
        kindm, data = smp; role = roles.get(mi, "plain")
        for li in poly.loop_indices:
            vi = loops[li].vertex_index; co = matw @ verts[vi].co
            # cache per vertex per material for speed
            key = (vi, mi)
            col = cache.get(key)
            if col is None:
                col = sample(kindm, data, co)
                if role != "plain":
                    r = r_in_hex(co.x, co.y); edge = clamp((r - 0.66) / 0.27)
                    if edge > 0.0:
                        target = SEAM_WATER if role == "water_border" else SEAM_GRASS
                        col = tuple(col[k] * (1.0 - edge) + target[k] * edge for k in range(3))
                cache[key] = col
            attr.data[li].color = (col[0], col[1], col[2], 1.0)
    mesh.color_attributes.active_color = attr
    mesh.color_attributes.render_color_index = 0
    # one shared material per asset kind
    mesh.materials.clear()
    if kind == "water": mesh.materials.append(make_vertex_material("M_TownTileRework_WaterVertexColor", 0.24, 0.5))
    else: mesh.materials.append(make_vertex_material("M_TownTileRework_MatteVertexColor", 0.58, 0.32))
    for p in mesh.polygons: p.material_index = 0; p.use_smooth = True
    mesh.update()
    # rename only, export selection
    for o in bpy.context.view_layer.objects: o.select_set(False)
    obj.select_set(True); bpy.context.view_layer.objects.active = obj
    outfile = os.path.join(OUT, asset + ".glb")
    bpy.ops.export_scene.gltf(filepath=outfile, export_format='GLB', use_selection=True, export_apply=True, export_yup=True, export_vertex_color='ACTIVE', export_all_vertex_colors=False, export_active_vertex_color_when_no_material=True, export_materials='EXPORT', export_cameras=False, export_lights=False)
    # quick readback of exported GLB JSON (COLOR_0 present, bounds in glTF space)
    raw = open(outfile, "rb").read(); jl = int.from_bytes(raw[12:16], "little"); gj = json.loads(raw[20:20 + jl])
    prim = gj["meshes"][0]["primitives"][0]; attrs = list(prim["attributes"].keys())
    posacc = gj["accessors"][prim["attributes"]["POSITION"]]
    item = {"asset": asset, "glb": outfile, "glbBytes": len(raw), "inputObjects": before_objs, "inputTris": before_tris, "outputTris": after_tris, "vertices": posacc["count"],
            "attributes": attrs, "materials": [m.get("name") for m in gj.get("materials", [])], "boundsMinGltf": [round(v, 4) for v in posacc["min"]], "boundsMaxGltf": [round(v, 4) for v in posacc["max"]], "decimateRatio": ratio}
    REPORT["outputs"].append(item); print("CONVERT_DONE", json.dumps(item, ensure_ascii=False))
with open(os.path.join(OUT, "game_ready_conversion_report.json"), "w", encoding="utf-8") as f: json.dump(REPORT, f, indent=1, ensure_ascii=False)
print("CONVERT_ALL_DONE", len(REPORT["outputs"]))
