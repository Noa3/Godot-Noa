#!/usr/bin/env python3
"""Packs a project folder into a PCK (format 2, uncompressed) without needing an editor.

Export templates cannot run a project folder (no --path, no --main-pack), but they load "<binary name>.pck"
next to the binary. This is enough for small test projects made of text files (project.godot, .tscn, .gd).
Usage: make_test_pck.py <project folder> <out.pck>
"""

import hashlib
import struct
import sys
from pathlib import Path


def main():
    src = Path(sys.argv[1])
    out = Path(sys.argv[2])
    files = sorted(p for p in src.rglob("*") if p.is_file() and ".godot" not in p.parts)
    entries = []
    blob = bytearray()
    for p in files:
        data = p.read_bytes()
        rel = "res://" + p.relative_to(src).as_posix()
        entries.append((rel.encode("utf-8"), len(blob), len(data), hashlib.md5(data).digest()))
        blob += data
        blob += b"\0" * ((-len(blob)) % 16)
    header = struct.pack("<IIIIII", 0x43504447, 2, 4, 9, 0, 0)
    dir_size = 4 + sum(4 + len(e[0]) + ((-len(e[0])) % 4) + 8 + 8 + 16 + 4 for e in entries)
    file_base = len(header) + 8 + 16 * 4 + dir_size
    file_base += (-file_base) % 16
    buf = bytearray(header)
    buf += struct.pack("<Q", file_base)
    buf += b"\0" * 64
    buf += struct.pack("<I", len(entries))
    for path, ofs, size, md5 in entries:
        pad = (-len(path)) % 4
        buf += struct.pack("<I", len(path) + pad) + path + b"\0" * pad
        buf += struct.pack("<QQ", ofs, size) + md5 + struct.pack("<I", 0)
    buf += b"\0" * (file_base - len(buf))
    out.write_bytes(bytes(buf) + bytes(blob))


main()
