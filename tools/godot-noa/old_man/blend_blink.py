#!/usr/bin/env python3
"""Add a "Blink" morph target to old_man.glb (new file, geometry of the source stays the same).

One position-only function, applied to every mesh that touches the lids (Head, Lashes, LidRim_L/R, TearLine_L/R, WetLine_L/R, Brows), so
skin, lashes and the lid lines stay in step:
  each eye: the angle phi = atan2(y, z) of a vertex around the eye's x axis (eye centre from the glTF eye node, face +z, y up);
  upper lid skin (phi above the upper margin) is rotated down by UPPER degrees, lower lid skin (below the lower margin) up by LOWER degrees,
  with smooth weights towards the brow/cheek and towards the eye corners. Radius from the eye centre is kept, so nothing sinks into the eyeball.
Positions and normals are written as sparse accessors (only the moved vertices), the file stays about as large as the source.
Usage: blend_blink.py <in old_man.glb> <out old_man.glb> [upper_deg=24] [lower_deg=8] [crease_shift_deg=-19]
"""
import json
import struct
import sys
import numpy as np

EYE = np.array([0.0329, 0.7842, 0.1208])   # glTF position of the eye node (left eye; the right eye mirrors x)
MESHES = ["Head", "Lashes", "LidRim_L", "LidRim_R", "TearLine_L", "TearLine_R", "WetLine_L", "WetLine_R", "Brows"]
CT = {5126: np.float32, 5123: np.uint16, 5125: np.uint32, 5121: np.uint8}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


_G = np.arange(-120.0, 120.5, 0.5)


def _smooth(v, width_deg):
    k = int(width_deg / 0.5) | 1
    pad = np.pad(v, (k // 2, k // 2), mode="edge")
    return np.convolve(pad, np.ones(k) / k, mode="valid")


def shift_table(upper, lower, crease):
    """Angle change (degrees) as a function of phi for the upper strip (lid margin at phi 0 goes to -upper, the fold at 22 deg to crease, the brow side fixed)
    and the lower strip (lower margin at -25 goes up by lower)."""
    du = _smooth(np.interp(_G, [0.0, 22.0, 50.0], [-upper, crease, 0.0]), 6.0)
    dl = _smooth(np.interp(_G, [-50.0, -25.0], [0.0, lower]), 6.0)
    return du, dl


def deform(p, upper, lower, crease, tabs):
    """Position-only closing function. The skin between the fold and the lid edge is moved along the eyeball (angle remap around the x axis through the
    eye centre), both eye corners and everything from the brow up stay, the fold flattens, the lid gets the bulge of the cornea."""
    du, dl = tabs
    side = np.where(p[:, 0] >= 0, 1.0, -1.0)
    c = np.stack([side * EYE[0], np.full(len(p), EYE[1]), np.full(len(p), EYE[2])], 1)
    d = p - c
    dx = d[:, 0]
    r = np.hypot(d[:, 1], d[:, 2])
    phi = np.degrees(np.arctan2(d[:, 1], d[:, 2]))
    sx = 1.0 - ss(0.008, 0.0135, np.abs(dx))      # 0 at the eye corners: the lid line becomes a gentle curve
    sx2 = 1.0 - ss(0.008, 0.020, np.abs(dx))
    wr = 1.0 - ss(0.035, 0.055, r)
    t = ss(-18.0, -6.0, phi)                       # 0 = lower lid, 1 = upper lid (the eye opening itself has no skin)
    delta = (1 - t) * np.interp(phi, _G, dl) + t * np.interp(phi, _G, du)
    phi2 = phi + delta * sx * wr
    # skin of the fold flattens towards the eyeball; the lid in front of the cornea bulges
    flat = ss(8.0, 20.0, phi) * (1.0 - ss(30.0, 60.0, phi)) * sx2
    r2 = r - 0.0 * np.maximum(r - 0.0150, 0.0) * flat   # no flattening: hairs (Brows) share this function and would shrink with the relief; the fold keeps its shape
    rho = np.hypot(dx, r2 * np.sin(np.radians(phi2)))
    wup = ss(-8.0, 0.0, phi) * (1.0 - ss(14.0, 26.0, phi)) * sx
    wlo = ss(-12.0, -22.0, phi) * (1.0 - ss(-34.0, -48.0, phi)) * sx
    r2 = r2 + (0.0022 * (1.0 - ss(0.0, 0.0068, rho)) * wup + 0.0007 * wlo)
    a = np.radians(phi2)
    q = c.copy()
    q[:, 0] = c[:, 0] + dx
    q[:, 1] = c[:, 1] + r2 * np.sin(a)
    q[:, 2] = c[:, 2] + r2 * np.cos(a)
    return q


def morph(p, n, upper, lower, crease):
    tabs = shift_table(upper, lower, crease)
    q = deform(p, upper, lower, crease, tabs)
    # normals of the deformed surface: n' = normalize(J^-T n), J from finite differences of the same function
    h = 2e-5
    J = np.zeros((len(p), 3, 3))
    for k in range(3):
        e = np.zeros(3)
        e[k] = h
        J[:, :, k] = (deform(p + e, upper, lower, crease, tabs) - deform(p - e, upper, lower, crease, tabs)) / (2 * h)
    det = np.linalg.det(J)
    ok = np.abs(det) > 1e-6
    m = n.copy()
    Jit = np.transpose(np.linalg.inv(np.where(ok[:, None, None], J, np.eye(3))), (0, 2, 1))
    mm = np.einsum("nij,nj->ni", Jit, n)
    mm /= np.linalg.norm(mm, axis=1, keepdims=True) + 1e-12
    m[ok] = mm[ok]
    return q - p, m - n


def main():
    src, dst = sys.argv[1], sys.argv[2]
    upper = float(sys.argv[3]) if len(sys.argv) > 3 else 24.0
    lower = float(sys.argv[4]) if len(sys.argv) > 4 else 8.0
    crease = float(sys.argv[5]) if len(sys.argv) > 5 else -19.0   # change of the fold (phi 22 deg) in degrees, see shift_table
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

    def add_view(data):
        while len(binb) % 4:
            binb.append(0)
        j["bufferViews"].append({"buffer": 0, "byteOffset": len(binb), "byteLength": len(data)})
        binb.extend(data)
        return len(j["bufferViews"]) - 1

    for mesh in j["meshes"]:
        if mesh["name"] not in MESHES:
            continue
        prim = mesh["primitives"][0]
        p = read(prim["attributes"]["POSITION"]).astype(np.float64)
        n = read(prim["attributes"]["NORMAL"]).astype(np.float64) if "NORMAL" in prim["attributes"] else np.zeros_like(p)
        dp, dn = morph(p, n, upper, lower, crease)
        idx = np.nonzero(np.abs(dp).max(1) > 1e-7)[0].astype(np.uint32)
        print(mesh["name"], "vertices", len(p), "moved", len(idx), "max move mm %.2f" % (np.abs(dp).max() * 1000))
        if len(idx) == 0:
            continue
        iv = add_view(idx.tobytes())
        pv = add_view(dp[idx].astype(np.float32).tobytes())
        nv = add_view(dn[idx].astype(np.float32).tobytes())
        pa = {"componentType": 5126, "count": len(p), "type": "VEC3", "sparse": {"count": int(len(idx)), "indices": {"bufferView": iv, "componentType": 5125}, "values": {"bufferView": pv}}}
        na = {"componentType": 5126, "count": len(p), "type": "VEC3", "sparse": {"count": int(len(idx)), "indices": {"bufferView": iv, "componentType": 5125}, "values": {"bufferView": nv}}}
        j["accessors"] += [pa, na]
        tgt = {"POSITION": len(j["accessors"]) - 2}
        if "NORMAL" in prim["attributes"]:
            tgt["NORMAL"] = len(j["accessors"]) - 1
        prim["targets"] = [tgt]
        mesh["weights"] = [0.0]
        mesh.setdefault("extras", {})["targetNames"] = ["Blink"]
        prim.setdefault("extras", {})["targetNames"] = ["Blink"]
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
