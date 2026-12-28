"""Writes the sample Unity scene (Assets/Fx/Particles.unity) of this test.

The YAML follows the layout of the text-serialized ParticleSystem as documented for Unity (modules, MinMaxCurve states,
Gradient keys). Run: python3 make_sample.py
"""

import math
import os

OUT = os.path.dirname(os.path.abspath(__file__)) + "/"


def curve(keys):
    s = "  serializedVersion: 2\n  m_Curve:\n"
    for t, v, i, o in keys:
        s += f"  - serializedVersion: 3\n    time: {t}\n    value: {v}\n    inSlope: {i}\n    outSlope: {o}\n    tangentMode: 0\n    weightedMode: 0\n"
    s += "  m_PreInfinity: 2\n  m_PostInfinity: 2\n  m_RotationOrder: 4\n"
    return s


def ind(s, n):
    return "".join((" " * n + line if line.strip() else line) for line in s.splitlines(True))


def const(v):
    return f"minMaxState: 0\nscalar: {v}\nmaxCurve:\n{curve([(0, 1, 0, 0), (1, 1, 0, 0)])}minCurve:\n{curve([(0, 1, 0, 0), (1, 1, 0, 0)])}minScalar: {v}\n"


def rand(lo, hi):
    return f"minMaxState: 3\nscalar: {hi}\nmaxCurve:\n{curve([(0, 1, 0, 0), (1, 1, 0, 0)])}minCurve:\n{curve([(0, 1, 0, 0), (1, 1, 0, 0)])}minScalar: {lo}\n"


def crv(keys, scalar=1):
    return f"minMaxState: 1\nscalar: {scalar}\nmaxCurve:\n{curve(keys)}minCurve:\n{curve(keys)}minScalar: {scalar}\n"


def grad(cols, alphas, mode=0):
    s = "serializedVersion: 2\n"
    for i in range(8):
        c = cols[i] if i < len(cols) else (0, 0, 0, 0)
        a = alphas[i][1] if i < len(alphas) else 0
        # color keys and alpha keys share slots
        r, g, b = c[1] if i < len(cols) else (0, 0, 0)
        s += f"key{i}: {{r: {r}, g: {g}, b: {b}, a: {a}}}\n"
    for i in range(8):
        t = int(cols[i][0] * 65535) if i < len(cols) else 0
        s += f"ctime{i}: {t}\n"
    for i in range(8):
        t = int(alphas[i][0] * 65535) if i < len(alphas) else 0
        s += f"atime{i}: {t}\n"
    s += f"m_Mode: {mode}\nm_NumColorKeys: {len(cols)}\nm_NumAlphaKeys: {len(alphas)}\n"
    return s


def mmgrad(cols, alphas):
    g = grad(cols, alphas)
    return f"minMaxState: 1\nmaxColor: {{r: 1, g: 1, b: 1, a: 1}}\nminColor: {{r: 1, g: 1, b: 1, a: 1}}\nmaxGradient:\n{ind(g, 2)}minGradient:\n{ind(g, 2)}"


def color(c):
    return f"minMaxState: 0\nmaxColor: {{r: {c[0]}, g: {c[1]}, b: {c[2]}, a: {c[3]}}}\nminColor: {{r: {c[0]}, g: {c[1]}, b: {c[2]}, a: {c[3]}}}\nmaxGradient:\n  serializedVersion: 2\n  key0: {{r: 1, g: 1, b: 1, a: 1}}\n  ctime0: 0\n  atime0: 0\n  m_Mode: 0\n  m_NumColorKeys: 2\n  m_NumAlphaKeys: 2\n"


def field(name, block, n=2):
    return f"{' ' * n}{name}:\n{ind(block, n + 2)}"


def module(name, enabled, body):
    return f"  {name}:\n    enabled: {enabled}\n{ind(body, 4)}"


docs: list[str] = []
fid = 1000


def add_system(
    name,
    pos,
    rot,
    initial,
    shape,
    emission,
    extra_modules="",
    render_mode=0,
    lenscale=2,
    velscale=0,
    rotation_euler=(-90, 0, 0),
    sim_local=1,
    looping=1,
    duration=5,
):
    global fid
    go = fid
    tr = fid + 1
    ps = fid + 2
    pr = fid + 3
    fid += 10
    docs.append(
        f"--- !u!1 &{go}\nGameObject:\n  m_ObjectHideFlags: 0\n  serializedVersion: 6\n  m_Component:\n  - component: {{fileID: {tr}}}\n  - component: {{fileID: {ps}}}\n  - component: {{fileID: {pr}}}\n  m_Layer: 0\n  m_Name: {name}\n  m_TagString: Untagged\n  m_IsActive: 1\n"
    )
    q = rot
    docs.append(
        f"--- !u!4 &{tr}\nTransform:\n  m_GameObject: {{fileID: {go}}}\n  m_LocalRotation: {{x: {q[0]}, y: {q[1]}, z: {q[2]}, w: {q[3]}}}\n  m_LocalPosition: {{x: {pos[0]}, y: {pos[1]}, z: {pos[2]}}}\n  m_LocalScale: {{x: 1, y: 1, z: 1}}\n  m_Children: []\n  m_Father: {{fileID: 0}}\n"
    )
    body = f"--- !u!198 &{ps}\nParticleSystem:\n  m_ObjectHideFlags: 0\n  m_GameObject: {{fileID: {go}}}\n  serializedVersion: 8\n  lengthInSec: {duration}\n  simulationSpeed: 1\n  looping: {looping}\n  prewarm: 0\n  playOnAwake: 1\n  startDelay:\n{ind(const(0), 4)}  moveWithTransform: {sim_local}\n"
    body += module("InitialModule", 1, initial)
    body += module("ShapeModule", 1 if shape else 0, shape or "type: 4\n")
    body += module("EmissionModule", 1, emission)
    body += extra_modules
    docs.append(body)
    docs.append(
        f"--- !u!199 &{pr}\nParticleSystemRenderer:\n  m_ObjectHideFlags: 0\n  m_GameObject: {{fileID: {go}}}\n  m_Enabled: 1\n  m_Materials:\n  - {{fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}}\n  m_RenderMode: {render_mode}\n  m_SortMode: 0\n  m_LengthScale: {lenscale}\n  m_VelocityScale: {velscale}\n"
    )


def q_x(deg):
    r = math.radians(deg) / 2
    return (math.sin(r), 0, 0, math.cos(r))


def initial(life, speed, size, col, grav=0, rot="0"):
    return (
        field("startLifetime", life, 0)
        + field("startSpeed", speed, 0)
        + field("startColor", col, 0)
        + field("startSize", size, 0)
        + field("startRotation", const(0), 0)
        + field("gravityModifier", const(grav), 0)
        + "maxNumParticles: 1000\n"
    )


def shape_cone(angle, radius, length=5, typ=4):
    return f"type: {typ}\nangle: {angle}\nlength: {length}\nradius:\n  value: {radius}\n  mode: 0\n  spread: 0\narc:\n  value: 360\n  mode: 0\nradiusThickness: 1\nm_Position: {{x: 0, y: 0, z: 0}}\nm_Rotation: {{x: 0, y: 0, z: 0}}\nm_Scale: {{x: 1, y: 1, z: 1}}\nrandomDirectionAmount: 0\nsphericalDirectionAmount: 0\nrandomPositionAmount: 0\nalignToDirection: 0\n"


def emission(rate, bursts=()):
    s = (
        field("rateOverTime", const(rate), 0)
        + field("rateOverDistance", const(0), 0)
        + f"m_BurstCount: {len(bursts)}\nm_Bursts:\n"
    )
    if not bursts:
        s = (
            "rateOverTime:\n"
            + ind(const(rate), 2)
            + "rateOverDistance:\n"
            + ind(const(0), 2)
            + "m_BurstCount: 0\nm_Bursts: []\n"
        )
    else:
        s = (
            "rateOverTime:\n"
            + ind(const(rate), 2)
            + "rateOverDistance:\n"
            + ind(const(0), 2)
            + f"m_BurstCount: {len(bursts)}\nm_Bursts:\n"
        )
        for t, lo, hi, cyc, iv in bursts:
            s += f"  - serializedVersion: 2\n    time: {t}\n    countCurve:\n{ind(rand(lo, hi), 6)}    cycleCount: {cyc}\n    repeatInterval: {iv}\n    probability: 1\n"
    return s


orange = [(0, (1, 0.8, 0.2)), (1, (1, 0.2, 0.0))]
fade = [(0, 1), (1, 0)]
# 1 fountain
add_system(
    "Fountain",
    (-6, 0, 0),
    q_x(-90),
    initial(rand(1.5, 2.5), rand(5, 7), rand(0.15, 0.3), color((0.4, 0.7, 1, 1)), grav=1),
    shape_cone(18, 0.2),
    emission(40),
    module("SizeModule", 1, field("curve", crv([(0, 1, 0, 0), (1, 0.2, 0, 0)]), 0) + "separateAxes: 0\n")
    + module(
        "ColorModule", 1, field("gradient", mmgrad([(0, (1, 1, 1)), (1, (0.3, 0.6, 1))], [(0, 1), (0.7, 1), (1, 0)]), 0)
    ),
)
# 2 explosion (sphere + burst)
add_system(
    "Explosion",
    (-3, 0, 0),
    q_x(-90),
    initial(const(1.2), rand(2, 4), rand(0.1, 0.25), color((1, 0.7, 0.2, 1)), grav=0.3),
    shape_cone(0, 1, typ=0),
    emission(0, bursts=[(0, 40, 60, 3, 0.8)]),
    module("ColorModule", 1, field("gradient", mmgrad(orange, fade), 0)),
    duration=3,
)
# 3 sparks stretched
add_system(
    "Sparks",
    (0, 0, 0),
    q_x(-90),
    initial(rand(0.8, 1.2), rand(4, 6), const(0.06), color((1, 0.9, 0.5, 1)), grav=1.2),
    shape_cone(10, 0.05),
    emission(30),
    render_mode=1,
    lenscale=1,
    velscale=0.15,
)
# 4 smoke with noise/force
add_system(
    "Smoke",
    (3, 0, 0),
    q_x(-90),
    initial(const(3), rand(0.4, 0.8), rand(0.4, 0.6), color((0.6, 0.6, 0.6, 0.7))),
    shape_cone(5, 0.2),
    emission(10),
    module("SizeModule", 1, field("curve", crv([(0, 0.5, 0, 1), (1, 1.5, 1, 0)]), 0) + "separateAxes: 0\n")
    + module(
        "NoiseModule",
        1,
        "strength:\n"
        + ind(const(0.6), 2)
        + "frequency: 0.8\nscrollSpeed:\n"
        + ind(const(0.2), 2)
        + "octaves: 1\ndamping: 1\nseparateAxes: 0\n",
    )
    + module(
        "ForceModule",
        1,
        "x:\n"
        + ind(const(0.5), 2)
        + "y:\n"
        + ind(const(0), 2)
        + "z:\n"
        + ind(const(0), 2)
        + "inWorldSpace: 0\nrandomizePerFrame: 0\n",
    ),
)
# 5 box shape rotated 90 on X, with trails (width 1 -> 0 along the trail) and a collision module that is not converted
add_system(
    "RotatedBox",
    (6, 0, 0),
    q_x(-90),
    initial(const(1.5), const(3), const(0.15), color((0.5, 1, 0.5, 1))),
    "type: 5\nm_Position: {x: 0, y: 0, z: 0}\nm_Rotation: {x: 90, y: 0, z: 0}\nm_Scale: {x: 1.5, y: 1, z: 1}\nradius:\n  value: 1\nradiusThickness: 1\n",
    emission(25),
    module("CollisionModule", 1, "type: 0\n")
    + module(
        "TrailModule",
        1,
        "mode: 0\nratio: 1\nlifetime:\n"
        + ind(const(0.4), 2)
        + "minVertexDistance: 0.2\ntextureMode: 0\nworldSpace: 0\ndieWithParticles: 1\nsizeAffectsWidth: 1\nsizeAffectsLifetime: 0\ninheritParticleColor: 1\nwidthOverTrail:\n"
        + ind(crv([(0, 1, -1, -1), (1, 0, -1, -1)]), 2),
    ),
)

open(OUT + "Assets/Fx/Particles.unity", "w").write("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" + "".join(docs))
open(OUT + "Assets/Fx/Particles.unity.meta", "w").write(
    "fileFormatVersion: 2\nguid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\nDefaultImporter:\n  userData:\n"
)
open(OUT + "Assets/Fx/Glow.mat", "w").write(
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!21 &2100000\nMaterial:\n  serializedVersion: 8\n  m_Name: Glow\n  m_Shader: {fileID: 200, guid: 0000000000000000f000000000000000, type: 0}\n  m_SavedProperties:\n    serializedVersion: 3\n    m_TexEnvs: []\n    m_Floats:\n    - _DstBlend: 1\n    - _SrcBlend: 5\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"
)
open(OUT + "Assets/Fx/Glow.mat.meta", "w").write(
    "fileFormatVersion: 2\nguid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nNativeFormatImporter:\n  mainObjectFileID: 2100000\n"
)
