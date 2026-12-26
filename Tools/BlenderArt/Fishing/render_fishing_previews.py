# -*- coding: utf-8 -*-
"""Stage and render the AI Town Fishing assets in real Blender Cycles.

Usage (after build_fishing_art.py has produced FishingAssets.blend):
    blender.exe -b --factory-startup --python render_fishing_previews.py -- --shots fish_pair,unripe,ripe,rod,waterline [--draft] [--outdir DIR]

Every pixel comes from Cycles rendering the generated meshes. Annotation / titles
are added afterwards by compose_fishing_panels.py with Pillow.
The staged presentation is saved back into FishingAssets.blend when --save-stage is given.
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
from fishing_meshlib import ellipsoid, torus, revolve, Shell

import bpy
from mathutils import Vector, Euler

LOG = []


def log(s):
    print("[render] " + str(s), flush=True)
    LOG.append(str(s))


def lin(h):
    h = h.lstrip("#")
    v = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple((c / 12.92) if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in v) + (1.0,)


# ---------------------------------------------------------------------------
# Renderer / world
# ---------------------------------------------------------------------------
def enable_cycles(sc, draft=False, exposure=-1.25, view="Khronos PBR Neutral", look_override=None):
    sc.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    chosen = None
    for dt in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = dt
            prefs.get_devices()
            gpu_devs = [d for d in prefs.devices if d.type == dt]
            if gpu_devs:
                for d in prefs.devices:
                    d.use = (d.type == dt)
                chosen = dt
                break
        except Exception as e:
            log(f"device probe {dt}: {e!r}")
    if chosen:
        sc.cycles.device = "GPU"
    else:
        sc.cycles.device = "CPU"
        for d in prefs.devices:
            d.use = (d.type == "CPU")
    log(f"Cycles device={sc.cycles.device} backend={chosen or 'CPU'} devices={[(d.name, d.type, d.use) for d in prefs.devices]}")
    sc.cycles.samples = 28 if draft else 160
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.adaptive_threshold = 0.035 if draft else 0.012
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPTIX" if chosen == "OPTIX" else "OPENIMAGEDENOISE"
    except Exception as e:
        log("denoiser fallback: " + repr(e))
    try:
        sc.cycles.denoising_use_gpu = bool(chosen)
    except Exception:
        pass
    sc.cycles.max_bounces = 6
    sc.cycles.diffuse_bounces = 3
    sc.cycles.glossy_bounces = 4
    sc.cycles.transmission_bounces = 4
    sc.cycles.transparent_max_bounces = 4
    sc.cycles.caustics_reflective = False
    sc.cycles.caustics_refractive = False
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGB"
    sc.render.image_settings.color_depth = "8"
    sc.render.image_settings.compression = 30
    sc.render.film_transparent = False
    sc.render.use_persistent_data = False
    sc.view_settings.view_transform = view
    look = "None"
    if look_override:
        sc.view_settings.look = look_override
        look = look_override
    elif view == "AgX":
        for candidate in ("AgX - Medium High Contrast", "AgX - Punchy", "None"):
            try:
                sc.view_settings.look = candidate
                look = candidate
                break
            except Exception:
                continue
    else:
        try:
            sc.view_settings.look = "None"
        except Exception:
            pass
    log(f"view transform={sc.view_settings.view_transform} look={sc.view_settings.look} exposure={exposure}")
    sc.view_settings.exposure = float(exposure)
    sc.view_settings.gamma = 1.0


def set_world(sc, hexcol="#FFF0DE", strength=0.48):
    w = bpy.data.worlds.get("STG_World") or bpy.data.worlds.new("STG_World")
    w.use_nodes = True
    bg = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = lin(hexcol)
    bg.inputs["Strength"].default_value = strength
    sc.world = w


def stage_material(name, hexcol, rough=0.5, metal=0.0, coat=0.0, coat_rough=0.08,
                   emission=None, em_strength=0.0):
    nm = "STG_" + name
    # Reuse (never remove) stage materials: removing an existing datablock would
    # detach it from puddles built by an earlier call and silently fall back to white.
    mat = bpy.data.materials.get(nm)
    if mat is None:
        mat = bpy.data.materials.new(nm)
    mat.use_nodes = True
    b = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    col = lin(hexcol)
    b.inputs["Base Color"].default_value = col
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if "Coat Weight" in b.inputs:
        b.inputs["Coat Weight"].default_value = coat
        b.inputs["Coat Roughness"].default_value = coat_rough
    if emission:
        b.inputs["Emission Color"].default_value = lin(emission)
        b.inputs["Emission Strength"].default_value = em_strength
    mat.diffuse_color = col
    return mat


def new_stage_collection(sc):
    old = bpy.data.collections.get("STAGE_PreviewOnly")
    if old:
        for o in list(old.objects):
            data = o.data
            bpy.data.objects.remove(o, do_unlink=True)
            if data and getattr(data, "users", 1) == 0:
                try:
                    if isinstance(data, bpy.types.Mesh):
                        bpy.data.meshes.remove(data)
                    elif isinstance(data, bpy.types.Light):
                        bpy.data.lights.remove(data)
                    elif isinstance(data, bpy.types.Camera):
                        bpy.data.cameras.remove(data)
                except Exception:
                    pass
        bpy.data.collections.remove(old)
    col = bpy.data.collections.new("STAGE_PreviewOnly")
    sc.collection.children.link(col)
    return col


def add_shell_mesh(col, name, shell, mat, location=(0, 0, 0), scale=(1, 1, 1), rot=(0, 0, 0)):
    me = bpy.data.meshes.new("STG_" + name + "_Mesh")
    me.from_pydata(shell.verts, [], shell.faces)
    me.update()
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mat)
    ob = bpy.data.objects.new("STG_" + name, me)
    col.objects.link(ob)
    ob.location = location
    ob.scale = scale
    ob.rotation_euler = rot
    return ob


def add_plane(col, name, size, z, mat):
    me = bpy.data.meshes.new("STG_" + name + "_Mesh")
    s = size / 2.0
    me.from_pydata([(-s, -s, z), (s, -s, z), (s, s, z), (-s, s, z)], [], [(0, 1, 2, 3)])
    me.update()
    me.materials.append(mat)
    ob = bpy.data.objects.new("STG_" + name, me)
    col.objects.link(ob)
    return ob


def add_area(col, name, loc, target, energy, color, size, shape="DISK", size_y=None):
    ld = bpy.data.lights.new("STG_" + name, type="AREA")
    ld.energy = energy
    ld.color = color
    ld.shape = shape
    ld.size = size
    if size_y is not None and shape == "RECTANGLE":
        ld.size_y = size_y
    ob = bpy.data.objects.new("STG_" + name, ld)
    col.objects.link(ob)
    ob.location = loc
    ob.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    return ob


def add_camera(col, loc, target, lens, name="Camera"):
    cd = bpy.data.cameras.new("STG_" + name)
    cd.lens = lens
    cd.sensor_width = 36.0
    cd.clip_start = 0.01
    cd.clip_end = 200.0
    ob = bpy.data.objects.new("STG_" + name, cd)
    col.objects.link(ob)
    ob.location = loc
    ob.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    return ob


def project_report(sc, cam, objects, tag=""):
    bpy.context.view_layer.update()
    W, H = sc.render.resolution_x, sc.render.resolution_y
    cdata = cam.data
    tan_h = (cdata.sensor_width / 2.0) / cdata.lens
    tan_v = tan_h * H / W
    inv = cam.matrix_world.inverted()
    xs, ys = [], []
    behind = 0
    for ob in objects:
        mw = ob.matrix_world
        for v in ob.data.vertices:
            pc = inv @ (mw @ v.co)
            depth = -pc.z
            if depth <= 1e-4:
                behind += 1
                continue
            xs.append(pc.x / (depth * tan_h))
            ys.append(pc.y / (depth * tan_v))
    mx, my = max(abs(min(xs)), abs(max(xs))), max(abs(min(ys)), abs(max(ys)))
    rep = {"shot": tag, "max_abs_ndc_x": round(mx, 4), "max_abs_ndc_y": round(my, 4),
           "ndc_x_min_max": [round(min(xs), 4), round(max(xs), 4)],
           "ndc_y_min_max": [round(min(ys), 4), round(max(ys), 4)],
           "inside_frame": mx < 1.0 and my < 1.0 and behind == 0}
    log(f"PROJECTION {rep}")
    return rep


# ---------------------------------------------------------------------------
# Asset posing helpers
# ---------------------------------------------------------------------------
def reset_assets(visible=()):
    """Return all props to identity and render only the listed asset keys."""
    objs = {}
    for key, info in spec.ASSETS.items():
        ob = bpy.data.objects.get(info["object"])
        if ob is None:
            raise RuntimeError("asset object missing from blend: " + info["object"])
        ob.hide_render = key not in visible
        ob.hide_set(False)
        ob.location = (0.0, 0.0, 0.0)
        ob.rotation_euler = (0.0, 0.0, 0.0)
        ob.scale = (1.0, 1.0, 1.0)
        objs[key] = ob
    return objs


def add_fish_puddle(col, x, y, z_floor, accent="#E6FFF7"):
    """Opaque glossy 'resin water' puddle with three pale ripple lines. Stage only."""
    water = stage_material("Water_Teal", "#3CBEC8", rough=0.085, coat=0.50, coat_rough=0.05,
                           emission="#3CBEC8", em_strength=0.018)
    ripple = stage_material("Ripple_Cream", accent, rough=0.22, coat=0.22,
                            emission=accent, em_strength=0.075)
    rx, ry, rz = 0.252, 0.176, 0.0135
    body = ellipsoid((0, 0, 0), (rx, ry, rz), 56, 18, "ripple", name="puddle")
    add_shell_mesh(col, f"Puddle_{x:+.2f}", body, water, location=(x, y, z_floor - 0.0006))
    for k, (rho, width) in enumerate(((0.50, 0.0062), (0.70, 0.0070), (0.86, 0.0060))):
        ring = torus((0, 0, 0), rho, width, "Z", 72, 8, "ripple", name="ring")
        zs = rz * math.sqrt(max(0.0, 1.0 - rho * rho))
        add_shell_mesh(col, f"Ripple_{x:+.2f}_{k}", ring, ripple,
                       location=(x, y, z_floor - 0.0006 + zs + 0.0004), scale=(rx, ry, 0.34))
    # tiny bright bead highlights (opaque cream 'sparkle' droplets) on the water
    sparkle = stage_material("Dew_Highlight", "#F4FFFB", rough=0.12, coat=0.5, emission="#E8FFF8", em_strength=0.22)
    for j, (dx, dy, rr) in enumerate(((0.175, 0.080, 0.0075), (0.195, 0.065, 0.0045), (-0.180, -0.096, 0.0068))):
        bead = ellipsoid((0, 0, 0), (rr, rr, rr * 0.62), 14, 8, "ripple", name="bead")
        add_shell_mesh(col, f"Dew_{x:+.2f}_{j}", bead, sparkle, location=(x + dx, y + dy, z_floor + 0.011))


# ---------------------------------------------------------------------------
# Shots
# ---------------------------------------------------------------------------
def shot_fish_pair(sc, draft=False, waterline=False):
    """Clean catalogue line-up: both opaque fish resting afloat above two resin puddles."""
    reset_assets(visible=("Fish_Normal_Unripe", "Fish_Normal_Ripe"))
    col = new_stage_collection(sc)
    set_world(sc, "#FFE9D2", 0.30)
    floor = stage_material("Floor_Cream", "#F8E2C9", rough=0.72)
    add_plane(col, "Floor", 200.0, 0.0, floor)
    ty = 0.118
    add_fish_puddle(col, -0.252, 0.0, 0.0)
    add_fish_puddle(col, 0.252, 0.0, 0.0)
    ure = bpy.data.objects["GEO_Fish_Normal_Unripe"]
    rip = bpy.data.objects["GEO_Fish_Normal_Ripe"]
    # Camera is at +Y, so world +X is screen-left: Unripe sits left, Ripe right.
    ure.location = (0.252, 0.0, ty); ure.rotation_euler = (0, 0, math.radians(180 - 6))
    rip.location = (-0.252, 0.0, ty); rip.rotation_euler = (0, 0, math.radians(6))
    cam = add_camera(col, (0.055, 1.67, 0.60), (0.0, 0.0, 0.108), 58)
    res = (960, 600) if draft else (1680, 1080)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    # Warm key, cool bounce fill, warm rim. Energies tuned by draft renders (the first
    # 190/55/155 W attempt bleached the palette; PBR Neutral at -1.25 EV was chosen).
    add_area(col, "Key_Warm", (-0.30, 1.20, 1.22), (0.0, 0.0, 0.12), 78.0, (1.0, 0.91, 0.82), 1.08)
    add_area(col, "Fill_Cool", (1.05, 0.95, 0.62), (0.0, 0.0, 0.12), 20.0, (0.86, 0.94, 1.0), 1.25)
    add_area(col, "Rim_Honey", (0.16, -0.95, 0.90), (0.0, 0.0, 0.12), 52.0, (1.0, 0.89, 0.74), 0.84)
    sc.camera = cam
    return cam, [ure, rip], res


def shot_waterline(sc, draft=False):
    """In-context beauty shot: both states floating at an opaque stylised pond surface.

    The fish meshes stay complete and opaque; this render simply lets the stage's water
    plane hide their lower halves, showing how little needs to emerge to read the state.
    """
    reset_assets(visible=("Fish_Normal_Unripe", "Fish_Normal_Ripe"))
    col = new_stage_collection(sc)
    set_world(sc, "#FFE9D2", 0.34)
    pond = stage_material("Pond_Water", "#32BEC8", rough=0.14, coat=0.42, coat_rough=0.08,
                          emission="#32BEC8", em_strength=0.025)
    add_plane(col, "Pond_Surface", 200.0, 0.0, pond)
    ripple = stage_material("Pond_Ripple", "#D5FAF2", rough=0.30, emission="#D5FAF2", em_strength=0.05)
    dew = stage_material("Dew_Highlight", "#F4FFFB", rough=0.12, coat=0.5, emission="#E8FFF8", em_strength=0.22)
    for cx in (0.252, -0.252):
        for k, (rho, width) in enumerate(((0.238, 0.0023), (0.305, 0.0026), (0.392, 0.0020), (0.500, 0.0015))):
            ring = torus((0, 0, 0), rho, width, "Z", 88, 8, "ripple", name="pond_ring")
            add_shell_mesh(col, f"Pond_Ripple_{cx:+.2f}_{k}", ring, ripple,
                           location=(cx, 0.018, 0.0004 + k * 0.00012), scale=(1.0, 0.80, 0.42))
        for j, (dx, dy, rr) in enumerate(((0.190, 0.095, 0.0065), (0.213, 0.074, 0.0040), (-0.195, -0.108, 0.0055))):
            bead = ellipsoid((0, 0, 0), (rr, rr, rr * 0.55), 14, 8, "ripple", name="pond_dew")
            add_shell_mesh(col, f"Pond_Dew_{cx:+.2f}_{j}", bead, dew, location=(cx + dx, dy + 0.018, 0.0023))
    ure = bpy.data.objects["GEO_Fish_Normal_Unripe"]
    rip = bpy.data.objects["GEO_Fish_Normal_Ripe"]
    # Water plane at world z=0. Origin z=+0.028 -> local z=-0.028 sits at the waterline:
    # roughly the upper two-thirds of the body, both eyes, lips, dorsal and upper tail emerge.
    ty = 0.028
    ure.location = (0.252, 0.0, ty); ure.rotation_euler = (0, 0, math.radians(180 - 6))
    rip.location = (-0.252, 0.0, ty); rip.rotation_euler = (0, 0, math.radians(6))
    cam = add_camera(col, (0.055, 1.67, 0.60), (0.0, 0.0, 0.108), 58)
    res = (960, 600) if draft else (1680, 1080)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    add_area(col, "Key_Warm", (-0.30, 1.20, 1.22), (0.0, 0.0, 0.12), 78.0, (1.0, 0.91, 0.82), 1.08)
    add_area(col, "Fill_Cool", (1.05, 0.95, 0.62), (0.0, 0.0, 0.12), 20.0, (0.86, 0.94, 1.0), 1.25)
    add_area(col, "Rim_Honey", (0.16, -0.95, 0.90), (0.0, 0.0, 0.12), 52.0, (1.0, 0.89, 0.74), 0.84)
    sc.camera = cam
    return cam, [ure, rip], res


def shot_single_fish(sc, state, draft=False):
    reset_assets(visible=("Fish_Normal_" + state,))
    col = new_stage_collection(sc)
    set_world(sc, "#FFEBD8", 0.24)
    floor = stage_material("Floor_Cream", "#F8E3CC", rough=0.72)
    add_plane(col, "Floor", 200.0, 0.0, floor)
    add_fish_puddle(col, 0.0, 0.0, 0.0)
    ob = bpy.data.objects["GEO_Fish_Normal_" + state]
    ob.location = (0.0, 0.0, 0.121)
    if state == "Unripe":
        ob.rotation_euler = (math.radians(0), math.radians(0), math.radians(5))
        cam = add_camera(col, (0.95, 1.08, 0.455), (0.005, 0.0, 0.082), 62)
        key_col = (0.86, 0.93, 1.0)
    else:
        ob.location = (0.0, 0.0, 0.121)
        ob.rotation_euler = (0, 0, math.radians(5))
        cam = add_camera(col, (0.95, 1.08, 0.455), (0.005, 0.0, 0.082), 62)
        key_col = (1.0, 0.90, 0.78)
    res = (960, 680) if draft else (1500, 1060)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    add_area(col, "Key_Warm", (-0.70, 1.05, 1.15), (0.0, 0.0, 0.10), 76.0, key_col, 0.95)
    add_area(col, "Fill_Cool", (1.10, 0.80, 0.62), (0.0, 0.0, 0.10), 20.0, (0.80, 0.91, 1.0), 1.20)
    add_area(col, "Rim_Honey", (0.25, -0.95, 0.88), (0.0, 0.0, 0.11), 58.0, (1.0, 0.88, 0.72), 0.78)
    sc.camera = cam
    return cam, [ob], res


def shot_rod(sc, draft=False):
    objs = reset_assets(visible=("Prop_FishingRod", "Prop_Bobber"))
    col = new_stage_collection(sc)
    set_world(sc, "#FFE9D2", 0.25)
    floor_col = "#F6DFC6"
    floor = stage_material("Floor_Cream", floor_col, rough=0.72)
    add_plane(col, "Floor", 200.0, 0.0, floor)
    rod = objs["Prop_FishingRod"]
    bob = objs["Prop_Bobber"]
    # presentation pose: only yaw toward the camera so the static line still hangs along gravity
    yaw = math.radians(24.0)
    rod.location = (0.0, 0.0, 0.248)
    rod.rotation_euler = (0.0, 0.0, yaw)
    # place bobber so its top eye links through the rod's line-end eye; perpendicular rings
    Rw = Euler(rod.rotation_euler).to_matrix()
    end = Rw @ Vector(spec.BOBBER_AT_LINE_END)
    bob.location = Vector(rod.location) + end
    bob.rotation_euler = (0.0, 0.0, yaw + math.radians(90.0))
    # decorative small aqua 'water coin' beneath the hanging bobber
    ripple = stage_material("Ripple_Cream", "#DFFAF3", rough=0.24, emission="#DFFAF3", em_strength=0.055)
    water = stage_material("Water_Teal", "#3CBEC8", rough=0.085, coat=0.50, coat_rough=0.05,
                           emission="#3CBEC8", em_strength=0.018)
    bob_x, bob_y = bob.location.x, bob.location.y
    # Small flattened aqua 'dew puddle' with two thin ripples; stage-only, kept well inside frame.
    rx, ry, rz = 0.066, 0.052, 0.0070
    dome = ellipsoid((0, 0, 0), (rx, ry, rz), 44, 14, "ripple", name="rod_drop")
    drop_objs = [add_shell_mesh(col, "Rod_WaterDrop", dome, water, location=(bob_x, bob_y, 0.0008))]
    for k, (rho, width) in enumerate(((0.50, 0.032), (0.78, 0.038))):
        ring = torus((0, 0, 0), rho, width, "Z", 56, 6, "ripple", name="rod_ring")
        zs = rz * math.sqrt(1 - rho * rho)
        drop_objs.append(add_shell_mesh(col, f"Rod_Ripple_{k}", ring, ripple,
                                        location=(bob_x, bob_y, 0.0012 + zs + 0.0003), scale=(rx, ry, 0.13)))
    cam = add_camera(col, (0.411, 1.42, 0.617), (0.316, 0.08, 0.155), 53)
    res = (1100, 680) if draft else (1760, 1088)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    add_area(col, "Key_Warm", (-0.55, 1.25, 1.42), (0.25, 0.0, 0.14), 112.0, (1.0, 0.91, 0.82), 1.10)
    add_area(col, "Fill_Cool", (1.35, 1.10, 0.75), (0.25, 0.0, 0.12), 27.0, (0.80, 0.92, 1.0), 1.40)
    add_area(col, "Rim_Honey", (0.40, -0.55, 1.05), (0.25, 0.0, 0.12), 64.0, (1.0, 0.87, 0.70), 0.90)
    add_area(col, "Kicker_Brass", (1.25, 0.25, 0.42), (0.12, 0.03, 0.14), 9.0, (1.0, 0.86, 0.66), 0.42)
    sc.camera = cam
    return cam, [rod, bob] + drop_objs, res


def render_to(sc, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    sc.render.filepath = str(path)
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    dt = time.time() - t0
    if not path.exists() or path.stat().st_size < 5000:
        raise RuntimeError("render output missing: " + str(path))
    log(f"RENDERED {path.name} {sc.render.resolution_x}x{sc.render.resolution_y} in {dt:.1f}s samples={sc.cycles.samples}")
    return dt


def main():
    argv = sys.argv
    args = argv[argv.index("--") + 1:] if "--" in argv else []
    draft = "--draft" in args
    save_stage = "--save-stage" in args
    outdir = None
    if "--outdir" in args:
        outdir = Path(args[args.index("--outdir") + 1])
    if "--shots" in args:
        shots = args[args.index("--shots") + 1].split(",")
    else:
        shots = ["fish_pair", "unripe", "ripe", "rod", "waterline"]
    if outdir is None:
        outdir = (spec.QA / "_drafts") if draft else (spec.PREVIEWS / "clean")
    raw_dir = outdir
    raw_dir.mkdir(parents=True, exist_ok=True)
    # Final look: Khronos PBR Neutral at -1.25 EV keeps the authored toy palette saturated
    # without clipping. (AgX tests looked chalky; Standard clipped the cream backdrop;
    # -0.8 EV was still too pale for the honey-oak grip / chestnut shaft.)
    exposure = -1.25
    if "--exposure" in args:
        exposure = float(args[args.index("--exposure") + 1])
    view = "Khronos PBR Neutral"
    if "--view" in args:
        view = args[args.index("--view") + 1]
    look_override = args[args.index("--look") + 1] if "--look" in args else None
    bpy.ops.wm.open_mainfile(filepath=str(spec.BLEND_PATH))
    sc = bpy.context.scene
    enable_cycles(sc, draft=draft, exposure=exposure, view=view, look_override=look_override)
    name_map = {"fish_pair": "fish_states_raw", "unripe": "fish_unripe_raw", "ripe": "fish_ripe_raw",
                "rod": "rod_bobber_raw", "waterline": "fish_at_waterline_raw"}
    reports = []
    for key in shots:
        t0 = time.time()
        if key == "fish_pair":
            cam, objs, res = shot_fish_pair(sc, draft=draft)
        elif key in ("unripe", "ripe"):
            cam, objs, res = shot_single_fish(sc, "Unripe" if key == "unripe" else "Ripe", draft=draft)
        elif key == "rod":
            cam, objs, res = shot_rod(sc, draft=draft)
        elif key == "waterline":
            cam, objs, res = shot_waterline(sc, draft=draft)
        else:
            raise ValueError("unknown shot " + key)
        rep = project_report(sc, cam, objs, key)
        rep["resolution"] = list(res)
        rep["samples"] = int(sc.cycles.samples)
        path = raw_dir / (name_map[key] + ("_draft" if draft else "") + ".png")
        dt = render_to(sc, path)
        rep["render_seconds"] = round(dt, 2)
        rep["file"] = str(path.relative_to(spec.OUT)) if path.is_relative_to(spec.OUT) else str(path)
        reports.append(rep)
    if save_stage:
        # Leave the saved master blend staged as the both-fish hero line-up (not the last draft shot).
        cam, objs, res = shot_fish_pair(sc, draft=False)
        project_report(sc, cam, objs, "saved_stage")
        # Persistent render settings in the .blend: full-quality Cycles, hero resolution.
        sc.render.filepath = "//previews/clean/fish_states_raw.png"
        bpy.ops.wm.save_as_mainfile(filepath=str(spec.BLEND_PATH))
        log("Saved staged presentation into FishingAssets.blend")
        # Refresh the final blend digest in the audit record.
        audit_path = spec.QA / "mesh_audit.json"
        if audit_path.exists():
            a = json.loads(audit_path.read_text(encoding="utf-8"))
            raw = a.get("blend_sha256_raw_save") or a.get("blend_sha256")
            a["blend_sha256_raw_save"] = raw
            h = hashlib.sha256()
            with open(spec.BLEND_PATH, "rb") as fh:
                h.update(fh.read())
            a["blend_sha256"] = h.hexdigest()
            a["blend_staged_presentation"] = True
            a["staged_main_scene_description"] = "Opening FishingAssets.blend shows the posed hero line-up in Cycles stage; local mesh data and exported GLBs remain at documented origins."
            audit_path.write_text(json.dumps(a, ensure_ascii=False, indent=2), encoding="utf-8")
    if not draft:
        outjson = spec.QA / ("render_receipts.json" if outdir == spec.PREVIEWS / "clean" else "render_receipts_draft.json")
        prev = []
        if outjson.exists() and outdir != spec.PREVIEWS / "clean":
            try:
                prev = json.loads(outjson.read_text(encoding="utf-8")).get("shots", [])
            except Exception:
                prev = []
        # merge by shot name when running shots incrementally
        merged = {x["shot"]: x for x in prev}
        for x in reports:
            merged[x["shot"]] = x
        outjson.write_text(json.dumps({"engine": "CYCLES", "renderer_version": bpy.app.version_string, "shots": list(merged.values())}, ensure_ascii=False, indent=2), encoding="utf-8")
    print("FISHING_RENDER_OK", flush=True)


if __name__ == "__main__":
    main()
