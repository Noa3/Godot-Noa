"""Numerical albedo of the Burley diffuse term and the fit used by burley_energy_factor() in the shaders.

Prints the albedo table (rows: roughness, columns: NdotV = 1.0, 0.7, 0.4, 0.1, 0.02), then the coefficients of the fit of the surplus over 1
and the albedo with the factor applied. Needs numpy.
"""

import numpy as np


def fresnel(u):
    return (1 - np.clip(u, 0, 1)) ** 5


def albedo(nv, r, n=200):
    """Integral of the Burley term times N.L over the hemisphere of light directions, for a view with N.V = nv."""
    th = (np.arange(n) + 0.5) / n * np.pi / 2
    ph = (np.arange(2 * n) + 0.5) / (2 * n) * 2 * np.pi
    t, p = np.meshgrid(th, ph, indexing="ij")
    nl = np.cos(t)
    v = np.array([np.sqrt(1 - nv * nv), 0, nv])
    ldir = np.stack([np.sin(t) * np.cos(p), np.sin(t) * np.sin(p), np.cos(t)], -1)
    h = ldir + v
    h /= np.linalg.norm(h, axis=-1, keepdims=True)
    ldh = np.clip((ldir * h).sum(-1), 0, 1)
    f = 2 * ldh * ldh * r - 0.5
    fd = (1 + f * fresnel(nv)) * (1 + f * fresnel(nl))
    w = np.sin(t) * (np.pi / 2 / n) * (2 * np.pi / (2 * n))
    return (fd / np.pi * nl * w).sum()


nvs = np.array([1.0, 0.85, 0.7, 0.55, 0.4, 0.28, 0.18, 0.1, 0.05, 0.02])
rs = np.linspace(0, 1, 9)
e = np.array([[albedo(nv, r) for nv in nvs] for r in rs])
np.set_printoptions(precision=3, suppress=True, linewidth=200)
print("albedo, rows roughness 0..1, columns NdotV", nvs)
print(e)

x = []
y = []
for i, r in enumerate(rs):
    for j, nv in enumerate(nvs):
        m = 1 - nv
        x.append([r * r, r * r * m, r * r * m * m, r * r * m**3, r**3, r**3 * m, r**3 * m * m, r**3 * m**3])
        y.append(e[i, j] - 1)
x = np.array(x)
y = np.array(y)
weight = np.where(y > 0, 1.0, 0.0) + 0.05  # the surplus matters, the part below 1 is left alone
c = np.linalg.lstsq(x * weight[:, None], y * weight, rcond=None)[0]
print("coefficients (r^2 * (c0 + c1 m + c2 m^2 + c3 m^3) + r^3 * (c4 + ... c7 m^3), m = 1 - NdotV):", c)
fit = np.maximum((x @ c).reshape(e.shape), 0.0)
print("albedo with the factor 1 / (1 + fit):")
print(e / (1 + fit))
print("largest:", (e / (1 + fit)).max())
