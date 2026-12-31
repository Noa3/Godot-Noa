#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of the "Compress Lossless Textures" export option.

Makes small pictures for tests/vram_compress_project, imports them lossless with mipmaps, exports a .pck with the
option off, on, and on with a limit that nothing can meet (headless, no export templates needed) and lets the engine
read every texture back from the pack. A smooth colour picture, a normal map, a data map and an HDR sky must come back
VRAM compressed; noise (error above the limit), a picture that is not a multiple of 4 pixels, a texture used by a node
and an excluded one must stay lossless. With the tiny limit nothing may be compressed, and the report must name the
textures that were kept with the reason.

  python3 tools/godot-noa/test_vram_compress.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import hashlib
import math
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "vram_compress_project"
SIZE = 64


def run(cmd, env=None, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=600, **kw)
    except subprocess.TimeoutExpired as e:
        sys.exit(f"Timed out: {' '.join(str(c) for c in cmd)}\n{(e.stdout or b'')[-1500:]}")


def png(path, w, h, pixel):
    rows = []
    for y in range(h):
        row = bytearray([0])
        for x in range(w):
            row += bytes(pixel(x, y))
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def smooth(x, y):
    return (40 + x * 2, 60 + y * 2, 120 + (x + y) // 2)


def normal(x, y):
    nx = 0.4 * math.sin(x / 10.0)
    ny = 0.4 * math.cos(y / 12.0)
    nz = math.sqrt(1 - nx * nx - ny * ny)
    return (int((nx * 0.5 + 0.5) * 255), int((ny * 0.5 + 0.5) * 255), int((nz * 0.5 + 0.5) * 255))


def hdr(path, w=128, h=64):
    """Radiance .hdr, a smooth sky with a bright sun."""
    out = bytearray(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n" + f"-Y {h} +X {w}\n".encode())
    for y in range(h):
        for x in range(w):
            r = 0.2 + 0.6 * x / w + (30.0 if abs(x - 40) < 3 and abs(y - 20) < 3 else 0.0)
            g = 0.3 + 0.4 * y / h
            b = 0.8 - 0.3 * x / w
            m = max(r, g, b)
            e = math.frexp(m)
            scale = e[0] * 256.0 / m
            out += bytes([int(r * scale), int(g * scale), int(b * scale), e[1] + 128])
    path.write_bytes(bytes(out))


def tree_hash(root):
    h = hashlib.md5()
    for p in sorted(root.rglob("*")):
        if p.is_file() and ".godot" not in p.parts and p.name != "export_presets.cfg":
            h.update(str(p.relative_to(root)).encode())
            h.update(p.read_bytes())
    return h.hexdigest()


def results(output):
    found = {}
    for line in output.splitlines():
        if line.startswith("RESULT "):
            parts = line.split()
            found[parts[1]] = dict(p.split("=") for p in parts[2:])
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    def check(cond, message):
        if not cond:
            failures.append(message)

    with tempfile.TemporaryDirectory(prefix="godot-noa-vram-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (work / "home").mkdir()

        rng = random.Random(7)
        noise = [[(rng.randrange(256), rng.randrange(256), rng.randrange(256)) for _ in range(SIZE)] for _ in range(SIZE)]
        png(project / "colour.png", SIZE, SIZE, smooth)
        png(project / "noisy.png", SIZE, SIZE, lambda x, y: noise[y][x])
        png(project / "odd.png", 62, 62, smooth)
        png(project / "normal.png", SIZE, SIZE, normal)
        png(project / "rough.png", SIZE, SIZE, lambda x, y: (x * 3, 20 + y, 90))
        png(project / "excluded.png", SIZE, SIZE, smooth)
        png(project / "node_use.png", SIZE, SIZE, smooth)
        hdr(project / "sky.hdr")
        run([editor, "--headless", "--path", project, "--import"], env=env)
        for name in ("colour", "noisy", "odd", "normal", "rough", "excluded", "node_use"):
            imp = project / f"{name}.png.import"
            text = imp.read_text().replace("mipmaps/generate=false", "mipmaps/generate=true")
            imp.write_text(text)
            st = imp.stat()
            os.utime(imp, (st.st_atime + 10, st.st_mtime + 10))
        run([editor, "--headless", "--path", project, "--import"], env=env)
        before = tree_hash(project)

        def export(name, enabled, limit_scale=1.0, platform="Linux", mobile_format=0):
            (project / "export_presets.cfg").write_text(
                f'[preset.0]\n\nname="Pack"\nplatform="{platform}"\nrunnable=false\nexport_filter="all_resources"\n'
                'include_filter=""\nexclude_filter=""\nexport_path=""\nscript_export_mode=0\n\n[preset.0.options]\n\n'
                f"godot_noa/vram_compress_mobile_format={mobile_format}\n"
                f'godot_noa/vram_compress={"true" if enabled else "false"}\n'
                f"godot_noa/vram_compress_colour_limit={8.0 * limit_scale}\n"
                f"godot_noa/vram_compress_normal_limit={8.0 * limit_scale}\n"
                f"godot_noa/vram_compress_data_limit={max(1.0, 4.0 * limit_scale)}\n"
                f"godot_noa/vram_compress_hdr_limit={0.25 * limit_scale}\n"
                'godot_noa/vram_compress_exclude="excluded.png"\n'
                "godot_noa/strip_unused_files=0\n"
            )
            pack = work / f"{name}.pck"
            r = run([editor, "--headless", "--path", project, "--export-pack", "Pack", pack], env=env)
            check(pack.exists(), f"{name}: no pack was written\n{(r.stdout + r.stderr)[-1500:]}")
            report = ""
            for line in (r.stdout + r.stderr).splitlines():
                if "Compress Lossless Textures" in line or line.startswith("  ") or line.startswith("Kept lossless") or line.startswith("Left as"):
                    report += line + "\n"
            r2 = run([editor, "--headless", "--main-pack", pack], env=env)
            return results(r2.stdout), report, r2

        off, _, r_off = export("off", False)
        on, report, r_on = export("on", True)
        tight, report_tight, r_tight = export("tight", True, 0.01)
        astc, report_astc, r_astc = export("astc", True, platform="Android", mobile_format=0)
        etc2, report_etc2, r_etc2 = export("etc2", True, platform="Android", mobile_format=1)
        print(report)
        print(report_tight)
        print(report_astc)
        print(report_etc2)

        names = ["colour.png", "noisy.png", "odd.png", "normal.png", "rough.png", "excluded.png", "node_use.png", "sky.hdr"]
        for label, got, r in (("off", off, r_off), ("on", on, r_on), ("tight", tight, r_tight)):
            check(len(got) == len(names), f"{label}: not every texture could be read:\n" + (r.stdout + r.stderr)[-1500:])
        if len(off) == len(names):
            check(all(off[n]["compressed"] == "false" for n in names), f"option off: nothing may be compressed: {off}")
        if len(on) == len(names):
            for n in ("colour.png", "normal.png", "rough.png", "sky.hdr"):
                check(on[n]["compressed"] == "true", f"on: {n} should be VRAM compressed: {on[n]}")
            for n in ("noisy.png", "odd.png", "excluded.png", "node_use.png"):
                check(on[n]["compressed"] == "false", f"on: {n} must stay lossless: {on[n]}")
            for n in ("colour.png", "normal.png", "rough.png", "sky.hdr"):
                check(on[n]["size"] == off[n]["size"], f"on: {n} reports another size ({on[n]['size']} instead of {off[n]['size']})")
        if len(tight) == len(names):
            check(all(tight[n]["compressed"] == "false" for n in names), f"tiny limit: nothing may be compressed: {tight}")
        check("noisy.png" in report and "error above the limit" in report, "report does not list the noisy picture with the error:\n" + report)
        check("node_use.png" in report and "not known" in report, "report does not list the texture used by a node:\n" + report)
        check("odd.png" in report, "report does not list the odd sized picture:\n" + report)
        check("colour.png" in report_tight and "error above the limit" in report_tight, "tight report does not list the held back picture:\n" + report_tight)
        # Phones: ASTC 4x4 or ETC2 instead of BC; HDR has no phone format here and stays as it is.
        for label, got, fmt_range, rep in (("ASTC", astc, "ASTC 4x4", report_astc), ("ETC2", etc2, "ETC2", report_etc2)):
            if len(got) == len(names):
                for n in ("colour.png", "normal.png", "rough.png"):
                    check(got[n]["compressed"] == "true", f"{label}: {n} should be VRAM compressed: {got[n]}")
                for n in ("noisy.png", "odd.png", "excluded.png", "node_use.png", "sky.hdr"):
                    check(got[n]["compressed"] == "false", f"{label}: {n} must stay lossless: {got[n]}")
            else:
                check(False, f"{label}: not every texture could be read")
            check(fmt_range in rep, f"{label}: report does not name the format:\n{rep}")
        if len(astc) == len(names) and len(etc2) == len(names):
            check(astc["colour.png"]["format"] != etc2["colour.png"]["format"], "ASTC and ETC2 give the same image format")
        check(tree_hash(project) == before, "project files changed during the export")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("\nOK: lossless textures are compressed only within the limit, everything else is untouched.")


if __name__ == "__main__":
    main()
