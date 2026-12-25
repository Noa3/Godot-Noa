#!/usr/bin/env python3
"""Godot-Noa: show where the size of an exported game goes.

Measure first, then optimize: this prints a breakdown for

  * Android packages (.apk / .aab / .aar): native libraries per architecture, code (dex), resources,
    assets (the game's .pck), signature, other.
  * Web exports (a folder, or the exported .html file): every file with its size, its size when gzip
    compressed (what a server with compression sends), and, if the `brotli` Python module or the
    `brotli` command is available, with brotli.
  * Any other file or folder: a plain size list.

Nothing is modified. Example:

  python3 tools/godot-noa/measure_export_size.py MyGame.apk
  python3 tools/godot-noa/measure_export_size.py build/web/index.html
"""

import argparse
import gzip
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path


def mb(n):
    return f"{n / 1e6:8.2f} MB"


def table(rows, total, headers):
    width = max([len(r[0]) for r in rows] + [len(headers[0])])
    print(f"{headers[0]:<{width}}  " + "  ".join(f"{h:>11}" for h in headers[1:]))
    print("-" * (width + 2 + 13 * (len(headers) - 1)))
    for r in rows:
        print(f"{r[0]:<{width}}  " + "  ".join(f"{c:>11}" for c in r[1:]))
    print("-" * (width + 2 + 13 * (len(headers) - 1)))
    print(total)


def classify_zip_entry(name):
    if name.startswith("lib/") and name.endswith(".so"):
        parts = name.split("/")
        return f"native libraries ({parts[1]})" if len(parts) > 2 else "native libraries"
    if name.startswith("base/lib/") and name.endswith(".so"):
        return f"native libraries ({name.split('/')[2]})"
    if name.endswith(".dex"):
        return "code (dex)"
    if name == "resources.arsc" or name.startswith("res/") or name.startswith("base/res/"):
        return "Android resources (icons, strings)"
    if name.startswith("assets/") or name.startswith("base/assets/"):
        return "assets (game data, .pck)"
    if name.startswith("META-INF/") or name.startswith("BUNDLE-METADATA/"):
        return "signature / metadata"
    return "other"


def report_zip(path):
    with zipfile.ZipFile(path) as z:
        groups = {}
        biggest = []
        for info in z.infolist():
            if info.is_dir():
                continue
            g = classify_zip_entry(info.filename)
            stored, raw = groups.get(g, (0, 0))
            groups[g] = (stored + info.compress_size, raw + info.file_size)
            biggest.append((info.compress_size, info.file_size, info.filename))
    total_stored = sum(v[0] for v in groups.values())
    total_raw = sum(v[1] for v in groups.values())
    rows = []
    for g, (stored, raw) in sorted(groups.items(), key=lambda kv: -kv[1][0]):
        rows.append((g, mb(stored), mb(raw), f"{100 * stored / max(total_stored, 1):5.1f} %"))
    print(f"\n{path.name}: {mb(path.stat().st_size).strip()} on disk\n")
    table(
        rows,
        f"{'sum of entries':<30} {mb(total_stored).strip()} stored, {mb(total_raw).strip()} unpacked",
        ("Part", "in package", "unpacked", "share"),
    )
    print("\nLargest entries:")
    for stored, raw, name in sorted(biggest, reverse=True)[:8]:
        print(f"  {mb(stored)}  ({mb(raw).strip()} unpacked)  {name}")
    print(
        "\nHints: more than one native architecture? Untick the ones you do not ship (Export > Architectures)."
        "\n       Big 'native libraries' share? Build a slim template (docs/godot-noa/SLIM_EXPORT.md)."
        "\n       Big 'assets' share? Look at texture compression, audio formats and unused files, not at scripts."
    )


def brotli_size(data):
    try:
        import brotli  # type: ignore

        return len(brotli.compress(data, quality=11))
    except ImportError:
        pass
    exe = shutil.which("brotli")
    if exe:
        out = subprocess.run([exe, "-c", "-q", "11"], input=data, capture_output=True, check=True)
        return len(out.stdout)
    return None


def report_dir(root, files):
    rows = []
    total = total_gz = total_br = 0
    have_br = True
    for f in sorted(files, key=lambda p: -p.stat().st_size):
        data = f.read_bytes()
        size = len(data)
        already = data[:2] == b"\x1f\x8b"
        gz = size if already else len(gzip.compress(data, 9))
        br = None if already else brotli_size(data)
        if br is None and not already:
            have_br = False
        total += size
        total_gz += min(gz, size)
        total_br += br if br is not None else min(gz, size)
        label = str(f.relative_to(root)) + ("  (already gzip-packed)" if already else "")
        rows.append((label, mb(size), mb(min(gz, size)), mb(br) if br is not None else "-"))
    print(f"\n{root}\n")
    table(
        rows,
        f"{'sum':<30} {mb(total).strip()} plain, {mb(total_gz).strip()} gzip"
        + (f", {mb(total_br).strip()} brotli" if have_br else ""),
        ("File", "plain", "gzip", "brotli"),
    )
    print(
        "\nHints: a server without compression sends the 'plain' column. Tick 'Godot Noa > Compress Download' in"
        "\n       the Web export preset to ship the gzip column on any host; servers that compress (brotli) on the fly"
        "\n       already give you the last column. The .wasm is the engine, the .pck is your game."
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("path", help="Exported .apk/.aab/.aar, web export folder or .html file, or any file/folder.")
    path = Path(ap.parse_args().path).resolve()
    if not path.exists():
        sys.exit(f"{path} does not exist")
    if path.is_file() and path.suffix.lower() in (".apk", ".aab", ".aar", ".zip"):
        report_zip(path)
    elif path.is_file() and path.suffix.lower() == ".html":
        stem = path.stem
        report_dir(path.parent, [p for p in path.parent.iterdir() if p.is_file() and p.name.startswith(stem)])
    elif path.is_dir():
        report_dir(path, [p for p in path.rglob("*") if p.is_file()])
    else:
        report_dir(path.parent, [path])


if __name__ == "__main__":
    main()
