# -*- coding: utf-8 -*-
"""Pure-Python low-poly mesh generators for the AI Town Fishing pack.

Every generator returns a closed Shell (verts, faces, per-face material names).
No bpy / numpy dependency: the module can be unit-tested with plain Python and is
imported by build_fishing_art.py inside Blender's bundled interpreter.

Geometry conventions: metres, right-handed, +Z up. Winding is normalised outward
per closed shell by signed volume; a directed-edge balance check proves that each
shell is a consistently oriented closed 2-manifold before it reaches Blender.
"""
from __future__ import annotations

import math
from collections import Counter, defaultdict

TAU = 2.0 * math.pi


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a, b):
    return (a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def v_len(a):
    return math.sqrt(v_dot(a, a))


def v_norm(a):
    l = v_len(a)
    if l < 1e-12:
        raise ValueError("zero vector cannot be normalised")
    return (a[0] / l, a[1] / l, a[2] / l)


class Shell:
    """One closed connected shell with named material per face."""

    def __init__(self, name, verts, faces, face_mats, tag="generic"):
        self.name = name
        self.verts = [tuple(float(c) for c in v) for v in verts]
        self.faces = [tuple(int(i) for i in f) for f in faces]
        self.face_mats = list(face_mats)
        self.tag = tag
        if len(self.faces) != len(self.face_mats):
            raise ValueError(f"{name}: faces/material count mismatch")
        self.volume = signed_volume(self.verts, self.faces)
        if self.volume < 0:
            self.faces = [tuple(reversed(f)) for f in self.faces]
            self.volume = -self.volume
        self.validate()

    def validate(self):
        nv = len(self.verts)
        used = set()
        edge_dir = Counter()
        edge_und = Counter()
        for fi, f in enumerate(self.faces):
            if len(set(f)) != len(f) or len(f) < 3:
                raise ValueError(f"{self.name}: degenerate face {fi}: {f}")
            for v in f:
                if not (0 <= v < nv):
                    raise ValueError(f"{self.name}: bad vertex index")
                used.add(v)
            for a, b in zip(f, f[1:] + f[:1]):
                edge_dir[(a, b)] += 1
                edge_und[(min(a, b), max(a, b))] += 1
        loose = nv - len(used)
        bad_und = sum(1 for c in edge_und.values() if c != 2)
        dup_dir = sum(1 for c in edge_dir.values() if c > 1)
        self.stats = {
            "name": self.name, "tag": self.tag,
            "verts": nv, "faces": len(self.faces),
            "tris": sum(len(f) - 2 for f in self.faces),
            "edges": len(edge_und), "loose_verts": loose,
            "non_two_face_edges": bad_und, "duplicate_directed_edges": dup_dir,
            "signed_volume_m3": round(self.volume, 12),
            "closed": loose == 0 and bad_und == 0 and dup_dir == 0,
        }
        if not self.stats["closed"]:
            raise ValueError(f"{self.name}: not a closed oriented 2-manifold: {self.stats}")


def signed_volume(verts, faces):
    vol = 0.0
    for f in faces:
        a = verts[f[0]]
        for k in range(1, len(f) - 1):
            b = verts[f[k]]
            c = verts[f[k + 1]]
            vol += v_dot(a, v_cross(b, c)) / 6.0
    return vol


def _axis_frame(axis):
    """Right-handed (u, v, w) triad with given primary axis."""
    if axis == "X":
        return (0, 1, 0), (0, 0, 1), (1, 0, 0)
    if axis == "Y":
        return (0, 0, 1), (1, 0, 0), (0, 1, 0)
    if axis == "Z":
        return (1, 0, 0), (0, 1, 0), (0, 0, 1)
    raise ValueError(axis)


def revolve(axis, profile, segs, mats, origin=(0.0, 0.0, 0.0), name="revolve", tag="lathe"):
    """Closed solid of revolution.

    profile: [(t, radius), ...] along `axis` (relative to origin), all radii > 0.
    mats: list of len(profile)-1 material names, one per span (or a single string).
    Flat n-gon caps are fanned at both profile ends.
    """
    if isinstance(mats, str):
        mats = [mats] * (len(profile) - 1)
    if len(mats) != len(profile) - 1:
        raise ValueError(f"{name}: need len(profile)-1 materials")
    u, v, w = _axis_frame(axis)
    origin = tuple(float(c) for c in origin)
    m = len(profile)
    verts = []
    for t, r in profile:
        for i in range(segs):
            a = TAU * i / segs
            p = v_add(origin, v_add(v_mul(w, t), v_add(v_mul(u, r * math.cos(a)), v_mul(v, r * math.sin(a)))))
            verts.append(p)
    centers = [v_add(origin, v_mul(w, profile[0][0])), v_add(origin, v_mul(w, profile[-1][0]))]
    c0 = len(verts)
    verts.extend(centers)
    c1 = c0 + 1
    faces, fm = [], []
    for j in range(m - 1):
        for i in range(segs):
            ni = (i + 1) % segs
            faces.append((j * segs + i, j * segs + ni, (j + 1) * segs + ni, (j + 1) * segs + i))
            fm.append(mats[j])
    for i in range(segs):
        ni = (i + 1) % segs
        faces.append((c0, ni, i))                         # start cap
        fm.append(mats[0])
        faces.append((c1, (m - 1) * segs + i, (m - 1) * segs + ni))  # end cap
        fm.append(mats[-1])
    return Shell(name, verts, faces, fm, tag=tag)


def ellipsoid(center, radii, n_seg=14, n_ring=8, mat="mat", name="ellipsoid",
              axes=((1, 0, 0), (0, 1, 0), (0, 0, 1)), mats_by_band=None, tag="ellipsoid"):
    """Closed UV ellipsoid / ellipsoid built on right-handed `axes`.

    n_ring = number of latitude intervals from south pole to north pole.
    mats_by_band optional list len n_ring with material per lat band (south->north).
    """
    ax, ay, az = axes
    if mats_by_band is None:
        mats_by_band = [mat] * n_ring
    verts = []
    lat_rings = []
    for k in range(1, n_ring):
        lat = -math.pi / 2 + math.pi * k / n_ring
        cl, sl = math.cos(lat), math.sin(lat)
        ring = []
        for i in range(n_seg):
            a = TAU * i / n_seg
            ca, sa = math.cos(a), math.sin(a)
            p = v_add(center, v_add(v_mul(ax, radii[0] * cl * ca),
                                    v_add(v_mul(ay, radii[1] * cl * sa), v_mul(az, radii[2] * sl))))
            ring.append(len(verts))
            verts.append(p)
        lat_rings.append(ring)
    south = len(verts)
    verts.append(v_add(center, v_mul(az, -radii[2])))
    north = len(verts)
    verts.append(v_add(center, v_mul(az, radii[2])))
    faces, fm = [], []
    nr = len(lat_rings)
    # Quads between latitude rings (south -> north)
    for k in range(nr - 1):
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            faces.append((lat_rings[k][i], lat_rings[k][ni], lat_rings[k + 1][ni], lat_rings[k + 1][i]))
            fm.append(mats_by_band[k])
    # south cap (below first ring)
    for i in range(n_seg):
        ni = (i + 1) % n_seg
        faces.append((south, lat_rings[0][ni], lat_rings[0][i]))
        fm.append(mats_by_band[0])
    # north cap
    for i in range(n_seg):
        ni = (i + 1) % n_seg
        faces.append((north, lat_rings[-1][i], lat_rings[-1][ni]))
        fm.append(mats_by_band[-1])
    return Shell(name, verts, faces, fm, tag=tag)


def torus(center, R, r, axis="Y", n_major=20, n_minor=8, mat="mat", name="torus",
          v_scale=1.0, w_scale=1.0):
    """Closed ring torus. `axis` is the symmetry axis of the hole.

    v_scale / w_scale allow a softly flattened oval ring (lips).
    """
    # (u, v) span the torus's major circle; w is the hole/symmetry axis.
    if axis == "X":
        u, v, w = (0, 1, 0), (0, 0, 1), (1, 0, 0)
    elif axis == "Y":
        u, v, w = (0, 0, 1), (1, 0, 0), (0, 1, 0)
    elif axis == "Z":
        u, v, w = (1, 0, 0), (0, 1, 0), (0, 0, 1)
    else:
        raise ValueError(axis)
    verts = []
    for i in range(n_major):
        th = TAU * i / n_major
        rr = v_add(v_mul(u, math.cos(th)), v_mul(v, math.sin(th)))
        for j in range(n_minor):
            ph = TAU * j / n_minor
            rad = R + r * math.cos(ph)
            off = v_add(v_mul(rr, rad), v_mul(w, r * math.sin(ph)))
            verts.append(v_add(center, off))
    faces, fm = [], []
    for i in range(n_major):
        ni = (i + 1) % n_major
        for j in range(n_minor):
            nj = (j + 1) % n_minor
            faces.append((i * n_minor + j, ni * n_minor + j, ni * n_minor + nj, i * n_minor + nj))
            fm.append(mat)
    return Shell(name, verts, faces, fm, tag="torus")


def pillow_fin(name, pivot, ex, ey, outline, half_thickness, rings, mat_inner, mat_edge, edge_bands=1):
    """Closed, softly inflated fin pillow around a 2-D outline.

    pivot: 3-D interior point of the outline (also the shrink centre), local (0,0).
    ex, ey: in-plane basis directions; thickness runs along normalize(ex x ey).
    outline: list of (u,v) relative to pivot, any winding (fixed to CCW).
    half_thickness: max half thickness at the core (metres).
    rings: [(scale, depth_fraction)] from outer to inner, e.g.
           [(0.96,0.28),(0.86,0.60),(0.62,0.88),(0.30,1.0)].
    First `edge_bands` bevel bands on both faces use mat_edge (painted fin rim).
    """
    ex, ey = v_norm(ex), v_norm(ey)
    en = v_norm(v_cross(ex, ey))
    # Signed area to enforce CCW in (u,v) space.
    area2 = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outline, outline[1:] + outline[:1]))
    if abs(area2) < 1e-12:
        raise ValueError(name + ": zero outline area")
    if area2 < 0:
        outline = list(reversed(outline))
    N = len(outline)
    K = len(rings)

    def P(u, v, h):
        return v_add(pivot, v_add(v_mul(ex, u), v_add(v_mul(ey, v), v_mul(en, h))))

    verts = []
    for u, v in outline:
        verts.append(P(u, v, 0.0))
    B = list(range(N))
    F, G = [], []
    for s, hfrac in rings:
        fr, gr = [], []
        for u, v in outline:
            fr.append(len(verts)); verts.append(P(u * s, v * s, +hfrac * half_thickness))
        for u, v in outline:
            gr.append(len(verts)); verts.append(P(u * s, v * s, -hfrac * half_thickness))
        F.append(fr); G.append(gr)
    cf = len(verts); verts.append(P(0, 0, +rings[-1][1] * half_thickness))
    cb = len(verts); verts.append(P(0, 0, -rings[-1][1] * half_thickness))
    faces, fm = [], []
    for i in range(N):
        ni = (i + 1) % N
        # front (+en) boundary band
        faces.append((B[i], B[ni], F[0][ni], F[0][i])); fm.append(mat_edge if edge_bands >= 1 else mat_inner)
        # back (-en) boundary band (reverse winding)
        faces.append((B[i], G[0][i], G[0][ni], B[ni])); fm.append(mat_edge if edge_bands >= 1 else mat_inner)
    for k in range(1, K):
        mat = mat_edge if k < edge_bands else mat_inner
        for i in range(N):
            ni = (i + 1) % N
            faces.append((F[k - 1][i], F[k - 1][ni], F[k][ni], F[k][i])); fm.append(mat)
            faces.append((G[k - 1][i], G[k][i], G[k][ni], G[k - 1][ni])); fm.append(mat)
    for i in range(N):
        ni = (i + 1) % N
        faces.append((F[-1][i], F[-1][ni], cf)); fm.append(mat_inner)
        faces.append((G[-1][i], cb, G[-1][ni])); fm.append(mat_inner)
    return Shell(name, verts, faces, fm, tag="fin")


def tube_along_path(points, radius, sides, mat, name="tube", closed_caps=True):
    """Closed round tube swept along a 3-D polyline using parallel-transport frames."""
    pts = [tuple(float(c) for c in p) for p in points]
    n = len(pts)
    if n < 2:
        raise ValueError("need at least 2 points")
    tangents = []
    for i in range(n):
        if i == 0:
            t = v_sub(pts[1], pts[0])
        elif i == n - 1:
            t = v_sub(pts[-1], pts[-2])
        else:
            t = v_add(v_norm(v_sub(pts[i], pts[i - 1])), v_norm(v_sub(pts[i + 1], pts[i])))
        tangents.append(v_norm(t))
    # initial normal perpendicular to first tangent
    ref = (0.0, 0.0, 1.0)
    if abs(v_dot(tangents[0], ref)) > 0.92:
        ref = (1.0, 0.0, 0.0)
    n0 = v_norm(v_sub(ref, v_mul(tangents[0], v_dot(ref, tangents[0]))))
    normals = [n0]
    for i in range(1, n):
        prev = normals[-1]
        t = tangents[i]
        nn = v_sub(prev, v_mul(t, v_dot(prev, t)))
        if v_len(nn) < 1e-9:
            ref = (1.0, 0.0, 0.0)
            nn = v_sub(ref, v_mul(t, v_dot(ref, t)))
        normals.append(v_norm(nn))
    verts = []
    for i in range(n):
        t = tangents[i]
        nn = normals[i]
        bb = v_cross(t, nn)
        for j in range(sides):
            a = TAU * j / sides
            verts.append(v_add(pts[i], v_add(v_mul(nn, radius * math.cos(a)), v_mul(bb, radius * math.sin(a)))))
    faces, fm = [], []
    for i in range(n - 1):
        for j in range(sides):
            nj = (j + 1) % sides
            faces.append((i * sides + j, (i + 1) * sides + j, (i + 1) * sides + nj, i * sides + nj))
            fm.append(mat)
    c0 = len(verts); verts.append(pts[0])
    c1 = len(verts); verts.append(pts[-1])
    for j in range(sides):
        nj = (j + 1) % sides
        faces.append((c0, j, nj)); fm.append(mat)
        faces.append((c1, (n - 1) * sides + nj, (n - 1) * sides + j)); fm.append(mat)
    return Shell(name, verts, faces, fm, tag="tube")


def catmull_rom(points, samples_per_segment=5):
    """Centripetal-ish uniform Catmull-Rom spline sampling through control points."""
    pts = [tuple(float(c) for c in p) for p in points]
    out = []
    n = len(pts)
    for i in range(n - 1):
        p0 = pts[i - 1] if i > 0 else v_sub(v_mul(pts[0], 2), pts[1])
        p1 = pts[i]
        p2 = pts[i + 1]
        p3 = pts[i + 2] if i + 2 < n else v_sub(v_mul(pts[-1], 2), pts[-2])
        for s in range(samples_per_segment):
            t = s / samples_per_segment
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * ((2 * p1[k]) + (-p0[k] + p2[k]) * t +
                                    (2 * p0[k] - 5 * p1[k] + 4 * p2[k] - p3[k]) * t2 +
                                    (-p0[k] + 3 * p1[k] - 3 * p2[k] + p3[k]) * t3) for k in range(3)))
    out.append(pts[-1])
    return out


def transform_scale_z_about(shell, center, factor):
    """In-place anisotropic Z scale about a point (used for oval lips)."""
    cx, cy, cz = center
    shell.verts = [(x, y, cz + (z - cz) * factor) for x, y, z in shell.verts]
    return shell
