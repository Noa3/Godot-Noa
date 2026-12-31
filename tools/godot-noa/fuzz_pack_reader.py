#!/usr/bin/env python3
"""Fuzz the pack reader with damaged method 3/4 chunk tables and chunk data.

Usage: python3 tools/godot-noa/fuzz_pack_reader.py --editor <editor binary> --pack <pack made with the texture transform>
       [--runs 100] [--seed 1]

Every run changes bytes inside the compressed files of the pack (chunk tables, frames, transformed streams, sizes),
or cuts the pack off, and lets the engine read every file of the damaged pack. The engine may refuse files with an
error message; it must not crash, hang or print a sanitizer report. Failures print the seed and the mutation.
"""

import argparse
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import measure_pck_compression as measure  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--editor", required=True)
    ap.add_argument("--pack", required=True)
    ap.add_argument("--runs", type=int, default=100)
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    original = Path(args.pack).read_bytes()
    # (path, offset, stored size = 16 byte header + packed size)
    entries = [
        (p, o, 16 + struct.unpack_from("<Q", original, o + 8)[0])
        for p, o, _s, fl in measure.read_pack(original)
        if fl & 0x100
    ]
    # Method 5: the shared block records are not in the directory; reach them through a file that refers to them
    # (16 byte header + 20 byte reference: distance, unpacked size, packed size, start; the record is 12 + packed bytes).
    blocks = {}
    for p, o, _s, fl in measure.read_pack(original):
        if fl & 0x100 and struct.unpack_from("<I", original, o + 4)[0] == 5:
            pos = o + struct.unpack_from("<q", original, o + 16)[0]
            blocks[pos] = (f"block@{pos}", pos, 12 + struct.unpack_from("<I", original, o + 28)[0])
    entries += list(blocks.values())
    if not entries:
        sys.exit("The pack has no compressed files.")
    rng = random.Random(args.seed)
    bad = 0
    with tempfile.TemporaryDirectory(prefix="godot-noa-fuzz-") as tmp:
        work = Path(tmp)
        (work / "home").mkdir()
        (work / "home" / "project.godot").write_text("config_version=5\n")
        for run in range(args.runs):
            data = bytearray(original)
            what = []
            kind = rng.choice(["table", "bytes", "bytes", "cut", "size"])
            path, ofs, size = rng.choice(entries)
            if kind == "table":
                # The first 64 bytes after the 16 byte header: chunk count and the table entries.
                for _ in range(rng.randint(1, 4)):
                    pos = ofs + 16 + rng.randrange(0, min(64, size - 16))
                    data[pos] = rng.randrange(256)
                    what.append(f"table byte at {pos - ofs}")
            elif kind == "bytes":
                for _ in range(rng.randint(1, 6)):
                    pos = ofs + rng.randrange(0, size)
                    data[pos] ^= 1 << rng.randrange(8)
                    what.append(f"bit flip at {pos - ofs}")
            elif kind == "size":
                pos = ofs + 8
                struct.pack_into("<Q", data, pos, rng.choice([0, 1, size, size * 2, 2**32 - 1, 2**40]))
                what.append("size field")
            else:
                data = data[: rng.randrange(len(data) // 2, len(data))]
                what.append("cut")
            f = work / f"fuzz_{run}.pck"
            f.write_bytes(bytes(data))
            try:
                r = subprocess.run(
                    [
                        str(editor),
                        "--headless",
                        "--path",
                        str(work / "home"),
                        "--script",
                        str(HERE / "tests" / "check_compress.gd"),
                        "--",
                        str(f),
                    ],
                    text=True,
                    capture_output=True,
                    timeout=120,
                )
                out = r.stdout + r.stderr
                crashed = r.returncode < 0 or r.returncode > 128 or "handle_crash" in out or "AddressSanitizer" in out
            except subprocess.TimeoutExpired:
                crashed = True
                r = None
                out = "timeout"
            if crashed:
                bad += 1
                print(
                    f"FAIL run {run} seed {args.seed}: {kind} on {path}: {what} -> {'timeout' if r is None else r.returncode}"
                )
                keep = Path(f"/tmp/fuzz_fail_{args.seed}_{run}.pck")
                keep.write_bytes(bytes(data))
                print(f"  damaged pack kept at {keep}")
            f.unlink()
    print(f"fuzz_pack_reader: {args.runs} runs, {bad} crashes or hangs")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
