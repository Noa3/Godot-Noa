"""Lip volume for the aged head (position-only function, applied to every aged mesh like lidfix.py).

Python -I mouthfix.py in.npz out.npz
The base lips are a nearly flat band. This adds a fuller lower lip, a slightly fuller upper lip, a deeper mouth line (seam) with
sagging corners and a soft groove under the lower lip. Front is -y, z up (aged head frame).
"""
import sys
import numpy as np

SEAM_Z = 1.4905     # z of the lip seam at x = 0 (step in the profile of the aged mesh)


def bell(t):
    return np.exp(-t * t)


def fix(co, scale=1.0):
    x, y, z = co[:, 0], co[:, 1], co[:, 2]
    out = co.copy()
    zs = SEAM_Z - 0.0016 * (x / 0.024) ** 2              # the seam sags towards the corners
    dz = z - zs
    xw = np.exp(-(np.abs(x) / 0.026) ** 4)                # lips end before the mouth corners fade into the cheek
    front = np.clip((-(y) - 0.12) / 0.02, 0, 1)           # only the front of the face
    # lower lip: fuller, peak 11 mm below the seam
    low = 0.0021 * bell((dz + 0.011) / 0.0085)
    # upper lip: slightly fuller, peak 6 mm above the seam
    up = 0.0011 * bell((dz - 0.006) / 0.0065)
    # seam and the groove under the lower lip go back
    seam = -0.0009 * bell(dz / 0.0012)
    groove = -0.0011 * bell((dz + 0.026) / 0.0035)
    d = (low + up + seam + groove) * xw * front * scale
    out[:, 1] -= d                                        # positive d = forward (-y)
    return out


if __name__ == "__main__":
    d = dict(np.load(sys.argv[1]))
    co = fix(d["co"].astype(np.float64))
    print("max move mm", np.abs(co - d["co"]).max() * 1000)
    d["co"] = co.astype(d["co"].dtype)
    np.savez(sys.argv[2], **d)
