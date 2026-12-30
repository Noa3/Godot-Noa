#!/usr/bin/env python3
"""Writes UnityProject/Assets/Scenes/Arena.unity in Unity's text serialization (a small 3D scene: ball, pickups, hazard, lift)."""
import os
import sys

out = []
_next = [100]


def new_id():
    _next[0] += 10
    return _next[0]


def vec(v):
    return "{x: %s, y: %s, z: %s}" % tuple(v)


def go(name, comps, tag="Untagged"):
    gid = new_id()
    return gid


def emit_go(gid, name, comp_ids, tag):
    out.append("--- !u!1 &%d\nGameObject:\n  m_Component:\n%s  m_Layer: 0\n  m_Name: %s\n  m_TagString: %s\n  m_IsActive: 1\n" % (gid, "".join("  - component: {fileID: %d}\n" % c for c in comp_ids), name, tag))


def obj(name, pos, scale=(1, 1, 1), rot=(0, 0, 0, 1), tag="Untagged", mesh=None, collider=None, trigger=False, rigidbody=False, scripts=(), extra=()):
    """scripts: list of (guid, fields-text); extra: list of (class_id, name, body)."""
    gid = new_id()
    tid = gid + 1
    comps = [tid]
    docs = ["--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n  m_LocalRotation: {x: %s, y: %s, z: %s, w: %s}\n  m_LocalPosition: %s\n  m_LocalScale: %s\n  m_Father: {fileID: 0}\n  m_Children: []\n" % (tid, gid, *rot, vec(pos), vec(scale))]
    n = 2
    if mesh:
        comps += [gid + n, gid + n + 1]
        docs.append("--- !u!33 &%d\nMeshFilter:\n  m_GameObject: {fileID: %d}\n  m_Mesh: {fileID: %d, guid: 0000000000000000e000000000000000, type: 0}\n" % (gid + n, gid, mesh))
        docs.append("--- !u!23 &%d\nMeshRenderer:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n  m_Materials:\n  - {fileID: 10303, guid: 0000000000000000f000000000000000, type: 0}\n" % (gid + n + 1, gid))
        n += 2
    if collider == "box":
        comps.append(gid + n)
        docs.append("--- !u!65 &%d\nBoxCollider:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n  m_IsTrigger: %d\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n" % (gid + n, gid, int(trigger)))
        n += 1
    elif collider == "sphere":
        comps.append(gid + n)
        docs.append("--- !u!135 &%d\nSphereCollider:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n  m_IsTrigger: %d\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n" % (gid + n, gid, int(trigger)))
        n += 1
    if rigidbody:
        comps.append(gid + n)
        docs.append("--- !u!54 &%d\nRigidbody:\n  m_GameObject: {fileID: %d}\n  m_Mass: 1\n  m_Drag: 0.5\n  m_AngularDrag: 0.05\n  m_UseGravity: 1\n  m_IsKinematic: 0\n  m_Constraints: 0\n" % (gid + n, gid))
        n += 1
    for cid, cname, body in extra:
        comps.append(gid + n)
        docs.append("--- !u!%d &%d\n%s:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n%s" % (cid, gid + n, cname, gid, body))
        n += 1
    ids = {}
    for guid, fields in scripts:
        comps.append(gid + n)
        ids[guid] = gid + n
        docs.append("--- !u!114 &%d\nMonoBehaviour:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: %s, type: 3}\n%s" % (gid + n, gid, guid, fields))
        n += 1
    emit_go(gid, name, comps, tag)
    out.extend(docs)
    return gid, tid, ids


G = {k: "b000000000000000000000000000000%d" % i for i, k in enumerate(["", "ball", "pickup", "manager", "lift", "camera"])}
# The manager is created first, because the ball refers to it.
mgr, _, mids = obj("Manager", (0, 0, 0), scripts=[(G["manager"], "")])
_, ball_t, bids = obj("Ball", (0, 0.5, 0), tag="Player", mesh=10207, collider="sphere", rigidbody=True,
                      scripts=[(G["ball"], "  force: 20\n  jumpImpulse: 5\n  manager: {fileID: %d}\n  groundMask:\n    serializedVersion: 2\n    m_Bits: 4294967295\n" % mids[G["manager"]])])
obj("Ground", (0, -0.5, 0), scale=(30, 1, 30), tag="Untagged", mesh=10202, collider="box")
for i, (x, v) in enumerate([(3, 1), (6, 2), (9, 3)]):
    obj("Pickup%d" % i, (x, 0.5, 0), scale=(0.5, 0.5, 0.5), tag="Pickup", mesh=10202, collider="box", trigger=True,
        scripts=[(G["pickup"], "  value: %d\n  spin: 90\n" % v)])
obj("Hazard", (13, 1, 0), scale=(1, 2, 6), tag="Hazard", mesh=10202, collider="box")
obj("Lift", (-5, 0.2, 3), scale=(2, 0.2, 2), mesh=10202, scripts=[(G["lift"], "  speed: 2\n  top: 3\n")])
obj("Sun", (0, 5, 0), rot=(0.4226, 0, 0, 0.9063), extra=[(108, "Light", "  m_Type: 1\n  m_Intensity: 1\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n")])
obj("Main Camera", (0, 6.5, -8), tag="MainCamera",
    extra=[(20, "Camera", "  field of view: 60\n  near clip plane: 0.3\n  far clip plane: 100\n")],
    scripts=[(G["camera"], "  target: {fileID: %d}\n  offset: {x: 0, y: 6, z: -8}\n" % ball_t)])
# An animated beacon: Animator with a controller of two layers (spin, and an override layer that lifts it).
beacon, _, _ = obj("Beacon", (-8, 0.5, -4), mesh=10202, extra=[(95, "Animator", "  m_Controller: {fileID: 9100000, guid: c0000000000000000000000000000001, type: 2}\n")])
open(sys.argv[1], "w").write("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" + "".join(out))

# Animation assets next to the scene.
anim = os.path.join(os.path.dirname(sys.argv[1]), "..", "Anim")
os.makedirs(anim, exist_ok=True)
HEAD = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"


def meta(path, guid, importer):
    open(path + ".meta", "w").write("fileFormatVersion: 2\nguid: %s\n%s:\n  externalObjects: {}\n" % (guid, importer))


open(os.path.join(anim, "Spin.anim"), "w").write(HEAD + """--- !u!74 &7400000
AnimationClip:
  m_Name: Spin
  m_EulerCurves:
  - curve:
      m_Curve:
      - {time: 0, value: {x: 0, y: 0, z: 0}}
      - {time: 1, value: {x: 0, y: 180, z: 0}}
    path:
  m_AnimationClipSettings:
    m_StartTime: 0
    m_StopTime: 1
    m_LoopTime: 1
""")
meta(os.path.join(anim, "Spin.anim"), "c0000000000000000000000000000002", "NativeFormatImporter")
open(os.path.join(anim, "Raise.anim"), "w").write(HEAD + """--- !u!74 &7400000
AnimationClip:
  m_Name: Raise
  m_PositionCurves:
  - curve:
      m_Curve:
      - {time: 0, value: {x: -8, y: 2, z: -4}}
      - {time: 1, value: {x: -8, y: 3, z: -4}}
    path:
  m_AnimationClipSettings:
    m_StartTime: 0
    m_StopTime: 1
    m_LoopTime: 1
""")
meta(os.path.join(anim, "Raise.anim"), "c0000000000000000000000000000003", "NativeFormatImporter")
open(os.path.join(anim, "Beacon.controller"), "w").write(HEAD + """--- !u!91 &9100000
AnimatorController:
  m_Name: Beacon
  m_AnimatorParameters: []
  m_AnimatorLayers:
  - serializedVersion: 5
    m_Name: Base Layer
    m_StateMachine: {fileID: 1100}
    m_DefaultWeight: 0
    m_BlendingMode: 0
  - serializedVersion: 5
    m_Name: Lift
    m_StateMachine: {fileID: 1200}
    m_DefaultWeight: 0.75
    m_BlendingMode: 0
--- !u!1107 &1100
AnimatorStateMachine:
  m_Name: Base Layer
  m_States:
  - serializedVersion: 1
    m_State: {fileID: 1101}
    m_Position: {x: 0, y: 0, z: 0}
  m_ChildStateMachines: []
  m_AnyStateTransitions: []
  m_DefaultState: {fileID: 1101}
--- !u!1102 &1101
AnimatorState:
  m_Name: Spinning
  m_Speed: 1
  m_Transitions: []
  m_Motion: {fileID: 7400000, guid: c0000000000000000000000000000002, type: 2}
--- !u!1107 &1200
AnimatorStateMachine:
  m_Name: Lift
  m_States:
  - serializedVersion: 1
    m_State: {fileID: 1201}
    m_Position: {x: 0, y: 0, z: 0}
  m_ChildStateMachines: []
  m_AnyStateTransitions: []
  m_DefaultState: {fileID: 1201}
--- !u!1102 &1201
AnimatorState:
  m_Name: Raised
  m_Speed: 1
  m_Transitions: []
  m_Motion: {fileID: 7400000, guid: c0000000000000000000000000000003, type: 2}
""")
meta(os.path.join(anim, "Beacon.controller"), "c0000000000000000000000000000001", "NativeFormatImporter")
