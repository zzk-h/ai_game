"""Independent round-trip check of the delivered raw files.

Run: blender -b --factory-startup -P 21_verify_exports.py -- <Animations dir>
Re-imports each raw GLB and FBX into a fresh empty Blender scene, checks skeleton
bone names, action name/range, compares world-space joint positions at sampled
frames against reference_poses.json recorded from the master .blend, and checks
in-place root + loop closure. Writes validation/roundtrip_report.json.
"""
import bpy, sys, os, json, math
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
OUT = argv[0]
RAW = os.path.join(OUT, "raw")
VAL = os.path.join(OUT, "validation")
ref = json.load(open(os.path.join(VAL, "reference_poses.json"), encoding="utf-8"))
report = {"files": {}, "overall_pass": True}


def load_ref(f):
    return ref["frames"][f]


def inspect_import(kind, name, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    # The glTF payload stores time in seconds; import at the 30 fps authoring rate
    # so the frame timeline is directly comparable with the master .blend.
    bpy.context.scene.render.fps = 30
    bpy.context.scene.render.fps_base = 1.0
    if kind == "glb":
        bpy.ops.import_scene.gltf(filepath=path)
    else:
        bpy.ops.import_scene.fbx(filepath=path)
    sc = bpy.context.scene
    arms = [o for o in sc.objects if o.type == 'ARMATURE']
    meshes = [o for o in sc.objects if o.type == 'MESH']
    info = {"kind": kind, "file": os.path.basename(path), "bytes": os.path.getsize(path),
            "armatures": [a.name for a in arms], "meshes": [m.name for m in meshes]}
    if len(arms) != 1:
        info["pass"] = False; info["error"] = "expected exactly one armature"
        return info
    arm = arms[0]
    info["bone_count"] = len(arm.data.bones)
    info["bone_names_sample"] = list(arm.data.bones.keys())[:8]
    info["has_dots_in_bones"] = any('.' in b.name for b in arm.data.bones)
    ad = arm.animation_data or arm.animation_data_create()
    for tr in ad.nla_tracks:
        tr.mute = True
    acts = list(bpy.data.actions)
    info["actions_in_file"] = [a.name for a in acts]
    act = None
    for a in acts:
        if name.lower() in a.name.lower():
            act = a
    if act is None and acts:
        act = acts[0]
    if act is None:
        info["pass"] = False; info["error"] = "no action"
        return info
    ad.action = act
    if hasattr(ad, "action_slot") and act.slots:
        try:
            ad.action_slot = act.slots[0]
        except Exception:
            pass
    f0, f1 = act.frame_range
    info["action"] = act.name
    info["frame_range"] = [f0, f1]
    info["fps"] = sc.render.fps / sc.render.fps_base
    info["duration_s"] = (f1 - f0) / (sc.render.fps / sc.render.fps_base)
    info["fcurves"] = len(act.fcurves) if hasattr(act, "fcurves") else None

    key_bones = list(next(iter(load_ref(name).values())).keys())
    ren = (lambda b: b.replace('.', '_')) if kind == "fbx" else (lambda b: b)
    missing = [ren(b) for b in key_bones if ren(b) not in arm.pose.bones]
    info["missing_key_bones"] = missing
    errs = []
    worst = {"error_m": 0.0}
    for fs, exp in load_ref(name).items():
        f = int(fs)
        sc.frame_set(int(round(f0 + f)))
        bpy.context.view_layer.update()
        for bn, xyz in exp.items():
            pb = arm.pose.bones.get(ren(bn))
            if pb is None:
                continue
            got = pb.head
            err = (got - Vector(xyz)).length
            errs.append(err)
            if err > worst["error_m"]:
                worst = {"error_m": err, "frame_master": f, "imported_frame": int(round(f0 + f)), "bone": bn,
                         "expected": xyz, "got": [round(v, 6) for v in got]}
    info["pose_compare_samples"] = len(errs)
    info["max_joint_head_error_m"] = max(errs) if errs else None
    info["worst_sample"] = worst
    # root in-place + loop closure, every integer frame from f0..f1
    root = arm.pose.bones.get(ren("root"))
    root_mats = []
    first_pose = None; last_pose = None; max_loop_diff = 0.0; max_root_drift = 0.0
    hips_z = []; head_pos = []
    nframes = int(round(f1 - f0)) + 1
    for i in range(nframes):
        fr = int(round(f0 + i))
        sc.frame_set(fr)
        bpy.context.view_layer.update()
        m = root.matrix.copy()
        if root_mats:
            drift = max(abs(m[r][c] - root_mats[0][r][c]) for r in range(4) for c in range(4))
            max_root_drift = max(max_root_drift, drift)
        root_mats.append(m)
        cur = {bn: arm.pose.bones[ren(bn)].head.copy() for bn in key_bones if ren(bn) in arm.pose.bones}
        if i == 0:
            first_pose = cur
        if i == nframes - 1:
            last_pose = cur
        hips_z.append(arm.pose.bones[ren("hips")].head.z)
        head_pos.append(arm.pose.bones[ren("head")].head.copy())
    for bn in first_pose:
        max_loop_diff = max(max_loop_diff, (last_pose[bn] - first_pose[bn]).length)
    # maximum displacement of any key joint from its first frame (after loop check, first used)
    sc.frame_set(int(round(f0))); bpy.context.view_layer.update()
    base = {bn: arm.pose.bones[ren(bn)].head.copy() for bn in key_bones if ren(bn) in arm.pose.bones}
    max_disp = {bn: 0.0 for bn in base}
    for i in range(nframes):
        sc.frame_set(int(round(f0 + i))); bpy.context.view_layer.update()
        for bn in base:
            d = (arm.pose.bones[ren(bn)].head - base[bn]).length
            if d > max_disp[bn]:
                max_disp[bn] = d
    info["root_matrix_max_drift"] = max_root_drift
    info["loop_first_last_max_joint_gap_m"] = max_loop_diff
    info["hips_height_range_m"] = [min(hips_z), max(hips_z)]
    info["max_joint_head_displacement_from_first_frame_m"] = max_disp
    info["frames_sampled"] = nframes
    ok = (len(arm.data.bones) == 41 and len(missing) == 0 and info["max_joint_head_error_m"] < 0.003
          and max_root_drift < 1e-5 and max_loop_diff < 1e-4 and info["duration_s"] >= 2.99)
    if kind == "glb":
        ok = ok and info["has_dots_in_bones"]      # canonical KayKit names with dots
    if kind == "fbx":
        ok = ok and (not info["has_dots_in_bones"])  # UE-safe underscore names
    info["pass"] = bool(ok)
    return info


for name in ("Planting", "Fishing"):
    report["files"][name + ".glb"] = inspect_import("glb", name, os.path.join(RAW, name + ".glb"))
    report["files"][name + ".fbx"] = inspect_import("fbx", name, os.path.join(RAW, name + ".fbx"))
    print("ROUNDTRIP", name)
    for k in (name + ".glb", name + ".fbx"):
        d = report["files"][k]
        print("  ", k, "pass", d.get("pass"), "action", d.get("action"), "range", d.get("frame_range"),
              "fps", d.get("fps"), "dur", d.get("duration_s"), "bones", d.get("bone_count"),
              "maxJointErr_m", d.get("max_joint_head_error_m"), "rootDrift", d.get("root_matrix_max_drift"),
              "loopGap", d.get("loop_first_last_max_joint_gap_m"), "hipsZ", [round(x, 4) for x in d.get("hips_height_range_m", [])])
        worst = d.get("worst_sample")
        if worst and worst.get("error_m", 0) > 0.001:
            print("      worst", worst)
        if not d.get("pass"):
            report["overall_pass"] = False
            print("      FAIL DETAIL", {kk: vv for kk, vv in d.items() if kk not in ("max_joint_head_displacement_from_first_frame_m",)})
report["overall_pass"] = bool(report["overall_pass"])
with open(os.path.join(VAL, "roundtrip_report.json"), "w", encoding="utf-8") as fh:
    json.dump(report, fh, indent=1)
print("ROUNDTRIP OVERALL PASS", report["overall_pass"])
