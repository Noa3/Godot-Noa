#!/usr/bin/env python3
# ruff: noqa: UP031
"""How well does the file order in a .pck match the order a game reads its files?

  pck_locality.py game.pck load_order.txt [--project project_dir]

Reads the pack directory (format version 3 or 5, directory not encrypted), takes the files of the load order
file (what `--record-load-order` wrote) in that order, and walks through the pack as the game would. It prints
  - how many of the reads continue right where the last one ended (forward, no gap),
  - how many jump backwards or skip more than 64 KiB,
  - the total distance of the jumps in MiB.
On a hard disk or a cold network drive every jump is a seek; on an SSD the order matters little. A pack made
with the load order file should have nearly all reads "continuing".
Imported files (textures, meshes) are stored under .godot/imported; with --project their .import file tells
which stored file belongs to a source path. Without it, they are matched by file name.
"""

import argparse
import os
import re
import struct
import sys


def read_directory(path):
    with open(path, "rb") as f:
        head = f.read(4)
        if head != b"GDPC":
            sys.exit(f"not a pack (magic {head!r})")
        ver, major, minor, patch, flags = struct.unpack("<5I", f.read(20))
        file_base, dir_ofs = struct.unpack("<QQ", f.read(16))
        if flags & 1:
            sys.exit("directory is encrypted")
        f.seek(dir_ofs)
        (count,) = struct.unpack("<I", f.read(4))
        entries = {}
        for _ in range(count):
            (plen,) = struct.unpack("<I", f.read(4))
            name = f.read(plen).split(b"\0")[0].decode("utf-8")
            ofs, size = struct.unpack("<QQ", f.read(16))
            md5 = f.read(16).hex()
            (fl,) = struct.unpack("<I", f.read(4))
            entries["res://" + name] = (ofs + file_base, size, fl, md5)
        return entries


def stored_files_for(src, entries, project):
    """The pack entries a load of `src` reads: the file itself, or the imported file(s)."""
    out = []
    if src in entries:
        out.append(src)
    imp = None
    if project:
        p = os.path.join(project, src[len("res://") :] + ".import")
        if os.path.exists(p):
            imp = open(p).read()
    if imp is not None:
        for m in re.finditer(r'path(?:\.[a-z0-9_]+)?="(res://[^"]+)"', imp):
            if m.group(1) in entries:
                out.append(m.group(1))
    else:
        base = os.path.basename(src)
        for k in entries:
            if k.startswith("res://.godot/imported/" + base + "-"):
                out.append(k)
    return out


def walk(entries, order, project):
    """Walk the pack in load order. Returns (reads, jumps, backward jumps, jump distance in bytes).

    A read "continues" when it starts at or after the previous file's start and within the previous file's size
    plus 64 KiB (a compressed file is stored smaller than its listed size, so the end is an upper bound)."""
    prev = None  # (ofs, size)
    reads = jumps = back = 0
    dist = 0
    seen = set()
    for src in order:
        for name in stored_files_for(src, entries, project):
            if name in seen:
                continue
            seen.add(name)
            ofs, size = entries[name][:2]
            reads += 1
            if prev is not None:
                gap = ofs - (prev[0] + prev[1])
                if ofs < prev[0] or gap > 64 * 1024:
                    jumps += 1
                    back += ofs < prev[0]
                    dist += abs(ofs - prev[0])
            prev = (ofs, size)
    return reads, jumps, back, dist


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pck")
    ap.add_argument("order")
    ap.add_argument("--project")
    args = ap.parse_args()
    entries = read_directory(args.pck)
    order = [ln.strip() for ln in open(args.order) if ln.strip().startswith("res://")]
    reads, jumps, back, dist = walk(entries, order, args.project)
    print(
        "reads: %d, continuing: %d, jumps (backwards or > 64 KiB): %d (%d backwards), jump distance: %.1f MiB, pack: %.1f MiB"
        % (reads, max(0, reads - 1 - jumps), jumps, back, dist / 1048576, os.path.getsize(args.pck) / 1048576)
    )


if __name__ == "__main__":
    main()
