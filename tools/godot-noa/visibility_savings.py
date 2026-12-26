#!/usr/bin/env python3
"""Prototype measurement: how much of a model is never seen from a camera volume.

Conservative sampling (see docs): a triangle counts as seen when any camera sample (including a
safety margin) sees any of several points on it without an occluder in between. Octahedral impostor
views count as needed when any camera sample, jittered by a margin, looks at the prop from that
direction. Run: visibility_savings.py model.glb
"""

import json
import struct
import sys

import numpy as np


def load_glb(path):
    data = open(path, "rb").read()
    jlen, _ = struct.unpack_from("<II", data, 12)
    js = json.loads(data[20 : 20 + jlen])
    bin_start = 20 + jlen + 8
    binary = data[bin_start:]
    prim = js["meshes"][0]["primitives"][0]

    def acc(i):
        a = js["accessors"][i]
        bv = js["bufferViews"][a["bufferView"]]
        comps = {"SCALAR": 1, "VEC3": 3, "VEC2": 2}[a["type"]]
        dt = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}[a["componentType"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(binary, dtype=dt, count=a["count"] * comps, offset=off).reshape(-1, comps)

    pos = acc(prim["attributes"]["POSITION"]).astype(np.float64)
    idx = acc(prim["indices"]).reshape(-1, 3).astype(np.int64)
    return pos, idx


def ray_tri_hits(origins, targets, v0, e1, e2, skip):
    """Moller-Trumbore; True where the segment origin->target is blocked by any triangle (except `skip`)."""
    d = targets - origins  # (N,3)
    blocked = np.zeros(len(origins), dtype=bool)
    for t in range(len(v0)):
        if t == skip:
            continue
        p = np.cross(d, e2[t])
        det = p @ e1[t]
        ok = np.abs(det) > 1e-12
        inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
        s = origins - v0[t]
        u = np.einsum("ij,ij->i", s, p) * inv
        q = np.cross(s, e1[t])
        v = (d @ e2[t] * 0 + np.einsum("ij,ij->i", d, q)) * inv
        tt = (q @ e2[t]) * inv
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (tt > 1e-4) & (tt < 0.999)
        blocked |= hit
    return blocked


def seen_triangles(pos, idx, cams):
    v0, v1, v2 = pos[idx[:, 0]], pos[idx[:, 1]], pos[idx[:, 2]]
    e1, e2 = v1 - v0, v2 - v0
    n = np.cross(e1, e2)
    nl = np.linalg.norm(n, axis=1, keepdims=True)
    n = n / np.maximum(nl, 1e-12)
    seen = np.zeros(len(idx), dtype=bool)
    bary = np.array([[1 / 3, 1 / 3, 1 / 3], [0.8, 0.1, 0.1], [0.1, 0.8, 0.1], [0.1, 0.1, 0.8]])
    for ti in range(len(idx)):
        for b in bary:
            pt = b[0] * v0[ti] + b[1] * v1[ti] + b[2] * v2[ti]
            front = ((cams - pt) @ n[ti]) > 0  # camera in front of the face (two-sided: back faces are culled)
            c = cams[front]
            if len(c) == 0:
                continue
            blocked = ray_tri_hits(c, np.tile(pt, (len(c), 1)), v0, e1, e2, ti)
            if (~blocked).any():
                seen[ti] = True
                break
    return seen


def octa_cells(dirs, n):
    """Cell index on an n x n octahedral map for unit directions."""
    d = dirs / np.abs(dirs).sum(axis=1, keepdims=True)
    x, y = d[:, 0], d[:, 2]
    neg = d[:, 1] < 0
    xo = np.where(neg, (1 - np.abs(y)) * np.sign(x + 1e-12), x)
    yo = np.where(neg, (1 - np.abs(x)) * np.sign(y + 1e-12), y)
    ix = np.clip(((xo * 0.5 + 0.5) * n).astype(int), 0, n - 1)
    iy = np.clip(((yo * 0.5 + 0.5) * n).astype(int), 0, n - 1)
    return ix, iy


def used_views(cams, center, n, margin):
    d = cams - center
    d = d / np.linalg.norm(d, axis=1, keepdims=True)
    used = np.zeros((n, n), dtype=bool)
    ix, iy = octa_cells(d, n)
    used[ix, iy] = True
    for _ in range(margin):  # safety margin: one cell in every direction
        u = used.copy()
        u[1:, :] |= used[:-1, :]
        u[:-1, :] |= used[1:, :]
        u[:, 1:] |= used[:, :-1]
        u[:, :-1] |= used[:, 1:]
        used = u
    return used


def scenario_cams(kind, rng, yaw):
    """Camera samples in the prop's local space; the prop sits at the origin, y up."""
    if kind == "street":  # corridor 60 x 2 m, 6 to 15 m away, eye height 1.5 to 2 m, prop base at ground
        x = rng.uniform(-30, 30, 1500)
        z = rng.uniform(6, 15, 1500)
        y = rng.uniform(1.5, 2.0, 1500)
    elif kind == "room":  # prop 0.3 m from the wall of a 6 x 6 m room, camera anywhere in the room
        x = rng.uniform(-3, 3, 1500)
        z = rng.uniform(0.8, 6, 1500)
        y = rng.uniform(1.0, 2.0, 1500)
    elif kind == "edge":  # rock at the level edge: camera within 120 degrees of azimuth, 10 to 40 m
        a = rng.uniform(-np.pi / 3, np.pi / 3, 1500)
        d = rng.uniform(10, 40, 1500)
        x, z, y = d * np.sin(a), d * np.cos(a), rng.uniform(1.7, 3.0, 1500)
    elif kind == "path":  # fixed path (2.5D or rail): line of 60 m, 12 m away, one height
        x = rng.uniform(-30, 30, 1500)
        z = np.full(1500, 12.0)
        y = np.full(1500, 1.7)
    elif kind == "facade":  # seen from the street only, 10 to 30 m away, any height up to 10 m
        x = rng.uniform(-15, 15, 1500)
        z = rng.uniform(10, 30, 1500)
        y = rng.uniform(1.5, 10.0, 1500)
    else:
        raise ValueError(kind)
    c, s = np.cos(yaw), np.sin(yaw)
    return np.stack([c * x + s * z, y, -s * x + c * z], axis=1)


def main():
    pos, idx = load_glb(sys.argv[1])
    pos = pos / np.abs(pos).max() * 0.5  # about 1 m tall prop
    pos[:, 1] += 0.5 - pos[:, 1].min() * 0 + 0.0
    center = pos.mean(axis=0)
    rng = np.random.default_rng(1)
    print("triangles", len(idx))
    for kind in ("street", "room", "edge", "path", "facade"):
        for placements in (1, 8):
            yaws = [0.0] if placements == 1 else list(rng.uniform(0, 2 * np.pi, placements))
            if kind in ("room", "edge", "path", "facade"):
                yaws = [0.0] if placements == 1 else [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
            cams = np.concatenate([scenario_cams(kind, rng, y) for y in yaws])
            # Safety margin: every camera sample is jittered by 0.5 m.
            cams = np.concatenate([cams, cams + rng.normal(0, 0.5, cams.shape)])
            cams = cams[np.linalg.norm(cams - center, axis=1) > 0.8]
            seen = seen_triangles(pos, idx, cams[::3])
            views = used_views(cams, center, 12, 1)
            c = (np.arange(12) + 0.5) / 6.0 - 1.0
            hemi = (np.abs(c)[:, None] + np.abs(c)[None, :]) <= 1.0  # inner diamond = upper hemisphere
            hemi_unused = 100 * (1 - views[hemi].mean())
            print(
                f"{kind:6s} placements {placements}: triangles never seen {100 * (1 - seen.mean()):5.1f}%  octa views unused {100 * (1 - views.mean()):5.1f}% of 144 (of the {hemi.sum()} hemisphere views: {hemi_unused:5.1f}%)"
            )


main()
