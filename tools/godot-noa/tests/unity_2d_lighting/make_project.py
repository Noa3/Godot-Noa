#!/usr/bin/env python3
"""Writes a tiny Unity 2D project (a grey sprite lit by a URP Global light, and by a Global light plus a point light)."""

import os
import struct
import sys
import zlib

root = sys.argv[1]
os.makedirs(os.path.join(root, "Assets"), exist_ok=True)
os.makedirs(os.path.join(root, "ProjectSettings"), exist_ok=True)


def png(path, w, h, rgb):
    raw = b"".join(b"\x00" + bytes(rgb) * w for _ in range(h))

    def ch(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    open(path, "wb").write(
        b"\x89PNG\r\n\x1a\n"
        + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + ch(b"IDAT", zlib.compress(raw))
        + ch(b"IEND", b"")
    )


png(os.path.join(root, "Assets/grey.png"), 64, 64, (128, 128, 128))
open(os.path.join(root, "Assets/grey.png.meta"), "w").write(
    "fileFormatVersion: 2\nguid: aaaa1111aaaa1111aaaa1111aaaa1111\nTextureImporter:\n  spriteMode: 1\n  spritePixelsToUnits: 100\n  textureType: 8\n"
)
hdr = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"


def go(i, name, comps):
    return "--- !u!1 &%d\nGameObject:\n  m_Component:\n%s  m_Layer: 0\n  m_Name: %s\n" % (
        i,
        "".join("  - component: {fileID: %d}\n" % c for c in comps),
        name,
    )


def tr(i, g):
    return (
        "--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 0}\n  m_Children: []\n"
        % (i, g)
    )


sprite = "--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 21300000, guid: aaaa1111aaaa1111aaaa1111aaaa1111, type: 3}\n"


def light(i, g, kind, intensity, outer=1):
    return (
        "--- !u!114 &%d\nMonoBehaviour:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 073797afb82c5a1438f328866b10b3f0, type: 3}\n"
        "  m_LightType: %d\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Intensity: %s\n  m_PointLightInnerRadius: 0\n  m_PointLightOuterRadius: %s\n  m_ShadowsEnabled: 0\n"
    ) % (i, g, kind, intensity, outer)


open(os.path.join(root, "Assets/Global.unity"), "w").write(
    hdr + go(10, "Sprite", [11, 12, 13]) + tr(11, 10) + sprite + light(13, 10, 4, 0.3)
)
open(os.path.join(root, "Assets/GlobalPoint.unity"), "w").write(
    hdr
    + go(10, "Sprite", [11, 12, 13])
    + tr(11, 10)
    + sprite
    + light(13, 10, 4, 0.3)
    + go(20, "Lamp", [21, 22])
    + tr(21, 20)
    + light(22, 20, 3, 1.0, 4)
)
open(os.path.join(root, "project.godot"), "w").write(
    'config_version=5\n\n[application]\nconfig/name="lighting test"\n\n[unity_import]\nsource_unity_version="6000.0.1f1"\n\n[rendering]\nrenderer/rendering_method="gl_compatibility"\n'
)
