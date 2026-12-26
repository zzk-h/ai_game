"""Shared FK/IK authoring helpers for the AI Town original work animations.

All maths is done in the armature object space of KayKit Rogue.glb imported into
Blender 4.5 LTS: +X = character's LEFT, -Y = FORWARD, +Z = UP, 1 unit = 1 m.

The helper poses real pose bones only (no object-level rotation/translation):
  * torso: relative quaternion deltas in rest-armature axes
  * arms/legs: analytic two-bone IK solved in armature space, written back as
    ordinary pose-bone quaternion keyframes (baked every frame, 30 fps)
  * palms: iterative wrist target correction so the palm centre lands on a
    requested armature-space point and the hand orientation aims the prop.
Nothing here touches the original game files; Rogue.glb is read-only input.
"""
import bpy, math
from mathutils import Vector, Quaternion, Matrix

DEG = math.pi / 180.0
FPS = 30
LOOP_FRAMES = 90          # 0..90 inclusive -> 3.000 s loop
ANKLE_Z = 0.14524
HAND_LEN = 0.112
WRIST_LEN = 0.07383


def qX(deg): return Quaternion((1, 0, 0), deg * DEG)
def qY(deg): return Quaternion((0, 1, 0), deg * DEG)
def qZ(deg): return Quaternion((0, 0, 1), deg * DEG)


def torso_q(pitch=0.0, yaw=0.0, roll=0.0):
    """Pitch>0 = bend forward (toward -Y); yaw>0 = turn toward character LEFT (+X);
    roll>0 = side-bend toward character LEFT (+X). Applied yaw * roll * pitch."""
    return (qZ(yaw) @ qY(roll) @ qX(pitch)).normalized()


def smooth(u):
    u = max(0.0, min(1.0, u))
    return u * u * (3.0 - 2.0 * u)


def interp_keys(keys, t, period=None, tension=1.0):
    """Cubic Hermite (Catmull-Rom tangents) across keys [(time, value|dict)].
    If period is given the curve is periodic (t is wrapped); otherwise ends clamp.
    Dict values are interpolated component-wise (numbers, tuples, Vectors)."""
    times = [float(k[0]) for k in keys]
    if period is not None:
        t = t % period
    # locate segment
    n = len(keys)
    if period is None:
        if t <= times[0]:
            return _copy_val(keys[0][1])
        if t >= times[-1]:
            return _copy_val(keys[-1][1])
        i = max(j for j in range(n - 1) if times[j] <= t)
    else:
        i = max(j for j in range(n) if times[j] <= t)
    t0 = times[i]
    t1 = times[(i + 1) % n] if period is not None else times[i + 1]
    if period is not None and i + 1 >= n:
        t1 += period
    dt = t1 - t0
    u = (t - t0) / dt
    # neighbours for tangents
    if period is not None:
        im1 = (i - 1) % n
        tprev = times[im1]
        if im1 > i:
            tprev -= period
        ip2 = (i + 2) % n
        tnext = times[ip2]
        if ip2 <= i:
            tnext += period
    else:
        im1 = max(i - 1, 0)
        tprev = times[im1]
        ip2 = min(i + 2, n - 1)
        tnext = times[ip2]
    vprev, v0 = keys[im1][1], keys[i][1]
    v1, vnext = keys[(i + 1) % n][1] if period is not None else keys[i + 1][1], keys[ip2][1]
    m0 = _scale(_sub(v1, vprev), tension / max(t1 - tprev, 1e-9))
    m1 = _scale(_sub(vnext, v0), tension / max(tnext - t0, 1e-9))
    h00 = 2 * u ** 3 - 3 * u ** 2 + 1
    h10 = u ** 3 - 2 * u ** 2 + u
    h01 = -2 * u ** 3 + 3 * u ** 2
    h11 = u ** 3 - u ** 2
    return _add(_add(_scale(v0, h00), _scale(m0, h10 * dt)), _add(_scale(v1, h01), _scale(m1, h11 * dt)))


def _copy_val(v):
    if isinstance(v, dict):
        return {k: _copy_val(x) for k, x in v.items()}
    if isinstance(v, Vector):
        return v.copy()
    if isinstance(v, Quaternion):
        return v.copy()
    if isinstance(v, (list, tuple)):
        return type(v)(_copy_val(x) for x in v)
    return v


def _is_vec(v):
    return isinstance(v, (Vector, list, tuple))


def _add(a, b):
    if isinstance(a, dict):
        return {k: _add(a[k], b[k]) for k in a}
    if isinstance(a, (list, tuple)):
        return type(a)(x + y for x, y in zip(a, b))
    return a + b


def _sub(a, b):
    if isinstance(a, dict):
        return {k: _sub(a[k], b[k]) for k in a}
    if isinstance(a, (list, tuple)):
        return type(a)(x - y for x, y in zip(a, b))
    return a - b


def _scale(a, s):
    if isinstance(a, dict):
        return {k: _scale(v, s) for k, v in a.items()}
    if isinstance(a, (list, tuple)):
        return type(a)(x * s for x in a)
    return a * s


class WorkRig:
    PALM_REST = {"l": Vector((0.860, 0.0, 1.090)), "r": Vector((-0.860, 0.0, 1.090))}

    def __init__(self, arm):
        self.arm = arm
        if arm.animation_data is None:
            arm.animation_data_create()
        self.pb = arm.pose.bones
        self.rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
        self.rest_inv = {n: m.inverted() for n, m in self.rest.items()}
        self.Bq = {n: m.to_quaternion().normalized() for n, m in self.rest.items()}
        self.head = {b.name: b.head_local.copy() for b in arm.data.bones}
        self.tail = {b.name: b.tail_local.copy() for b in arm.data.bones}
        self.parent = {b.name: (b.parent.name if b.parent else None) for b in arm.data.bones}
        self.rest_dir = {n: (self.tail[n] - self.head[n]).normalized() for n in self.rest}
        self.reset()
        self.prev_q = {}

    def reset(self):
        for pb in self.pb:
            pb.rotation_mode = 'QUATERNION'
            pb.rotation_quaternion = Quaternion((1, 0, 0, 0))
            pb.location = (0, 0, 0)
            pb.scale = (1, 1, 1)

    def update(self):
        bpy.context.view_layer.update()

    # ---------- low-level pose setters ----------
    def set_delta(self, name, q_delta):
        """Rotation relative to the parent-carried rest axes (armature rest axes)."""
        pb = self.pb[name]
        B = self.Bq[name]
        pb.rotation_quaternion = (B.inverted() @ q_delta @ B).normalized()

    def set_world_q(self, name, W):
        """Force the bone's armature-space orientation to W (the parent must already be posed)."""
        pb = self.pb[name]
        B = self.Bq[name]
        par = self.parent[name]
        if par is None:
            basis = B.inverted() @ W
        else:
            Prest = self.Bq[par]
            Ppose = self.pb[par].matrix.to_quaternion().normalized()
            basis = B.inverted() @ Prest @ Ppose.inverted() @ W
        pb.rotation_quaternion = basis.normalized()

    def aim_q(self, name, direction):
        rd = self.rest_dir[name]
        d = Vector(direction).normalized()
        q = rd.rotation_difference(d)
        return (q @ self.Bq[name]).normalized()

    def set_hips(self, offset=(0, 0, 0), pitch=0.0, yaw=0.0, roll=0.0):
        self.set_delta('hips', torso_q(pitch, yaw, roll))
        self.pb['hips'].location = (self.Bq['hips'].inverted() @ Vector(offset))

    def pose_torso(self, p):
        """Uses dict keys hips_dx, hips_dy, hips_dz, hips_pitch|yaw|roll, spine_*, chest_*, head_pitch|yaw|roll."""
        g = p.get
        self.set_hips((g('hips_dx', 0.0), g('hips_dy', 0.0), g('hips_dz', 0.0)),
                      g('hips_pitch', 0.0), g('hips_yaw', 0.0), g('hips_roll', 0.0))
        self.set_delta('spine', torso_q(g('spine_pitch', 0.0), g('spine_yaw', 0.0), g('spine_roll', 0.0)))
        self.set_delta('chest', torso_q(g('chest_pitch', 0.0), g('chest_yaw', 0.0), g('chest_roll', 0.0)))
        self.set_delta('head', torso_q(g('head_pitch', 0.0), g('head_yaw', 0.0), g('head_roll', 0.0)))
        self.update()

    # ---------- IK ----------
    def _two_bone(self, upper, lower, target, pole):
        S = self.pb[upper].head.copy()
        l1 = (self.head[lower] - self.head[upper]).length
        l2 = (self.tail[lower] - self.head[lower]).length
        vec = Vector(target) - S
        d = vec.length
        dmax = l1 + l2 - 0.0008
        dmin = abs(l1 - l2) + 0.0008
        clamped = d > dmax or d < dmin
        dcl = max(dmin, min(dmax, d))
        dirv = vec.normalized() if d > 1e-9 else Vector((0, 0, -1))
        Teff = S + dirv * dcl
        pv = Vector(pole)
        perp = pv - dirv * pv.dot(dirv)
        if perp.length < 1e-6:
            perp = Vector((0, -1, 0)) - dirv * dirv.y * -1
        perp.normalize()
        a = (l1 * l1 - l2 * l2 + dcl * dcl) / (2 * dcl)
        h = math.sqrt(max(l1 * l1 - a * a, 0.0))
        E = S + dirv * a + perp * h
        self.set_world_q(upper, self.aim_q(upper, E - S))
        self.update()
        self.set_world_q(lower, self.aim_q(lower, Teff - E))
        self.update()
        return E, Teff, clamped, d, dmax

    def _hand_delta(self, side):
        name = f'hand.{side}'
        return self.pb[name].matrix @ self.rest_inv[name]

    def place_palm(self, side, palm_target, W_hand, pole, iters=16, tol=0.0008, damping=0.65):
        """Put the palm centre at palm_target with world hand orientation W_hand.
        Iteratively corrects the wrist target (damped fixed point); returns the residual palm error (m)."""
        palm_target = Vector(palm_target)
        upper, lower = f'upperarm.{side}', f'lowerarm.{side}'
        self.pb[f'wrist.{side}'].rotation_quaternion = (1, 0, 0, 0)
        T = palm_target.copy()
        info = None
        err = Vector((1, 1, 1))
        best = (1e9, None)
        for _ in range(iters):
            info = self._two_bone(upper, lower, T, pole)
            self.set_world_q(f'hand.{side}', W_hand)
            self.update()
            actual = self._hand_delta(side) @ self.PALM_REST[side]
            err = palm_target - actual
            if err.length < tol:
                break
            T = T + err * damping
        self.last_arm_info = getattr(self, 'last_arm_info', {})
        self.last_arm_info[side] = {"clamped": bool(info[2]), "dist": float(info[3]), "max": float(info[4])}
        return err.length

    def palm_pos(self, side):
        return self._hand_delta(side) @ self.PALM_REST[side]

    def hand_dir(self, side):
        return (self._hand_delta(side).to_3x3() @ Vector((0, 1, 0))).normalized()

    def solve_leg(self, side, ankle_target, foot_yaw, toe_pitch=0.0, pole=None):
        ankle = Vector(ankle_target)
        upper, lower = f'upperleg.{side}', f'lowerleg.{side}'
        if pole is None:
            sx = 0.10 if side == 'l' else -0.10
            pole = Vector((sx, -1.0, 0.02))
        E, Teff, clamped, d, dmax = self._two_bone(upper, lower, ankle, pole)
        Qy = qZ(foot_yaw)
        self.set_world_q(f'foot.{side}', (Qy @ self.Bq[f'foot.{side}']).normalized())
        self.update()
        self.set_world_q(f'toes.{side}', (Qy @ qX(toe_pitch) @ self.Bq[f'toes.{side}']).normalized())
        self.update()
        return clamped, d, dmax

    # ---------- action / keyframes ----------
    def start_action(self, name):
        ad = self.arm.animation_data
        ad.action = None
        for tr in list(ad.nla_tracks):
            ad.nla_tracks.remove(tr)
        act = bpy.data.actions.new(name)
        act.use_fake_user = True
        ad.action = act
        try:
            if not act.slots:
                slot = act.slots.new(id_type='OBJECT', name=self.arm.name)
                ad.action_slot = slot
            else:
                ad.action_slot = act.slots[0]
        except Exception as e:
            print("slot creation note:", e)
        self.prev_q = {}
        self.action = act
        return act

    def key_all(self, frame):
        for pb in self.pb:
            q = pb.rotation_quaternion.copy().normalized()
            prev = self.prev_q.get(pb.name)
            if prev is not None and prev.dot(q) < 0:
                q.negate()
            self.prev_q[pb.name] = q.copy()
            pb.rotation_quaternion = q
            pb.keyframe_insert(data_path='rotation_quaternion', frame=frame, group=pb.name)
        self.pb['hips'].keyframe_insert(data_path='location', frame=frame, group='hips')

    def action_fcurves(self, act=None):
        act = act or self.action
        out = []
        try:
            for layer in act.layers:
                for strip in layer.strips:
                    for cb in strip.channelbags:
                        out.extend(cb.fcurves)
        except Exception:
            out = list(getattr(act, 'fcurves', []))
        return out

    def linearize(self, act=None):
        for fc in self.action_fcurves(act):
            for kp in fc.keyframe_points:
                kp.interpolation = 'LINEAR'
        try:
            self.action_fcurves(act)[0].update()
        except Exception:
            pass


def clear_stock_actions(keep=()):
    for a in list(bpy.data.actions):
        if a.name not in keep:
            bpy.data.actions.remove(a)
