"""Quantitative motion validation of source/WorkAnimations.blend.

Run: blender -b --factory-startup -P 22_validate_motion.py -- <Animations dir>
Writes validation/motion_metrics.json and per-frame CSVs. Reads the master blend
only; never saves it again. All values are measured from evaluated poses/meshes.
"""
import bpy, sys, os, json, math, csv
from mathutils import Vector, Quaternion

argv = sys.argv[sys.argv.index("--") + 1:]
OUT = argv[0]
VAL = os.path.join(OUT, "validation")
bpy.ops.wm.open_mainfile(filepath=os.path.join(OUT, "source", "WorkAnimations.blend"))
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == 'ARMATURE')
meshes = [o for o in sc.objects if o.type == 'MESH' and not o.hide_render]
print("MOTION master fps", sc.render.fps, "range", sc.frame_start, sc.frame_end, "arm", arm.name, "meshes", [o.name for o in meshes])
rest_q = {b.name: b.matrix_local.to_quaternion().normalized() for b in arm.data.bones}
rest_head = {b.name: b.head_local.copy() for b in arm.data.bones}
PALM = {"l": Vector((0.860, 0.0, 1.090)), "r": Vector((-0.860, 0.0, 1.090))}
SKINNED = ["hips", "spine", "chest", "head", "upperarm.l", "lowerarm.l", "wrist.l", "hand.l", "upperarm.r", "lowerarm.r", "wrist.r", "hand.r",
           "upperleg.l", "lowerleg.l", "foot.l", "toes.l", "upperleg.r", "lowerleg.r", "foot.r", "toes.r"]
# helper: rest angles for elbows/knees
def ang(a, b):
    a = Vector(a); b = Vector(b)
    return math.degrees(a.angle(b))

rest_knee = {}
rest_elbow = {}
for s in ('l', 'r'):
    rest_knee[s] = ang(arm.data.bones[f'lowerleg.{s}'].head_local - arm.data.bones[f'upperleg.{s}'].head_local,
                       arm.data.bones[f'foot.{s}'].head_local - arm.data.bones[f'lowerleg.{s}'].head_local)
    rest_elbow[s] = ang(arm.data.bones[f'lowerarm.{s}'].head_local - arm.data.bones[f'upperarm.{s}'].head_local,
                        arm.data.bones[f'wrist.{s}'].head_local - arm.data.bones[f'lowerarm.{s}'].head_local)

summary = {"fps": sc.render.fps, "frame_start": sc.frame_start, "frame_end": sc.frame_end,
           "armature_object": arm.name, "deform_meshes": [o.name for o in meshes], "actions": {}}
dg = bpy.context.evaluated_depsgraph_get()

for an in ("Planting", "Fishing"):
    act = bpy.data.actions[an]
    ad = arm.animation_data
    ad.action = act
    if hasattr(ad, 'action_slot') and act.slots:
        ad.action_slot = act.slots[0]
    rows = []
    # per bone tracking
    bone_rot_change = {b.name: 0.0 for b in arm.data.bones}
    bone_head_disp = {b.name: 0.0 for b in arm.data.bones}
    ref_pose = {}; ref_pose_last = {}
    root_mats = []
    obj_mats = []
    foot_pos = {"l": [], "r": []}
    chest_angles = []; head_angles = []; knee = {"l": [], "r": []}; elbow = {"l": [], "r": []}
    hips_pos = []; palm_z = {"l": [], "r": []}
    minz_all = 1e9; minz_frame = -1; maxz_all = -1e9; mesh_minz = {o.name: [1e9, -1] for o in meshes}
    max_joint_rot_deg = 0.0
    loop_gap = 0.0; loop_rot = 0.0
    for f in range(0, 91):
        sc.frame_set(f)
        bpy.context.view_layer.update()
        dg = bpy.context.evaluated_depsgraph_get()
        obj_mats.append([list(r) for r in arm.matrix_world])
        pm = {pb.name: pb.matrix.copy() for pb in arm.pose.bones}
        if f == 0:
            ref_pose = {k: v.copy() for k, v in pm.items()}
        for bn, M in pm.items():
            q = M.to_quaternion().normalized()
            q0 = ref_pose[bn].to_quaternion().normalized()
            dot = min(1.0, abs(q.dot(q0)))
            chg = math.degrees(2.0 * math.acos(dot))
            if chg > bone_rot_change[bn]:
                bone_rot_change[bn] = chg
            d = (M.translation - ref_pose[bn].translation).length
            if d > bone_head_disp[bn]:
                bone_head_disp[bn] = d
        if f == 90:
            for bn, M in pm.items():
                q = M.to_quaternion().normalized(); q0 = ref_pose[bn].to_quaternion().normalized()
                loop_rot = max(loop_rot, math.degrees(2.0 * math.acos(min(1.0, abs(q.dot(q0))))))
                loop_gap = max(loop_gap, (M.translation - ref_pose[bn].translation).length)
        rm = arm.pose.bones['root'].matrix.copy()
        root_mats.append(rm)

        def rdelta(bn):
            return pm[bn].to_quaternion() @ rest_q[bn].inverted()
        cd = rdelta('chest') @ Vector((0, 0, 1))
        chest_pitch = math.degrees(math.atan2(-cd.y, cd.z))
        hd = rdelta('head') @ Vector((0, 0, 1))
        head_pitch = math.degrees(math.atan2(-hd.y, hd.z))
        chest_angles.append(chest_pitch); head_angles.append(head_pitch)
        for s in ('l', 'r'):
            t = pm[f'lowerleg.{s}'].translation - pm[f'upperleg.{s}'].translation
            sh = pm[f'foot.{s}'].translation - pm[f'lowerleg.{s}'].translation
            knee[s].append(ang(t, sh))
            ua = pm[f'lowerarm.{s}'].translation - pm[f'upperarm.{s}'].translation
            fa = pm[f'wrist.{s}'].translation - pm[f'lowerarm.{s}'].translation
            elbow[s].append(ang(ua, fa))
            foot_pos[s].append(pm[f'foot.{s}'].translation.copy())
            md = pm[f'hand.{s}'] @ arm.data.bones[f'hand.{s}'].matrix_local.inverted()
            palm_z[s].append((md @ PALM[s]).z)
        hp = arm.pose.bones['hips'].head.copy(); hips_pos.append(hp)
        # evaluated mesh bounds (skinned + bone-parented cape)
        fmin = 1e9; fmax = -1e9
        for o in meshes:
            ev = o.evaluated_get(dg)
            me = ev.to_mesh()
            mw = ev.matrix_world
            for v in me.vertices:
                z = (mw @ v.co).z
                if z < fmin: fmin = z
                if z > fmax: fmax = z
                if z < mesh_minz[o.name][0]: mesh_minz[o.name] = [z, f]
            ev.to_mesh_clear()
        if fmin < minz_all:
            minz_all = fmin; minz_frame = f
        if fmax > maxz_all: maxz_all = fmax
        rows.append({"frame": f, "t": round(f / 30.0, 4),
                     "chest_forward_pitch_deg": round(chest_pitch, 3), "head_forward_pitch_deg": round(head_pitch, 3),
                     "hips_x": round(hp.x, 5), "hips_y": round(hp.y, 5), "hips_z": round(hp.z, 5),
                     "knee_l_deg": round(knee['l'][-1], 3), "knee_r_deg": round(knee['r'][-1], 3),
                     "elbow_l_deg": round(elbow['l'][-1], 3), "elbow_r_deg": round(elbow['r'][-1], 3),
                     "palm_l_x": round((pm['hand.l'] @ arm.data.bones['hand.l'].matrix_local.inverted() @ PALM['l']).x, 5),
                     "palm_l_y": round((pm['hand.l'] @ arm.data.bones['hand.l'].matrix_local.inverted() @ PALM['l']).y, 5),
                     "palm_l_z": round(palm_z['l'][-1], 5),
                     "palm_r_x": round((pm['hand.r'] @ arm.data.bones['hand.r'].matrix_local.inverted() @ PALM['r']).x, 5),
                     "palm_r_y": round((pm['hand.r'] @ arm.data.bones['hand.r'].matrix_local.inverted() @ PALM['r']).y, 5),
                     "palm_r_z": round(palm_z['r'][-1], 5),
                     "mesh_min_z": round(fmin, 6), "mesh_max_z": round(fmax, 6)})
    # root / object drift
    root_drift = max(abs(root_mats[i][r][c] - root_mats[0][r][c]) for i in range(len(root_mats)) for r in range(4) for c in range(4))
    obj_drift = max(abs(obj_mats[i][r][c] - obj_mats[0][r][c]) for i in range(len(obj_mats)) for r in range(4) for c in range(4))
    footprints = {s: max((p - foot_pos[s][0]).length for p in foot_pos[s]) for s in foot_pos}
    skinned_move = [(bn, round(bone_rot_change[bn], 2), round(bone_head_disp[bn], 4)) for bn in SKINNED]
    moved5 = [x for x in skinned_move if x[1] >= 5.0]
    movedhead = [x for x in skinned_move if x[2] >= 0.01]
    # fcurve data path check
    dp = []
    for layer in act.layers:
        for strip in layer.strips:
            for cb in strip.channelbags:
                for fc in cb.fcurves:
                    dp.append(fc.data_path)
    only_pose = all(d.startswith('pose.bones["') for d in dp)
    only_root_free = not any(d.startswith('pose.bones["root"]') for d in dp)
    summary["actions"][an] = {
        "frame_range": [0, 90], "frames": 91, "duration_s": 3.0, "fcurves": len(dp),
        "all_fcurves_are_pose_bones": only_pose, "root_has_no_fcurves": only_root_free,
        "armature_object_matrix_max_drift": obj_drift, "root_pose_matrix_max_drift": root_drift,
        "loop_all_bones_head_gap_m": loop_gap, "loop_all_bones_rot_gap_deg": loop_rot,
        "chest_forward_pitch_deg": {"min": min(chest_angles), "max": max(chest_angles), "range": max(chest_angles) - min(chest_angles), "at_min_frame": chest_angles.index(min(chest_angles)), "at_max_frame": chest_angles.index(max(chest_angles))},
        "head_forward_pitch_deg": {"min": min(head_angles), "max": max(head_angles)},
        "knee_interior_angle_deg": {s: {"rest": rest_knee[s], "min": min(knee[s]), "max": max(knee[s]), "range": max(knee[s]) - min(knee[s]), "at_max_frame": knee[s].index(max(knee[s]))} for s in ('l', 'r')},
        "elbow_interior_angle_deg": {s: {"rest": rest_elbow[s], "min": min(elbow[s]), "max": max(elbow[s]), "range": max(elbow[s]) - min(elbow[s]), "at_max_frame": elbow[s].index(max(elbow[s]))} for s in ('l', 'r')},
        "hips_head_range_m": {"x": [min(p.x for p in hips_pos), max(p.x for p in hips_pos)], "y": [min(p.y for p in hips_pos), max(p.y for p in hips_pos)], "z": [min(p.z for p in hips_pos), max(p.z for p in hips_pos)]},
        "palm_z_range_m": {s: [min(palm_z[s]), max(palm_z[s])] for s in ('l', 'r')},
        "palm_z_at_frames": {str(f): {"l": round(palm_z['l'][f], 4), "r": round(palm_z['r'][f], 4)} for f in (0, 15, 23, 44, 45, 59, 75, 90)},
        "foot_head_max_travel_m": footprints,
        "evaluated_mesh_z_bounds_m": {"min": minz_all, "min_at_frame": minz_frame, "max": maxz_all},
        "evaluated_mesh_min_z_per_mesh_m": {k: {"min_z": round(v[0], 6), "at_frame": v[1]} for k, v in mesh_minz.items()},
        "skinned_bones_with_ge5deg_pose_change": len(moved5), "skinned_bones_total": len(SKINNED),
        "skinned_bone_stats_deg_rot__m_head_disp": skinned_move,
        "all_bone_rotation_change_deg": {k: round(v, 3) for k, v in bone_rot_change.items() if v > 0.05},
    }
    # csv
    with open(os.path.join(VAL, an + "_motion_per_frame.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
        w.writeheader(); w.writerows(rows)
    a = summary["actions"][an]
    print("MOTION", an, "chest pitch range", round(a["chest_forward_pitch_deg"]["min"], 2), "->", round(a["chest_forward_pitch_deg"]["max"], 2),
          "| hips z", round(a["hips_head_range_m"]["z"][0], 4), "->", round(a["hips_head_range_m"]["z"][1], 4),
          "| knee max", {s: round(a["knee_interior_angle_deg"][s]["max"], 2) for s in ('l', 'r')},
          "| elbow max", {s: round(a["elbow_interior_angle_deg"][s]["max"], 2) for s in ('l', 'r')},
          "| palm z R", [round(v, 3) for v in a["palm_z_range_m"]["r"]], "L", [round(v, 3) for v in a["palm_z_range_m"]["l"]],
          "| moved>=5deg", a["skinned_bones_with_ge5deg_pose_change"], "/", a["skinned_bones_total"],
          "| mesh z min", round(minz_all, 5), "frame", minz_frame, "max", round(maxz_all, 3),
          "| root drift", root_drift, "obj drift", obj_drift, "loopGap", loop_gap, "loopRot", loop_rot)
    print("   top rotated skinned bones:", sorted([(round(x[1], 1), x[0]) for x in skinned_move], reverse=True)[:12])

with open(os.path.join(VAL, "motion_metrics.json"), "w", encoding="utf-8") as fh:
    json.dump(summary, fh, indent=1)
print("MOTION REPORT WRITTEN")
