"""Group 4: subdivide the aged head once (Catmull-Clark) and cut fine wrinkles that follow the muscle direction.
Input aged_g3.npz -> aged_g4.npz. Finest pores/creases are left to the normal map (texgen)."""
import bpy, sys, json, shutil
import numpy as np
sys.path.insert(0, '/home/user/nb')
import agelib as A
d = np.load('/home/user/nb/aged_g3.npz')
co, q, uv = A.crop(d['co'], d['q'], d['uv'], 1.25)
bpy.ops.wm.read_factory_settings(use_empty=True)
ob = A.build_object(bpy, 'h', co, q, uv)
md = ob.modifiers.new('s', 'SUBSURF'); md.levels = 1; md.render_levels = 1; md.subdivision_type = 'CATMULL_CLARK'
ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()); me = ev.to_mesh()
n = len(me.vertices)
co = np.empty(n * 3, np.float32); me.vertices.foreach_get('co', co); co = co.reshape(-1, 3)
lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get('vertex_index', lv); q = lv.reshape(-1, 4)
u = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].data.foreach_get('uv', u); uv = u.reshape(-1, 4, 2)
print('subdivided', n, len(q))
N = A.smooth_field(co, q, A.normals(co, q), 3); N /= np.linalg.norm(N, axis=1, keepdims=True)
x, y, z = co[:, 0], co[:, 1], co[:, 2]; ax = np.abs(x); mm = 0.001
def sm(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)
FACE = sm(0.085, 0.115, -y) * sm(1.40, 1.46, z)
rng = np.random.default_rng(7)
def noise1(t, scale, seed):
    r = np.random.default_rng(seed); k = np.linspace(-1, 1, int(2 / scale) + 3)
    return np.interp(t, k * 1.0, r.uniform(0, 1, len(k)))
def groove(D, pts, sigma, depth, mask, mirror=False, vary=0.5, taper=0.15, seed=0, sx=None):
    """pts: polyline of (x, z); depth in m (positive = groove, negative = ridge); fades at the ends; depth varies along the line."""
    pts = np.array(pts, np.float64)
    for sd in ((1, -1) if mirror else (1,)):
        p = pts * np.array([sd, 1.0])
        seglen = np.linalg.norm(np.diff(p, axis=0), axis=1); L = seglen.sum(); cum = np.r_[0, np.cumsum(seglen)]
        bb = (x > p[:, 0].min() - 4 * sigma) & (x < p[:, 0].max() + 4 * sigma) & (z > p[:, 1].min() - 4 * sigma) & (z < p[:, 1].max() + 4 * sigma)
        idx = np.where(bb & (mask > 0.01))[0]
        if not len(idx): continue
        px, pz = x[idx], z[idx]
        best = np.full(len(idx), 1e9); bt = np.zeros(len(idx))
        for i in range(len(p) - 1):
            a, b = p[i], p[i + 1]; dv = b - a; l2 = dv @ dv
            t = np.clip(((px - a[0]) * dv[0] + (pz - a[1]) * dv[1]) / l2, 0, 1)
            dd = np.hypot(px - a[0] - t * dv[0], pz - a[1] - t * dv[1])
            m = dd < best; best[m] = dd[m]; bt[m] = (cum[i] + t[m] * seglen[i]) / L
        tp = sm(0, taper, bt) * sm(1, 1 - taper, bt)
        var = (1 - vary) + vary * np.interp(bt, np.linspace(0, 1, 9), np.random.default_rng(seed).uniform(0.15, 1.0, 9))
        w = np.exp(-0.5 * (best / sigma) ** 2) * tp * var * mask[idx]
        D[idx] += (-depth * w)[:, None] * N[idx]
    return D
D = np.zeros_like(co)
fm = FACE; tmask = sm(0.02, 0.07, -y) * sm(1.50, 1.56, z) * sm(1.62, 1.585, z)        # side of the face for crow's feet
nmask = sm(0.025, 0.065, -y) * sm(1.452, 1.43, z) * sm(1.32, 1.36, z)
# forehead: long, slightly arched lines that sag towards the temples, varied depth, broken in places
fdepth = [0.9, 1.3, 1.1, 0.9, 0.5]
for k in range(5):
    z0 = 1.610 + 0.0108 * k
    xs = np.linspace(-0.062, 0.062, 26)
    wob = (np.random.default_rng(100 + k).uniform(-1, 1, 26)); wob = np.convolve(wob, np.ones(5) / 5, 'same') * 0.0016
    zz = z0 - 0.0050 * (xs / 0.062) ** 2 + wob + 0.0008 * (k % 2)
    fmask = FACE * sm(1.0, 0.0, 0)  # placeholder (kept for clarity)
    groove(D, list(zip(xs, zz)), 0.0014, fdepth[k] * 1.25 * mm, FACE * sm(0.075, 0.05, ax), vary=0.8, taper=0.15, seed=10 + k)
# glabella: two frown lines and a bridge crease
groove(D, [(0.0075, 1.582), (0.0058, 1.593), (0.0088, 1.606)], 0.0011, 0.95 * mm, FACE, mirror=True, vary=0.5, taper=0.3, seed=21)
groove(D, [(-0.013, 1.5775), (0.0, 1.5755), (0.013, 1.5775)], 0.0011, 0.7 * mm, FACE, vary=0.3, seed=22)
# eyelids: upper lid crease, lower lid fold
groove(D, [(0.019, 1.5845), (0.032, 1.5885), (0.046, 1.5875), (0.054, 1.583)], 0.0011, 0.8 * mm, FACE, mirror=True, vary=0.3, seed=23)
groove(D, [(0.021, 1.5625), (0.036, 1.5605), (0.050, 1.5585)], 0.0009, 0.5 * mm, FACE, mirror=True, vary=0.4, seed=24)
# crow's feet: fan from the outer corner
ox, oz = 0.0565, 1.5735
for ang, ln, dp in ((-48, 0.009, 0.45), (-24, 0.013, 0.6), (-3, 0.014, 0.65), (20, 0.012, 0.55), (45, 0.009, 0.4)):
    a = np.radians(ang); pts = [(ox + (0.004 + ln * f) * np.cos(a), oz + (0.004 + ln * f) * np.sin(a) * -1.0) for f in np.linspace(0, 1, 5)]
    groove(D, pts, 0.0011, dp * mm, np.maximum(fm * sm(0.08, 0.06, ax) * 0 + tmask, FACE * sm(0.066, 0.05, ax)), mirror=True, vary=0.4, taper=0.25, seed=100 + int(ang) + 40)
# upper lip: vertical lines radiating from the border of the lip
for i, xl in enumerate((0.0045, 0.0125, 0.0195)):
    groove(D, [(xl, 1.5085), (xl * 1.1, 1.5135), (xl * 1.2, 1.5195)], 0.0008, (0.38 - 0.05 * i) * mm, FACE, mirror=True, vary=0.7, taper=0.35, seed=40 + i)
# lower lip / chin: mentolabial crease
groove(D, [(-0.021, 1.4715), (-0.01, 1.4685), (0.0, 1.468), (0.01, 1.4685), (0.021, 1.4715)], 0.0025, 0.9 * mm, FACE, vary=0.5, seed=50)
# nasolabial and marionette: sharpen the lower part a little
groove(D, [(0.0225, 1.523), (0.029, 1.508), (0.0345, 1.489), (0.036, 1.478)], 0.0034, 0.6 * mm, FACE, mirror=True, vary=0.4, seed=51)
# neck: loose horizontal creases that sag in the middle, plus a few short ones at the sides
for k, (z0, dp) in enumerate(((1.4005, 1.0), (1.4165, 1.3), (1.4325, 0.9))):
    xs = np.linspace(-0.05, 0.05, 15); zz = z0 - 0.0035 * (1 - (xs / 0.05) ** 2) + np.convolve(np.random.default_rng(60 + k).uniform(-1, 1, 15), np.ones(3) / 3, 'same') * 0.0012
    groove(D, list(zip(xs, zz)), 0.0026, dp * mm, nmask, vary=0.55, taper=0.2, seed=60 + k)
co4 = co + D
print('wrinkle max mm', (np.linalg.norm(D, axis=1).max() * 1000).round(2))
np.savez('/home/user/nb/aged_g4.npz', co=co4.astype(np.float32), q=q.astype(np.int32), uv=uv.astype(np.float32))
np.savez('/home/user/nb/aged_g3s.npz', co=co.astype(np.float32), q=q.astype(np.int32), uv=uv.astype(np.float32))
shutil.copy('/home/user/nb/aged_g3_eyes.json', '/home/user/nb/aged_g4_eyes.json'); shutil.copy('/home/user/nb/aged_g3_eyes.json', '/home/user/nb/aged_g3s_eyes.json')
