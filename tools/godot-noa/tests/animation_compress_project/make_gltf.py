#!/usr/bin/env python3
"""Writes anim.gltf: a chain of N nodes with a 30 fps animation (translation, rotation, scale) and a little noise.
Usage: make_gltf.py out.gltf [bones] [seconds]"""
import base64, json, math, random, struct, sys

out = sys.argv[1]
bones = int(sys.argv[2]) if len(sys.argv) > 2 else 40
seconds = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
fps = 30
steps = int(seconds * fps) + 1
rng = random.Random(7)

buf = bytearray()
views, accessors = [], []

def add(data, ctype, count, atype, mins=None, maxs=None):
    off = len(buf)
    buf.extend(data)
    while len(buf) % 4:
        buf.append(0)
    views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data)})
    acc = {"bufferView": len(views) - 1, "componentType": ctype, "count": count, "type": atype}
    if mins is not None:
        acc["min"], acc["max"] = mins, maxs
    accessors.append(acc)
    return len(accessors) - 1

times = [s / fps for s in range(steps)]
t_acc = add(struct.pack("<%df" % steps, *times), 5126, steps, "SCALAR", [0.0], [times[-1]])

nodes = []
channels, samplers = [], []
for b in range(bones):
    nodes.append({"name": "bone%d" % b, "children": [b + 1] if b + 1 < bones else []})
    ph = rng.random() * math.tau
    pos, rot, scl = [], [], []
    for s in range(steps):
        w = times[s] * 3.0 + ph
        pos += [math.sin(w) * 0.2 + rng.random() * 0.002, math.cos(w * 0.7) * 0.5 + b * 0.03, math.sin(w * 1.3) * 0.1 + rng.random() * 0.002]
        a = math.sin(w) * 0.6 + rng.random() * 0.002
        c = math.cos(w * 0.5) * 0.4
        qx = (math.sin(a / 2), 0, 0, math.cos(a / 2))
        qy = (0, math.sin(c / 2), 0, math.cos(c / 2))
        # q = qx * qy
        x = qx[3] * qy[0] + qx[0] * qy[3] + qx[1] * qy[2] - qx[2] * qy[1]
        y = qx[3] * qy[1] - qx[0] * qy[2] + qx[1] * qy[3] + qx[2] * qy[0]
        z = qx[3] * qy[2] + qx[0] * qy[1] - qx[1] * qy[0] + qx[2] * qy[3]
        wq = qx[3] * qy[3] - qx[0] * qy[0] - qx[1] * qy[1] - qx[2] * qy[2]
        n = math.sqrt(x * x + y * y + z * z + wq * wq)
        rot += [x / n, y / n, z / n, wq / n]
        scl += [1 + math.sin(w) * 0.02] * 3
    for path, data, n, t in (("translation", pos, 3, "VEC3"), ("rotation", rot, 4, "VEC4"), ("scale", scl, 3, "VEC3")):
        acc = add(struct.pack("<%df" % len(data), *data), 5126, steps, t)
        samplers.append({"input": t_acc, "output": acc, "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": b, "path": path}})

gltf = {
    "asset": {"version": "2.0"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": nodes,
    "animations": [{"name": "walk", "samplers": samplers, "channels": channels}],
    "buffers": [{"byteLength": len(buf), "uri": "data:application/octet-stream;base64," + base64.b64encode(bytes(buf)).decode()}],
    "bufferViews": views,
    "accessors": accessors,
}
json.dump(gltf, open(out, "w"))
