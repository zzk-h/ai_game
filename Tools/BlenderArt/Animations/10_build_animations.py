"""Author the two original AI Town player work animations on the KayKit Rogue rig.

  Planting : "Rice transplanting" - deep forward-bent crouch, left hand holds a
             seedling bundle, right hand dips to the paddy three times per loop.
  Fishing  : two-handed rod work - staggered stance, wind-up overhead/back,
             forward cast, then two tug-and-give pulls with knees/torso pumping.

Usage (Blender 4.5 LTS headless):
  blender -b --factory-startup -P 10_build_animations.py -- \
      --src Rogue.glb --out <Animations> [--no-export] [--blend-only]
Outputs in <out>: raw/Planting.fbx, raw/Fishing.fbx, raw/Planting.glb,
raw/Fishing.glb, source/WorkAnimations.blend, validation/authoring_metrics.json
"""
import bpy, sys, os, json, math, time
from mathutils import Vector, Quaternion

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import anim_common as ac
from anim_common import FPS, LOOP_FRAMES, ANKLE_Z, DEG, qX, qY, qZ


def arg(name, default=None):
    a = sys.argv
    return a[a.index(name) + 1] if name in a else default


SRC = arg("--src")
OUT = arg("--out")
DO_EXPORT = "--no-export" not in sys.argv
BLEND_ONLY = "--blend-only" in sys.argv

# =====================================================================
#  1. PLANTING  (original; "俯身插秧 / 点种")  3.0 s loop, keys every 0.5 s
# =====================================================================
# Emphasis: body stays low over the paddy; three reaching dibbles land at
# slightly different spots from the character's right to centre. The left hand
# keeps a bundle of seedlings low; the torso rocks forward/down on each reach.
PLANT_KEYS = [
    (0.00, dict(  # high / carry: hovering above the paddy, bundle ready
        hips_dx=-0.015, hips_dy=0.005, hips_dz=-0.060, hips_pitch=8, hips_yaw=0, hips_roll=0,
        spine_pitch=30, spine_yaw=0, spine_roll=0,
        chest_pitch=20, chest_yaw=-3, chest_roll=0,
        head_pitch=-22, head_yaw=-2, head_roll=0,
        R=(-0.155, -0.365, 0.700), dR=(-0.18, -0.36, -0.92),
        L=(0.468, -0.272, 0.765), dL=(-0.22, -0.45, -0.86),
    )),
    (0.50, dict(  # dibble 1: far right-front of the stance
        hips_dx=-0.036, hips_dy=-0.028, hips_dz=-0.110, hips_pitch=12, hips_yaw=2, hips_roll=-2,
        spine_pitch=38, spine_yaw=5, spine_roll=-2,
        chest_pitch=25, chest_yaw=6, chest_roll=-2,
        head_pitch=-26, head_yaw=-6, head_roll=0,
        R=(-0.205, -0.505, 0.235), dR=(-0.06, -0.20, -0.978),
        L=(0.458, -0.310, 0.705), dL=(-0.22, -0.42, -0.88),
    )),
    (1.00, dict(  # high: small recovery, weight begins moving to centre
        hips_dx=-0.010, hips_dy=0.000, hips_dz=-0.065, hips_pitch=9, hips_yaw=1, hips_roll=0,
        spine_pitch=30, spine_yaw=1, spine_roll=0,
        chest_pitch=20, chest_yaw=0, chest_roll=0,
        head_pitch=-22, head_yaw=1, head_roll=0,
        R=(-0.090, -0.345, 0.685), dR=(-0.10, -0.38, -0.92),
        L=(0.474, -0.277, 0.770), dL=(-0.22, -0.45, -0.86),
    )),
    (1.50, dict(  # dibble 2: the deepest reach, centre-front
        hips_dx=-0.020, hips_dy=-0.034, hips_dz=-0.118, hips_pitch=13, hips_yaw=3, hips_roll=-1,
        spine_pitch=39, spine_yaw=7, spine_roll=-2,
        chest_pitch=26, chest_yaw=8, chest_roll=-2,
        head_pitch=-27, head_yaw=-8, head_roll=0,
        R=(-0.100, -0.570, 0.212), dR=(-0.02, -0.18, -0.983),
        L=(0.460, -0.318, 0.700), dL=(-0.22, -0.42, -0.88),
    )),
    (2.00, dict(  # high: light recovery
        hips_dx=-0.004, hips_dy=0.005, hips_dz=-0.060, hips_pitch=8, hips_yaw=1, hips_roll=0,
        spine_pitch=29, spine_yaw=1, spine_roll=1,
        chest_pitch=19, chest_yaw=2, chest_roll=0,
        head_pitch=-21, head_yaw=-2, head_roll=0,
        R=(-0.020, -0.365, 0.695), dR=(-0.06, -0.40, -0.91),
        L=(0.476, -0.272, 0.775), dL=(-0.22, -0.45, -0.86),
    )),
    (2.50, dict(  # dibble 3: slightly across toward the left-front
        hips_dx=0.000, hips_dy=-0.030, hips_dz=-0.106, hips_pitch=11, hips_yaw=2, hips_roll=0,
        spine_pitch=37, spine_yaw=8, spine_roll=-1,
        chest_pitch=24, chest_yaw=7, chest_roll=-1,
        head_pitch=-26, head_yaw=-6, head_roll=0,
        R=(0.000, -0.565, 0.222), dR=(-0.02, -0.21, -0.977),
        L=(0.458, -0.314, 0.704), dL=(-0.22, -0.42, -0.88),
    )),
]

PLANT_STANCE = {
    "l": ((0.208, 0.000, ANKLE_Z), 9.0),
    "r": ((-0.208, 0.000, ANKLE_Z), -9.0),
}


def hand_w_from_dir(side, d):
    rd = Vector((1, 0, 0)) if side == 'l' else Vector((-1, 0, 0))
    q = rd.rotation_difference(Vector(d).normalized())
    return (q @ BQ_HAND[side]).normalized()


BQ_HAND = {}


def apply_planting(rig, p):
    rig.reset()
    rig.pose_torso(p)
    pole_r = Vector((-0.85, 0.30, -0.05))
    pole_l = Vector((0.35, 0.40, -0.85))
    WR = hand_w_from_dir('r', p['dR'])
    WL = hand_w_from_dir('l', p['dL'])
    rig.last_arm_info = {}
    errR = rig.place_palm('r', p['R'], WR, pole_r)
    errL = rig.place_palm('l', p['L'], WL, pole_l)
    cl = {}
    for side in ('l', 'r'):
        ank, yaw = PLANT_STANCE[side]
        cl[side] = rig.solve_leg(side, ank, yaw, pole=Vector((0.12 if side == 'l' else -0.12, -1.0, 0.02)))
    rig.update()
    return {"errR": errR, "errL": errL, "leg_l": cl['l'], "leg_r": cl['r'],
            "arm": dict(rig.last_arm_info), "palmR": list(rig.palm_pos('r')), "palmL": list(rig.palm_pos('l'))}


# =====================================================================
#  2. FISHING  (original; "双手持竿：上举后引 → 前甩 → 两次提竿收线")
# =====================================================================
FISH_KEYS = [
    (0.00, dict(  # READY: two hands on the rod, knees soft, eyes on the float
        hips_dx=0.005, hips_dy=0.000, hips_dz=-0.045, hips_pitch=4, hips_yaw=-4, hips_roll=0,
        spine_pitch=8, spine_yaw=-5, spine_roll=0,
        chest_pitch=4, chest_yaw=-5, chest_roll=0,
        head_pitch=-9, head_yaw=8, head_roll=0,
        R=(-0.110, -0.300, 0.900), elev=30, yaw=-5, rollR=-10, rollL=0, sep=0.270,
    )),
    (0.42, dict(  # WIND-UP peak: weight back on rear foot, rod up/back over right shoulder
        hips_dx=-0.025, hips_dy=0.045, hips_dz=-0.060, hips_pitch=1, hips_yaw=-12, hips_roll=2,
        spine_pitch=2, spine_yaw=-14, spine_roll=2,
        chest_pitch=-2, chest_yaw=-14, chest_roll=2,
        head_pitch=-2, head_yaw=20, head_roll=0,
        R=(-0.275, -0.060, 1.020), elev=68, yaw=-42, rollR=-5, rollL=0, sep=0.192,
    )),
    (0.50, dict(  # start of the whip: arms already driving forward
        hips_dx=-0.020, hips_dy=0.040, hips_dz=-0.065, hips_pitch=3, hips_yaw=-11, hips_roll=1,
        spine_pitch=5, spine_yaw=-12, spine_roll=1,
        chest_pitch=2, chest_yaw=-12, chest_roll=1,
        head_pitch=-5, head_yaw=18, head_roll=0,
        R=(-0.265, -0.110, 1.030), elev=62, yaw=-35, rollR=-5, rollL=0, sep=0.197,
    )),
    (0.60, dict(  # WHIP MID: torso flexing, rod sweeps overhead through the vertical
        hips_dx=0.000, hips_dy=-0.018, hips_dz=-0.075, hips_pitch=6, hips_yaw=-2, hips_roll=0,
        spine_pitch=14, spine_yaw=0, spine_roll=-1,
        chest_pitch=10, chest_yaw=2, chest_roll=-1,
        head_pitch=-8, head_yaw=0, head_roll=0,
        R=(-0.185, -0.370, 1.020), elev=42, yaw=2, rollR=-2, rollL=0, sep=0.242,
    )),
    (0.72, dict(  # CAST EXTENSION: arms reach forward, hips drop, deep knee bend, rod low ahead
        hips_dx=0.020, hips_dy=-0.050, hips_dz=-0.105, hips_pitch=10, hips_yaw=3, hips_roll=-1,
        spine_pitch=20, spine_yaw=5, spine_roll=-2,
        chest_pitch=13, chest_yaw=5, chest_roll=-2,
        head_pitch=-16, head_yaw=-7, head_roll=0,
        R=(-0.115, -0.460, 0.790), elev=10, yaw=4, rollR=-2, rollL=0, sep=0.260,
    )),
    (0.88, dict(  # SETTLE: rod comes back up, line in the water
        hips_dx=0.010, hips_dy=-0.020, hips_dz=-0.075, hips_pitch=7, hips_yaw=0, hips_roll=0,
        spine_pitch=12, spine_yaw=-1, spine_roll=-1,
        chest_pitch=7, chest_yaw=-2, chest_roll=-1,
        head_pitch=-9, head_yaw=2, head_roll=0,
        R=(-0.110, -0.360, 0.865), elev=30, yaw=-2, rollR=-4, rollL=0, sep=0.265,
    )),
    (1.12, dict(  # GIVE: line goes taut, rod tip dips
        hips_dx=0.012, hips_dy=-0.012, hips_dz=-0.080, hips_pitch=8, hips_yaw=0, hips_roll=0,
        spine_pitch=13, spine_yaw=-2, spine_roll=-1,
        chest_pitch=8, chest_yaw=-3, chest_roll=-1,
        head_pitch=-10, head_yaw=3, head_roll=0,
        R=(-0.110, -0.355, 0.860), elev=23, yaw=-2, rollR=-4, rollL=0, sep=0.265,
    )),
    (1.38, dict(  # TUG 1 peak: pull rod back/up toward chest, torso leans back, knees extend
        hips_dx=0.000, hips_dy=0.022, hips_dz=-0.040, hips_pitch=1, hips_yaw=-5, hips_roll=1,
        spine_pitch=2, spine_yaw=-6, spine_roll=1,
        chest_pitch=-3, chest_yaw=-6, chest_roll=1,
        head_pitch=2, head_yaw=13, head_roll=0,
        R=(-0.105, -0.185, 0.955), elev=46, yaw=-9, rollR=-6, rollL=0, sep=0.250,
    )),
    (1.62, dict(  # ease back forward after tug 1
        hips_dx=0.006, hips_dy=-0.005, hips_dz=-0.068, hips_pitch=6, hips_yaw=-2, hips_roll=0,
        spine_pitch=10, spine_yaw=-3, spine_roll=-1,
        chest_pitch=6, chest_yaw=-3, chest_roll=-1,
        head_pitch=-8, head_yaw=6, head_roll=0,
        R=(-0.110, -0.330, 0.875), elev=29, yaw=-3, rollR=-4, rollL=0, sep=0.262,
    )),
    (1.92, dict(  # TUG 2 peak: stronger pull, more lean back and rod elevation
        hips_dx=-0.015, hips_dy=0.032, hips_dz=-0.048, hips_pitch=0, hips_yaw=-8, hips_roll=2,
        spine_pitch=0, spine_yaw=-8, spine_roll=2,
        chest_pitch=-4, chest_yaw=-7, chest_roll=1,
        head_pitch=3, head_yaw=16, head_roll=0,
        R=(-0.085, -0.160, 0.995), elev=54, yaw=-13, rollR=-8, rollL=0, sep=0.235,
    )),
    (2.22, dict(  # GIVE again
        hips_dx=0.000, hips_dy=-0.005, hips_dz=-0.070, hips_pitch=6, hips_yaw=-2, hips_roll=0,
        spine_pitch=11, spine_yaw=-2, spine_roll=-1,
        chest_pitch=7, chest_yaw=-2, chest_roll=-1,
        head_pitch=-9, head_yaw=6, head_roll=0,
        R=(-0.110, -0.330, 0.870), elev=28, yaw=-2, rollR=-4, rollL=0, sep=0.264,
    )),
    (2.55, dict(  # RESET: lift the rod to prepare the next cast
        hips_dx=0.005, hips_dy=0.000, hips_dz=-0.055, hips_pitch=5, hips_yaw=-3, hips_roll=0,
        spine_pitch=9, spine_yaw=-4, spine_roll=-1,
        chest_pitch=5, chest_yaw=-4, chest_roll=-1,
        head_pitch=-8, head_yaw=8, head_roll=0,
        R=(-0.110, -0.310, 0.895), elev=35, yaw=-4, rollR=-4, rollL=0, sep=0.268,
    )),
    (2.82, dict(  # ANTICIPATE: almost back at READY
        hips_dx=0.005, hips_dy=0.000, hips_dz=-0.047, hips_pitch=4, hips_yaw=-4, hips_roll=0,
        spine_pitch=8, spine_yaw=-5, spine_roll=0,
        chest_pitch=4, chest_yaw=-5, chest_roll=0,
        head_pitch=-9, head_yaw=8, head_roll=0,
        R=(-0.110, -0.300, 0.900), elev=32, yaw=-5, rollR=-5, rollL=0, sep=0.270,
    )),
]

FISH_STANCE = {
    "l": ((0.195, -0.075, ANKLE_Z), 9.0),
    "r": ((-0.205, 0.075, ANKLE_Z), -12.0),
}
# Note: boots are planted exactly at their rest ankle positions. The only sub-zero
# evaluated geometry in Fishing is the un-boned cape mesh (bone-parented to chest),
# whose hem tilts up to ~8.4 mm into the floor at the lean-back accent (frame 58);
# see validation/motion_metrics.json (evaluated mesh bounds and per-mesh probe).
ROD_REST_AXIS = Vector((0, -1, 0))


def rod_rotation(yaw, elev):
    return (qZ(yaw) @ qX(-elev)).normalized()


def apply_fishing(rig, p):
    rig.reset()
    rig.pose_torso(p)
    Rrod = rod_rotation(p['yaw'], p['elev'])
    rollR = Quaternion(ROD_REST_AXIS, p['rollR'] * DEG)
    rollL = Quaternion(ROD_REST_AXIS, p['rollL'] * DEG)
    WR = (Rrod @ rollR @ BQ_HAND['r']).normalized()
    WL = (Rrod @ rollL @ BQ_HAND['l']).normalized()
    rod_dir = (Rrod @ ROD_REST_AXIS).normalized()
    pole_r = Vector((-0.80, 0.20, -0.55))
    pole_l = Vector((0.80, 0.20, -0.55))
    rig.last_arm_info = {}
    errR = rig.place_palm('r', p['R'], WR, pole_r)
    actualR = rig.palm_pos('r')
    left_target = actualR + rod_dir * p['sep']
    errL = rig.place_palm('l', left_target, WL, pole_l)
    cl = {}
    for side in ('l', 'r'):
        ank, yaw = FISH_STANCE[side]
        cl[side] = rig.solve_leg(side, ank, yaw, pole=Vector((0.12 if side == 'l' else -0.12, -1.0, 0.02)))
    rig.update()
    return {"errR": errR, "errL": errL, "leg_l": cl['l'], "leg_r": cl['r'],
            "arm": dict(rig.last_arm_info), "palmR": list(rig.palm_pos('r')), "palmL": list(rig.palm_pos('l')),
            "rod_dir": list(rod_dir), "rod_yaw": p['yaw'], "rod_elev": p['elev']}


# =====================================================================
#  scene setup / build / export
# =====================================================================
def load_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SRC)
    sc = bpy.context.scene
    sc.render.fps = FPS
    sc.render.fps_base = 1.0
    sc.frame_start = 0
    sc.frame_end = LOOP_FRAMES
    arm = next(o for o in sc.objects if o.type == 'ARMATURE')
    for o in sc.objects:
        if o.type == 'MESH':
            o.hide_render = True
            o.hide_set(True) if False else None
    arm.hide_render = False
    BQ_HAND['l'] = arm.data.bones['hand.l'].matrix_local.to_quaternion().normalized()
    BQ_HAND['r'] = arm.data.bones['hand.r'].matrix_local.to_quaternion().normalized()
    ac.clear_stock_actions()
    return sc, arm


def build_action(rig, name, keys, apply_fn, period=3.0):
    t0 = time.time()
    act = rig.start_action(name)
    frames = []
    for f in range(0, LOOP_FRAMES + 1):
        t = f / float(FPS)
        p = ac.interp_keys(keys, t, period=period)
        info = apply_fn(rig, p)
        rig.key_all(f)
        info['frame'] = f
        info['t'] = t
        info['params'] = {k: (list(v) if isinstance(v, (Vector, list, tuple)) else v) for k, v in p.items()}
        frames.append(info)
    rig.linearize(act)
    rig.update()
    print(f"BUILT {name}: frames={len(frames)} fcurves={len(rig.action_fcurves(act))} in {time.time()-t0:.2f}s")
    return act, frames


def main():
    os.makedirs(OUT, exist_ok=True)
    for sub in ("raw", "source", "validation", "previews", "refs"):
        os.makedirs(os.path.join(OUT, sub), exist_ok=True)
    sc, arm = load_scene()
    rig = ac.WorkRig(arm)
    ad = arm.animation_data
    ad.action = None

    actP, framesP = build_action(rig, "Planting", PLANT_KEYS, apply_planting)
    actF, framesF = build_action(rig, "Fishing", FISH_KEYS, apply_fishing)

    # save validation metrics
    def summarize(frames, name):
        er = [x['errR'] for x in frames]
        el = [x['errL'] for x in frames]
        worst_er = sorted(frames, key=lambda x: -x['errR'])[:5]
        worst_el = sorted(frames, key=lambda x: -x['errL'])[:5]
        return {
            "name": name, "frames": len(frames), "fps": FPS, "duration_s": LOOP_FRAMES / FPS,
            "max_palm_err_R_m": max(er), "max_palm_err_L_m": max(el),
            "mean_palm_err_R_m": sum(er) / len(er), "mean_palm_err_L_m": sum(el) / len(el),
            "worst_R": [(x['frame'], round(x['errR'], 4), x['arm']['r']) for x in worst_er],
            "worst_L": [(x['frame'], round(x['errL'], 4), x['arm']['l']) for x in worst_el],
            "leg_clamped_frames": [x['frame'] for x in frames if x['leg_l'][0] or x['leg_r'][0]],
            "per_frame": [{"f": x['frame'], "errR": round(x['errR'], 5), "errL": round(x['errL'], 5),
                           **(x.get('per_frame_extra') or {})} for x in frames],
        }
    metrics = {"planting": summarize(framesP, "Planting"), "fishing": summarize(framesF, "Fishing")}
    os.makedirs(os.path.join(OUT, "validation"), exist_ok=True)
    with open(os.path.join(OUT, "validation", "authoring_metrics.json"), "w", encoding="utf-8") as f:
        json.dump(metrics, f, ensure_ascii=False, indent=1)
    for k in ("planting", "fishing"):
        m = metrics[k]
        print("METRICS", k, "maxErrR", round(m["max_palm_err_R_m"], 4), "maxErrL", round(m["max_palm_err_L_m"], 4),
              "worstR", m["worst_R"][:3], "worstL", m["worst_L"][:3], "legClamp", len(m["leg_clamped_frames"]))

    # reset to first action for saving; put frame 0
    ad.action = actP
    try:
        ad.action_slot = actP.slots[0]
    except Exception:
        pass
    sc.frame_set(0)
    rig.update()
    if not DO_EXPORT or BLEND_ONLY:
        devpath = os.path.join(OUT, "_work", "dev.blend")
        os.makedirs(os.path.dirname(devpath), exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=devpath)
        print("NO EXPORT / blend-only run done ->", devpath)
        return

    # optional modules imported lazily so authoring iteration stays quick
    import importlib
    exporter = importlib.import_module("20_export_and_validate") if os.path.exists(os.path.join(HERE, "20_export_and_validate.py")) else None
    if exporter is None:
        print("No exporter module yet; done building actions")
        return
    exporter.run_exports(sc, arm, rig, actP, actF, OUT, SRC)


if __name__ == "__main__":
    main()
