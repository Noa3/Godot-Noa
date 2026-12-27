#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of the "Convert Grey Textures" export option.

Makes small pictures for tests/grey_textures_project, imports them lossless, exports a .pck with the option off and
on (headless, no export templates needed) and lets the engine read every texture back from the pack. A grey texture
that a material reads as linear data must come back as L8 (LA8 with alpha) with the same pixels; everything else
(colour pictures, colour slots, nodes, a mention in a script, the exclude list) must stay as it was.

  python3 tools/godot-noa/test_grey_textures.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "grey_textures_project"
SIZE = 16

# Image::Format
L8, LA8, RGB8, RGBA8 = 0, 1, 4, 5


def run(cmd, env=None, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=300, **kw)
    except subprocess.TimeoutExpired as e:
        sys.exit(f"Timed out after 300 s: {' '.join(str(c) for c in cmd)}\n{(e.stdout or b'')[-1500:]}")


def png(path, grey, alpha):
    """RGB or RGBA picture, the same formula as check.gd."""
    rows = []
    for y in range(SIZE):
        row = bytearray([0])
        for x in range(SIZE):
            v = (x * 16 + y * 3) % 256
            px = [v, v, v] if grey else [v, (y * 9) % 256, (x * 5) % 256]
            if alpha:
                px.append((x * 7 + y * 11) % 200 + 40)
            row += bytes(px)
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6 if alpha else 2, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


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

    with tempfile.TemporaryDirectory(prefix="godot-noa-grey-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (work / "home").mkdir()

        pictures = {
            "grey_rough": (True, False),
            "grey_alpha": (True, True),
            "colour_rough": (False, False),
            "grey_excluded": (True, False),
            "grey_script": (True, False),
            "grey_srgb": (True, False),
            "grey_node": (True, False),
        }
        for name, (grey, alpha) in pictures.items():
            png(project / f"{name}.png", grey, alpha)
        run([editor, "--headless", "--path", project, "--import"], env=env)
        # Give one texture a mipmap chain.
        for name in pictures:
            imp = project / f"{name}.png.import"
            text = imp.read_text()
            if name == "grey_rough":
                text = text.replace("mipmaps/generate=false", "mipmaps/generate=true")
            imp.write_text(text)
            st = imp.stat()
            os.utime(imp, (st.st_atime + 10, st.st_mtime + 10))
        run([editor, "--headless", "--path", project, "--import"], env=env)
        before = tree_hash(project)

        def export(name, enabled):
            (project / "export_presets.cfg").write_text(
                '[preset.0]\n\nname="Pack"\nplatform="Linux"\nrunnable=false\nexport_filter="all_resources"\n'
                'include_filter=""\nexclude_filter=""\nexport_path=""\nscript_export_mode=0\n\n[preset.0.options]\n\n'
                f'godot_noa/convert_grey_textures={"true" if enabled else "false"}\n'
                'godot_noa/convert_grey_textures_exclude="grey_excluded.png"\n'
                "godot_noa/strip_unused_files=0\n"
            )
            pack = work / f"{name}.pck"
            r = run([editor, "--headless", "--path", project, "--export-pack", "Pack", pack], env=env)
            check(pack.exists(), f"{name}: no pack was written\n{(r.stdout + r.stderr)[-1500:]}")
            report = ""
            for line in (r.stdout + r.stderr).splitlines():
                if "Convert Grey Textures" in line or line.startswith("  ") or line.startswith("Grey textures") or line.startswith("Left as"):
                    report += line + "\n"
            r2 = run([editor, "--headless", "--main-pack", pack], env=env)
            return results(r2.stdout), report, r2

        off, _, r_off = export("off", False)
        on, report, r_on = export("on", True)
        print(report)

        check(len(off) == len(pictures), "option off: not every texture could be read:\n" + (r_off.stdout + r_off.stderr)[-1500:])
        check(len(on) == len(pictures), "option on: not every texture could be read:\n" + (r_on.stdout + r_on.stderr)[-1500:])
        for name, (grey, alpha) in pictures.items():
            if name in off:
                check(int(off[name]["format"]) == (RGBA8 if alpha else RGB8), f"off: {name} should be as imported, got {off[name]}")
                check(off[name]["pixels"] == "same", f"off: {name} pixels differ")
            if name in on:
                check(on[name]["pixels"] == "same", f"on: {name} pixels differ: {on[name]}")

        def fmt(name):
            return int(on[name]["format"]) if name in on else -1

        check(fmt("grey_rough") == L8, f"grey_rough should be L8, got {fmt('grey_rough')}")
        if "grey_rough" in on:
            check(on["grey_rough"]["levels"] == off["grey_rough"]["levels"] and int(on["grey_rough"]["levels"]) > 1, "grey_rough lost its mipmaps")
        check(fmt("grey_alpha") == LA8, f"grey_alpha should be LA8, got {fmt('grey_alpha')}")
        check(fmt("colour_rough") == RGB8, "colour picture must stay RGB8")
        check(fmt("grey_excluded") == RGB8, "excluded texture must stay RGB8")
        check(fmt("grey_script") == RGB8, "texture mentioned in a script must stay RGB8")
        check(fmt("grey_srgb") == RGB8, "texture that is also a colour (albedo) must stay RGB8")
        check(fmt("grey_node") == RGB8, "texture used by a node must stay RGB8")
        check("2 grey textures stored as one channel" in report, "report does not name the 2 converted textures:\n" + report)
        # What was held back is listed with the reason, so a developer sees what could be gained.
        for name, why in (("grey_srgb", "also used"), ("grey_script", "named in a script"), ("grey_node", "node")):
            check(f"{name}.png" in report, f"report does not list {name} as held back:\n{report}")
        check("could be stored as one channel" in report, "report has no held back section")
        check(tree_hash(project) == before, "project files changed during the export")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("\nOK: grey textures are converted only where it is exact, everything else is untouched.")


if __name__ == "__main__":
    main()
