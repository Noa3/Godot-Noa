#!/usr/bin/env python3
"""Godot-Noa: the export log points at HDR textures that are stored uncompressed (message only, nothing changes).

Makes an .exr picture in a copy of tests/hdr_hint_project, exports a pack and checks that the log names the picture
under "HDR Textures". Then the picture is imported as VRAM Compressed and the log must not name it any more.

  python3 tools/godot-noa/test_hdr_hint.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# The export log is searched for English lines, so the editor must not pick up the language of the machine.
os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "hdr_hint_project"


def run(cmd, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, timeout=600, **kw)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    with tempfile.TemporaryDirectory(prefix="godot-noa-hdrhint-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (work / "home").mkdir()
        r = run([editor, "--headless", "--path", project, "--script", project / "make_hdr.gd"], env=env)
        if "FIXTURE: hdr done err=0" not in r.stdout:
            sys.stdout.write((r.stdout + r.stderr)[-3000:])
            sys.exit("Test setup error: the .exr was not made.")
        run([editor, "--headless", "--path", project, "--import"], env=env)

        pack = work / "plain.pck"
        r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", pack], env=env)
        log = r.stdout + r.stderr
        if not pack.exists():
            sys.stdout.write(log[-3000:])
            sys.exit("Export did not produce a pack.")
        if not re.search(r"1 HDR textures are stored uncompressed.*\n\s+[\d.]+ MiB\s+res://sky\.exr", log):
            failures.append("the export log does not name res://sky.exr as an uncompressed HDR texture")

        # Import it as VRAM Compressed: the hint must go away.
        import_file = project / "sky.exr.import"
        text = import_file.read_text()
        if "compress/mode=0" not in text:
            failures.append("setup: sky.exr.import has no compress/mode=0")
        import_file.write_text(text.replace("compress/mode=0", "compress/mode=2"))
        os.utime(import_file, (import_file.stat().st_atime + 10, import_file.stat().st_mtime + 10))
        for old in (project / ".godot" / "imported").glob("sky.exr-*"):
            old.unlink()
        run([editor, "--headless", "--path", project, "--import"], env=env)
        pack2 = work / "vram.pck"
        r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", pack2], env=env)
        log2 = r.stdout + r.stderr
        if not pack2.exists():
            sys.stdout.write(log2[-3000:])
            sys.exit("Second export did not produce a pack.")
        if "HDR textures are stored uncompressed" in log2:
            failures.append("the hint is still given after importing the picture as VRAM Compressed")
        if pack2.stat().st_size >= pack.stat().st_size / 2:
            failures.append(
                f"VRAM compressed pack is not much smaller: {pack.stat().st_size} -> {pack2.stat().st_size}"
            )
        print(f"Pack sizes: uncompressed {pack.stat().st_size}, VRAM compressed {pack2.stat().st_size}")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("\nOK: the HDR hint appears for an uncompressed HDR texture and disappears after VRAM compression.")


if __name__ == "__main__":
    main()
