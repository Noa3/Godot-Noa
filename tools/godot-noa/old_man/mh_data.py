"""Minimal loader for the CC0 MakeHuman / MPFB2 base mesh data (plain-text files only, no GPL code is used).

Source: https://github.com/makehumancommunity/mpfb2  (src/mpfb/data, CC0 1.0, see LICENSE.ASSETS.md there).
Units are decimeters, +Y up, +Z towards the viewer.
"""
import gzip
import os

import numpy as np


def load_obj(path):
    """Returns verts (N,3), uv (M,2), quads (F,4) vertex ids, quad_uvs (F,4) uv ids for the group 'body' only."""
    v, vt, faces = [], [], []
    group = None
    for line in open(path):
        p = line.split()
        if not p:
            continue
        if p[0] == "v":
            v.append([float(x) for x in p[1:4]])
        elif p[0] == "vt":
            vt.append([float(x) for x in p[1:3]])
        elif p[0] == "g":
            group = p[1]
        elif p[0] == "f" and group == "body":
            ids = [t.split("/") for t in p[1:]]
            faces.append(([int(i[0]) - 1 for i in ids], [int(i[1]) - 1 for i in ids]))
    v = np.array(v, dtype=np.float64)
    vt = np.array(vt, dtype=np.float64)
    quads = np.array([f[0] for f in faces], dtype=np.int64)
    quv = np.array([f[1] for f in faces], dtype=np.int64)
    return v, vt, quads, quv


def load_target(path, n_verts):
    """Returns a dense (n_verts,3) offset array from a .target(.gz) file ('index dx dy dz' lines)."""
    op = gzip.open if path.endswith(".gz") else open
    out = np.zeros((n_verts, 3))
    with op(path, "rt") as f:
        for line in f:
            p = line.split()
            if len(p) == 4 and not line.startswith("#"):
                out[int(p[0])] = (float(p[1]), float(p[2]), float(p[3]))
    return out


def find_target(data_dir, name):
    """name like 'nose/nose-hump-incr' or 'expression/units/caucasian/mouth-open'."""
    for ext in (".target.gz", ".target"):
        p = os.path.join(data_dir, "targets", name + ext)
        if os.path.exists(p):
            return p
    raise FileNotFoundError(name)


def load_groups(path):
    """Vertex ids per object group of the obj (all groups, including helpers)."""
    groups, cur = {}, None
    for line in open(path):
        p = line.split()
        if not p:
            continue
        if p[0] == "g":
            cur = p[1]
            groups.setdefault(cur, set())
        elif p[0] == "f":
            groups[cur].update(int(t.split("/")[0]) - 1 for t in p[1:])
    return groups
