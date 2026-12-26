# -*- coding: utf-8 -*-
"""Reproducible Cycles preview renders for the P12 grass pack.

Opens the neutral-mesh master Grass_Atlas.blend, swaps in ATTRIBUTE-DRIVEN preview
materials (palette colours read UV0.u + COLOR_0.R/G/B at render time), stages the tufts
on a warm studio cyclorama with low-poly soil pads (preview props only, never exported)
and writes clean PNGs to Art/Created/Production/Grass/Previews_Clean/.

Usage:
  blender -b --factory-startup --python Tools/BlenderArt/Grass/grass_render.py -- --shot palette --quick
  blender -b --factory-startup --python Tools/BlenderArt/Grass/grass_render.py -- --shot flowers
  blender -b --factory-startup --python Tools/BlenderArt/Grass/grass_render.py -- --shot attr
"""
import bpy
import sys
import os
import math
import time
import json
import random
import argparse
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import grass_spec as S

OUT = S.OUT
CLEAN = S.CLEAN
REPORT = os.path.join(HERE, "grass_render_report.json")
PREVIEW_COLL = "GRASS_PREVIEW_STAGE"

REPORT_DATA = {}


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--blend", default=os.path.join(OUT, S.BLEND_NAME))
    ap.add_argument("--shot", default="palette")   # palette | flowers | attr | all
    ap.add_argument("--width", type=int, default=0)
    ap.add_argument("--height", type=int, default=0)
    ap.add_argument("--samples", type=int, default=0)
    ap.add_argument("--out", default="")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--attr-rgb", action="store_true", help="also render raw RGB COLOR_0 pass")
    ap.add_argument("--batch1", action="store_true", help="attribute shot: only the 7 grass assets available in batch 1")
    return ap.parse_args(argv)


# ---------------------------------------------------------------------------
# colour helpers
# ---------------------------------------------------------------------------
def srgb_to_lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_lin(h):
    h = h.lstrip("#")
    return tuple(srgb_to_lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


# ---------------------------------------------------------------------------
# Cycles / GPU
# ---------------------------------------------------------------------------
def setup_cycles(scene, samples, quick):
    scene.render.engine = 'CYCLES'
    ok = False
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        for dt in ("OPTIX", "CUDA"):
            try:
                prefs.compute_device_type = dt
                prefs.get_devices()
                devs = [d for d in prefs.devices if d.type == dt]
                if devs:
                    for d in prefs.devices:
                        d.use = (d.type == dt)
                    scene.cycles.device = "GPU"
                    ok = True
                    print("[GRASS-RENDER] cycles device", dt, [d.name for d in devs])
                    break
            except Exception as e:
                print("[GRASS-RENDER] device try failed", dt, e)
    except Exception as e:
        print("[GRASS-RENDER] GPU setup error", e)
    if not ok:
        scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.02 if quick else 0.012
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = 'OPTIX' if ok else 'OPENIMAGEDENOISE'
    except Exception:
        pass
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 2
    scene.cycles.transmission_bounces = 2
    scene.cycles.transparent_max_bounces = 4
    scene.render.use_persistent_data = False
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGB'
    scene.render.image_settings.color_depth = '8'
    scene.render.image_settings.compression = 30
    return "GPU" if ok else "CPU"


def set_view_transform(scene, transform, look):
    scene.view_settings.view_transform = transform
    try:
        scene.view_settings.look = look
    except Exception as e:
        print("[GRASS-RENDER] look not available", look, e)
    scene.view_settings.exposure = 0.0
    scene.view_settings.gamma = 1.0


# ---------------------------------------------------------------------------
# preview materials (attribute-driven)
# ---------------------------------------------------------------------------
_MAT_CACHE = {}


def _apply_ramp(node, stops):
    ramp = node.color_ramp
    els = ramp.elements
    ramp.interpolation = 'EASE'
    els[0].position = stops[0][0]
    els[0].color = (*hex_lin(stops[0][1]), 1.0)
    els[1].position = stops[-1][0]
    els[1].color = (*hex_lin(stops[-1][1]), 1.0)
    for pos, hx in stops[1:-1]:
        e = els.new(pos)
        e.color = (*hex_lin(hx), 1.0)


ROLE_OF_SLOT = {"Grass_Blade": "leaf", "Reed_Foliage": "leaf", "Flower_Foliage": "leaf",
                "Reed_Spike": "spike", "Flower_Petal": "petal", "Flower_Heart": "heart"}


def make_preview_material(palette_key, role):
    key = (palette_key, role)
    if key in _MAT_CACHE:
        return _MAT_CACHE[key]
    pal = S.PALETTES[palette_key]
    mat = bpy.data.materials.new("PV_%s_%s" % (role, palette_key))
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (900, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (560, 0)
    attr = nt.nodes.new("ShaderNodeAttribute")
    attr.attribute_name = "COLOR_0"
    attr.attribute_type = 'GEOMETRY'
    attr.location = (-900, 120)
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    sep.location = (-700, 120)
    nt.links.new(attr.outputs["Color"], sep.inputs[0])
    uvn = nt.nodes.new("ShaderNodeUVMap")
    uvn.uv_map = "UV0"
    uvn.location = (-900, -180)
    suv = nt.nodes.new("ShaderNodeSeparateXYZ")
    suv.location = (-700, -180)
    nt.links.new(uvn.outputs["UV"], suv.inputs[0])

    # gradient parameter t
    if role == "leaf":
        m1 = nt.nodes.new("ShaderNodeMath"); m1.operation = 'MULTIPLY'; m1.inputs[1].default_value = 0.55
        m2 = nt.nodes.new("ShaderNodeMath"); m2.operation = 'MULTIPLY'; m2.inputs[1].default_value = 0.45
        m3 = nt.nodes.new("ShaderNodeMath"); m3.operation = 'ADD'; m3.use_clamp = True
        nt.links.new(sep.outputs[0], m1.inputs[0])
        nt.links.new(suv.outputs[0], m2.inputs[0])
        nt.links.new(m1.outputs[0], m3.inputs[0])
        nt.links.new(m2.outputs[0], m3.inputs[1])
        t_socket = m3.outputs[0]
    elif role == "petal":
        t_socket = suv.outputs[0]
    elif role == "spike":
        t_socket = suv.outputs[0]
    elif role == "heart":
        m = nt.nodes.new("ShaderNodeMath"); m.operation = 'ADD'; m.use_clamp = True
        m.inputs[0].default_value = 0.70
        m.inputs[1].default_value = 0.0
        t_socket = m.outputs[0]
    else:
        raise ValueError(role)

    ramp_a = nt.nodes.new("ShaderNodeValToRGB"); ramp_a.location = (-360, 240)
    ramp_b = nt.nodes.new("ShaderNodeValToRGB"); ramp_b.location = (-360, -140)
    _apply_ramp(ramp_a, pal["main"])
    _apply_ramp(ramp_b, pal["alt"])
    nt.links.new(t_socket, ramp_a.inputs[0])
    nt.links.new(t_socket, ramp_b.inputs[0])

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = 'RGBA'
    mix.blend_type = 'MIX'
    mix.location = (-40, 60)
    mix.inputs[0].default_value = 0.5
    nt.links.new(sep.outputs[2], mix.inputs[0])        # per-element random B drives hue variant
    nt.links.new(ramp_a.outputs["Color"], mix.inputs[6])
    nt.links.new(ramp_b.outputs["Color"], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])

    rough = {"leaf": 0.52, "petal": 0.46, "heart": 0.55, "spike": 0.64}[role]
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = 0.0
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = 0.32
    if "Sheen Weight" in bsdf.inputs:
        bsdf.inputs["Sheen Weight"].default_value = 0.22 if role in ("leaf", "petal") else 0.05
        bsdf.inputs["Sheen Roughness"].default_value = 0.45

    # translucent back-lit glow for leaves / petals (stylized illustration look)
    trans_weight = {"leaf": 0.20, "petal": 0.30, "heart": 0.0, "spike": 0.04}[role]
    if trans_weight > 0.0:
        tr = nt.nodes.new("ShaderNodeBsdfTranslucent")
        tr.location = (560, -260)
        nt.links.new(mix.outputs[2], tr.inputs["Color"])
        ms = nt.nodes.new("ShaderNodeMixShader")
        ms.location = (800, 0)
        ms.inputs[0].default_value = trans_weight
        nt.links.new(bsdf.outputs[0], ms.inputs[1])
        nt.links.new(tr.outputs[0], ms.inputs[2])
        nt.links.new(ms.outputs[0], out.inputs["Surface"])
    else:
        nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    _MAT_CACHE[key] = mat
    return mat


def make_attr_material(channel):
    name = "PV_ATTR_" + channel
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    em = nt.nodes.new("ShaderNodeEmission")
    em.inputs["Strength"].default_value = 1.0
    attr = nt.nodes.new("ShaderNodeAttribute")
    attr.attribute_name = "COLOR_0"
    attr.attribute_type = 'GEOMETRY'
    if channel == "RGB":
        nt.links.new(attr.outputs["Color"], em.inputs["Color"])
    else:
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(attr.outputs["Color"], sep.inputs[0])
        idx = {"R": 0, "G": 1, "B": 2}[channel]
        comb = nt.nodes.new("ShaderNodeCombineColor")
        for k in (0, 1, 2):
            nt.links.new(sep.outputs[idx], comb.inputs[k])
        nt.links.new(comb.outputs[0], em.inputs["Color"])
    nt.links.new(em.outputs[0], out.inputs["Surface"])
    mat.use_backface_culling = False
    return mat


def plain_material(name, hex_color, rough=0.8, spec=0.25):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    b = mat.node_tree.nodes.get("Principled BSDF")
    c = hex_lin(hex_color)
    b.inputs["Base Color"].default_value = (*c, 1.0)
    b.inputs["Roughness"].default_value = rough
    if "Specular IOR Level" in b.inputs:
        b.inputs["Specular IOR Level"].default_value = spec
    mat.diffuse_color = (*c, 1.0)
    mat.use_backface_culling = False
    return mat


# ---------------------------------------------------------------------------
# scene staging helpers
# ---------------------------------------------------------------------------
def get_preview_coll():
    c = bpy.data.collections.get(PREVIEW_COLL)
    if c is None:
        c = bpy.data.collections.new(PREVIEW_COLL)
        bpy.context.scene.collection.children.link(c)
    return c


def clear_preview():
    c = bpy.data.collections.get(PREVIEW_COLL)
    if c is not None:
        for o in list(c.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(c)
    for o in list(bpy.data.objects):
        if o.type in ('LIGHT', 'CAMERA'):
            bpy.data.objects.remove(o, do_unlink=True)


def link_preview(obj):
    get_preview_coll().objects.link(obj)
    return obj


def make_cyclorama(scene, color_hex="#EBCBA9", y_curve=1.15, radius=1.5, wall_h=7.0, width=24.0):
    """Seamless warm studio sweep: floor (-Y) -> quarter cylinder -> back wall (+Y)."""
    mat = plain_material("PV_StudioSweep", color_hex, rough=0.92, spec=0.1)
    profile = []
    # floor
    for i in range(14):
        y = -9.0 + (y_curve + 9.0) * i / 14.0
        profile.append((y, 0.0))
    # quarter arc
    for i in range(0, 17):
        a = (math.pi / 2.0) * i / 16.0
        profile.append((y_curve + radius * math.sin(a), radius * (1.0 - math.cos(a))))
    # back wall
    for i in range(1, 7):
        z = radius + (wall_h - radius) * i / 6.0
        profile.append((y_curve + radius, z))
    verts = []
    nx = 2
    for i in range(nx + 1):
        x = -width / 2.0 + width * i / nx
        for (y, z) in profile:
            verts.append((x, y, z))
    n = len(profile)
    faces = []
    for i in range(nx):
        for j in range(n - 1):
            a = i * n + j
            b = i * n + j + 1
            c = (i + 1) * n + j + 1
            d = (i + 1) * n + j
            faces.append((a, b, c, d))
    mesh = bpy.data.meshes.new("PV_StudioSweep_Mesh")
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    mesh.materials.append(mat)
    for p in mesh.polygons:
        p.use_smooth = True
    obj = bpy.data.objects.new("PV_StudioSweep", mesh)
    link_preview(obj)
    return obj


def add_pad(center_x, center_y, z_top, radius, top_hex, side_hex, seed, n=14, name="Pad"):
    rnd = random.Random(seed)
    top_mat = plain_material("PV_%s_Top" % name, top_hex, rough=0.85, spec=0.18)
    side_mat = plain_material("PV_%s_Side" % name, side_hex, rough=0.82, spec=0.2)
    verts = [(0.0, 0.0, z_top + 0.004)]
    rim = []
    radii = [radius * (0.94 + 0.10 * rnd.random()) for _ in range(n)]
    for k in range(n):
        a = 2 * math.pi * k / n + rnd.uniform(-0.05, 0.05)
        r = radii[k]
        rim.append((r * math.cos(a), r * math.sin(a), z_top + rnd.uniform(-0.002, 0.002)))
    verts += rim
    m = len(verts)
    for k in range(n):
        a = 2 * math.pi * k / n
        r = radii[k] * 1.025
        verts.append((r * math.cos(a), r * math.sin(a) + 0.006 * math.sin(a * 3), 0.0))
    faces = []
    fm = []
    for k in range(n):
        k2 = (k + 1) % n
        faces.append((0, 1 + k, 1 + k2)); fm.append(0)
        faces.append((1 + k, m + k, m + k2, 1 + k2)); fm.append(1)
    mesh = bpy.data.meshes.new("PV_%s_Mesh" % name)
    mesh.from_pydata([(x + center_x, y + center_y, z) for (x, y, z) in verts], [], faces)
    mesh.update()
    mesh.materials.append(top_mat)
    mesh.materials.append(side_mat)
    for p, mi in zip(mesh.polygons, fm):
        p.material_index = mi
        p.use_smooth = False
    obj = bpy.data.objects.new("PV_" + name, mesh)
    link_preview(obj)
    return obj


def scheme_slot_palette(slot_name, scheme):
    if scheme in ("meadow", "forest", "dry"):
        return {"Grass_Blade": scheme}.get(slot_name)
    if scheme == "reed":
        return {"Reed_Foliage": "reed_foliage", "Reed_Spike": "reed_spike"}.get(slot_name)
    if scheme.startswith("flower_"):
        color = scheme.split("_", 1)[1]
        return {"Flower_Petal": "petal_" + color, "Flower_Heart": "heart", "Flower_Foliage": "meadow"}.get(slot_name)
    if scheme == "attr":
        return "ATTR"
    raise ValueError("unknown scheme " + scheme)


def place_instance(src, loc, rot_deg, scale, scheme, instance_name, attr_channel="RGB", yaw_extra=0.0):
    """Copy the generated mesh, assign preview materials reading the mesh attributes, place it."""
    mesh = src.data.copy()
    obj = bpy.data.objects.new(instance_name, mesh)
    link_preview(obj)
    for i, mat in enumerate(list(mesh.materials)):
        sl = src.data.materials[i].name if i < len(src.data.materials) else ""
        # material slot name is stored on mesh material list; copy() keeps names
        sl_name = mat.name if mat is not None else ""
        if scheme == "attr":
            mesh.materials[i] = make_attr_material(attr_channel)
        else:
            pk = scheme_slot_palette(sl_name, scheme)
            if pk is None:
                raise ValueError("no preview palette for slot %s scheme %s" % (sl_name, scheme))
            mesh.materials[i] = make_preview_material(pk, ROLE_OF_SLOT[sl_name])
    obj.location = loc
    obj.rotation_euler = (0.0, 0.0, math.radians(rot_deg + yaw_extra))
    obj.scale = (scale, scale, scale)
    return obj


def add_camera(scene, position, target, lens=74.0, name="PV_Camera"):
    cam_data = bpy.data.cameras.new(name)
    cam_data.lens = lens
    cam_data.sensor_width = 36.0
    cam_data.sensor_fit = 'HORIZONTAL'
    cam_data.clip_start = 0.02
    cam_data.clip_end = 100.0
    cam = bpy.data.objects.new(name, cam_data)
    link_preview(cam)
    cam.location = position
    d = Vector(target) - Vector(position)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    scene.camera = cam
    return cam


def orbit_camera(scene, target, az_deg, el_deg, dist, lens, name="PV_Camera"):
    a = math.radians(az_deg)
    e = math.radians(el_deg)
    t = Vector(target)
    pos = t + Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e))) * dist
    return add_camera(scene, pos, target, lens, name)


def add_sun(scene, name="PV_Sun", energy=3.2, color=(1.0, 0.86, 0.70), angle_deg=8.0, rot=(52.0, 0.0, -35.0), loc=(0, 0, 3)):
    ld = bpy.data.lights.new(name, 'SUN')
    ld.energy = energy
    ld.color = color
    ld.angle = math.radians(angle_deg)
    ob = bpy.data.objects.new(name, ld)
    ob.location = loc
    ob.rotation_euler = tuple(math.radians(v) for v in rot)
    link_preview(ob)
    return ob


def add_area(scene, name, loc, target, energy, color, size=2.5):
    ld = bpy.data.lights.new(name, 'AREA')
    ld.energy = energy
    ld.color = color
    ld.size = size
    ob = bpy.data.objects.new(name, ld)
    ob.location = loc
    ob.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    link_preview(ob)
    return ob


def setup_world(scene, hex_color="#EBCBA9", strength=0.55):
    w = bpy.data.worlds.get("PV_World") or bpy.data.worlds.new("PV_World")
    w.use_nodes = True
    bg = w.node_tree.nodes.get("Background")
    c = hex_lin(hex_color)
    bg.inputs[0].default_value = (*c, 1.0)
    bg.inputs[1].default_value = strength
    scene.world = w


def ndc_check(scene, cam, objects, res_x, res_y):
    """Worst projected NDC over all evaluated vertices of staged instances (sampled if huge)."""
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    mw = cam.matrix_world
    C = mw.translation.copy()
    X = mw.col[0].to_3d().normalized()
    Y = mw.col[1].to_3d().normalized()
    fwd = -mw.col[2].to_3d().normalized()
    tan_h = (cam.data.sensor_width / 2.0) / cam.data.lens
    aspect = res_y / float(res_x)
    worst = 0.0
    worst_lo = 9.0
    behind = 0
    for ob in objects:
        ev = ob.evaluated_get(dg)
        me = ev.to_mesh()
        step = max(1, len(me.vertices) // 400)
        for i in range(0, len(me.vertices), step):
            P = ev.matrix_world @ me.vertices[i].co
            V = P - C
            dep = V.dot(fwd)
            if dep <= 1e-5:
                behind += 1
                continue
            ax = abs(V.dot(X)) / (dep * tan_h)
            ay = abs(V.dot(Y)) / (dep * tan_h * aspect)
            worst = max(worst, ax, ay)
            worst_lo = min(worst_lo, dep)
        ev.to_mesh_clear()
    return dict(worst_ndc=round(worst, 4), min_depth=round(worst_lo, 4), behind=behind)


def render_to(scene, path, res_x, res_y):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.resolution_percentage = 100
    scene.render.filepath = path
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    dt = time.time() - t0
    print("[GRASS-RENDER] wrote %s (%dx%d) in %.1fs" % (path, res_x, res_y, dt))
    return dt


# ---------------------------------------------------------------------------
# shot 1: palette triptych (short/lush/dry in one warm scene)
# ---------------------------------------------------------------------------
def shot_palette(args):
    sc = bpy.context.scene
    quick = args.quick
    rx = args.width or (1200 if quick else 2400)
    ry = args.height or (int(round(rx * 9 / 16.0)))
    samples = args.samples or (24 if quick else 128)
    device = setup_cycles(sc, samples, quick)
    set_view_transform(sc, 'AgX', 'AgX - Medium High Contrast')
    setup_world(sc, "#E7C3A2", 0.55)
    make_cyclorama(sc, "#E7C19E")
    add_sun(sc, energy=3.9, color=(1.0, 0.85, 0.68), angle_deg=9.0, rot=(50.0, 0.0, -32.0))
    add_area(sc, "PV_Fill", (1.8, -2.2, 1.6), (0, 0, 0.25), 34.0, (1.0, 0.92, 0.84), size=3.0)
    ztop = 0.042
    pads = [(-0.66, "#ADA482", "#A77457", "Pad_Meadow", 11),
            (0.0, "#868A7B", "#796A62", "Pad_Forest", 23),
            (0.66, "#CFA97D", "#AB7B5D", "Pad_Dry", 37)]
    for (px, top, side, nm, sd) in pads:
        add_pad(px, 0.0, ztop, 0.292, top, side, sd, name=nm)
    inst = []
    plan = {
        "meadow": [  # pad centre -0.68
            ("SM_Grass_Lush_A", -0.105, 0.13, 18, 1.00), ("SM_Grass_Lush_A", 0.115, 0.135, 152, 0.93),
            ("SM_Grass_Lush_A", 0.015, 0.06, 255, 0.86),
            ("SM_Grass_Short_A", -0.175, -0.03, 12, 1.05), ("SM_Grass_Short_A", -0.055, -0.145, 115, 0.95),
            ("SM_Grass_Short_B", 0.045, -0.015, 60, 1.00), ("SM_Grass_Short_B", -0.215, 0.09, 222, 0.92),
            ("SM_Grass_Short_C", 0.195, 0.02, 192, 0.95), ("SM_Grass_Short_C", 0.095, -0.145, 300, 0.95),
        ],
        "forest": [  # pad centre 0.0
            ("SM_Grass_Lush_B", -0.10, 0.135, 78, 1.00), ("SM_Grass_Lush_B", 0.12, 0.14, 205, 0.92),
            ("SM_Grass_Lush_B", 0.0, 0.045, 305, 0.86),
            ("SM_Grass_Short_C", -0.175, -0.02, 118, 1.0), ("SM_Grass_Short_C", 0.125, -0.065, 22, 0.95),
            ("SM_Grass_Short_B", -0.045, -0.135, 176, 0.96), ("SM_Grass_Short_B", 0.2, 0.055, 260, 0.90),
            ("SM_Grass_Short_A", -0.20, 0.085, 328, 0.9),
        ],
        "dry": [  # pad centre 0.68
            ("SM_Grass_Dry_B", -0.10, 0.12, 110, 0.96), ("SM_Grass_Dry_B", 0.095, 0.14, 248, 0.88),
            ("SM_Grass_Dry_B", 0.01, 0.035, 300, 0.80),
            ("SM_Grass_Dry_A", -0.155, -0.05, 68, 1.0), ("SM_Grass_Dry_A", 0.07, -0.05, 188, 0.95),
            ("SM_Grass_Dry_A", 0.175, 0.06, 32, 0.9),
            ("SM_Grass_Short_A", -0.035, -0.16, 246, 0.82),
        ],
    }
    centres = {"meadow": -0.66, "forest": 0.0, "dry": 0.66}
    for scheme, rows in plan.items():
        for k, (aid, dx, dy, rot, scl) in enumerate(rows):
            src = bpy.data.objects[aid]
            src.hide_render = True
            ob = place_instance(src, (centres[scheme] + dx, dy, ztop + 0.002), rot, scl, scheme,
                                "PV_%s_%02d_%s" % (scheme, k, aid.replace("SM_Grass_", "")))
            inst.append(ob)
    target = (0.0, 0.0, 0.238)
    cam = orbit_camera(sc, target, az_deg=4.0, el_deg=16.5, dist=4.34, lens=78.0)
    chk = ndc_check(sc, cam, inst, rx, ry)
    print("[GRASS-RENDER] palette NDC", chk)
    out = args.out or os.path.join(CLEAN, "Clean_01_PaletteTriptych.png")
    dt = render_to(sc, out, rx, ry)
    REPORT_DATA["palette"] = dict(out=os.path.basename(out), res=[rx, ry], samples=samples, device=device, ndc=chk, seconds=round(dt, 2), instances=len(inst))
    return dict(out=os.path.basename(out), res=[rx, ry], samples=samples, device=device, ndc=chk, seconds=round(dt, 2), instances=len(inst))


# ---------------------------------------------------------------------------
# shot 2: wildflowers + reeds detail
# ---------------------------------------------------------------------------
def shot_flowers(args):
    sc = bpy.context.scene
    quick = args.quick
    rx = args.width or (1200 if quick else 2400)
    ry = args.height or (int(round(rx * 0.625)))     # 2400 x 1500
    samples = args.samples or (24 if quick else 128)
    device = setup_cycles(sc, samples, quick)
    set_view_transform(sc, 'AgX', 'AgX - Medium High Contrast')
    setup_world(sc, "#DDB292", 0.60)
    make_cyclorama(sc, "#DDAF90")
    add_sun(sc, energy=3.4, color=(1.0, 0.86, 0.70), angle_deg=9.0, rot=(50.0, 0.0, -30.0))
    add_area(sc, "PV_Fill", (1.9, -2.3, 1.6), (0.0, 0.0, 0.35), 46.0, (1.0, 0.93, 0.85), size=3.0)
    add_pad(-0.02, -0.02, 0.038, 0.555, "#D9C19B", "#AE7F61", 51, n=18, name="Pad_Detail")
    ztop = 0.040
    # A few meadow short tufts as ground context, then the hero flowers and reeds.
    plan = [
        ("SM_Grass_Short_B", -0.405, -0.02, 40, 0.72, "meadow"),
        ("SM_Grass_Short_A", 0.405, 0.035, 200, 0.72, "meadow"),
        ("SM_Grass_Short_C", -0.30, -0.17, 80, 0.62, "meadow"),
        ("SM_Reed_A", -0.235, 0.135, 15, 1.00, "reed"),
        ("SM_Reed_B", 0.255, 0.155, -32, 0.99, "reed"),
        ("SM_Flower_White_A", 0.000, -0.225, 12, 1.06, "flower_white"),
        ("SM_Flower_Pink_A", 0.150, -0.300, 60, 1.05, "flower_pink"),
        ("SM_Flower_Yellow_A", -0.130, -0.300, -20, 1.06, "flower_yellow"),
    ]
    inst = []
    for k, (aid, dx, dy, rot, scl, scheme) in enumerate(plan):
        src = bpy.data.objects[aid]
        src.hide_render = True
        inst.append(place_instance(src, (dx, dy, ztop), rot, scl, scheme, "PV_F_%02d_%s" % (k, aid.replace("SM_", ""))))
    target = (0.0, -0.05, 0.325)
    cam = orbit_camera(sc, target, az_deg=2.0, el_deg=17.0, dist=2.82, lens=52.0)
    chk = ndc_check(sc, cam, inst, rx, ry)
    print("[GRASS-RENDER] flowers/reeds NDC", chk)
    out = args.out or os.path.join(CLEAN, "Clean_02_FlowersReeds.png")
    dt = render_to(sc, out, rx, ry)
    r = dict(out=os.path.basename(out), res=[rx, ry], samples=samples, device=device, ndc=chk, seconds=round(dt, 2), instances=len(inst))
    REPORT_DATA["flowers_reeds"] = r
    return r


# ---------------------------------------------------------------------------
# shot 3: attribute visualisation (pure emission, grayscale channels + raw RGB)
# ---------------------------------------------------------------------------
def shot_attr(args):
    sc = bpy.context.scene
    quick = args.quick
    rx = args.width or (990 if quick else 1800)
    ry = args.height or (int(round(rx * 2 / 3.0)))   # 1800 x 1200
    samples = args.samples or (16 if quick else 192)
    device = setup_cycles(sc, samples, quick)
    set_view_transform(sc, 'Standard', 'None')
    setup_world(sc, "#05070A", 1.0)
    bg = sc.world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.010, 0.012, 0.016, 1.0)
    bg.inputs[1].default_value = 1.0
    sc.cycles.use_denoising = False
    sc.cycles.use_adaptive_sampling = False
    # emissive materials do not need lights; make sure none leak in
    for o in list(bpy.data.objects):
        if o.type == 'LIGHT':
            bpy.data.objects.remove(o, do_unlink=True)
    plan = [
        ("SM_Grass_Lush_A", -0.52, 0.03, 20, 1.00),
        ("SM_Grass_Short_C", -0.265, -0.03, 120, 1.00),
        ("SM_Grass_Dry_B", 0.0, 0.03, 250, 1.00),
        ("SM_Reed_A", 0.265, 0.06, 10, 0.95),
        ("SM_Flower_Pink_A", 0.515, 0.0, 40, 1.15),
    ]
    if args.batch1:
        plan = [
            ("SM_Grass_Lush_B", -0.44, 0.05, 20, 0.95),
            ("SM_Grass_Short_C", -0.19, -0.03, 120, 1.05),
            ("SM_Grass_Lush_A", 0.03, 0.03, 250, 1.00),
            ("SM_Grass_Short_B", 0.235, -0.04, 60, 1.08),
            ("SM_Grass_Dry_B", 0.445, 0.05, 15, 1.02),
        ]
    channels = ["R", "G", "B"] + (["RGB"] if args.attr_rgb else [])
    names = {"R": "Clean_03_Attr_Height_R.png", "G": "Clean_03_Attr_Wind_G.png", "B": "Clean_03_Attr_Random_B.png", "RGB": "Clean_03_Attr_RawRGB.png"}
    res = {}
    for ch in channels:
        # clear previous instances
        c = bpy.data.collections.get(PREVIEW_COLL)
        if c is not None:
            for o in list(c.objects):
                if o.type == 'MESH':
                    bpy.data.objects.remove(o, do_unlink=True)
            if ch == channels[0]:
                bpy.data.collections.remove(c)
        inst = []
        for k, (aid, dx, dy, rot, scl) in enumerate(plan):
            src = bpy.data.objects[aid]
            src.hide_render = True
            inst.append(place_instance(src, (dx, dy, 0.0), rot, scl, "attr", "PV_ATTR_%s_%02d" % (ch, k), attr_channel=ch))
        if ch == channels[0]:
            if args.batch1:
                cam = orbit_camera(sc, (0.0, 0.02, 0.325), az_deg=0.0, el_deg=7.5, dist=2.85, lens=74.0)
            else:
                cam = orbit_camera(sc, (0.0, 0.02, 0.345), az_deg=0.0, el_deg=7.5, dist=2.90, lens=74.0)
            chk = ndc_check(sc, cam, inst, rx, ry)
            print("[GRASS-RENDER] attr NDC", chk)
        names_b1 = {"R": "Clean_Batch1_Attr_Height_R.png", "G": "Clean_Batch1_Attr_Wind_G.png", "B": "Clean_Batch1_Attr_Random_B.png", "RGB": "Clean_Batch1_Attr_RawRGB.png"}
        out = os.path.join(CLEAN, names_b1[ch] if args.batch1 else names[ch]) if not args.out else args.out.replace(".png", "_" + ch + ".png")
        dt = render_to(sc, out, rx, ry)
        res[ch] = dict(out=os.path.basename(out), seconds=round(dt, 2))
    r = dict(res=res, res_px=[rx, ry], samples=samples, device=device, ndc=chk)
    REPORT_DATA["attr"] = r
    return r


def main():
    args = parse_args()
    if not os.path.exists(args.blend):
        raise SystemExit("missing blend: " + args.blend)
    bpy.ops.wm.open_mainfile(filepath=args.blend)
    # all source atlas objects are neutral preview-free meshes: hide them; only staged copies render
    for o in bpy.data.objects:
        if o.type == 'MESH':
            o.hide_render = True
    shots = ["palette", "flowers", "attr"] if args.shot == "all" else [args.shot]
    for sh in shots:
        clear_preview()
        fn = {"palette": shot_palette, "flowers": shot_flowers, "attr": shot_attr}[sh]
        r = fn(args)
        print("[GRASS-RENDER] RESULT", sh, json.dumps(r, ensure_ascii=False))
    # merge report
    old = {}
    if os.path.exists(REPORT):
        try:
            old = json.load(open(REPORT, "r", encoding="utf-8"))
        except Exception:
            old = {}
    old.update(REPORT_DATA)
    old["blender"] = bpy.app.version_string
    old["note"] = "Preview-only: palettes read vertex attributes at render time; raw GLB/FBX carry neutral gray source materials."
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(old, f, ensure_ascii=False, indent=1)


if __name__ == "__main__":
    main()
