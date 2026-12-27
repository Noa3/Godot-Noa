#!/usr/bin/env python3
"""Add a "Blink" morph target to old_man.glb (new file, geometry of the source stays the same).

One position-only function, applied to every mesh that touches the lids (Head, Lashes, LidRim_L/R, TearLine_L/R, WetLine_L/R, Brows), so
skin, lashes and the lid lines stay in step:
  each eye: the angle phi = atan2(y, z) of a vertex around the eye's x axis (eye centre from the glTF eye node, face +z, y up);
  upper lid skin (phi above the upper margin) is rotated down by UPPER degrees, lower lid skin (below the lower margin) up by LOWER degrees,
  with smooth weights towards the brow/cheek and towards the eye corners. Radius from the eye centre is kept, so nothing sinks into the eyeball.
Positions and normals are written as sparse accessors (only the moved vertices), the file stays about as large as the source.
Usage: blend_blink.py <in old_man.glb> <out old_man.glb> [upper_deg=28] [lower_deg=11]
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


def angle_shift(p, upper, lower):
    """Per-vertex rotation angle (radians) about the eye axis for positions p (n,3); also returns the eye centre per vertex."""
    side = np.where(p[:, 0] >= 0, 1.0, -1.0)
    c = np.stack([side * EYE[0], np.full(len(p), EYE[1]), np.full(len(p), EYE[2])], 1)
    d = p - c
    phi = np.degrees(np.arctan2(d[:, 1], d[:, 2]))
    wx = 1.0 - ss(0.0115, 0.021, np.abs(d[:, 0]))
    wr = 1.0 - ss(0.015, 0.028, np.hypot(d[:, 1], d[:, 2]))   # skin far from the eye (brow, cheek) moves little: the lid crease is about 2 cm out
    wu = ss(-8.0, 0.0, phi) * (1.0 - ss(35.0, 80.0, phi))
    wl = ss(-12.0, -22.0, phi) * (1.0 - ss(-50.0, -85.0, phi))
    alpha = (np.radians(-upper) * wu + np.radians(lower) * wl) * wx * wr
    return alpha, c


def morph(p, n, upper, lower):
    alpha, c = angle_shift(p, upper, lower)
    d = p - c
    ca, sa = np.cos(alpha), np.sin(alpha)
    # rotation in the (z, y) plane: z' = z cos - y sin, y' = z sin + y cos
    q = p.copy()
    q[:, 2] = c[:, 2] + d[:, 2] * ca - d[:, 1] * sa
    q[:, 1] = c[:, 1] + d[:, 2] * sa + d[:, 1] * ca
    m = n.copy()
    m[:, 2] = n[:, 2] * ca - n[:, 1] * sa
    m[:, 1] = n[:, 2] * sa + n[:, 1] * ca
    return q - p, m - n


def main():
    src, dst = sys.argv[1], sys.argv[2]
    upper = float(sys.argv[3]) if len(sys.argv) > 3 else 28.0
    lower = float(sys.argv[4]) if len(sys.argv) > 4 else 11.0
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
        dp, dn = morph(p, n, upper, lower)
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
