"""Lip volume for the aged head (position-only function, applied to every aged mesh like lidfix.py).

Python -I mouthfix.py in.npz out.npz
The base lips are a nearly flat band. This adds a fuller lower lip, a slightly fuller upper lip, a deeper mouth line (seam) with
sagging corners and a soft groove under the lower lip. Front is -y, z up (aged head frame).
"""
import sys
import numpy as np

SEAM_Z = 1.5005     # z of the lip seam at x = 0: glTF y 0.711 + 0.7895 (the step in the profile at 1.491 is the lower edge of the lower lip)


def bell(t):
    return np.exp(-t * t)


def fix(co, scale=1.0):
    x, y, z = co[:, 0], co[:, 1], co[:, 2]
    out = co.copy()
    zs = SEAM_Z - 0.0016 * (x / 0.024) ** 2              # the seam sags towards the corners
    dz = z - zs
    xw = np.clip(1 - (np.abs(x) / 0.033) ** 2, 0, 1) ** 0.8     # lips taper into the mouth corners instead of ending square
    front = np.clip((-(y) - 0.12) / 0.02, 0, 1)           # only the front of the face
    asym = 1 + 0.10 * np.tanh(x / 0.02)                   # slight left/right asymmetry
    centre = np.exp(-(x / 0.011) ** 2)
    # lower lip (spans 10 mm below the seam): fuller in the middle, peak 5.5 mm below the seam
    low = 0.0022 * (1 + 0.45 * centre) * bell((dz + 0.0055) / 0.0050)
    # upper lip (spans ~7 mm above the seam): peak 3.5 mm above it, with the cupid's bow (top edge dips at the centre, peaks at +-6 mm)
    up = 0.0008 * bell((dz - 0.0033) / 0.0036)               # thinner upper lip
    # seam and the groove under the lower lip go back
    seam = -0.0010 * bell(dz / 0.0010)
    groove = -0.0012 * bell((dz + 0.0140) / 0.0030)
    philtrum = -0.0007 * centre * bell((dz - 0.012) / 0.0045)
    d = (low + up + seam + groove + philtrum) * asym * xw * front * scale
    bow = (0.0007 * (np.exp(-((np.abs(x) - 0.006) / 0.0035) ** 2)) - 0.0007 * np.exp(-(x / 0.0022) ** 2)) * bell((dz - 0.0072) / 0.0030) * front * xw
    out[:, 2] += bow                                       # cupid's bow: vertex heights move, not only depth
    out[:, 2] -= 0.0005 * np.tanh(-x / 0.015) * np.exp(-(np.abs(x) / 0.03) ** 2) * bell(dz / 0.012) * front   # corner on one side slightly lower
    out[:, 1] -= d                                        # positive d = forward (-y)
    return out


if __name__ == "__main__":
    d = dict(np.load(sys.argv[1]))
    co = fix(d["co"].astype(np.float64))
    print("max move mm", np.abs(co - d["co"]).max() * 1000)
    d["co"] = co.astype(d["co"].dtype)
    np.savez(sys.argv[2], **d)
