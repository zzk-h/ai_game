# -*- coding: utf-8 -*-
"""P12 planning helper: derive an objective "open green ground" mask for the shop meadow sample.

Reads (never writes):
  Art/KayKit/MedievalHexagon/addons/kaykit_medieval_hexagon_pack/Assets/gltf/tiles/roads/*.gltf + atlas texture
  Design/TownPlan/TownLayout_ResidentialDraft_v3.json   (road variants, rotation steps, water cells, hex mapping)
Writes (build cache only):
  Saved/Review/GrassSample/_road_masks_raw.npz, _world_raw.npy, _world_safe.npy

How: the KayKit hex_road_* meshes are tan dirt paths baked into the same atlas as the green ground. For every top-facing
triangle we barycentrically sample the atlas to classify dirt vs green. The v3 layout records each road tile's variant,
cell and rotation; mapping was verified against all 29 layout "connects" exits (see verify_connects()).
World mask: 10 cm cells; 'raw green' = grass ground or non-dirt part of a road tile (never water, never path).
'safe' = raw eroded by an 8-neighbour erosion (2 cells => ~20 cm clearance from dirt paths and hex rims).
"""
import json
import math
import os
import struct

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RAW_TILES = os.path.join(ROOT, "Art", "KayKit", "MedievalHexagon", "addons", "kaykit_medieval_hexagon_pack", "Assets", "gltf", "tiles", "roads")
LAYOUT_PATH = os.path.join(ROOT, "Design", "TownPlan", "TownLayout_ResidentialDraft_v3.json")
CACHE_DIR = os.path.join(ROOT, "Saved", "Review", "GrassSample")
ROW = 173.205080757
N_RASTER = 181
LR = 1.1547
_CT = {5126: ("f", 4), 5123: ("H", 2), 5125: ("I", 4), 5121: ("B", 1)}
_NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def load_atlas():
    return np.asarray(Image.open(os.path.join(RAW_TILES, "hexagons_medieval.png")).convert("RGB")).astype(np.float32) / 255.0


def load_tile(variant):
    g = json.load(open(os.path.join(RAW_TILES, variant + ".gltf"), encoding="utf-8"))
    buf = open(os.path.join(RAW_TILES, g["buffers"][0]["uri"]), "rb").read()

    def acc(i):
        a = g["accessors"][i]
        bv = g["bufferViews"][a["bufferView"]]
        fmt, sz = _CT[a["componentType"]]
        n = _NC[a["type"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = bv.get("byteStride", sz * n)
        arr = np.frombuffer(buf, dtype=np.dtype("<" + fmt), count=a["count"] * n, offset=off)
        if stride != sz * n:
            arr = np.array([struct.unpack_from("<" + fmt * n, buf, off + k * stride) for k in range(a["count"])])
        return arr.reshape(a["count"], n)

    prim = g["meshes"][0]["primitives"][0]
    return (acc(prim["attributes"]["POSITION"]).astype(np.float64), acc(prim["attributes"]["TEXCOORD_0"]).astype(np.float64),
            acc(prim["attributes"]["NORMAL"]).astype(np.float64), acc(prim["indices"]).reshape(-1))


def raster_variant(variant, tex, n=N_RASTER):
    """grid[ix, iz] in the raw glTF XZ frame: 1 = dirt path, 0 = green ground, -1 = outside hex."""
    pos, uv, nor, idx = load_tile(variant)
    tri = idx.reshape(-1, 3)
    top = tri[(nor[tri, 1] > 0.6).all(1)]
    grid = np.full((n, n), -1, dtype=np.int8)
    coords = -LR + 2 * LR * (np.arange(n) + 0.5) / n
    for iz in range(n):
        z = coords[iz]
        for ix in range(n):
            x = coords[ix]
            for t in top:
                p = pos[t]
                a, b, c = (p[0][0], p[0][2]), (p[1][0], p[1][2]), (p[2][0], p[2][2])
                d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
                if abs(d) < 1e-12:
                    continue
                w0 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (z - c[1])) / d
                w1 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (z - c[1])) / d
                w2 = 1 - w0 - w1
                if w0 < -1e-6 or w1 < -1e-6 or w2 < -1e-6:
                    continue
                u = w0 * uv[t[0]] + w1 * uv[t[1]] + w2 * uv[t[2]]
                tx = int(np.clip((u[0] % 1.0) * (tex.shape[1] - 1), 0, tex.shape[1] - 1))
                ty = int(np.clip((u[1] % 1.0) * (tex.shape[0] - 1), 0, tex.shape[0] - 1))
                col = tex[ty, tx]
                dirt = (col[0] > col[1] * 1.04) and (col[0] > col[2] * 1.35)
                grid[ix, iz] = 1 if dirt else 0
                break
    return grid


def get_road_masks(refresh=False):
    cache = os.path.join(CACHE_DIR, "_road_masks_raw.npz")
    layout = json.load(open(LAYOUT_PATH, encoding="utf-8"))
    variants = sorted({t["variant"] for t in layout["road_tiles"]})
    if os.path.isfile(cache) and not refresh:
        data = np.load(cache)
        if all(v in data.files for v in variants) and data[variants[0]].shape[0] == N_RASTER:
            return {v: data[v] for v in variants}, layout
    os.makedirs(CACHE_DIR, exist_ok=True)
    tex = load_atlas()
    grids = {v: raster_variant(v, tex) for v in variants}
    np.savez_compressed(cache, **grids)
    return grids, layout


def verify_connects(grids, layout):
    """Every dirt exit on a rotated tile boundary must land on a neighbour listed in layout connects."""
    neigh = {"E": (1, 0), "W": (-1, 0), "NE": (1, -1), "NW": (0, -1), "SE": (1, 1), "SW": (-1, 1)}
    hit = tot = 0
    for t in layout["road_tiles"]:
        g = grids[t["variant"]]
        n = g.shape[0]
        izs, ixs = np.where(g == 1)
        xs = -LR + 2 * LR * (ixs + 0.5) / n
        zs = -LR + 2 * LR * (izs + 0.5) / n
        m = np.sqrt(xs * xs + zs * zs) > 0.985
        # UE local frame measured as (lx, ly) = (glTF z, glTF x); layout yaw = -60 deg * rotation_steps
        lx, ly = zs[m], xs[m]
        yaw = math.radians(-60 * t["rotation_steps_60_ccw"])
        cs, sn = math.cos(yaw), math.sin(yaw)
        wx = lx * cs - ly * sn
        wy = lx * sn + ly * cs
        ang = np.degrees(np.arctan2(wy, wx))
        for d in t["connects"]:
            v = neigh[d]
            ea = math.degrees(math.atan2(ROW * v[1], 200 * v[0] + 100 * v[1]))
            da = np.abs((ang - ea + 180) % 360 - 180)
            tot += 1
            if len(da) and da.min() < 20:
                hit += 1
    return hit, tot


def erode(mask, cells=1):
    m = mask.copy()
    for _ in range(cells):
        p = np.pad(m, 1, mode="constant", constant_values=False)
        e = p[1:-1, 1:-1].copy()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                e &= p[1 + dy:1 + dy + m.shape[0], 1 + dx:1 + dx + m.shape[1]]
        m = e
    return m


class WorldMask:
    def __init__(self, x0=-760.0, y0=-700.0, x1=900.0, y1=860.0, step=10.0, erosion_cells=2, refresh=False):
        self.x0, self.y0, self.x1, self.y1, self.step = x0, y0, x1, y1, step
        self.cols = int(round((x1 - x0) / step))
        self.rows = int(round((y1 - y0) / step))
        grids, layout = get_road_masks(refresh)
        self.layout = layout
        self.verify = verify_connects(grids, layout)
        road_by_key = {t["key"]: t for t in layout["road_tiles"]}
        water = set(layout["lake"]["water_cells"])
        water.add(layout["lake"]["islet_cells"][0])  # islet is lake-bound; no meadow sample there
        raw = np.zeros((self.rows, self.cols), dtype=bool)
        n = N_RASTER
        for iy in range(self.rows):
            py = y0 + (iy + 0.5) * step
            r = int(round(py / ROW))
            for ix in range(self.cols):
                px = x0 + (ix + 0.5) * step
                q = int(round((px - 100 * r) / 200.0))
                cx, cy = 200 * q + 100 * r, ROW * r
                if abs(px - cx) > 100 or abs(py - cy) > 115.4701:
                    continue
                k = f"{q},{r}"
                if k in water:
                    continue
                if k == "0,0":
                    raw[iy, ix] = True  # hidden under the shop; runtime actor-bounds rejection removes it
                    continue
                t = road_by_key.get(k)
                if t is None:
                    raw[iy, ix] = True  # open hex_grass ground
                    continue
                yaw = math.radians(-60 * t["rotation_steps_60_ccw"])
                cs, sn = math.cos(yaw), math.sin(yaw)
                dx, dy = px - cx, py - cy
                lx = dx * cs + dy * sn
                ly = -dx * sn + dy * cs
                # inverse of UE local (lx,ly) = (gltf z, gltf x): gltf x = ly, gltf z = lx
                xg, zg = ly / 100.0, lx / 100.0
                ixx = int((xg + LR) / (2 * LR) * n)
                izz = int((zg + LR) / (2 * LR) * n)
                if 0 <= ixx < n and 0 <= izz < n:
                    raw[iy, ix] = grids[t["variant"]][ixx, izz] == 0
        self.raw = raw
        self.safe = erode(raw, erosion_cells)
        # Clearance levels for the Art Studio "路缘退让" slider: 255 = never green, k = raw green survives k erosions
        # (k * step_cm clearance from dirt paths / hex rims). bits above == (clearance >= 1).
        cur = raw.copy()
        level = np.zeros((self.rows, self.cols), dtype=np.uint8)
        for k in range(0, 10):
            if k > 0:
                cur = erode(cur, 1)
            level[cur] = k
        level[~raw] = 255
        self.clearance = level


if __name__ == "__main__":
    wm = WorldMask()
    print("mask", wm.cols, "x", wm.rows, "connect exits verified", wm.verify, "raw green m2", int(wm.raw.sum()) * wm.step * wm.step / 10000.0, "safe m2", int(wm.safe.sum()) * wm.step * wm.step / 10000.0)
