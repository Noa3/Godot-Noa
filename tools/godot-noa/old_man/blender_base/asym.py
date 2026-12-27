"""Small left/right asymmetries on an aged head (object space: x lateral, face looks to -y, z up): one brow higher,
the nose slightly bent, one mouth corner lower, one lid a hair lower. Usage: python asym.py in.npz out.npz"""
import sys
import numpy as np


def sm(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


d = dict(np.load(sys.argv[1]))
co = d["co"].astype(np.float64)
x, y, z = co[:, 0], co[:, 1], co[:, 2]
front = sm(-0.085, -0.115, y)                       # front of the face only
# brow on the image-right side (+x) 3.5 mm higher, with its tail
g = np.exp(-(((x - 0.040) / 0.026) ** 2 + ((z - 1.600) / 0.014) ** 2))
dz = 0.0035 * g * front
# nose: tip and lower dorsum pushed 3 mm to -x, the bridge stays
t = sm(1.600, 1.538, z) * (1 - sm(0.022, 0.050, np.abs(x))) * sm(-0.12, -0.14, y)
dx = -0.0030 * t
# mouth corner on the -x side 2.8 mm lower, a little pulled in
gm = np.exp(-(((x + 0.028) / 0.010) ** 2 + ((z - 1.4985) / 0.0075) ** 2)) * front
dz += -0.0028 * gm
dx += 0.0006 * gm
# upper lid on the +x eye 0.7 mm lower
gl = np.exp(-(((x - 0.033) / 0.016) ** 2 + ((z - 1.578) / 0.004) ** 2)) * front
dz += -0.0007 * gl
co[:, 0] += dx
co[:, 2] += dz
d["co"] = co.astype(d["co"].dtype)
np.savez_compressed(sys.argv[2], **d)
print("moved max mm", np.abs(np.stack([dx, dz])).max() * 1000)
