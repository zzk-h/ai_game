# -*- coding: utf-8 -*-
"""P12 original grass ground-cover pack - procedural builder.

Run (portable Blender 5.2.3 LTS, headless):
  blender -b --factory-startup --python Tools/BlenderArt/Grass/grass_build.py -- --only all
  blender -b --factory-startup --python Tools/BlenderArt/Grass/grass_build.py -- --only batch1

Everything is generated from the hand-authored parameter tables below. No external
mesh, scan, AI-generated image, video frame or third-party model is read.
"""
import bpy
import sys
import os
import json
import math
import random
import time
import hashlib
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import grass_spec as S

OUT = S.OUT
STATS_PATH = os.path.join(HERE, "grass_build_stats.json")

# ===========================================================================
# 1. Low level mesh accumulator + ribbon / tube primitives
# ===========================================================================

class MB:
    """Accumulates vertices + triangles with per-vertex (u, wind, random)."""

    def __init__(self, asset):
        self.asset = asset
        self.v = []
        self.vu = []
        self.vw = []
        self.vb = []
        self.tris = []
        self.tmat = []
        self.roots = []
        self.groups = {}
        self.group_of_tri = []

    def vert(self, p, u, w, b):
        self.v.append((float(p[0]), float(p[1]), float(p[2])))
        self.vu.append(float(u))
        self.vw.append(float(min(1.0, max(0.0, w))))
        self.vb.append(float(b))
        return len(self.v) - 1

    def tri(self, a, b, c, slot, group):
        self.tris.append((a, b, c))
        self.tmat.append(slot)
        self.group_of_tri.append(group)

    def count(self, group, n=1):
        self.groups[group] = self.groups.get(group, 0) + n


def _bez(P, u):
    s = 1.0 - u
    return P[0] * (s * s * s) + P[1] * (3 * s * s * u) + P[2] * (3 * s * u * u) + P[3] * (u * u * u)


def _dbez(P, u):
    s = 1.0 - u
    return (P[1] - P[0]) * (3 * s * s) + (P[2] - P[1]) * (6 * s * u) + (P[3] - P[2]) * (3 * u * u)


def rows_for_m(m, u_last=0.88):
    """m full cross-section rows; the apex is appended by add_ribbon at u=1."""
    return [round(u_last * i / float(m - 1), 5) for i in range(m)]


def grass_width_fn(wmax, u_peak, a0, taper_p, taper_q):
    def fn(u):
        if u <= u_peak:
            return wmax * (a0 + (1.0 - a0) * math.sin(0.5 * math.pi * u / u_peak))
        t = (u - u_peak) / (1.0 - u_peak)
        return wmax * max(0.0, 1.0 - t ** taper_p) ** taper_q
    return fn


def petal_width_fn(wmax, c=0.08, q=0.62):
    def fn(u):
        uu = min(1.0, max(0.0, u))
        return wmax * (math.sin(math.pi * (c + (1.0 - c) * uu)) ** q)
    return fn


def add_ribbon(mb, P, us_full, width_fn, wref, twist_fn=None, ridge_k=0.0,
               wind_fn=None, rnd=0.5, slot=0, group="blade", apex_shift=None, ridge_fn=None):
    """Folded 3-column ribbon: full rows (L, M=ridge, R) + single apex.

    Triangle count = 4*(rows-1) + 2.  Winding yields face normal N = T x W.
    wref is the reference width axis; it is projected perpendicular to the tangent.
    """
    P = [Vector(p) for p in P]
    wref = Vector(wref)
    rows = []
    for u in list(us_full) + [1.0]:
        C = _bez(P, u)
        T = _dbez(P, u).normalized()
        W = wref - T * wref.dot(T)
        if W.length < 1e-7:
            W = Vector((1.0, 0.0, 0.0)) - T * T.x
        W.normalize()
        N = T.cross(W).normalized()
        phi = twist_fn(u) if twist_fn else 0.0
        if phi:
            Wt = W * math.cos(phi) + N * math.sin(phi)
            Nt = N * math.cos(phi) - W * math.sin(phi)
            W, N = Wt, Nt
        rows.append((u, C, W, N))
    full = rows[:-1]
    au, aC, aW, aN = rows[-1]
    if apex_shift is not None:
        aC = aC + Vector(apex_shift)
    idx = []
    for (u, C, W, N) in full:
        w = width_fn(u)
        wk = ridge_fn(u) if ridge_fn else ridge_k
        L = C - W * (0.5 * w)
        R = C + W * (0.5 * w)
        M = C + N * (wk * w)
        ww = wind_fn(u) if wind_fn else u
        a = mb.vert(L, u, ww, rnd)
        b = mb.vert(M, u, ww, rnd)
        c = mb.vert(R, u, ww, rnd)
        idx.append((a, b, c))
    ww = wind_fn(1.0) if wind_fn else 1.0
    ai = mb.vert(aC, 1.0, ww, rnd)
    for i in range(len(full) - 1):
        a, b, c = idx[i]
        d, e, f = idx[i + 1]
        mb.tri(a, d, b, slot, group)
        mb.tri(b, d, e, slot, group)
        mb.tri(b, e, c, slot, group)
        mb.tri(c, e, f, slot, group)
    a, b, c = idx[-1]
    mb.tri(a, ai, b, slot, group)
    mb.tri(b, ai, c, slot, group)
    mb.count(group, 1)
    return rows


def blade_ctrl(root_r, root_az, bend_az, h, lean, sweep, droop, root_z=0.0):
    ra = math.radians(root_az)
    ba = math.radians(bend_az)
    eb = Vector((math.cos(ba), math.sin(ba), 0.0))
    ep = Vector((-math.sin(ba), math.cos(ba), 0.0))
    P0 = Vector((root_r * math.cos(ra), root_r * math.sin(ra), root_z))
    P1 = P0 + eb * (lean * 0.05) + ep * (sweep * 0.08) + Vector((0, 0, h * 0.52))
    P2 = P0 + eb * (lean * 0.52) + ep * (sweep * 0.45) + Vector((0, 0, h * 1.04))
    P3 = P0 + eb * lean + ep * sweep + Vector((0, 0, h - droop))
    ep = Vector((-math.sin(ba), math.cos(ba), 0.0))
    return [P0, P1, P2, P3], eb, ep


def add_blade(mb, root_r, root_az, bend_az, h, lean, sweep, droop, wmax, m,
              twist=0.0, ridge_k=0.40, u_peak=0.36, a0=0.42, taper_p=1.50, taper_q=0.92,
              twist0=0.0, wind_top=1.0, wind_p=1.5, slot=0, rnd=None, rows_u=None,
              u_last=0.88, root_z=0.0, group="blade", return_ctrl=False):
    """Grass / leaf blade: cubic Bezier spine in the bend plane + folded width profile."""
    P, eb, ep = blade_ctrl(root_r, root_az, bend_az, h, lean, sweep, droop, root_z)
    if rnd is None:
        rnd = mb.rng.uniform(0.06, 0.94)
    us = rows_u if rows_u is not None else rows_for_m(m, u_last)
    wfn = grass_width_fn(wmax, u_peak, a0, taper_p, taper_q)
    tfn = (lambda u: math.radians(twist0 + twist * u)) if (twist or twist0) else None
    wfn_wind = lambda u: min(1.0, wind_top * (u ** wind_p))
    mb.roots.append((P[0].x, P[0].y))
    add_ribbon(mb, P, us, wfn, -ep, twist_fn=tfn, ridge_k=ridge_k, wind_fn=wfn_wind,
               rnd=rnd, slot=slot, group=group)
    if return_ctrl:
        return P, ep, rnd


def _ring_frame(T, wref):
    T = T.normalized()
    W = Vector(wref) - T * Vector(wref).dot(T)
    if W.length < 1e-7:
        W = Vector((1, 0, 0)) - T * T.x
    W.normalize()
    B = T.cross(W)          # wref = +X, T=+Z -> B=+Y ; ring ref W->B is CCW seen from +T
    return W, B


def add_tube(mb, P, ring_us, radius_fn, sides, wind_fn, rnd, slot, group="stalk",
             is_root=True, wref=(1.0, 0.0, 0.0), cap_top=True, roll=0.0):
    """Open-bottom tube (triangular flower/reed stalk). Tris = sides*2*(rings-1)+(sides-2)."""
    P = [Vector(p) for p in P]
    rings = []
    for u in ring_us:
        C = _bez(P, u)
        T = _dbez(P, u).normalized()
        W, B = _ring_frame(T, wref)
        r = radius_fn(u)
        ids = []
        for k in range(sides):
            th = roll + 2.0 * math.pi * k / sides
            v = C + (W * math.cos(th) + B * math.sin(th)) * r
            ids.append(mb.vert(v, u, wind_fn(u), rnd))
        rings.append(ids)
    for i in range(len(rings) - 1):
        A, Bn = rings[i], rings[i + 1]
        for k in range(sides):
            k2 = (k + 1) % sides
            mb.tri(A[k], A[k2], Bn[k2], slot, group)
            mb.tri(A[k], Bn[k2], Bn[k], slot, group)
    if cap_top:
        A = rings[-1]
        for k in range(1, sides - 1):
            mb.tri(A[0], A[k], A[k + 1], slot, group)
    mb.count(group, 1)
    if is_root:
        mb.roots.append((P[0].x, P[0].y))
    return rings


def add_spindle(mb, P, t_rings, radii, sides, wind_fn, rnd, slot, group="spike",
                wref=(1.0, 0.0, 0.0), t_bottom=-0.06, t_top=1.07, roll=0.0):
    """Closed(ish) slender capsule: len(radii) full rings + two apexes.

    Tris = (n-1)*sides*2 + 2*sides.  Used for cattail spikes / drooping reed seed heads.
    """
    P = [Vector(p) for p in P]
    rings = []
    for t, r in zip(t_rings, radii):
        C = _bez(P, t)
        T = _dbez(P, t).normalized()
        W, B = _ring_frame(T, wref)
        ids = []
        for k in range(sides):
            th = roll + 2.0 * math.pi * k / sides
            v = C + (W * math.cos(th) + B * math.sin(th)) * r
            ids.append(mb.vert(v, min(1.0, max(0.0, t)), wind_fn(t), rnd))
        rings.append(ids)
    bot = mb.vert(_bez(P, t_bottom), 0.0, wind_fn(0.0), rnd)
    top = mb.vert(_bez(P, t_top), 1.0, wind_fn(1.0), rnd)
    for i in range(len(rings) - 1):
        A, Bn = rings[i], rings[i + 1]
        for k in range(sides):
            k2 = (k + 1) % sides
            mb.tri(A[k], A[k2], Bn[k2], slot, group)
            mb.tri(A[k], Bn[k2], Bn[k], slot, group)
    A = rings[0]
    for k in range(sides):
        k2 = (k + 1) % sides
        mb.tri(A[k], bot, A[k2], slot, group)
    A = rings[-1]
    for k in range(sides):
        k2 = (k + 1) % sides
        mb.tri(A[k], A[k2], top, slot, group)
    mb.count(group, 1)


def add_grain(mb, base, direction, length, wmax, rnd, slot, wind_base, sag=Vector((0, 0, 0)),
              group="grain", u_list=(0.0, 0.46), c=0.10, q=0.90, wind_pow=1.3):
    """Small teardrop spikelet / seed attached to a stalk (6 tris with 2 full rows)."""
    base = Vector(base)
    d = Vector(direction).normalized()
    ep = Vector((-d.y, d.x, 0.0))
    if ep.length < 1e-5:
        ep = Vector((1.0, 0.0, 0.0))
    ep.normalize()
    P0 = base
    P1 = base + d * (length * 0.34)
    P2 = base + d * (length * 0.70) + sag * 0.55
    P3 = base + d * length + sag
    wfn = petal_width_fn(wmax, c=c, q=q)
    wf = lambda u: wind_base + (1.0 - wind_base) * (u ** wind_pow)
    add_ribbon(mb, [P0, P1, P2, P3], u_list, wfn, ep, twist_fn=None, ridge_k=0.24,
               wind_fn=wf, rnd=rnd, slot=slot, group=group)
    return P3


def add_awn(mb, base, direction, length, wmax, rnd, slot, wind_base, sag=Vector((0, 0, 0)),
            group="awn", u_list=(0.0, 0.40), wind_pow=1.2):
    """Hair-thin tapering sliver (bristle awn). 6 tris."""
    base = Vector(base)
    d = Vector(direction).normalized()
    ep = Vector((-d.y, d.x, 0.0))
    if ep.length < 1e-5:
        ep = Vector((1.0, 0.0, 0.0))
    ep.normalize()
    P0 = base
    P1 = base + d * (length * 0.36) + sag * 0.15
    P2 = base + d * (length * 0.70) + sag * 0.55
    P3 = base + d * length + sag
    wfn = lambda u: wmax * max(0.02, (1.0 - u) ** 0.75) * (0.55 + 0.45 * math.sin(math.pi * min(1.0, u * 2.2)) if u < 0.4545 else 1.0)
    wf = lambda u: wind_base + (1.0 - wind_base) * (u ** wind_pow)
    add_ribbon(mb, [P0, P1, P2, P3], u_list, wfn, ep, twist_fn=None, ridge_k=0.12,
               wind_fn=wf, rnd=rnd, slot=slot, group=group)
    return P3


# ===========================================================================
# 2. Recipes - batch 1: short / lush / dry grass
# ===========================================================================

def grass_blade(mb, t, **kw):
    """Table row helper: (root_r, root_az, bend_az, h, lean, sweep, droop, wmax, m, twist, ridge_k[, u_peak[, wind_p]])"""
    root_r, root_az, bend_az, h, lean, sweep, droop, wmax, m, twist, ridge_k = t[:11]
    extra = dict(kw)
    if len(t) > 11:
        extra["u_peak"] = t[11]
    if len(t) > 12:
        extra["wind_p"] = t[12]
    rnd = mb.rng.uniform(0.06, 0.94)
    return add_blade(mb, root_r, root_az, bend_az, h, lean, sweep, droop, wmax, m,
                     twist=twist, ridge_k=ridge_k, rnd=rnd, **extra)


def rec_short_A(mb):
    mb.rng = random.Random(1201)
    rows = [
        (.004, 15, 35, .212, .018, .004, .004, .0220, 5, -28, .46, .40),
        (.005, 140, 150, .196, .034, -.006, .012, .0210, 5, 38, .44, .39),
        (.008, 260, 270, .176, .055, .004, .022, .0200, 4, 20, .42, .38),
        (.009, 90, 80, .166, .070, -.006, .040, .0190, 4, -42, .42, .38),
        (.010, 0, -15, .142, .086, .005, .042, .0190, 4, 52, .40, .36),
        (.011, 200, 215, .132, .080, .008, .036, .0180, 4, -30, .40, .38),
        (.007, 320, 320, .152, .060, -.004, .030, .0180, 4, 44, .41, .38),
        (.012, 55, 60, .118, .092, -.008, .044, .0200, 4, -18, .42, .37),
    ]
    for t in rows:
        grass_blade(mb, t, wind_p=1.50)


def rec_short_B(mb):
    mb.rng = random.Random(1202)
    rows = [
        (.003, 20, 40, .170, .012, .004, .008, .0240, 5, 55, .50, .40, 1.46),
        (.006, 100, 120, .158, .058, .006, .028, .0270, 5, -48, .50, .44, 1.44),
        (.008, 170, 185, .162, .070, -.008, .034, .0280, 5, 36, .50, .42, 1.48),
        (.007, 235, 250, .150, .074, .006, .040, .0260, 4, -62, .48, .42, 1.42),
        (.009, 300, 310, .152, .068, -.004, .032, .0290, 4, 54, .50, .44, 1.46),
        (.006, 350, 5, .144, .082, .008, .046, .0270, 4, -38, .49, .43, 1.45),
        (.010, 55, 65, .136, .094, -.006, .042, .0280, 4, 66, .48, .42, 1.50),
    ]
    for t in rows:
        grass_blade(mb, t)


def rec_short_C(mb):
    mb.rng = random.Random(1203)
    rows = [
        (.004, 210, 200, .235, .028, -.006, .020, .0180, 6, -34, .44, .38, 1.48),
        (.005, 5, 20, .238, .100, .028, .080, .0190, 6, 46, .46, .40, 1.44),
        (.007, 75, 55, .218, .118, -.022, .085, .0180, 5, -50, .45, .40, 1.46),
        (.008, 135, 150, .200, .072, .014, .050, .0170, 5, 38, .43, .38, 1.52),
        (.006, 300, 315, .190, .095, -.028, .060, .0170, 5, 56, .44, .40, 1.45),
        (.010, 30, 45, .170, .130, .020, .075, .0180, 4, -40, .44, .40, 1.46),
        (.009, 250, 235, .155, .085, .016, .050, .0160, 4, -32, .42, .37, 1.50),
        (.011, 180, 170, .128, .105, -.030, .058, .0170, 4, 44, .43, .39, 1.44),
        (.010, 330, 350, .110, .112, -.014, .052, .0160, 4, -28, .42, .38, 1.48),
    ]
    for t in rows:
        grass_blade(mb, t)


def rec_lush_A(mb):
    mb.rng = random.Random(1211)
    rows = [
        (.004, 30, 35, .318, .020, .004, .010, .0300, 6, -22, .52, .38, 1.48),
        (.005, 120, 130, .306, .026, -.005, .016, .0290, 6, 30, .50, .38, 1.50),
        (.004, 230, 225, .324, .018, .006, .006, .0310, 6, 24, .52, .39, 1.46),
        (.006, 305, 310, .300, .038, .004, .020, .0280, 5, -36, .48, .38, 1.50),
        (.006, 175, 170, .290, .046, -.006, .028, .0300, 5, 42, .50, .37, 1.46),
        (.009, 80, 70, .286, .082, .006, .042, .0320, 5, 28, .50, .40, 1.48),
        (.008, 350, 345, .272, .092, -.008, .050, .0310, 5, -34, .49, .40, 1.50),
        (.010, 205, 215, .262, .100, .008, .060, .0320, 5, 46, .50, .40, 1.46),
        (.010, 265, 260, .252, .112, -.006, .070, .0300, 5, -24, .48, .40, 1.48),
        (.007, 45, 50, .276, .070, .008, .038, .0290, 5, 36, .48, .39, 1.47),
        (.012, 150, 140, .228, .140, .010, .085, .0310, 5, -40, .48, .42, 1.50),
        (.011, 315, 305, .220, .148, -.010, .092, .0300, 5, 32, .47, .42, 1.46),
        (.012, 15, 10, .205, .152, .008, .096, .0290, 4, -28, .46, .42, 1.48),
        (.013, 235, 240, .198, .158, -.008, .100, .0300, 4, 38, .46, .42, 1.50),
    ]
    for t in rows:
        grass_blade(mb, t)


def rec_lush_B(mb):
    mb.rng = random.Random(1212)
    rows = [
        (.004, 15, 25, .400, .022, .005, .012, .0330, 6, -24, .54, .38, 1.50),
        (.005, 75, 80, .386, .030, -.006, .024, .0320, 6, 32, .52, .38, 1.48),
        (.004, 140, 150, .406, .018, .004, .010, .0310, 6, 20, .54, .39, 1.47),
        (.005, 200, 195, .392, .034, -.004, .022, .0330, 6, -30, .53, .38, 1.50),
        (.006, 265, 270, .372, .048, .006, .036, .0320, 5, 40, .52, .38, 1.46),
        (.005, 330, 335, .360, .060, -.006, .044, .0330, 5, -36, .52, .39, 1.48),
        (.009, 40, 45, .350, .086, .010, .058, .0360, 5, 30, .53, .40, 1.50),
        (.010, 110, 105, .340, .094, -.008, .066, .0350, 5, -34, .52, .40, 1.46),
        (.010, 170, 175, .334, .098, .008, .072, .0360, 6, 26, .54, .40, 1.48),
        (.011, 230, 225, .322, .112, -.010, .084, .0340, 5, -44, .52, .41, 1.50),
        (.010, 300, 295, .314, .120, .008, .090, .0350, 5, 38, .52, .41, 1.47),
        (.009, 350, 5, .330, .080, -.006, .050, .0340, 5, -28, .51, .39, 1.48),
        (.013, 60, 70, .262, .165, .010, .105, .0360, 5, -38, .52, .42, 1.50),
        (.013, 135, 140, .250, .172, -.008, .112, .0350, 5, 34, .51, .42, 1.46),
        (.014, 215, 220, .240, .178, .010, .118, .0340, 4, -32, .50, .42, 1.48),
        (.014, 320, 315, .236, .174, -.010, .112, .0350, 4, 44, .50, .42, 1.47),
    ]
    for t in rows:
        grass_blade(mb, t)


def _dry_stalk_with_grain(mb, rng, root_r, root_az, bend_az, h, lean, sweep, droop, wmax,
                          m, twist, ridge_k, u_peak, a0, tp, tq, wind_p, grain_specs, awn_spec):
    """Slender seeded stalk + teardrop spikelets + one hair awn. Returns nothing."""
    P, eb, ep = blade_ctrl(root_r, root_az, bend_az, h, lean, sweep, droop)
    rnd_stalk = rng.uniform(0.06, 0.94)
    mb.roots.append((P[0].x, P[0].y))
    us = rows_for_m(m, 0.88)
    wfn = grass_width_fn(wmax, u_peak, a0, tp, tq)
    add_ribbon(mb, P, us, wfn, -ep, twist_fn=(lambda u: math.radians(twist * u)) if twist else None,
               ridge_k=ridge_k, wind_fn=lambda u: min(1.0, u ** wind_p), rnd=rnd_stalk,
               slot=0, group="seed_stalk")
    tips = []
    for (u_att, side, spread_deg, length, gw, up_bias) in grain_specs:
        T = _dbez(P, u_att).normalized()
        base = _bez(P, u_att)
        th = math.radians(spread_deg)
        d_g = (T * math.cos(th) + (ep * side) * math.sin(th)).normalized()
        d_g.z += up_bias
        d_g.normalize()
        w_att = min(1.0, u_att ** wind_p)
        tip = add_grain(mb, base, d_g, length, gw, rng.uniform(0.06, 0.94), slot=0,
                        wind_base=w_att, sag=Vector((0, 0, -length * 0.10)))
        tips.append((tip, d_g, min(1.0, u_att ** wind_p)))
    if awn_spec:
        tip, d_g, w_att = tips[awn_spec.get("which", 0)]
        side = awn_spec.get("side", 1.0)
        d_a = (d_g * 0.75 + ep * side * 0.55 + Vector((0, 0, 0.20))).normalized()
        add_awn(mb, tip, d_a, awn_spec["len"], awn_spec["wmax"], rng.uniform(0.06, 0.94), slot=0,
                wind_base=w_att, sag=Vector((0, 0, -awn_spec["len"] * awn_spec.get("sag", 0.35))))
    return P, eb, ep, rnd_stalk


def rec_dry_A(mb):
    mb.rng = random.Random(1301)
    rng = mb.rng
    kw = dict(a0=0.55, taper_p=1.32, taper_q=1.02, wind_p=1.48)
    rows = [
        (.004, 40, 50, .270, .045, .010, .035, .0135, 4, 34, .40, .32),
        (.005, 160, 150, .262, .060, -.012, .050, .0130, 4, -52, .38, .34),
        (.006, 280, 290, .248, .082, .014, .068, .0125, 4, 68, .38, .32),
        (.007, 100, 95, .236, .090, -.010, .075, .0120, 4, -78, .36, .34),
        (.006, 215, 225, .226, .074, .010, .062, .0115, 3, 46, .36, .33),
        (.008, 345, 335, .214, .100, -.012, .080, .0125, 3, -64, .36, .34),
        (.007, 20, 15, .200, .062, .008, .050, .0115, 3, 96, .36, .32),
        (.009, 250, 250, .190, .108, .012, .082, .0110, 3, -58, .35, .34),
        (.008, 125, 130, .172, .086, -.008, .062, .0120, 4, 42, .36, .35),
        (.009, 300, 310, .156, .104, .010, .066, .0110, 4, -36, .35, .33),
        (.010, 180, 185, .140, .096, -.012, .058, .0110, 4, -44, .34, .33),
        (.010, 60, 70, .122, .106, .010, .058, .0105, 4, 54, .34, .34),
    ]
    for t in rows:
        grass_blade(mb, t, **kw)
    # seeded stalks (slender folded wiry stems) + oat-like spikelets + wispy awns
    _dry_stalk_with_grain(mb, rng, .005, 65, 75, .286, .035, .006, .028, .0038, 5, 12, .30, .30, .75, 1.30, 1.0, 1.48,
                          [(.865, 1.0, 30, .022, .0064, .18), (.950, -1.0, 24, .019, .0058, .22)],
                          dict(which=1, side=1.0, len=.050, wmax=.0022, sag=.38))
    _dry_stalk_with_grain(mb, rng, .006, 230, 250, .262, .052, -.007, .046, .0036, 5, -10, .30, .30, .75, 1.30, 1.0, 1.48,
                          [(.875, -1.0, 28, .020, .0060, .16), (.952, 1.0, 22, .018, .0056, .20)],
                          dict(which=1, side=-1.0, len=.042, wmax=.0020, sag=.42))


def rec_dry_B(mb):
    mb.rng = random.Random(1302)
    rng = mb.rng
    kw = dict(a0=0.52, taper_p=1.38, taper_q=0.98, wind_p=1.46)
    rows = [
        # 12 leafy blades (9 x m4, 3 x m3) taller, swept, tousled
        (.004, 20, 30, .345, .060, .012, .050, .0150, 4, 42, .42, .33),
        (.005, 80, 70, .330, .090, -.014, .075, .0145, 4, -58, .40, .34),
        (.005, 145, 155, .320, .050, .010, .040, .0140, 4, 66, .40, .32),
        (.006, 200, 190, .310, .080, -.010, .070, .0150, 4, -74, .40, .34),
        (.006, 260, 265, .328, .070, .014, .060, .0140, 4, 86, .40, .33),
        (.007, 320, 325, .300, .105, -.012, .082, .0135, 4, -46, .38, .33),
        (.007, 100, 110, .286, .118, .012, .088, .0135, 4, 52, .38, .34),
        (.008, 30, 40, .270, .130, -.016, .096, .0140, 4, -88, .38, .34),
        (.008, 180, 170, .250, .100, .010, .072, .0130, 4, 62, .37, .33),
        (.009, 230, 235, .238, .106, -.010, .078, .0125, 3, -48, .36, .34),
        (.009, 300, 305, .214, .120, .012, .084, .0125, 3, 74, .36, .34),
        (.010, 65, 60, .190, .112, -.010, .076, .0120, 3, -40, .35, .34),
    ]
    for t in rows:
        grass_blade(mb, t, **kw)
    # three seeded stalks: one tall wind-swept arching hero, two counter-leaning companions
    _dry_stalk_with_grain(mb, rng, .004, 45, 55, .372, .068, .020, .075, .0042, 5, 16, .30, .30, .74, 1.34, 1.0, 1.48,
                          [(.855, 1.0, 28, .026, .0070, .20), (.946, -1.0, 24, .022, .0063, .24)],
                          dict(which=1, side=1.0, len=.060, wmax=.0024, sag=.42))
    _dry_stalk_with_grain(mb, rng, .006, 195, 205, .345, .062, -.015, .070, .0040, 5, -14, .30, .30, .74, 1.34, 1.0, 1.48,
                          [(.862, -1.0, 28, .023, .0066, .18), (.948, 1.0, 22, .020, .0060, .22)],
                          dict(which=1, side=-1.0, len=.052, wmax=.0022, sag=.40))
    _dry_stalk_with_grain(mb, rng, .007, 300, 290, .300, .088, .012, .086, .0036, 4, 12, .30, .30, .74, 1.30, 1.0, 1.46,
                          [(.870, 1.0, 26, .021, .0062, .18), (.950, -1.0, 22, .018, .0056, .22)],
                          dict(which=1, side=1.0, len=.044, wmax=.0020, sag=.46))


# ===========================================================================
# 2b. Recipes - batch 2: wildflowers (3) and reeds / cattails (2)
# ===========================================================================

FLOWER_W_TOP = 0.90      # flower stems/leaves top wind weight; petals flex 0.90 -> 1.0
REED_W_TOP = 0.93        # reed stalk top weight; brown spike flexes 0.93 -> 1.0


def stem_ctrl(root_xy, top_xyz, bend_xy=(0.0, 0.0)):
    P0 = Vector((root_xy[0], root_xy[1], 0.0))
    P3 = Vector(top_xyz)
    d = P3 - P0
    b = Vector((bend_xy[0], bend_xy[1], 0.0))
    P1 = P0 + d * 0.34 + b * 0.55
    P2 = P0 + d * 0.70 + b * 1.00
    return [P0, P1, P2, P3]


def add_stem(mb, rng, root_xy, top_xyz, bend_xy, ring_us, r_base, r_top, p_stem, wind_top,
             slot, group="stem", sides=3, wref=(1.0, 0.0, 0.0), angle=0.0):
    P = stem_ctrl(root_xy, top_xyz, bend_xy)
    # gentle azimuthal bow so 3-sided stalks read as round-ish without a perfectly straight prism
    rf = lambda u: r_top + (r_base - r_top) * ((1.0 - u) ** 1.15)
    rnd = rng.uniform(0.06, 0.94)
    add_tube(mb, P, ring_us, rf, sides, lambda u: min(1.0, wind_top * (u ** p_stem)), rnd, slot,
             group=group, is_root=True, wref=wref, cap_top=True, roll=angle)
    return P, rnd


def add_blossom(mb, rng, center, tilt_out, tilt, petal_len, petal_wmax, n_petals, rows_u,
                c, q, cup, ridge_k, r_inner, rot_deg, heart_r, heart_h, stem_rnd, w_attach=FLOWER_W_TOP,
                tip_shift=0.0, wind_pow=1.4, slot_petal=0, slot_heart=1):
    """One open blossom: n folded rounded petals radiating around a faceted opaque dome heart."""
    nf = (Vector((0.0, 0.0, 1.0)) + Vector((tilt_out[0], tilt_out[1], 0.0)) * tilt).normalized()
    U = Vector((1.0, 0.0, 0.0))
    U = (U - nf * U.dot(nf)).normalized()
    V = nf.cross(U)
    C = Vector(center)
    wf = lambda u: w_attach + (1.0 - w_attach) * (u ** wind_pow)
    for k in range(n_petals):
        ang = math.radians(rot_deg + 360.0 * k / n_petals + rng.uniform(-3.5, 3.5))
        d = math.cos(ang) * U + math.sin(ang) * V
        lj = petal_len * rng.uniform(0.93, 1.06)
        wj = petal_wmax * rng.uniform(0.95, 1.05)
        h0 = 0.0009
        P0 = C + d * r_inner + nf * h0
        P1 = C + d * (r_inner + lj * 0.32) + nf * (h0 + cup * 0.0045)
        P2 = C + d * (r_inner + lj * 0.66) + nf * (h0 + cup * 0.0095)
        P3 = C + d * (r_inner + lj) + nf * (h0 + cup * 0.0075 + tip_shift)
        wref = nf.cross(d)
        wfn = petal_width_fn(wj, c=c, q=q)
        tw = math.radians(rng.uniform(-9.0, 9.0))
        add_ribbon(mb, [P0, P1, P2, P3], rows_u, wfn, wref,
                   twist_fn=(lambda u, tw=tw: tw * u) if abs(tw) > 1e-6 else None,
                   ridge_k=ridge_k, wind_fn=wf, rnd=rng.uniform(0.06, 0.94),
                   slot=slot_petal, group="petal")
    # faceted dome heart (hexagonal low-poly pollen disc), opaque, warmer/darker slot
    n = 6
    ang0 = math.radians(rot_deg + 30.0 + rng.uniform(-5.0, 5.0))
    rim = []
    for k in range(n):
        a = ang0 + 2.0 * math.pi * k / n
        pos = C + nf * 0.0007 + (math.cos(a) * U + math.sin(a) * V) * heart_r
        rim.append(mb.vert(pos, 1.0, w_attach, stem_rnd))
    apex = mb.vert(C + nf * (0.0007 + heart_h), 1.0, w_attach, stem_rnd)
    for k in range(n):
        mb.tri(rim[k], rim[(k + 1) % n], apex, slot_heart, "heart")
    mb.count("heart", 1)


def rec_flower_white_A(mb):
    mb.rng = random.Random(1401)
    rng = mb.rng
    # main stem (5 rings = 25 tris)
    P1, rnd1 = add_stem(mb, rng, (-0.010, 0.004), (-0.004, 0.010, 0.238), (0.007, -0.002),
                        [0.0, 0.27, 0.52, 0.77, 1.0], 0.00235, 0.00132, 1.58, FLOWER_W_TOP, 2)
    # taller side stem (4 rings = 19 tris)
    P2, rnd2 = add_stem(mb, rng, (0.013, -0.008), (0.039, -0.012, 0.176), (-0.004, 0.006),
                        [0.0, 0.36, 0.70, 1.0], 0.00198, 0.00115, 1.56, FLOWER_W_TOP, 2)
    add_blossom(mb, rng, (-0.004, 0.010, 0.238), (-0.22, -0.9755), 0.32,
                petal_len=0.0360, petal_wmax=0.0225, n_petals=5, rows_u=[0.0, 0.38, 0.745],
                c=0.075, q=0.66, cup=0.80, ridge_k=0.22, r_inner=0.0018, rot_deg=18.0,
                heart_r=0.0080, heart_h=0.0048, stem_rnd=rnd1)
    add_blossom(mb, rng, (0.039, -0.012, 0.176), (0.40, -0.9165), 0.56,
                petal_len=0.0310, petal_wmax=0.0200, n_petals=5, rows_u=[0.0, 0.38, 0.745],
                c=0.075, q=0.66, cup=0.72, ridge_k=0.22, r_inner=0.0016, rot_deg=47.0,
                heart_r=0.0066, heart_h=0.0040, stem_rnd=rnd2)
    base = dict(m=3, ridge_k=0.38, u_peak=0.36, a0=0.42, taper_p=1.40, taper_q=0.95,
                wind_top=FLOWER_W_TOP, wind_p=1.55, slot=2, group="leaf")
    add_blade(mb, 0.004, 0.0, 200.0, 0.082, 0.060, 0.006, 0.024, 0.0125, twist=28.0, rnd=rng.uniform(0.06, 0.94), **base)
    add_blade(mb, 0.008, 0.0, 318.0, 0.074, 0.056, -0.006, 0.020, 0.0115, twist=-26.0, rnd=rng.uniform(0.06, 0.94), **base)


def rec_flower_pink_A(mb):
    mb.rng = random.Random(1402)
    rng = mb.rng
    P1, rnd1 = add_stem(mb, rng, (-0.009, 0.003), (0.006, 0.006, 0.238), (-0.009, 0.005),
                        [0.0, 0.24, 0.48, 0.73, 1.0], 0.00250, 0.00145, 1.56, FLOWER_W_TOP, 2)
    P2, rnd2 = add_stem(mb, rng, (0.012, -0.010), (0.052, -0.010, 0.162), (0.002, 0.007),
                        [0.0, 0.50, 1.0], 0.00200, 0.00115, 1.55, FLOWER_W_TOP, 2)
    add_blossom(mb, rng, (0.006, 0.006, 0.238), (0.18, -0.9837), 0.34,
                petal_len=0.0320, petal_wmax=0.0290, n_petals=5, rows_u=[0.0, 0.38, 0.745],
                c=0.075, q=0.62, cup=1.15, ridge_k=0.16, r_inner=0.0015, rot_deg=10.0,
                heart_r=0.0074, heart_h=0.0046, stem_rnd=rnd1)
    add_blossom(mb, rng, (0.052, -0.010, 0.162), (0.50, -0.866), 0.56,
                petal_len=0.0280, petal_wmax=0.0260, n_petals=5, rows_u=[0.0, 0.38, 0.745],
                c=0.075, q=0.62, cup=1.08, ridge_k=0.16, r_inner=0.0014, rot_deg=38.0,
                heart_r=0.0064, heart_h=0.0040, stem_rnd=rnd2)
    base = dict(m=3, ridge_k=0.38, u_peak=0.36, a0=0.42, taper_p=1.42, taper_q=0.95,
                wind_top=FLOWER_W_TOP, wind_p=1.55, slot=2, group="leaf")
    add_blade(mb, 0.004, 0.0, 160.0, 0.075, 0.062, 0.006, 0.025, 0.0135, twist=30.0, rnd=rng.uniform(0.06, 0.94), **base)
    add_blade(mb, 0.007, 0.0, 290.0, 0.068, 0.058, -0.006, 0.022, 0.0125, twist=-28.0, rnd=rng.uniform(0.06, 0.94), **base)
    add_blade(mb, 0.004, 0.0, 225.0, 0.058, 0.050, 0.008, 0.020, 0.0115, twist=24.0, rnd=rng.uniform(0.06, 0.94), **base)


def rec_flower_yellow_A(mb):
    mb.rng = random.Random(1403)
    rng = mb.rng
    P1, rnd1 = add_stem(mb, rng, (-0.008, -0.004), (0.000, 0.000, 0.171), (0.006, 0.002),
                        [0.0, 0.34, 0.68, 1.0], 0.00195, 0.00112, 1.52, FLOWER_W_TOP, 2)
    P2, rnd2 = add_stem(mb, rng, (0.012, 0.006), (0.044, 0.014, 0.125), (-0.002, 0.005),
                        [0.0, 0.50, 1.0], 0.00172, 0.00098, 1.55, FLOWER_W_TOP, 2)
    P3, rnd3 = add_stem(mb, rng, (-0.014, 0.010), (-0.034, 0.026, 0.112), (0.003, -0.005),
                        [0.0, 0.50, 1.0], 0.00160, 0.00094, 1.55, FLOWER_W_TOP, 2)
    rows = [0.0, 0.46]
    add_blossom(mb, rng, (0.000, 0.000, 0.171), (-0.12, -0.9928), 0.26,
                petal_len=0.0240, petal_wmax=0.0215, n_petals=5, rows_u=rows, c=0.06, q=0.68, cup=0.92,
                ridge_k=0.18, r_inner=0.0012, rot_deg=25.0, heart_r=0.0056, heart_h=0.0036, stem_rnd=rnd1)
    add_blossom(mb, rng, (0.044, 0.014, 0.125), (0.48, -0.877), 0.52,
                petal_len=0.0210, petal_wmax=0.0190, n_petals=5, rows_u=rows, c=0.06, q=0.68, cup=0.88,
                ridge_k=0.18, r_inner=0.0011, rot_deg=10.0, heart_r=0.0047, heart_h=0.0031, stem_rnd=rnd2)
    add_blossom(mb, rng, (-0.034, 0.026, 0.112), (-0.46, -0.888), 0.52,
                petal_len=0.0200, petal_wmax=0.0180, n_petals=5, rows_u=rows, c=0.06, q=0.68, cup=0.86,
                ridge_k=0.18, r_inner=0.0011, rot_deg=30.0, heart_r=0.0045, heart_h=0.0030, stem_rnd=rnd3)
    base = dict(m=3, ridge_k=0.37, u_peak=0.36, a0=0.42, taper_p=1.40, taper_q=0.95,
                wind_top=FLOWER_W_TOP, wind_p=1.55, slot=2, group="leaf")
    add_blade(mb, 0.004, 0.0, 130.0, 0.065, 0.055, 0.005, 0.022, 0.0120, twist=26.0, rnd=rng.uniform(0.06, 0.94), **base)
    add_blade(mb, 0.008, 0.0, 315.0, 0.058, 0.052, -0.004, 0.018, 0.0115, twist=-24.0, rnd=rng.uniform(0.06, 0.94), **base)


def _smoothstep(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3.0 - 2.0 * u)


def rec_reed_A(mb):
    """Cattail (Typha-like): one upright 3-sided stalk with a single fat chestnut spike + 6 sword leaves."""
    mb.rng = random.Random(1501)
    rng = mb.rng
    # --- tall sword leaves (slot 0 Reed_Foliage) ---
    lkw = dict(a0=0.55, taper_p=1.32, taper_q=1.0, slot=0, group="leaf")
    rows = [
        (.008, 40, 50, .700, .052, .012, .065, .0125, 5, 26, .34, .30, 1.42),
        (.009, 150, 140, .640, .080, -.012, .085, .0120, 5, -34, .34, .31, 1.40),
        (.010, 250, 265, .605, .100, .014, .110, .0115, 5, 42, .33, .30, 1.42),
        (.011, 320, 310, .540, .120, -.014, .120, .0110, 4, -36, .32, .31, 1.44),
        (.012, 90, 100, .470, .130, .012, .120, .0105, 4, 38, .32, .31, 1.42),
        (.013, 200, 195, .420, .118, -.012, .105, .0100, 4, -30, .32, .31, 1.44),
    ]
    for t in rows:
        grass_blade(mb, t, **lkw)
    # --- tall stalk (slot 0), top wind weight 0.93 ---
    P, eb, ep = blade_ctrl(.005, 0, 15, .675, .028, .006, .012)
    rnd_stalk = rng.uniform(0.06, 0.94)
    mb.roots.append((P[0].x, P[0].y))
    rf = lambda u: .0026 + (.0042 - .0026) * ((1.0 - u) ** 1.15)
    add_tube(mb, P, [0.0, 0.25, 0.50, 0.75, 1.0], rf, 3,
             lambda u: REED_W_TOP * (u ** 1.44), rnd_stalk, 0, group="stalk", is_root=False)
    # --- chestnut sausage spike (slot 1 Reed_Spike): 8 sides x 4 rings + 2 apex fans = 64 tris ---
    top = _bez(P, 1.0)
    H0 = top + Vector((0, 0, -0.010))
    HP = [H0, H0 + eb * .006 + Vector((0, 0, .035)), H0 + eb * .016 + Vector((0, 0, .070)),
          H0 + eb * .020 + Vector((0, 0, .105))]
    spwf = lambda t: REED_W_TOP + (1.0 - REED_W_TOP) * _smoothstep(t)
    r = 0.0140
    add_spindle(mb, HP, [0.06, 0.27, 0.55, 0.82], [r * .58, r * .97, r * 1.02, r * .90], 8,
                spwf, rng.uniform(0.06, 0.94), 1, group="spike", wref=(1.0, 0.0, 0.0),
                t_bottom=-0.06, t_top=1.09, roll=0.15)


def _reed_plume(mb, rng, stalk_P, dir_xy, scale, slot=1):
    """Slender drooping brown seed plume (6 sides x 4 rings = 48 tris) + 2 bristle awns."""
    top = _bez(stalk_P, 1.0)
    H0 = top + Vector((0, 0, -0.006))
    d = Vector((dir_xy[0], dir_xy[1], 0.0)).normalized()
    HP = [H0, H0 + d * (.045 * scale) + Vector((0, 0, .040 * scale)),
          H0 + d * (.095 * scale) + Vector((0, 0, .050 * scale)),
          H0 + d * (.155 * scale) + Vector((0, 0, -.018 * scale))]
    spwf = lambda t: REED_W_TOP + (1.0 - REED_W_TOP) * _smoothstep(t)
    r = 0.0108 * scale
    add_spindle(mb, HP, [0.06, 0.26, 0.55, 0.84], [r * .46, r * .91, r * .98, r * .72], 6,
                spwf, rng.uniform(0.06, 0.94), slot, group="spike", wref=(1.0, 0.0, 0.0),
                t_bottom=-0.04, t_top=1.07, roll=rng.uniform(0.0, 0.6))
    # two hair-thin awns near the plume tip
    ep = Vector((-d.y, d.x, 0.0))
    for (t, side, length, wmax, sagz) in [(0.86, 1.0, 0.060 * scale, 0.0024, -0.022),
                                          (0.92, -1.0, 0.050 * scale, 0.0021, -0.020)]:
        T = _dbez(HP, t).normalized()
        base = _bez(HP, t) + ep * side * (0.0015 * scale)
        d_a = (T * 0.80 + ep * side * 0.34 + Vector((0, 0, 0.30))).normalized()
        add_awn(mb, base, d_a, length, wmax, rng.uniform(0.06, 0.94), slot=slot,
                wind_base=REED_W_TOP + (1.0 - REED_W_TOP) * _smoothstep(t),
                sag=Vector((0, 0, sagz)), group="awn")


def rec_reed_B(mb):
    """Feather-reed: two slender stalks each ending in a drooping brown plume + awns; 5 arching leaves."""
    mb.rng = random.Random(1502)
    rng = mb.rng
    lkw = dict(a0=0.55, taper_p=1.32, taper_q=1.0, slot=0, group="leaf")
    rows = [
        (.008, 30, 40, .760, .060, .010, .070, .0125, 5, 28, .34, .30, 1.42),
        (.009, 160, 150, .700, .085, -.012, .090, .0120, 5, -36, .34, .31, 1.40),
        (.010, 270, 260, .650, .100, .014, .105, .0115, 5, 40, .33, .30, 1.42),
        (.011, 100, 110, .560, .120, -.014, .115, .0110, 4, -34, .32, .31, 1.44),
        (.012, 335, 325, .500, .128, .012, .120, .0105, 4, 36, .32, .31, 1.42),
    ]
    for t in rows:
        grass_blade(mb, t, **lkw)
    # main stalk (6 rings = 31 tris)
    P1, eb1, ep1 = blade_ctrl(.005, 80, 70, .742, .042, .008, .034)
    rnd1 = rng.uniform(0.06, 0.94)
    mb.roots.append((P1[0].x, P1[0].y))
    add_tube(mb, P1, [0.0, 0.20, 0.42, 0.65, 0.84, 1.0],
             lambda u: .0022 + (.0038 - .0022) * ((1.0 - u) ** 1.15), 3,
             lambda u: REED_W_TOP * (u ** 1.44), rnd1, 0, group="stalk", is_root=False)
    _reed_plume(mb, rng, P1, (eb1.x, eb1.y), 1.00, slot=1)
    # second stalk (5 rings = 25 tris)
    P2, eb2, ep2 = blade_ctrl(.006, 210, 225, .660, .058, -.010, .045)
    rnd2 = rng.uniform(0.06, 0.94)
    mb.roots.append((P2[0].x, P2[0].y))
    add_tube(mb, P2, [0.0, 0.25, 0.50, 0.75, 1.0],
             lambda u: .0020 + (.0034 - .0020) * ((1.0 - u) ** 1.15), 3,
             lambda u: REED_W_TOP * (u ** 1.44), rnd2, 0, group="stalk", is_root=False)
    _reed_plume(mb, rng, P2, (eb2.x, eb2.y), 0.88, slot=1)


RECIPES = {
    "SM_Grass_Short_A": rec_short_A, "SM_Grass_Short_B": rec_short_B, "SM_Grass_Short_C": rec_short_C,
    "SM_Grass_Lush_A": rec_lush_A, "SM_Grass_Lush_B": rec_lush_B,
    "SM_Grass_Dry_A": rec_dry_A, "SM_Grass_Dry_B": rec_dry_B,
    "SM_Flower_White_A": rec_flower_white_A, "SM_Flower_Pink_A": rec_flower_pink_A,
    "SM_Flower_Yellow_A": rec_flower_yellow_A, "SM_Reed_A": rec_reed_A, "SM_Reed_B": rec_reed_B,
}


# ===========================================================================
# 3. Materials / mesh finalisation / export
# ===========================================================================

def make_src_material(name):
    spec = S.SRC_MATERIALS[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    g = spec["gray"]
    bsdf.inputs["Base Color"].default_value = (g, g, g, 1.0)
    bsdf.inputs["Roughness"].default_value = spec["roughness"]
    bsdf.inputs["Metallic"].default_value = 0.0
    mat.use_backface_culling = False
    mat.diffuse_color = (g, g, g, 1.0)
    return mat


def finalize_asset(asset, mb):
    """Recentre XY on mean root, set ground at z=0, uniform-scale to target height, build mesh."""
    rx = sum(p[0] for p in mb.roots) / len(mb.roots)
    ry = sum(p[1] for p in mb.roots) / len(mb.roots)
    shifted = [(x - rx, y - ry, z) for (x, y, z) in mb.v]
    zmin = min(p[2] for p in shifted)
    zmax = max(p[2] for p in shifted)
    scale = asset["h_target"] / (zmax - zmin)
    verts = [(x * scale, y * scale, (z - zmin) * scale) for (x, y, z) in shifted]
    H = asset["h_target"]
    colours = []
    for i, (x, y, z) in enumerate(verts):
        R = min(1.0, max(0.0, z / H))
        colours.append((R, mb.vw[i], mb.vb[i], 1.0))

    mesh = bpy.data.meshes.new(asset["id"] + "_Mesh")
    mesh.from_pydata(verts, [], mb.tris)
    mesh.update()
    # material slots
    for mn in asset["slots"]:
        mesh.materials.append(bpy.data.materials[mn])
    mesh.polygons.foreach_set("material_index", mb.tmat)
    mesh.polygons.foreach_set("use_smooth", [False] * len(mesh.polygons))
    # UV0 per corner
    uvl = mesh.uv_layers.new(name="UV0")
    nl = len(mesh.loops)
    uv_flat = [0.0] * (2 * nl)
    col_flat = [0.0] * (4 * nl)
    loop_verts = [0] * nl
    mesh.loops.foreach_get("vertex_index", loop_verts)
    for li in range(nl):
        vi = loop_verts[li]
        uv_flat[2 * li] = mb.vu[vi]
        uv_flat[2 * li + 1] = mb.vw[vi]
        c = colours[vi]
        col_flat[4 * li:4 * li + 4] = c
    uvl.data.foreach_set("uv", uv_flat)
    ca = mesh.color_attributes.new(name="COLOR_0", type='FLOAT_COLOR', domain='CORNER')
    ca.data.foreach_set("color", col_flat)
    mesh.color_attributes.active_color = ca
    try:
        mesh.color_attributes.render_color_index = 0
    except Exception:
        pass
    mesh.color_attributes.active_color_index = 0
    mesh.update()
    mesh.validate(verbose=False)
    obj = bpy.data.objects.new(asset["id"], mesh)
    obj.matrix_world.identity()
    bpy.context.scene.collection.children["GRASS_ASSETS"].objects.link(obj)
    return obj


def mesh_stats(asset, mb, obj):
    mesh = obj.data
    xs = [v.co.x for v in mesh.vertices]
    ys = [v.co.y for v in mesh.vertices]
    zs = [v.co.z for v in mesh.vertices]
    tris = len(mesh.polygons)
    per_slot_tris = {}
    for mi, n in zip(mb.tmat, [1] * len(mb.tmat)):
        per_slot_tris[asset["slots"][mi]] = per_slot_tris.get(asset["slots"][mi], 0) + 1
    # normal sanity: fraction of faces whose normal has positive dot with outward-up ref
    outward = 0
    for p in mesh.polygons:
        c = p.center
        ref = Vector((c.x, c.y, max(0.02, c.z) * 0.25))
        if p.normal.dot(ref) > 0:
            outward += 1
    st = dict(
        id=asset["id"], species=asset["species"], cn=asset["cn"], batch=asset["batch"],
        materials=list(asset["slots"]), tris=tris, verts=len(mesh.vertices), loops=len(mesh.loops),
        edges=len(mesh.edges), per_slot_tris=per_slot_tris, groups=mb.groups,
        budget=asset["budget"], budget_ok=(asset["budget"][0] <= tris <= asset["budget"][1]),
        bbox_m=dict(min=[min(xs), min(ys), min(zs)], max=[max(xs), max(ys), max(zs)]),
        size_m=[max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)],
        height_m=max(zs) - min(zs), zmin_m=min(zs),
        root_crown_mean_xy=[sum(p[0] for p in mb.roots) / len(mb.roots), sum(p[1] for p in mb.roots) / len(mb.roots)],
        origin_xy_pre_scale=[(sum(p[0] for p in mb.roots) / len(mb.roots)), (sum(p[1] for p in mb.roots) / len(mb.roots))],
        transform_identity=all(abs(obj.matrix_world[i][j] - (1.0 if i == j else 0.0)) < 1e-9 for i in range(4) for j in range(4)),
        outward_normal_face_fraction=round(outward / float(tris), 4),
        uv_layers=[l.name for l in mesh.uv_layers],
        color_attributes=[(c.name, c.data_type, c.domain) for c in mesh.color_attributes],
    )
    return st


def export_asset(obj, asset, outdir):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    glb = os.path.join(outdir, asset["id"] + ".glb")
    fbx = os.path.join(outdir, asset["id"] + ".fbx")
    res = {}
    try:
        r = bpy.ops.export_scene.gltf(
            filepath=glb, export_format='GLB', use_selection=True, export_yup=True,
            export_apply=False, export_texcoords=True, export_normals=True, export_tangents=False,
            export_materials='EXPORT', export_vertex_color='ACTIVE', export_all_vertex_colors=False,
            export_active_vertex_color_when_no_material=True, export_animations=False,
            export_skins=False, export_cameras=False, export_lights=False, export_extras=False,
            export_attributes=False, check_existing=False)
        res["glb_op"] = sorted(r)
    except Exception as e:
        res["glb_error"] = repr(e)
    try:
        r = bpy.ops.export_scene.fbx(
            filepath=fbx, use_selection=True, object_types={'MESH'}, apply_unit_scale=True,
            apply_scale_options='FBX_SCALE_NONE', axis_forward='-Z', axis_up='Y',
            use_mesh_modifiers=False, mesh_smooth_type='OFF', colors_type='LINEAR',
            prioritize_active_color=True, use_triangles=True, bake_space_transform=False,
            use_tspace=False, add_leaf_bones=False, path_mode='AUTO', embed_textures=False,
            check_existing=False)
        res["fbx_op"] = sorted(r)
    except Exception as e:
        res["fbx_error"] = repr(e)
    return res


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = "all"
    outdir = OUT
    if "--only" in argv:
        only = argv[argv.index("--only") + 1]
    if "--out" in argv:
        outdir = argv[argv.index("--out") + 1]
    os.makedirs(outdir, exist_ok=True)
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.name = "GRASS_ATLAS"
    sc.unit_settings.system = 'METRIC'
    sc.unit_settings.scale_length = 1.0
    sc.unit_settings.length_unit = 'METERS'
    coll = bpy.data.collections.new("GRASS_ASSETS")
    sc.collection.children.link(coll)
    for mn in S.SRC_MATERIALS:
        make_src_material(mn)

    todo = [a for a in S.ASSETS if (only == "all" or str(a["batch"]) == str(only).replace("batch", ""))]
    stats = []
    for asset in todo:
        fn = RECIPES.get(asset["id"])
        if fn is None:
            print("SKIP (no recipe yet):", asset["id"])
            continue
        mb = MB(asset)
        fn(mb)
        obj = finalize_asset(asset, mb)
        st = mesh_stats(asset, mb, obj)
        st["export"] = export_asset(obj, asset, outdir)
        stats.append(st)
        print("BUILT %s tris=%d verts=%d H=%.3f bbox=%.3f x %.3f x %.3f slots=%s budget_ok=%s" % (
            asset["id"], st["tris"], st["verts"], st["height_m"], st["size_m"][0], st["size_m"][1], st["size_m"][2],
            st["per_slot_tris"], st["budget_ok"]))
        if "glb_error" in st["export"] or "fbx_error" in st["export"]:
            print("EXPORT ERROR", st["export"])

    # save editable master
    blend = os.path.join(outdir, S.BLEND_NAME)
    bpy.ops.wm.save_as_mainfile(filepath=blend, check_existing=False)
    payload = dict(
        tool="Blender " + bpy.app.version_string,
        build_utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        only=only, elapsed_s=round(time.time() - t0, 2), assets=stats,
        blend=os.path.basename(blend),
    )
    # merge with previous stats if partial build
    if only != "all" and os.path.exists(STATS_PATH):
        try:
            old = json.load(open(STATS_PATH, "r", encoding="utf-8"))
            keep = {a["id"]: a for a in old.get("assets", [])}
            for a in stats:
                keep[a["id"]] = a
            payload["assets"] = [keep[a["id"]] for a in S.ASSETS if a["id"] in keep]
            payload["only"] = "partial+previous"
        except Exception:
            pass
    with open(STATS_PATH, "w", encoding="utf-8") as f:
        json.dump(payload, f, ensure_ascii=False, indent=1)
    print("DONE", len(stats), "assets in %.1fs -> %s" % (time.time() - t0, outdir))


if __name__ == "__main__":
    main()
