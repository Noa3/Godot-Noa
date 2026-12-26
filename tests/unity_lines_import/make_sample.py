"""Writes the sample Unity scene (Assets/Lines.unity) of this test: a SplineContainer with two splines, a Line Renderer
and a Trail Renderer, in the text serialization layout of Unity. Run: python3 make_sample.py
"""

import os

OUT = os.path.dirname(os.path.abspath(__file__)) + "/"


def vec(v):
    return "{{x: {}, y: {}, z: {}}}".format(*tuple(v))


def curve(keys):
    s = "      serializedVersion: 2\n      m_Curve:\n"
    for t, v, i, o in keys:
        s += f"      - serializedVersion: 3\n        time: {t}\n        value: {v}\n        inSlope: {i}\n        outSlope: {o}\n        tangentMode: 0\n        weightedMode: 0\n"
    s += "      m_PreInfinity: 2\n      m_PostInfinity: 2\n      m_RotationOrder: 4\n"
    return s


def gradient(cols, alphas):
    s = "      serializedVersion: 2\n"
    for i in range(8):
        if i < len(cols):
            r, g, b = cols[i][1]
        else:
            r, g, b = 0, 0, 0
        a = alphas[i][1] if i < len(alphas) else 0
        s += f"      key{i}: {{r: {r}, g: {g}, b: {b}, a: {a}}}\n"
    for i in range(8):
        s += f"      ctime{i}: {int(cols[i][0] * 65535) if i < len(cols) else 0}\n"
    for i in range(8):
        s += f"      atime{i}: {int(alphas[i][0] * 65535) if i < len(alphas) else 0}\n"
    s += f"      m_Mode: 0\n      m_NumColorKeys: {len(cols)}\n      m_NumAlphaKeys: {len(alphas)}\n"
    return s


def parameters(width, width_keys, cols, alphas, alignment=0, texture_mode=0, corners=0, caps=0):
    return (
        "  m_Parameters:\n    serializedVersion: 3\n"
        f"    widthMultiplier: {width}\n    widthCurve:\n{curve(width_keys)}"
        f"    colorGradient:\n{gradient(cols, alphas)}"
        f"    numCornerVertices: {corners}\n    numCapVertices: {caps}\n    alignment: {alignment}\n    textureMode: {texture_mode}\n"
        "    shadowBias: 0.5\n    generateLightingData: 0\n"
    )


docs = []


def game_object(fid, name, components, pos, rot=(0, 0, 0, 1)):
    comp = "".join(f"  - component: {{fileID: {c}}}\n" for c in [fid + 1] + components)
    docs.append(
        f"--- !u!1 &{fid}\nGameObject:\n  m_ObjectHideFlags: 0\n  serializedVersion: 6\n  m_Component:\n{comp}  m_Layer: 0\n  m_Name: {name}\n  m_TagString: Untagged\n  m_IsActive: 1\n"
    )
    docs.append(
        f"--- !u!4 &{fid + 1}\nTransform:\n  m_GameObject: {{fileID: {fid}}}\n  m_LocalRotation: {{x: {rot[0]}, y: {rot[1]}, z: {rot[2]}, w: {rot[3]}}}\n"
        f"  m_LocalPosition: {vec(pos)}\n  m_LocalScale: {{x: 1, y: 1, z: 1}}\n  m_Children: []\n  m_Father: {{fileID: 0}}\n"
    )


def knot(p, t_in, t_out, mode):
    return f"      - Position: {vec(p)}\n        TangentIn: {vec(t_in)}\n        TangentOut: {vec(t_out)}\n        Rotation: {{x: 0, y: 0, z: 0, w: 1}}\n        Mode: {mode}\n"


# Spline container: an open road-like curve (auto smooth knots with computed tangents, one linear, one broken) and a ring.
road = [
    ((-6, 0, 0), (0, 0, -1.5), (0, 0, 1.5), 0),
    ((-3, 0, 3), (-1.5, 0, 0), (1.5, 0, 0), 0),
    ((0, 0, 1), (-1, 0, 0.5), (1, 0, -0.5), 2),
    ((3, 0, 3), (-1.5, 0, 0), (0, 0, -2), 4),
    ((6, 0, 0), (0, 0, 0), (0, 0, 0), 1),
]
ring_r = 1.6
k = 0.5523 * ring_r
ring = [
    ((ring_r, 0, 0), (0, 0, k), (0, 0, -k), 2),
    ((0, 0, -ring_r), (k, 0, 0), (-k, 0, 0), 2),
    ((-ring_r, 0, 0), (0, 0, -k), (0, 0, k), 2),
    ((0, 0, ring_r), (-k, 0, 0), (k, 0, 0), 2),
]


def spline(knots, closed):
    return "    - m_Knots:\n" + "".join(knot(*kn) for kn in knots) + f"      m_Closed: {closed}\n"


docs.append(
    "--- !u!114 &3002\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n  m_GameObject: {fileID: 3000}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: 0123456789abcdef0123456789abcdef, type: 3}\n  m_Name: \n"
    "  m_Splines:\n" + spline(road, 0) + spline(ring, 1)
)
docs.insert(0, "")  # placeholder so that the order stays stable
docs.pop(0)
# The GameObject of the container is written after its component so that ids stay readable.
go_docs_start = len(docs)

game_object(3000, "Spline", [3002], (0, 0, 0))

# Line Renderer.
points = [(-4, 3.2, 0), (-2.5, 4.4, 0), (-1, 3.2, 0), (0.5, 4.4, 0), (2, 3.2, 0), (3.5, 4.4, 0)]
docs.append(
    "--- !u!120 &4002\nLineRenderer:\n  m_ObjectHideFlags: 0\n  m_GameObject: {fileID: 4000}\n  m_Enabled: 1\n"
    "  m_Materials:\n  - {fileID: 2100000, guid: 11111111111111111111111111111111, type: 2}\n"
    "  m_Positions:\n" + "".join(f"  - {vec(p)}\n" for p in points) + "  m_Parameters:\n"
    "    serializedVersion: 3\n"
    + parameters(
        0.35,
        [(0, 0.3, 0, 0), (0.5, 1, 0, 0), (1, 0.15, 0, 0)],
        [(0, (1, 0.8, 0.1)), (1, (1, 0.1, 0.1))],
        [(0, 1), (1, 0.6)],
        0,
        0,
        0,
        0,
    ).split("m_Parameters:\n    serializedVersion: 3\n", 1)[1]
    + "  m_UseWorldSpace: 0\n  m_Loop: 0\n  m_ApplyActiveColorSpace: 1\n"
)
game_object(4000, "Cable", [4002], (0, 0, 0))

# Trail Renderer.
docs.append(
    "--- !u!96 &5002\nTrailRenderer:\n  m_ObjectHideFlags: 0\n  m_GameObject: {fileID: 5000}\n  m_Enabled: 1\n"
    "  m_Materials:\n  - {fileID: 2100000, guid: 11111111111111111111111111111111, type: 2}\n"
    "  m_Time: 1.6\n  m_PreviewTimeScale: 1\n"
    + parameters(
        0.5, [(0, 1, 0, 0), (1, 0, -1, -1)], [(0, (0.4, 0.8, 1)), (1, (0.1, 0.2, 1))], [(0, 1), (1, 0)], 0, 0, 0, 0
    )
    + "  m_MinVertexDistance: 0.05\n  m_Autodestruct: 0\n  m_Emitting: 1\n"
)
game_object(5000, "Comet", [5002], (3, 0.5, 0))

with open(OUT + "Assets/Lines.unity", "w") as f:
    f.write("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" + "".join(docs))
with open(OUT + "Assets/Glow.mat", "w") as f:
    f.write(
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!21 &2100000\nMaterial:\n  serializedVersion: 8\n  m_Name: Glow\n"
        "  m_Shader: {fileID: 200, guid: 0000000000000000f000000000000000, type: 0}\n  m_SavedProperties:\n    serializedVersion: 3\n"
        "    m_TexEnvs: []\n    m_Floats:\n    - _DstBlend: 1\n    - _SrcBlend: 5\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"
    )
with open(OUT + "Assets/Glow.mat.meta", "w") as f:
    f.write(
        "fileFormatVersion: 2\nguid: 11111111111111111111111111111111\nNativeFormatImporter:\n  mainObjectFileID: 2100000\n"
    )
with open(OUT + "ProjectSettings/ProjectVersion.txt", "w") as f:
    f.write("m_EditorVersion: 6000.0.0f1\n")
