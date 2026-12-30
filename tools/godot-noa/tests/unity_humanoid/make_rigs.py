#!/usr/bin/env python3
"""Writes two small humanoid rigs (own data, no third-party assets) as glTF plus Unity-style .meta files.

RigA ("Hero") and RigB ("Giant") use different bone names and different proportions. Both .meta files carry a
humanDescription like Unity's Avatar setup. Hero also has a clip "Wave" (bone tracks), the way an FBX carries clips.
Usage: make_rigs.py OUTDIR
"""

import base64
import json
import math
import struct
import sys

out = sys.argv[1]


# name -> (parent, translation) in a T-pose, y up. Scale factors make the second rig taller with longer arms.
def rig(prefix, leg, arm, height):
    t = {}

    def add(n, parent, pos):
        t[n] = (parent, pos)

    add("Hips", None, (0, height, 0))
    add("Spine", "Hips", (0, 0.15, 0))
    add("Chest", "Spine", (0, 0.2, 0))
    add("Neck", "Chest", (0, 0.2, 0))
    add("Head", "Neck", (0, 0.1, 0))
    for side, sx in (("Left", 1), ("Right", -1)):
        add(side + "Shoulder", "Chest", (sx * 0.05, 0.15, 0))
        add(side + "UpperArm", side + "Shoulder", (sx * 0.1 * arm, 0, 0))
        add(side + "LowerArm", side + "UpperArm", (sx * 0.25 * arm, 0, 0))
        add(side + "Hand", side + "LowerArm", (sx * 0.25 * arm, 0, 0))
        add(side + "UpperLeg", "Hips", (sx * 0.1, -0.05, 0))
        add(side + "LowerLeg", side + "UpperLeg", (0, -0.45 * leg, 0))
        add(side + "Foot", side + "LowerLeg", (0, -0.45 * leg, 0))
    return {prefix + n: (None if p is None else prefix + p, pos) for n, (p, pos) in t.items()}


def write_gltf(path, bones, clip):
    names = list(bones.keys())
    index = {n: i + 1 for i, n in enumerate(names)}  # node 0 = "Armature"
    nodes = [{"name": "Armature", "children": [index[names[0]]]}]
    for n in names:
        node = {"name": n, "translation": list(bones[n][1])}
        kids = [index[c] for c in names if bones[c][0] == n]
        if kids:
            node["children"] = kids
        nodes.append(node)
    # One triangle skinned to the first bone so that the importer builds a skeleton.
    mesh_node = len(nodes)
    nodes.append({"name": "Body", "mesh": 0, "skin": 0})
    nodes[0]["children"].append(mesh_node)
    buf = bytearray()

    def push(data):
        off = len(buf)
        buf.extend(data)
        while len(buf) % 4:
            buf.append(0)
        return off, len(data)

    pos_off, pos_len = push(struct.pack("<9f", 0, 0, 0, 0.1, 0, 0, 0, 0.1, 0))
    jnt_off, jnt_len = push(struct.pack("<12B", *([0, 0, 0, 0] * 3)))
    wgt_off, wgt_len = push(struct.pack("<12f", *([1, 0, 0, 0] * 3)))
    # Inverse bind matrices (translation only, column-major) from the rest positions.
    world = {}
    for n in names:
        p, t = bones[n]
        base = world[p] if p else (0, 0, 0)
        world[n] = (base[0] + t[0], base[1] + t[1], base[2] + t[2])
    ibm = b""
    for n in names:
        w = world[n]
        ibm += struct.pack("<16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -w[0], -w[1], -w[2], 1)
    ibm_off, ibm_len = push(ibm)
    views = [
        {"buffer": 0, "byteOffset": pos_off, "byteLength": pos_len},
        {"buffer": 0, "byteOffset": jnt_off, "byteLength": jnt_len},
        {"buffer": 0, "byteOffset": wgt_off, "byteLength": wgt_len},
        {"buffer": 0, "byteOffset": ibm_off, "byteLength": ibm_len},
    ]
    accessors = [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [0.1, 0.1, 0]},
        {"bufferView": 1, "componentType": 5121, "count": 3, "type": "VEC4"},
        {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"},
        {"bufferView": 3, "componentType": 5126, "count": len(names), "type": "MAT4"},
    ]
    animations = []
    if clip:
        times = [0.0, 0.5, 1.0]
        t_off, t_len = push(struct.pack("<3f", *times))
        views.append({"buffer": 0, "byteOffset": t_off, "byteLength": t_len})
        accessors.append({
            "bufferView": len(views) - 1,
            "componentType": 5126,
            "count": 3,
            "type": "SCALAR",
            "min": [0],
            "max": [1],
        })
        time_acc = len(accessors) - 1
        samplers, channels = [], []

        def track(node_name, quats):
            data = b"".join(struct.pack("<4f", *q) for q in quats)
            off, ln = push(data)
            views.append({"buffer": 0, "byteOffset": off, "byteLength": ln})
            accessors.append({"bufferView": len(views) - 1, "componentType": 5126, "count": 3, "type": "VEC4"})
            samplers.append({"input": time_acc, "output": len(accessors) - 1, "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": index[node_name], "path": "rotation"}})

        def rot(axis, deg):
            h = math.radians(deg) / 2
            return (axis[0] * math.sin(h), axis[1] * math.sin(h), axis[2] * math.sin(h), math.cos(h))

        ident = (0, 0, 0, 1)
        # The left upper arm is raised 80 degrees about Z, the spine leans 20 degrees about X.
        track(clip["arm"], [ident, rot((0, 0, 1), 80), ident])
        track(clip["spine"], [ident, rot((1, 0, 0), 20), ident])
        # Hips move up and down.
        d_off, d_len = push(
            struct.pack(
                "<9f",
                *(
                    bones[clip["hips"]][1]
                    + (bones[clip["hips"]][1][0], bones[clip["hips"]][1][1] + 0.2, 0)
                    + bones[clip["hips"]][1]
                ),
            )
        )
        views.append({"buffer": 0, "byteOffset": d_off, "byteLength": d_len})
        accessors.append({"bufferView": len(views) - 1, "componentType": 5126, "count": 3, "type": "VEC3"})
        samplers.append({"input": time_acc, "output": len(accessors) - 1, "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": index[clip["hips"]], "path": "translation"}})
        animations.append({"name": "Wave", "samplers": samplers, "channels": channels})
    doc = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": nodes,
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "JOINTS_0": 1, "WEIGHTS_0": 2}}]}],
        "skins": [{"inverseBindMatrices": 3, "joints": [index[n] for n in names], "skeleton": index[names[0]]}],
        "buffers": [
            {
                "byteLength": len(buf),
                "uri": "data:application/octet-stream;base64," + base64.b64encode(bytes(buf)).decode(),
            }
        ],
        "bufferViews": views,
        "accessors": accessors,
    }
    if animations:
        doc["animations"] = animations
    json.dump(doc, open(path, "w"))


# Unity names (what the avatar calls the slots) and the Godot-side bone names of each rig.
slots = [
    "Hips",
    "Spine",
    "Chest",
    "Neck",
    "Head",
    "LeftShoulder",
    "LeftUpperArm",
    "LeftLowerArm",
    "LeftHand",
    "RightShoulder",
    "RightUpperArm",
    "RightLowerArm",
    "RightHand",
    "LeftUpperLeg",
    "LeftLowerLeg",
    "LeftFoot",
    "RightUpperLeg",
    "RightLowerLeg",
    "RightFoot",
]


def write_meta(path, guid, prefix):
    lines = [
        "fileFormatVersion: 2",
        "guid: " + guid,
        "ModelImporter:",
        "  serializedVersion: 22200",
        "  meshes:",
        "    globalScale: 1",
        "  animationType: 3",
        "  humanDescription:",
        "    serializedVersion: 3",
        "    human:",
    ]
    for s in slots:
        lines += [
            "    - boneName: " + prefix + s,
            "      humanName: " + s,
            "      limit:",
            "        min: {x: 0, y: 0, z: 0}",
            "        max: {x: 0, y: 0, z: 0}",
            "        value: {x: 0, y: 0, z: 0}",
            "        length: 0",
            "        modified: 0",
        ]
    lines += ["    skeleton: []", "    armTwist: 0.5", "    legTwist: 0.5", "    hasTranslationDoF: 0"]
    open(path, "w").write("\n".join(lines) + "\n")


rig_a = rig("A_", 1.0, 1.0, 1.0)
rig_b = rig("B_", 1.4, 1.2, 1.4)
write_gltf(out + "/Hero.gltf", rig_a, {"arm": "A_LeftUpperArm", "spine": "A_Spine", "hips": "A_Hips"})
write_gltf(out + "/Giant.gltf", rig_b, None)
write_meta(out + "/Hero.gltf.meta", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1", "A_")
write_meta(out + "/Giant.gltf.meta", "b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2", "B_")

# Hero's meta also names the clip, the way Unity lists the clips of a model (id 7400000 = "Wave").
open(out + "/Hero.gltf.meta", "a").write("  internalIDToNameTable:\n  - first:\n      74: 7400000\n    second: Wave\n")

HERO, GIANT, CTRL = (
    "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1",
    "b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2",
    "d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1",
)
HEAD = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
open(out + "/Wave.controller", "w").write(
    HEAD
    + f"""--- !u!91 &9100000
AnimatorController:
  m_Name: Wave
  m_AnimatorParameters: []
  m_AnimatorLayers:
  - serializedVersion: 5
    m_Name: Base Layer
    m_StateMachine: {{fileID: 1100}}
    m_DefaultWeight: 0
    m_BlendingMode: 0
--- !u!1107 &1100
AnimatorStateMachine:
  m_Name: Base Layer
  m_States:
  - serializedVersion: 1
    m_State: {{fileID: 1101}}
    m_Position: {{x: 0, y: 0, z: 0}}
  m_ChildStateMachines: []
  m_AnyStateTransitions: []
  m_DefaultState: {{fileID: 1101}}
--- !u!1102 &1101
AnimatorState:
  m_Name: Wave
  m_Speed: 1
  m_Transitions: []
  m_Motion: {{fileID: 7400000, guid: {HERO}, type: 3}}
"""
)
open(out + "/Wave.controller.meta", "w").write(
    f"fileFormatVersion: 2\nguid: {CTRL}\nNativeFormatImporter:\n  mainObjectFileID: 9100000\n"
)


def instance(doc_id, guid, name, x, with_controller):
    mods = [
        ("m_Name", name, None),
        ("m_LocalPosition.x", x, None),
        ("m_LocalPosition.y", 0, None),
        ("m_LocalPosition.z", 0, None),
        ("m_LocalRotation.w", 1, None),
        ("m_LocalRotation.x", 0, None),
        ("m_LocalRotation.y", 0, None),
        ("m_LocalRotation.z", 0, None),
    ]
    text = (
        "--- !u!1001 &%d\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        % doc_id
    )
    for prop, value, _ in mods:
        target = 100000 if prop == "m_Name" else 400000
        text += (
            "    - target: {fileID: %d, guid: %s, type: 3}\n      propertyPath: %s\n      value: %s\n      objectReference: {fileID: 0}\n"
            % (target, guid, prop, value)
        )
    if with_controller:
        text += f"    - target: {{fileID: 9500000, guid: {guid}, type: 3}}\n      propertyPath: m_Controller\n      value: \n      objectReference: {{fileID: 9100000, guid: {CTRL}, type: 2}}\n"
    text += f"    m_RemovedComponents: []\n  m_SourcePrefab: {{fileID: 100100000, guid: {guid}, type: 3}}\n"
    return text


open(out + "/Cast.unity", "w").write(
    HEAD + instance(1001, HERO, "HeroInScene", -1.5, True) + instance(1002, GIANT, "GiantInScene", 1.5, True)
)
open(out + "/Cast.unity.meta", "w").write(
    "fileFormatVersion: 2\nguid: e1e1e1e1e1e1e1e1e1e1e1e1e1e1e1e1\nDefaultImporter:\n  userData:\n"
)
print("ok")
