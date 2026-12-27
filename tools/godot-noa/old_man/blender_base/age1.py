"""Age the Blender base head by anatomy (sculpted offsets only, no photo/texture). Writes aged_g1/g2/g3.npz.
Coordinates: object space, x lateral, face looks to -y, z up. Landmarks measured on the level-3 mesh."""
import numpy as np, sys
sys.path.insert(0, '/home/user/nb')
import agelib as A
d = np.load('/home/user/nb/base_crop.npz'); co0 = d['co']; q = d['q']; uv = d['uv']
N = A.smooth_field(co0, q, A.normals(co0, q), 8)
N /= np.linalg.norm(N, axis=1, keepdims=True)
x, y, z = co0[:, 0], co0[:, 1], co0[:, 2]
ax = np.abs(x); sx = np.sign(x)
def sm(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)
FACE = sm(0.045, 0.115, -y)           # front of the face, soft towards the sides (no step)
def gauss(cx, cz, sxm, sz, sgn, mask=None, cy=None, sy=None):
    xs = np.where(sgn > 0, x, -x)     # mirrored coordinate: > 0 means this side
    w = np.exp(-0.5 * (((xs - cx) / sxm) ** 2 + ((z - cz) / sz) ** 2))
    if cy is not None: w = w * np.exp(-0.5 * ((y - cy) / sy) ** 2)
    return w * (FACE if mask is None else mask)
disp = None
def new(): return np.zeros_like(co0)
LIPK = 1 - np.exp(-0.5 * ((x / 0.032) ** 2 + ((z - 1.498) / 0.017) ** 2))
_er = np.sqrt(((ax - 0.033) / 0.022) ** 2 + ((z - 1.574) / 0.0085) ** 2)
LIPK = LIPK * sm(0.9, 2.2, _er) * sm(0.75, 1.6, np.sqrt((x / 0.040) ** 2 + ((z - 1.4985) / 0.013) ** 2))      # keep the eye opening (lid margins) untouched
def bump(D, cx, cz, sxm, sz, amp=0.0, vec=(0, 0, 0), asym=0.0, mask=None, cy=None, sy=None, lips=True):
    """symmetric (mirrored) Gaussian: amp along the normal (m), vec = extra absolute displacement (m); asym skews the sides."""
    sides = (1, -1) if cx > 0.004 else (1,)
    for s in sides:
        k = 1.0 + asym * s
        w = gauss(cx, cz, sxm, sz, s, mask, cy, sy) * (LIPK if lips else 1.0)
        D += (k * amp * w)[:, None] * N + (k * w)[:, None] * np.array(vec, np.float32) * np.array([s if cx > 0.004 else 1, 1, 1], np.float32)
    return D

def seg_bump(D, p0, p1, width, amp, vec=(0, 0, 0), asym=0.0, mask=None, lips=True):
    """Gaussian ridge/groove along a segment (x,z) on each side; amp along the normal, vec absolute."""
    p0 = np.array(p0); p1 = np.array(p1); dv = p1 - p0; L2 = float(dv @ dv)
    for s in (1, -1):
        xs = np.where(s > 0, x, -x)
        px, pz = xs - p0[0], z - p0[1]
        t = np.clip((px * dv[0] + pz * dv[1]) / L2, 0, 1)
        dist = np.sqrt((px - t * dv[0]) ** 2 + (pz - t * dv[1]) ** 2)
        w = np.exp(-0.5 * (dist / width) ** 2) * (FACE if mask is None else mask) * (LIPK if lips else 1.0)
        w = w * (np.sign(x) == s)
        k = 1.0 + asym * s
        D += (k * amp * w)[:, None] * N + (k * w)[:, None] * np.array(vec, np.float32) * np.array([s, 1, 1], np.float32)
    return D
mm = 0.001
# ---- group 1: volume loss, bone shows ----
D = new()
TEMPLE = sm(-0.03, 0.07, -y) * sm(0.030, 0.075, ax)            # temple band, between face front and the hair side
bump(D, 0.068, 1.602, 0.030, 0.030, -3.2 * mm, mask=TEMPLE, asym=0.08)            # sunken temples
bump(D, 0.047, 1.498, 0.019, 0.019, -5.0 * mm, asym=-0.08)                        # hollow cheeks under the cheekbone
bump(D, 0.052, 1.563, 0.012, 0.009, +2.5 * mm, asym=0.06)                         # cheekbone shows
bump(D, 0.030, 1.598, 0.032, 0.0075, +1.4 * mm)
bump(D, 0.045, 1.604, 0.020, 0.008, 0.0, vec=(0, 0, -1.2 * mm), asym=0.15)   # brow tails sink                                   # brow ridge
seg_bump(D, (0.017, 1.566), (0.036, 1.548), 0.0048, -2.4 * mm)     # tear trough from the inner corner                                    # tear trough next to the nose
bump(D, 0.062, 1.472, 0.012, 0.012, -2.5 * mm, mask=sm(0.04, 0.08, -y))           # jaw edge: hollow below the cheek, edge shows
bump(D, 0.060, 1.452, 0.012, 0.005, +1.2 * mm)                                    # jaw edge
shoulders = np.abs(x)
D1 = D
# narrower shoulders, less neck muscle, softer trapezius slope
def body_edit(co):
    c = co.copy()
    xx, yy, zz = c[:, 0], c[:, 1], c[:, 2]
    narrow = 1 - 0.20 * sm(0.05, 0.42, np.abs(xx)) * sm(1.43, 1.20, zz)
    c[:, 0] = xx * narrow
    c[:, 2] = zz - 0.034 * sm(0.04, 0.30, np.abs(xx)) * sm(1.46, 1.30, zz) * (1 - 0.3 * sm(0.30, 0.42, np.abs(xx)))
    # neck: pull towards the centreline of each slice (less sterno/trapezius bulk), thinner
    for zc in np.arange(1.32, 1.45, 0.01):
        pass
    nm = sm(1.45, 1.40, zz) * sm(1.28, 1.34, zz) * sm(0.11, 0.05, np.abs(xx))
    # centre line of the neck as a function of z (linear fit to slice centroids)
    sl = (np.abs(co0[:, 0]) < 0.07) & (co0[:, 2] > 1.33) & (co0[:, 2] < 1.43)
    p = np.polyfit(co0[sl, 2], co0[sl, 1], 1)
    cy = np.polyval(p, zz)
    k = 0.14 * nm
    c[:, 0] = c[:, 0] * (1 - k)
    c[:, 1] = yy + (cy - yy) * k * 0.5
    c[:, 1] = c[:, 1] - 0.016 * sm(1.34, 1.46, c[:, 2])      # head carried forward
    return c
# ---- group 2: sagging ----
D = new()
bump(D, 0.036, 1.592, 0.015, 0.0065, +1.5 * mm, vec=(0, 0, -1.8 * mm), asym=0.18)  # upper-lid hood (inner/middle)
bump(D, 0.050, 1.584, 0.013, 0.0085, +1.5 * mm, vec=(0, 0, -3.5 * mm), asym=0.25)    # outer hood rests on the lashes
seg_bump(D, (0.021, 1.5605), (0.043, 1.5575), 0.0036, +3.0 * mm, asym=-0.2)  # eye bags right under the lid
seg_bump(D, (0.030, 1.5525), (0.045, 1.5505), 0.0030, -1.2 * mm, asym=-0.2)   # fine groove below the bag
seg_bump(D, (0.038, 1.514), (0.054, 1.478), 0.012, +5.5 * mm, vec=(0, 0, -4.5 * mm), asym=0.15)  # cheek mass sags beside the mouth
seg_bump(D, (0.021, 1.527), (0.036, 1.489), 0.0078, -2.3 * mm)                       # nasolabial fold, soft
seg_bump(D, (0.040, 1.448), (0.066, 1.462), 0.012, +9.0 * mm, vec=(0, 0, -9.0 * mm), asym=-0.22)  # jowls hang below the jaw line
seg_bump(D, (0.030, 1.456), (0.040, 1.462), 0.006, -3.5 * mm, asym=0.1)                # pre-jowl groove (breaks the jaw line)
bump(D, 0.0, 1.425, 0.040, 0.020, +1.5 * mm, vec=(0, 0.0, -9.0 * mm), mask=sm(0.03, 0.085, -y))  # loose skin under the chin
bump(D, 0.0, 1.405, 0.032, 0.018, +2.0 * mm, mask=sm(0.02, 0.07, -y))
bump(D, 0.011, 1.388, 0.004, 0.019, +2.2 * mm, mask=sm(0.02, 0.06, -y))               # platysma cords
bump(D, 0.030, 1.395, 0.012, 0.016, -1.6 * mm, mask=sm(0.02, 0.06, -y))               # hollow beside the cords
seg_bump(D, (0.031, 1.484), (0.035, 1.458), 0.0040, -1.6 * mm, asym=0.1)  # marionette line
D2 = D
# ---- group 3: proportions ----
D = new()
# ears: 10 % longer, heavier lobe, standing off a bit more
for s_ in (1, -1):
    ecy, ecz = -0.038, 1.543
    r = np.sqrt(((y - ecy) / 0.040) ** 2 + ((z - ecz) / 0.042) ** 2)
    wz = (1 - sm(0.55, 1.5, r)) * sm(0.060, 0.080, ax) * (sx == s_)       # soft, so the skull around the ear does not get a rim
    we = sm(0.078, 0.088, ax) * (1 - sm(0.8, 1.2, r)) * (sx == s_)            # only the ear itself
    D[:, 2] += wz * (z - ecz) * 0.11                                        # ear about 11 % longer
    D[:, 2] += -we * 0.0045 * sm(0.0, 1.0, (1.528 - z) / 0.016)             # lobe longer
    D += (we * 0.0030 * sm(1.54, 1.515, z))[:, None] * N                    # lobe heavier
    D[:, 0] += s_ * we * 0.0020                                             # slightly more standing off
# nose: tip lower, wing wider, a little more projection and length
nw = np.exp(-0.5 * (((z - 1.536) / 0.011) ** 2 + (x / 0.017) ** 2)) * sm(0.135, 0.155, -y)
D[:, 2] += -0.0070 * nw
D[:, 1] += -0.0008 * nw
alar = np.exp(-0.5 * (((z - 1.526) / 0.0075) ** 2 + ((ax - 0.021) / 0.008) ** 2)) * sm(0.125, 0.145, -y)
D[:, 0] += sx * 0.0020 * alar
br = np.exp(-0.5 * (((z - 1.568) / 0.014) ** 2)) * sm(0.12, 0.15, -y) * sm(0.03, 0.0, ax)
D[:, 0] += -x * 0.16 * br                                                    # thinner bridge
# lips: thinner, rolled in
lz = 1.498
lw = np.exp(-0.5 * ((x / 0.022) ** 2 + ((z - lz) / 0.015) ** 2)) * sm(0.125, 0.148, -y)
D[:, 2] += (lz - z) * 0.42 * lw
D[:, 1] += 0.0045 * lw
# mouth corners drop a little
bump(D, 0.0, 1.452, 0.020, 0.012, 0.0, vec=(0, -3.5 * mm, 0), lips=False)   # chin a little forward
# slight left/right asymmetry of the whole face (rotation of the lower face around z, shift of the nose)
asymw = sm(1.50, 1.40, z) * FACE * 0
# eyelids: the upper lid hood lowers 2.3 mm (covers the top of the iris), the lower lid sags 1 mm (a rim of sclera shows below)
lidx = sm(0.032, 0.012, np.abs(ax - 0.0329)) * sm(0.092, 0.102, -y)
upl = sm(1.570, 1.581, z) * (1 - sm(1.588, 1.608, z))   # gentle ramps: no step edge above the eye
lol = sm(1.585, 1.568, z) * (1 - sm(1.556, 1.543, z))
D[:, 2] += -lidx * (0.0023 * upl + 0.0011 * lol)
D3 = D
sxv = np.sign(x)
D1 = D1 * 1.3; D2 = D2 * 1.3
co1 = co0 + D1
body1 = body_edit(co1)
co2 = body1 + D2
co3 = co2 + D3
def save(name, c): np.savez(f'/home/user/nb/{name}.npz', co=c.astype(np.float32), q=q, uv=uv)
save('aged_g1', body1); save('aged_g2', co2); save('aged_g3', co3)
for nm, c in (('g1', body1), ('g2', co2), ('g3', co3)):
    print(nm, 'max move mm', (np.linalg.norm(c - co0, axis=1).max() * 1000).round(2))
import json
for n in ('aged_g1', 'aged_g2', 'aged_g3'):
    json.dump([0.0, -0.016, 0.0], open(f'/home/user/nb/{n}_eyes.json', 'w'))
np.savez('/home/user/nb/parts.npz', D1=D1, D2=D2, D3=D3, body1=body1, co0=co0, N=N)
