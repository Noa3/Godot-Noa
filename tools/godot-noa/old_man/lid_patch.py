#!/usr/bin/env venv-python
"""Closing eyelids for old_man.glb: an own upper-lid patch per eye that rolls out from under the lid strip, instead of stretching the lid skin.

Per eye (left eye at x>0, the right eye is mirrored): angle phi = atan2(y, z) around the x axis through the eye node, dx = x - eye x.
 - LidPatch_L / LidPatch_R: a shell (dx x phi0 grid) tucked behind the open lid (radius R_IN, hidden under the skin strip and the fold). Closing rotates
   each column by D(dx) degrees (upper margin to the lower margin curve) and, once a row is below the open margin, raises it to the lid surface
   (just outside the cornea), so it unrolls from under the strip. UV continues the skin colour of the strip, material = the same SkinMaterial.
 - LidRim, WetLine, TearLine, Lashes: the upper parts follow the patch edge (same rotation and radius step), the lower parts rise by LOWER_RISE deg.
 - Head: only the lower lid rises (3 deg, about 0.7 mm). Everything from the fold up, brow and its hair stay.
 - Morph targets Blink1..Blink5 are the poses at w = 0.2 .. 1.0 (a straight line between open and closed would cut through the eyeball), see FaceRig.
Usage: lid_patch.py <in old_man.glb> <out old_man.glb>      (run with the venv python, needs numpy and scipy)
"""
import json
import struct
import sys
import numpy as np
from scipy.spatial import cKDTree

EYE = np.array([0.0329, 0.7842, 0.1208])
KEYS = 5
R_IN, R_STRIP, R_OUT_MIN = 0.0128, 0.0144, 0.0154
LOWER_RISE = 3.0
# lower margin (phi of the lowest skin vertex of the upper boundary of the lower lid) over dx, mean of both eyes; upper margin is about 4 deg
LOW_DX = np.array([-0.019, -0.015, -0.013, -0.011, -0.009, -0.007, -0.005, -0.003, -0.001, 0.001, 0.003, 0.005, 0.007, 0.009, 0.012])
LOW_PHI = np.array([-37.0, -36.6, -35.5, -32.4, -28.6, -25.0, -23.2, -23.2, -23.8, -24.9, -26.3, -28.1, -32.7, -41.6, -50.0])
PHI_U = 4.0
CT = {5126: np.float32, 5123: np.uint16, 5125: np.uint32, 5121: np.uint8}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def taper(dx):
    return ss(-0.0195, -0.0155, dx) * (1.0 - ss(0.0065, 0.0095, dx))


def depth(dx):
    """Rotation D (deg) that brings the upper margin (open at PHI_U) onto the lower margin plus its rise, at column dx."""
    low = np.interp(dx, LOW_DX, LOW_PHI)
    return np.maximum(PHI_U - (low + LOWER_RISE - 0.7), 0.0) * taper(dx)


def reye(theta):
    return 0.0121 + 0.0024 * (1.0 - ss(0.0, np.radians(30.0), theta))


def r_out(phi_deg, dx):
    """Radius of the closed lid surface: outside the cornea dome and above the skin strip."""
    rho = np.hypot(dx, R_OUT_MIN * np.sin(np.radians(phi_deg)))
    theta = np.arcsin(np.clip(rho / 0.0145, 0.0, 1.0))
    return np.maximum(reye(theta) + 0.0013, R_OUT_MIN)


def emerge(phi_now, phi_open_edge):
    """0 while behind the open margin, 1 once 4 deg below it."""
    return ss(phi_open_edge + 1.0, phi_open_edge - 4.0, phi_now)


def patch_pos(dx, phi0, w):
    D = depth(dx)
    phi = phi0 - D * w
    e = emerge(phi, PHI_U)
    r = R_IN + (r_out(phi, dx) - R_IN) * e
    a = np.radians(phi)
    return np.stack([dx, r * np.sin(a), r * np.cos(a)], -1)


def item_pos(p, w, side_x):
    """Position-only closing for the lid items and the Head (side_x = +1 left eye, -1 right eye). Returns the new positions."""
    dx = side_x * p[:, 0] - EYE[0]
    d1, d2 = p[:, 1] - EYE[1], p[:, 2] - EYE[2]
    r = np.hypot(d1, d2)
    phi = np.degrees(np.arctan2(d1, d2))
    t = ss(-18.0, -6.0, phi)                       # 1 = upper lid items, 0 = lower lid
    wr = 1.0 - ss(0.020, 0.032, r)
    D = depth(dx)
    phi_up = phi - D * w
    e = emerge(phi_up, PHI_U)
    dr = (r_out(phi_up, dx) - R_STRIP) * e * (1.0 - ss(0.020, 0.032, r))
    phi_lo = phi + LOWER_RISE * w * ss(-14.0, -24.0, phi) * (1.0 - ss(-50.0, -80.0, phi)) * taper(dx) * wr
    phi2 = t * phi_up + (1 - t) * phi_lo
    r2 = r + t * dr
    q = p.copy()
    a = np.radians(phi2)
    q[:, 1] = EYE[1] + r2 * np.sin(a)
    q[:, 2] = EYE[2] + r2 * np.cos(a)
    return q


def head_pos(p, w):
    """Head: only the lower lid rises."""
    side = np.where(p[:, 0] >= 0, 1.0, -1.0)
    dx = side * p[:, 0] - EYE[0]
    d1, d2 = p[:, 1] - EYE[1], p[:, 2] - EYE[2]
    r = np.hypot(d1, d2)
    phi = np.degrees(np.arctan2(d1, d2))
    wr = 1.0 - ss(0.020, 0.032, r)
    phi2 = phi + LOWER_RISE * w * ss(-14.0, -24.0, phi) * (1.0 - ss(-50.0, -80.0, phi)) * taper(dx) * wr
    a = np.radians(phi2)
    q = p.copy()
    q[:, 1] = EYE[1] + r * np.sin(a)
    q[:, 2] = EYE[2] + r * np.cos(a)
    return q


def morph_item(p, n, w, kind):
    side = np.where(p[:, 0] >= 0, 1.0, -1.0)
    out = np.zeros_like(p)
    for s in (1.0, -1.0):
        m = side == s
        if not m.any():
            continue
        f = (lambda x: head_pos(x, w)) if kind == "head" else (lambda x: item_pos(x, w, s))
        out[m] = f(p[m])
    return out


def normals_from_jacobian(p, n, w, kind, h=2e-5):
    side = np.where(p[:, 0] >= 0, 1.0, -1.0)
    nn = n.copy()
    for s in (1.0, -1.0):
        m = np.nonzero(side == s)[0]
        if len(m) == 0:
            continue
        f = (lambda x: head_pos(x, w)) if kind == "head" else (lambda x: item_pos(x, w, s))
        J = np.zeros((len(m), 3, 3))
        for k in range(3):
            e = np.zeros(3)
            e[k] = h
            J[:, :, k] = (f(p[m] + e) - f(p[m] - e)) / (2 * h)
        ok = np.abs(np.linalg.det(J)) > 1e-6
        Jit = np.transpose(np.linalg.inv(np.where(ok[:, None, None], J, np.eye(3))), (0, 2, 1))
        v = np.einsum("nij,nj->ni", Jit, n[m])
        v /= np.linalg.norm(v, axis=1, keepdims=True) + 1e-12
        nn[m[ok]] = v[ok]
    return nn


def main():
    src, dst = sys.argv[1], sys.argv[2]
    raw = open(src, "rb").read()
    jl = struct.unpack("<I", raw[12:16])[0]
    j = json.loads(raw[20:20 + jl])
    bl = struct.unpack("<I", raw[20 + jl:24 + jl])[0]
    binb = bytearray(raw[28 + jl:28 + jl + bl])

    def read(i):
        a = j["accessors"][i]
        bv = j["bufferViews"][a["bufferView"]]
        k = NC[a["type"]]
        return np.frombuffer(bytes(binb), CT[a["componentType"]], a["count"] * k, bv.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, k)

    def add_view(data, target=None):
        while len(binb) % 4:
            binb.append(0)
        bv = {"buffer": 0, "byteOffset": len(binb), "byteLength": len(data)}
        if target:
            bv["target"] = target
        j["bufferViews"].append(bv)
        binb.extend(data)
        return len(j["bufferViews"]) - 1

    def add_acc(arr, ctype, typ, target=None, minmax=False):
        iv = add_view(arr.tobytes(), target)
        a = {"bufferView": iv, "componentType": ctype, "count": int(len(arr)), "type": typ}
        if minmax:
            a["min"] = arr.min(0).tolist()
            a["max"] = arr.max(0).tolist()
        j["accessors"].append(a)
        return len(j["accessors"]) - 1

    names = ["Blink%d" % (k + 1) for k in range(KEYS)]
    # ---- existing meshes: sparse targets
    for mesh in j["meshes"]:
        kind = {"Head": "head", "Lashes": "item", "LidRim_L": "item", "LidRim_R": "item", "TearLine_L": "item", "TearLine_R": "item", "WetLine_L": "item", "WetLine_R": "item"}.get(mesh["name"])
        if kind is None:
            continue
        prim = mesh["primitives"][0]
        p = read(prim["attributes"]["POSITION"]).astype(np.float64)
        n = read(prim["attributes"]["NORMAL"]).astype(np.float64)
        tg = []
        moved_any = np.zeros(len(p), bool)
        deltas = []
        for k in range(1, KEYS + 1):
            w = k / KEYS
            q = morph_item(p, n, w, kind)
            dn = normals_from_jacobian(p, n, w, kind) - n
            dp = q - p
            deltas.append((dp, dn))
            moved_any |= np.abs(dp).max(1) > 1e-7
        idx = np.nonzero(moved_any)[0].astype(np.uint32)
        print(mesh["name"], "vertices", len(p), "moved", len(idx), "max mm %.2f" % (max(np.abs(d[0]).max() for d in deltas) * 1000))
        if len(idx) == 0:
            continue
        iv = add_view(idx.tobytes())
        for dp, dn in deltas:
            pv = add_view(dp[idx].astype(np.float32).tobytes())
            nv = add_view(dn[idx].astype(np.float32).tobytes())
            sp = lambda v: {"componentType": 5126, "count": len(p), "type": "VEC3", "sparse": {"count": int(len(idx)), "indices": {"bufferView": iv, "componentType": 5125}, "values": {"bufferView": v}}}
            j["accessors"] += [sp(pv), sp(nv)]
            tg.append({"POSITION": len(j["accessors"]) - 2, "NORMAL": len(j["accessors"]) - 1})
        prim["targets"] = tg
        mesh["weights"] = [0.0] * KEYS
        mesh.setdefault("extras", {})["targetNames"] = names
        prim.setdefault("extras", {})["targetNames"] = names
    # ---- patch meshes
    head = [m for m in j["meshes"] if m["name"] == "Head"][0]["primitives"][0]
    hp = read(head["attributes"]["POSITION"]).astype(np.float64)
    huv = read(head["attributes"]["TEXCOORD_0"]).astype(np.float64)
    htan = read(head["attributes"]["TANGENT"]).astype(np.float64)
    hside = np.where(hp[:, 0] >= 0, 1.0, -1.0)
    ddx = hside * hp[:, 0] - EYE[0]
    d1, d2 = hp[:, 1] - EYE[1], hp[:, 2] - EYE[2]
    hr = np.hypot(d1, d2)
    hphi = np.degrees(np.arctan2(d1, d2))
    strip = (hr > 0.0138) & (hr < 0.0160) & (hphi > PHI_U + 2) & (hphi < PHI_U + 20) & (d2 > 0) & (np.abs(ddx) < 0.022)
    DX = np.arange(-0.0215, 0.0125 + 1e-9, 0.0005)
    PH = np.arange(PHI_U + 1.5, PHI_U + 1.5 + 50.0 + 1e-9, 1.0)
    for sname, s in (("L", 1.0), ("R", -1.0)):
        sel = strip & (hside == s)
        tree = cKDTree(np.stack([ddx[sel] / 0.0144 * 57.3, hphi[sel]], 1))
        gx, gp = np.meshgrid(DX, PH, indexing="ij")
        nxg, nyg = gx.shape
        # uv: the strip colour, stretched over the whole patch (smooth skin, horizontal soft creases from the stretched normal map)
        ps = PHI_U + 2 + (gp - (PHI_U + 1.5)) / 50.0 * 16.0
        _, nn = tree.query(np.stack([gx.ravel() / 0.0144 * 57.3, ps.ravel()], 1))
        uv = huv[sel][nn]
        tw = htan[sel][nn][:, 3]
        poses = [patch_pos(gx.ravel(), gp.ravel(), 0.0)] + [patch_pos(gx.ravel(), gp.ravel(), k / KEYS) for k in range(1, KEYS + 1)]
        # mirror for the right eye: x = side * (EYE_x + dx)
        pos = [np.stack([s * (EYE[0] + q[:, 0]), EYE[1] + q[:, 1], EYE[2] + q[:, 2]], 1) for q in poses]
        ii = np.arange(nxg * nyg).reshape(nxg, nyg)
        tri = []
        for a in range(nxg - 1):
            for b in range(nyg - 1):
                v00, v10, v01, v11 = ii[a, b], ii[a + 1, b], ii[a, b + 1], ii[a + 1, b + 1]
                tri += [(v00, v10, v01), (v10, v11, v01)]
        tri = np.array(tri, np.uint32)
        if s < 0:
            tri = tri[:, ::-1].copy()

        def vnormals(P):
            fn = np.cross(P[tri[:, 1]] - P[tri[:, 0]], P[tri[:, 2]] - P[tri[:, 0]])
            N = np.zeros_like(P)
            for k in range(3):
                np.add.at(N, tri[:, k], fn)
            N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-20
            ctr = P - np.array([s * EYE[0], EYE[1], EYE[2]])
            flip = (N * ctr).sum(1) < 0
            N[flip] *= -1       # outward from the eye centre
            return N

        norms = [vnormals(P) for P in pos]
        # tangents from the uv derivatives at the open pose (static, as Godot does not morph them)
        P0, N0 = pos[0], norms[0]
        e1 = P0[tri[:, 1]] - P0[tri[:, 0]]
        e2 = P0[tri[:, 2]] - P0[tri[:, 0]]
        u1 = uv[tri[:, 1]] - uv[tri[:, 0]]
        u2 = uv[tri[:, 2]] - uv[tri[:, 0]]
        det = u1[:, 0] * u2[:, 1] - u1[:, 1] * u2[:, 0]
        det = np.where(np.abs(det) < 1e-14, 1e-14, det)
        tfac = (e1 * u2[:, 1:2] - e2 * u1[:, 1:2]) / det[:, None]
        T = np.zeros_like(P0)
        for k in range(3):
            np.add.at(T, tri[:, k], tfac)
        T -= N0 * (T * N0).sum(1, keepdims=True)
        T /= np.linalg.norm(T, axis=1, keepdims=True) + 1e-20
        tan4 = np.concatenate([T, tw[:, None]], 1).astype(np.float32)
        pa = add_acc(pos[0].astype(np.float32), 5126, "VEC3", 34962, True)
        na = add_acc(norms[0].astype(np.float32), 5126, "VEC3", 34962)
        ua = add_acc(uv.astype(np.float32), 5126, "VEC2", 34962)
        ta = add_acc(tan4, 5126, "VEC4", 34962)
        ia = add_acc(tri.reshape(-1), 5125, "SCALAR", 34963)
        tg = []
        for k in range(1, KEYS + 1):
            dpa = add_acc((pos[k] - pos[0]).astype(np.float32), 5126, "VEC3", None, True)
            dna = add_acc((norms[k] - norms[0]).astype(np.float32), 5126, "VEC3")
            tg.append({"POSITION": dpa, "NORMAL": dna})
        mesh = {"name": "LidPatch_" + sname, "primitives": [{"attributes": {"POSITION": pa, "NORMAL": na, "TEXCOORD_0": ua, "TANGENT": ta}, "indices": ia, "targets": tg,
                                                              "extras": {"targetNames": names}}], "weights": [0.0] * KEYS, "extras": {"targetNames": names}}
        j["meshes"].append(mesh)
        j["nodes"].append({"mesh": len(j["meshes"]) - 1, "name": "LidPatch_" + sname})
        j["scenes"][0]["nodes"].append(len(j["nodes"]) - 1)
        print("LidPatch_" + sname, "verts", len(P0), "tris", len(tri))
    j["buffers"][0]["byteLength"] = len(binb)
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    while len(binb) % 4:
        binb.append(0)
    out = bytearray(b"glTF") + struct.pack("<II", 2, 12 + 8 + len(js) + 8 + len(binb))
    out += struct.pack("<I", len(js)) + b"JSON" + js + struct.pack("<I", len(binb)) + b"BIN\x00" + binb
    open(dst, "wb").write(out)
    print("written", dst, len(out))


main()
