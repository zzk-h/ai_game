"""
Render reproducible preview images for the Rice art pack (Cycles, GPU if available).

Examples:
  blender -b --python Tools/BlenderArt/Rice/rice_render.py -- --shot quick --stage unripe --res 900 --samples 48 --out path.png
  blender -b --python Tools/BlenderArt/Rice/rice_render.py -- --shot final
"""
import bpy
import os
import sys
import math
import time
import argparse
import json
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(REPO, "Art", "Created", "Production", "Rice")
BLEND = os.path.join(OUT, "Rice.blend")
QC = os.path.join(OUT, "Previews_QC")


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--shot", default="quick")
    ap.add_argument("--stage", default="unripe")
    ap.add_argument("--res", type=int, default=900)
    ap.add_argument("--width", type=int, default=0)
    ap.add_argument("--height", type=int, default=0)
    ap.add_argument("--samples", type=int, default=48)
    ap.add_argument("--out", default="")
    ap.add_argument("--az", type=float, default=22.0)
    ap.add_argument("--elev", type=float, default=17.0)
    ap.add_argument("--margin", type=float, default=1.18)
    ap.add_argument("--lens", type=float, default=75.0)
    ap.add_argument("--targetz", type=float, default=-1.0)
    ap.add_argument("--view", default="")
    ap.add_argument("--look", default="")
    ap.add_argument("--exposure", type=float, default=99.0)
    ap.add_argument("--sun", type=float, default=0.0)
    ap.add_argument("--world", type=float, default=0.0)
    ap.add_argument("--fill", type=float, default=-1.0)
    ap.add_argument("--rim", type=float, default=-1.0)
    ap.add_argument("--fillcolor", default="")
    ap.add_argument("--cycemit", type=float, default=0.0)
    ap.add_argument("--cycrot", type=float, default=0.0)
    return ap.parse_args(argv)


def setup_gpu(scene):
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        ok = False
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
                    print(f"[RICE-RENDER] cycles device {dt}: {[d.name for d in devs]}")
                    break
            except Exception as e:
                print("[RICE-RENDER] device try failed", dt, e)
        if not ok:
            scene.cycles.device = "CPU"
            print("[RICE-RENDER] GPU unavailable, using CPU")
    except Exception as e:
        print("[RICE-RENDER] GPU setup error", e, "-> CPU")
        scene.cycles.device = "CPU"


def set_layout(scene, stage):
    ru = bpy.data.objects["RICE_Unripe_Root"]
    rm = bpy.data.objects["RICE_Mature_Root"]
    def show(root, visible, x):
        root.location.x = x
        for c in root.children:
            c.hide_render = not visible
    if stage == "unripe":
        show(ru, True, 0.0)
        show(rm, False, 5.0)
        stage_objs = list(ru.children)
    elif stage == "mature":
        show(ru, False, -5.0)
        show(rm, True, 0.0)
        stage_objs = list(rm.children)
    else:
        show(ru, True, -0.27)
        show(rm, True, 0.27)
        stage_objs = list(ru.children) + list(rm.children)
    # pad roots are not hidden; fine
    bpy.context.view_layer.update()
    return stage_objs, [ru, rm] if stage == "both" else ([ru] if stage == "unripe" else [rm])


def look_at(obj, target):
    d = Vector(target) - obj.location
    obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def collect_points(roots, visible_only=True):
    pts = []
    for r in roots:
        for c in r.children:
            if c.type != "MESH":
                continue
            if visible_only and c.hide_render:
                continue
            mw = c.matrix_world
            for v in c.data.vertices:
                pts.append(mw @ v.co)
    return pts


def cam_axes(cam):
    mw = cam.matrix_world
    C = mw.translation.copy()
    X = mw.col[0].to_3d().normalized()
    Y = mw.col[1].to_3d().normalized()
    fwd = -mw.col[2].to_3d().normalized()
    return C, X, Y, fwd


def fit_camera(scene, cam, roots, az_deg, elev_deg, margin=1.18, lens=75.0, target_z=None, iters=90):
    """Projection-accurate framing: iterate distance so every model vertex sits inside NDC 1/margin."""
    pts = collect_points(roots)
    xs = [p.x for p in pts]; ys = [p.y for p in pts]; zs = [p.z for p in pts]
    bbmin = Vector((min(xs), min(ys), min(zs)))
    bbmax = Vector((max(xs), max(ys), max(zs)))
    look = (bbmin + bbmax) * 0.5
    if target_z is not None:
        look.z = target_z
    az, el = math.radians(az_deg), math.radians(elev_deg)
    d = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el))).normalized()
    W, H = scene.render.resolution_x, scene.render.resolution_y
    cam.data.sensor_width = 36.0
    cam.data.lens = lens
    if W >= H:
        tan_h = 18.0 / lens
        tan_v = tan_h * H / W
    else:
        tan_v = 18.0 / lens
        tan_h = tan_v * W / H
    target_k = 1.0 / margin
    dist = max(bbmax.x - bbmin.x, bbmax.y - bbmin.y, bbmax.z - bbmin.z) * 2.2 + 0.4
    k = cxm = cym = 0.0
    for _ in range(iters):
        cam.location = look + d * dist
        look_at(cam, look)
        bpy.context.view_layer.update()
        C, X, Y, fwd = cam_axes(cam)
        axs, ays = [], []
        behind = False
        for P in pts:
            V = P - C
            dep = V.dot(fwd)
            if dep <= 1e-5:
                behind = True
                break
            axs.append(V.dot(X) / (dep * tan_h))
            ays.append(V.dot(Y) / (dep * tan_v))
        if behind:
            dist *= 1.8
            continue
        k = max(max(abs(a) for a in axs), max(abs(a) for a in ays))
        cxm = (min(axs) + max(axs)) * 0.5
        cym = (min(ays) + max(ays)) * 0.5
        look = look + X * (cxm * dist * tan_h) + Y * (cym * dist * tan_v)
        dist *= (k / target_k) ** 0.85
        if abs(k - target_k) < 0.0015 and abs(cxm) < 0.0015 and abs(cym) < 0.0015:
            break
    cam.location = look + d * dist
    look_at(cam, look)
    bpy.context.view_layer.update()
    # final measurement (must be inside frame: k <= 1.0)
    return {"dist": round(dist, 5), "look": tuple(round(x, 5) for x in look), "ndc_target": round(target_k, 4),
            "ndc_measured_max": round(k, 4), "ndc_center": (round(cxm, 4), round(cym, 4))}


def render_still(scene, out_path, w, h, samples, denoise=True):
    scene.render.resolution_x = w
    scene.render.resolution_y = h
    scene.render.resolution_percentage = 100
    scene.cycles.samples = samples
    scene.cycles.use_denoising = denoise
    scene.render.filepath = out_path
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.use_file_extension = False
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    dt = time.time() - t0
    print(f"[RICE-RENDER] wrote {out_path} {w}x{h} samples={samples} in {dt:.1f}s")
    return dt


def main():
    a = parse_args()
    bpy.ops.wm.open_mainfile(filepath=BLEND)
    scene = bpy.context.scene
    cam = bpy.data.objects["STUDIO_Camera"]
    scene.camera = cam
    setup_gpu(scene)
    scene.render.threads_mode = "AUTO"
    def apply_overrides():
        if a.view:
            scene.view_settings.view_transform = a.view
        if a.look:
            try:
                scene.view_settings.look = a.look
            except Exception as e:
                print("[RICE-RENDER] look override failed:", a.look, e)
        if a.exposure != 99.0:
            scene.view_settings.exposure = a.exposure
        if a.sun:
            bpy.data.lights["STUDIO_Key_Sun"].energy = a.sun
        if a.world:
            scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = a.world
        if a.fill >= 0:
            bpy.data.lights["STUDIO_Fill_Area"].energy = a.fill
        if a.rim >= 0:
            bpy.data.lights["STUDIO_Rim_Area"].energy = a.rim
        if a.fillcolor:
            rgb = [float(x) for x in a.fillcolor.split(",")]
            bpy.data.lights["STUDIO_Fill_Area"].color = rgb
        if a.cycemit > 0:
            cyc_bsdf = next(n for n in bpy.data.materials["MAT_Studio_Cyc_WarmSand"].node_tree.nodes if n.type == "BSDF_PRINCIPLED")
            cyc_bsdf.inputs["Emission Color"].default_value = tuple(cyc_bsdf.inputs["Base Color"].default_value)
            cyc_bsdf.inputs["Emission Strength"].default_value = a.cycemit
        if a.cycrot:
            from math import radians
            bpy.data.objects["STUDIO_Cyclorama"].rotation_euler = (0.0, 0.0, radians(a.cycrot))
    apply_overrides()
    if a.shot == "quick":
        res = a.res
        w = a.width or res
        h = a.height or res
        stage = a.stage
        set_layout(scene, stage)
        roots = [bpy.data.objects["RICE_Unripe_Root"]] if stage == "unripe" else (
            [bpy.data.objects["RICE_Mature_Root"]] if stage == "mature" else
            [bpy.data.objects["RICE_Unripe_Root"], bpy.data.objects["RICE_Mature_Root"]])
        info = fit_camera(scene, cam, roots, a.az, a.elev, a.margin, a.lens, None if a.targetz < 0 else a.targetz)
        print("[RICE-RENDER] fit", info)
        out = a.out or os.path.join(os.environ.get("TEMP", "."), "rice_quick.png")
        render_still(scene, out, w, h, a.samples)
        return

    if a.shot == "compare":
        set_layout(scene, "both")
        roots = [bpy.data.objects["RICE_Unripe_Root"], bpy.data.objects["RICE_Mature_Root"]]
        info = fit_camera(scene, cam, roots, a.az, a.elev, a.margin, a.lens)
        print("[RICE-RENDER] fit", info)
        out = a.out or os.path.join(OUT, "Preview_Rice_Compare.png")
        render_still(scene, out, a.width or 3840, a.height or 2160, a.samples)
        return

    if a.shot == "final":
        os.makedirs(QC, exist_ok=True)
        rep = {"engine": scene.render.engine, "device": scene.cycles.device,
               "view_transform": scene.view_settings.view_transform, "look": scene.view_settings.look,
               "exposure": scene.view_settings.exposure, "heroes": {}, "compare": {}, "qc": [], "details": {}}
        # --- hero renders: identical camera/light for both stages ---
        ru = bpy.data.objects["RICE_Unripe_Root"]
        rm = bpy.data.objects["RICE_Mature_Root"]
        for stage, root, fname in (("unripe", ru, "Preview_Rice_Unripe.png"), ("mature", rm, "Preview_Rice_Mature.png")):
            set_layout(scene, stage)
            info = fit_camera(scene, cam, [root], az_deg=22.0, elev_deg=17.0, margin=1.19, lens=75.0)
            print("[RICE-RENDER] hero", stage, info)
            dt = render_still(scene, os.path.join(OUT, fname), 2400, 2400, 320)
            rep["heroes"][stage] = {"file": fname, "res": [2400, 2400], "samples": 320, "seconds": round(dt, 2),
                                    "az": 22.0, "elev": 17.0, "lens": 75.0, "margin": 1.19, **info}
        # --- same-frame comparison ---
        set_layout(scene, "both")
        info = fit_camera(scene, cam, [ru, rm], az_deg=16.0, elev_deg=15.0, margin=1.20, lens=72.0)
        print("[RICE-RENDER] compare", info)
        dt = render_still(scene, os.path.join(OUT, "Preview_Rice_Compare.png"), 3840, 2160, 320)
        rep["compare"] = {"file": "Preview_Rice_Compare.png", "res": [3840, 2160], "samples": 320, "seconds": round(dt, 2),
                          "az": 16.0, "elev": 15.0, "lens": 72.0, "margin": 1.20, **info}
        # --- QC multi-angle renders ---
        views = [("front", 0.0, 9.0), ("threequarter", 28.0, 18.0), ("right", 98.0, 11.0),
                 ("back", 197.0, 14.0), ("top", 20.0, 55.0)]
        # QC sheets use a gently self-lit cyclorama so no dark studio horizon appears at low camera angles.
        cyc_bsdf = next(n for n in bpy.data.materials["MAT_Studio_Cyc_WarmSand"].node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        orig_em = cyc_bsdf.inputs["Emission Strength"].default_value
        cyc_bsdf.inputs["Emission Color"].default_value = tuple(cyc_bsdf.inputs["Base Color"].default_value)
        cyc_bsdf.inputs["Emission Strength"].default_value = 0.35
        rep["qc_backdrop_emission_strength"] = 0.35
        for stage, root in (("unripe", ru), ("mature", rm)):
            set_layout(scene, stage)
            scene.render.resolution_x = 1000
            scene.render.resolution_y = 1000
            for vn, az, el in views:
                # turn the seamless studio sweep so the curved back wall sits behind the subject from this angle
                bpy.data.objects["STUDIO_Cyclorama"].rotation_euler = (0.0, 0.0, math.radians(az))
                vi = fit_camera(scene, cam, [root], az_deg=az, elev_deg=el, margin=1.14, lens=72.0)
                dt = render_still(scene, os.path.join(QC, f"{stage}_{vn}.png"), 1000, 1000, 96)
                print("[RICE-RENDER] qc", stage, vn, vi)
                rep["qc"].append({"file": f"{stage}_{vn}.png", "az": az, "elev": el, "seconds": round(dt, 2), **vi})
        bpy.data.objects["STUDIO_Cyclorama"].rotation_euler = (0.0, 0.0, 0.0)
        cyc_bsdf.inputs["Emission Strength"].default_value = orig_em
        # --- detail close-ups ---
        set_layout(scene, "mature")
        cam.location = (0.385, -0.687, 0.551)
        look_at(cam, (0.185, -0.055, 0.41))
        cam.data.lens = 80.0
        dt = render_still(scene, os.path.join(OUT, "Preview_Rice_Mature_Panicle_Closeup.png"), 1800, 1800, 256)
        rep["details"]["mature_panicle"] = {"file": "Preview_Rice_Mature_Panicle_Closeup.png", "res": [1800, 1800], "samples": 256,
                                            "seconds": round(dt, 2), "camera": [0.385, -0.687, 0.551], "look_at": [0.185, -0.055, 0.41], "lens": 80.0,
                                            "note": "intentional feature close-up (golden drooping panicle of the front-right tiller)"}
        set_layout(scene, "unripe")
        cam.location = (0.379, -0.800, 0.557)
        look_at(cam, (0.0, 0.0, 0.27))
        cam.data.lens = 100.0
        dt = render_still(scene, os.path.join(OUT, "Preview_Rice_Unripe_Closeup.png"), 1800, 1800, 256)
        rep["details"]["unripe_foliage"] = {"file": "Preview_Rice_Unripe_Closeup.png", "res": [1800, 1800], "samples": 256,
                                            "seconds": round(dt, 2), "camera": [0.379, -0.800, 0.557], "look_at": [0.0, 0.0, 0.27], "lens": 100.0,
                                            "note": "intentional upper-foliage detail; tall leaves fully in frame, lower base falls outside"}
        with open(os.path.join(OUT, "Rice_RenderReport.json"), "w", encoding="utf-8") as f:
            json.dump(rep, f, ensure_ascii=False, indent=2)
        return
    if a.shot == "details":
        ru = bpy.data.objects["RICE_Unripe_Root"]
        rm = bpy.data.objects["RICE_Mature_Root"]
        set_layout(scene, "mature")
        cam.location = (0.385, -0.687, 0.551)
        look_at(cam, (0.185, -0.055, 0.41))
        cam.data.lens = 80.0
        outdir = a.out or QC
        os.makedirs(outdir, exist_ok=True)
        render_still(scene, os.path.join(outdir, "detail_mature.png"), a.res or 1000, a.res or 1000, a.samples)
        set_layout(scene, "unripe")
        cam.location = (0.379, -0.800, 0.557)
        look_at(cam, (0.0, 0.0, 0.27))
        cam.data.lens = 100.0
        render_still(scene, os.path.join(outdir, "detail_unripe.png"), a.res or 1000, a.res or 1000, a.samples)
        return
    raise SystemExit("unknown shot " + a.shot)


if __name__ == "__main__":
    main()
