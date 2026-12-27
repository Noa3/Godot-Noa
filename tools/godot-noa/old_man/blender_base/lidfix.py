"""Keep the eyelid skin in front of the eyeball (sphere + cornea dome).

Usage: python -I lidfix.py in.npz out.npz [margin_mm=0.35]
The same position-only function is applied to every aged mesh (base topology and subdivided), so
lashes, lid rims and textures stay consistent. Skin vertices that lie inside the eye surface are
moved forward (-y) onto it; the push fades out towards the eye equator.
"""
import sys
import numpy as np

EYE_X, EYE_Y, EYE_Z = 0.0329, -0.1218 - 0.016 + 0.002, 1.5737   # same as build_new_head.EYE_C
R, BULGE, HALF = 0.0121, 0.0024, np.radians(30.0)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def eye_profile(n=2000):
    th = np.linspace(0, np.pi / 2, n)
    r = R + BULGE * (1 - smoothstep(0.0, HALF, th))
    return np.sin(th) * r, -np.cos(th) * r      # (rho, y relative to the eye centre), front is -y


def fix(co, margin=0.00035):
    rho_s, y_s = eye_profile()
    out = co.copy()
    moved = 0
    for side in (1, -1):
        c = np.array([side * EYE_X, EYE_Y, EYE_Z])
        # mild lift of the lower lid (1.4 mm): an old man's eye shows less sclera below the iris than the base mesh does
        d0 = co - c
        wy = smoothstep(-0.0055, -0.0095, d0[:, 1])      # smooth in depth: only the outer lid skin, no step edge
        wz = smoothstep(0.0, -0.006, d0[:, 2]) * (1 - smoothstep(-0.011, -0.019, d0[:, 2]))
        wx = 1 - smoothstep(0.011, 0.020, np.abs(d0[:, 0]))
        out[:, 2] += 0.0014 * wz * wx * wy
        co = out.copy()
        d = co - c
        rho = np.hypot(d[:, 0], d[:, 2])
        # only the outer lid skin (in front of the eye); the inner sac behind the eyeball stays untouched
        m = (rho < R) & (d[:, 1] < -0.0095)
        ys = np.interp(rho[m], rho_s, y_s) - margin       # required skin y (rel. to centre) at this radius
        # fade: full push inside 4 mm, none from 10 mm on; never more than 2.5 mm
        w = 1 - smoothstep(0.004, 0.010, rho[m])
        dy = np.minimum(np.maximum(0.0, d[m, 1] - ys), 0.0025) * w
        idx = np.where(m)[0]
        out[idx, 1] -= dy
        moved += int((dy > 1e-6).sum())
        # stage 2: nothing of the skin may stay inside the eyeball (inner lid sac cut thin lines through the sclera)
        d2 = out - c
        r3 = np.linalg.norm(d2, axis=1)
        lim = R + 0.0003
        m2 = (r3 < lim) & (d2[:, 1] < 0.0)
        out[m2] = c + d2[m2] / r3[m2, None] * lim
        moved += int(m2.sum())
    return out, moved


if __name__ == "__main__":
    src, dst = sys.argv[1], sys.argv[2]
    margin = float(sys.argv[3]) * 1e-3 if len(sys.argv) > 3 else 0.00035
    d = dict(np.load(src))
    co, n = fix(d["co"].astype(np.float64), margin)
    print("moved", n, "vertices, max push mm", np.abs(co - d["co"]).max() * 1000)
    d["co"] = co.astype(d["co"].dtype)
    np.savez(dst, **d)
