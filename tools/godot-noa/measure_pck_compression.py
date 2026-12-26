#!/usr/bin/env python3
"""Godot-Noa: how much would lossless compression save inside an exported .pck?

Reads the file list of a .pck (or a self-contained executable with an embedded pack), compresses every file
with Zstandard at a few levels and prints, per file type, the size before and after and how fast it unpacks.
Nothing is written, the pack is not changed. Packs with an encrypted directory cannot be read; encrypted
files are counted but not compressed.

  python3 tools/godot-noa/measure_pck_compression.py game.pck
  python3 tools/godot-noa/measure_pck_compression.py game.pck --levels 1 3 9 19 --min-saving 15

Needs `pip install zstandard`.
"""

import argparse
import struct
import sys
import time
from collections import defaultdict
from pathlib import Path

try:
    import zstandard
except ImportError:
    sys.exit("This tool needs the 'zstandard' package: pip install zstandard")

MAGIC = 0x43504447  # "GDPC"
PACK_DIR_ENCRYPTED = 1
PACK_REL_FILEBASE = 2
PACK_FILE_ENCRYPTED = 1
PACK_FILE_REMOVAL = 2
PACK_FILE_COMPRESSED = 0x100  # Godot-Noa "Compress Files" (pack version 5).


def find_header(data: bytes) -> int:
    magic = struct.pack("<I", MAGIC)
    if data[:4] == magic:
        return 0
    # Self-contained executable: the pack is appended, its size is stored in the last 12 bytes.
    if data[-4:] == magic:
        size: int = struct.unpack("<Q", data[-12:-4])[0]
        start: int = len(data) - size - 8
        if data[start : start + 4] == magic:
            return start
    pos = data.rfind(magic)
    if pos < 0:
        sys.exit("No pack header found.")
    return pos


def read_pack(data: bytes):
    """Returns a list of (path, offset, size, flags) for every file in the pack."""
    start = find_header(data)
    version, _maj, _min, _patch, flags = struct.unpack_from("<IIIII", data, start + 4)
    if version not in (2, 3, 4, 5):
        sys.exit(f"Pack format version {version} is not supported by this tool.")
    if flags & PACK_DIR_ENCRYPTED:
        sys.exit("The directory of this pack is encrypted; it cannot be read here.")
    (file_base,) = struct.unpack_from("<Q", data, start + 24)
    if version >= 3 or (version == 2 and flags & PACK_REL_FILEBASE):
        file_base += start
    if version >= 3:
        (dir_offset,) = struct.unpack_from("<Q", data, start + 32)
        pos = start + dir_offset
    else:
        pos = start + 32 + 16 * 4
    (count,) = struct.unpack_from("<I", data, pos)
    pos += 4
    files = []
    for _ in range(count):
        (name_len,) = struct.unpack_from("<I", data, pos)
        pos += 4
        path = data[pos : pos + name_len].split(b"\0", 1)[0].decode("utf-8", "replace")
        pos += name_len
        offset, size = struct.unpack_from("<QQ", data, pos)
        pos += 16 + 16  # offset, size, md5
        (fflags,) = struct.unpack_from("<I", data, pos)
        pos += 4
        files.append((path, file_base + offset, size, fflags))
    return files


def human(n: float) -> str:
    for unit in ("B", "KiB", "MiB", "GiB"):
        if abs(n) < 1024 or unit == "GiB":
            return f"{n:.0f} {unit}" if unit == "B" else f"{n:.1f} {unit}"
        n /= 1024
    return str(n)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack", type=Path, help="A .pck file or an executable with an embedded pack.")
    ap.add_argument("--levels", type=int, nargs="+", default=[1, 3, 9, 19], help="Zstandard levels to try.")
    ap.add_argument(
        "--min-saving",
        type=float,
        default=10.0,
        help="A file counts as 'worth compressing' when it shrinks by at least this many percent (default 10).",
    )
    ap.add_argument("--min-size", type=int, default=1024, help="Ignore files smaller than this many bytes.")
    args = ap.parse_args()

    data = args.pack.read_bytes()
    files = read_pack(data)
    levels = args.levels
    compressors = {lv: zstandard.ZstdCompressor(level=lv) for lv in levels}
    decompressor = zstandard.ZstdDecompressor()
    ref = levels[min(1, len(levels) - 1)]  # Level used for the decompression speed and the summary.

    by_type = defaultdict(lambda: {"files": 0, "raw": 0, "comp": {lv: 0 for lv in levels}, "ref_time": 0.0})
    total_raw = 0
    encrypted = 0
    already = 0
    already_size = 0
    encrypted_size = 0
    worth_raw = 0
    worth_comp = {lv: 0 for lv in levels}
    worth_files = 0
    small_raw = 0
    start = time.time()

    for path, offset, size, flags in files:
        if flags & PACK_FILE_REMOVAL:
            continue
        total_raw += size
        if flags & PACK_FILE_COMPRESSED:
            already += 1
            already_size += size
            continue
        if flags & PACK_FILE_ENCRYPTED:
            encrypted += 1
            encrypted_size += size
            continue
        if size < args.min_size:
            small_raw += size
            continue
        ext = Path(path).suffix.lower() or "(none)"
        blob = data[offset : offset + size]
        entry = by_type[ext]
        entry["files"] += 1
        entry["raw"] += size
        sizes = {}
        for lv in levels:
            sizes[lv] = len(compressors[lv].compress(blob))
            entry["comp"][lv] += sizes[lv]
        # Time to unpack the reference level (best of 2 to skip start-up noise).
        packed = compressors[ref].compress(blob)
        best = None
        for _ in range(2):
            t = time.perf_counter()
            decompressor.decompress(packed, max_output_size=size)
            dt = time.perf_counter() - t
            best = dt if best is None else min(best, dt)
        entry["ref_time"] += best
        if 100.0 * (size - sizes[ref]) / size >= args.min_saving:
            worth_files += 1
            worth_raw += size
            for lv in levels:
                worth_comp[lv] += sizes[lv]

    print(
        f"{args.pack.name}: {len(files)} files, {human(total_raw)} in the pack ({time.time() - start:.0f} s to measure)"
    )
    if already:
        print(
            f"  {already} files ({human(already_size)} unpacked) are already stored compressed (Compress Files) and were not measured."
        )
    if encrypted:
        print(
            f"  {encrypted} encrypted files ({human(encrypted_size)}) were not measured (encrypted data does not compress)."
        )
    if small_raw:
        print(f"  Files under {args.min_size} bytes ({human(small_raw)} together) were not measured.")
    print()
    head = (
        f"{'type':<14}{'files':>6}{'size':>11}"
        + "".join(f"{'zstd ' + str(lv):>10}" for lv in levels)
        + f"{'unpack MB/s':>13}"
    )
    print(head)
    print("-" * len(head))
    rows = sorted(by_type.items(), key=lambda kv: -kv[1]["raw"])
    for ext, e in rows:
        line = f"{ext:<14}{e['files']:>6}{human(e['raw']):>11}"
        for lv in levels:
            saving = 100.0 * (e["raw"] - e["comp"][lv]) / e["raw"]
            line += f"{saving:>9.0f}%"
        mbs = (e["raw"] / 1e6) / e["ref_time"] if e["ref_time"] > 0 else float("inf")
        line += f"{mbs:>13.0f}"
        print(line)
    print()
    print(f"Percent = how much smaller the files of that type get. Unpack speed is for zstd {ref}, one core.")
    measured_raw = sum(e["raw"] for e in by_type.values())
    if measured_raw:
        print()
        print(f"Everything measured ({human(measured_raw)}):")
        for lv in levels:
            c = sum(e["comp"][lv] for e in by_type.values())
            print(
                f"  zstd {lv:>2}: {human(c)}  (saves {human(measured_raw - c)}, {100.0 * (measured_raw - c) / measured_raw:.0f}%)"
            )
        print()
        print(f"Only the {worth_files} files that shrink by at least {args.min_saving:.0f}% ({human(worth_raw)}):")
        for lv in levels:
            c = worth_comp[lv]
            if worth_raw:
                print(
                    f"  zstd {lv:>2}: saves {human(worth_raw - c)} ({100.0 * (worth_raw - c) / worth_raw:.0f}% of those files)"
                )
        if total_raw:
            print(f"  = {100.0 * (worth_raw - worth_comp[ref]) / total_raw:.0f}% of the whole pack at zstd {ref}.")


if __name__ == "__main__":
    main()
