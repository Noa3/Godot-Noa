#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of the "Lower Texture Resolution" export option.

Exports tests/texture_scale_project to .pck files with the given editor binary (headless, no export templates needed)
with the option off, at half, quarter and a maximum size, for 3D textures only and for all textures, and checks with
the engine what a game sees: the size a texture reports, the pixels stored, normal maps, the exceptions (exclude
list and the per-texture setting in the import dialog) and that the project files stay as they were.

  python3 tools/godot-noa/test_texture_scale.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

# The export log is searched for English lines, so the editor must not pick up the language of the machine.
os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "texture_scale_project"


def run(cmd, env=None, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=300, **kw)
    except subprocess.TimeoutExpired as e:
        sys.exit(f"Timed out after 300 s: {' '.join(str(c) for c in cmd)}\n{(e.stdout or b'')[-1500:]}")


def tree_hash(root):
    h = hashlib.md5()
    for p in sorted(root.rglob("*")):
        if p.is_file() and ".godot" not in p.parts and p.name != "export_presets.cfg":
            h.update(str(p.relative_to(root)).encode())
            h.update(p.read_bytes())
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    def check(cond, message):
        if not cond:
            failures.append(message)

    with tempfile.TemporaryDirectory(prefix="godot-noa-texscale-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (work / "home").mkdir()
        (work / "empty").mkdir()
        (work / "empty" / "project.godot").write_text("config_version=5\n")

        run([editor, "--headless", "--path", project, "--import"], env=env)
        r = run(
            [editor, "--headless", "--path", project, "--script", HERE / "tests" / "make_scale_fixtures.gd"], env=env
        )
        if "FIXTURE: texture scale done" not in r.stdout:
            sys.stdout.write((r.stdout + r.stderr)[-3000:])
            sys.exit("Test setup error: fixtures were not made.")
        run([editor, "--headless", "--path", project, "--import"], env=env)

        def set_import(name, edits):
            imp = project / f"{name}.png.import"
            text = imp.read_text()
            for old, new in edits.items():
                if old not in text:
                    sys.exit(f"Test setup error: {old!r} not in {imp.name}")
                text = text.replace(old, new)
            imp.write_text(text)
            # The editor only reimports when the .import file looks newer than what it saw: make it newer.
            later = time.time() + 10
            os.utime(imp, (later, later))
            for old in (project / ".godot" / "imported").glob(f"{Path(name).name}.png-*"):
                old.unlink()

        mips = {"mipmaps/generate=false": "mipmaps/generate=true"}
        set_import("vram_mips", {"compress/mode=0": "compress/mode=2", **mips})
        set_import("lossless_mips", mips)
        set_import("normal_2d", {"compress/normal_map=0": "compress/normal_map=1"})
        set_import(
            "keep_me",
            {"compress/mode=0": "compress/mode=2", **mips, "export/lower_resolution=0": "export/lower_resolution=1"},
        )
        set_import("force_eighth", {**mips, "export/lower_resolution=0": "export/lower_resolution=4"})
        set_import("folder/excluded", {"compress/mode=0": "compress/mode=2", **mips})
        run([editor, "--headless", "--path", project, "--import"], env=env)
        before = tree_hash(project)

        def export(name, options):
            text = (PROJECT / "export_presets.cfg").read_text()
            for key, value in options.items():
                old = [line for line in text.splitlines() if line.startswith(key + "=")]
                if not old:
                    sys.exit(f"Test setup error: {key} not in export_presets.cfg")
                text = text.replace(old[0], f"{key}={value}")
            (project / "export_presets.cfg").write_text(text)
            pack = work / f"{name}.pck"
            r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", pack], env=env)
            if not pack.exists():
                sys.stdout.write((r.stdout + r.stderr)[-3000:])
                sys.exit(f"Export {name} did not produce a pack.")
            return pack, r.stdout + r.stderr

        def read(pack):
            r = run(
                [
                    editor,
                    "--headless",
                    "--path",
                    work / "empty",
                    "--script",
                    HERE / "tests" / "check_scale.gd",
                    "--",
                    pack,
                ],
                env=env,
            )
            rows = {}
            for line in r.stdout.splitlines():
                if line.startswith("PACK:ERROR"):
                    failures.append(f"engine could not load {pack.name}: {line}")
                if line.startswith("CTEX:") and line.count(":") >= 6:
                    parts = line.split(":", 7)
                    rows[parts[1]] = parts[2:]
            if len(rows) != 8:
                sys.stdout.write(r.stdout[-3000:])
                sys.exit(f"Test setup error: {pack.name} does not hold all 8 textures.")
            return rows

        def px(row):
            return row[1]  # Pixels stored.

        ALL = {
            "godot_noa/texture_scale_scope": 1,
            "godot_noa/texture_scale_exclude": '"res://folder/*"',
        }

        orig_pack, _ = export("orig", {})
        orig = read(orig_pack)
        sizes = {k: v[0] for k, v in orig.items()}
        check(sizes["vram_mips"] == "1024x512", f"original size of vram_mips is {sizes.get('vram_mips')}")
        check(px(orig["vram_mips"]) == "1024x512", "option off must keep the pixels")

        # Half, 3D textures only: the ones with mipmaps are halved, the 2D ones stay.
        half_pack, log = export("half", {"godot_noa/texture_scale": 1})
        half = read(half_pack)
        check(px(half["vram_mips"]) == "512x256", f"half: vram_mips pixels {px(half['vram_mips'])}")
        check(px(half["lossless_mips"]) == "512x512", f"half: lossless_mips pixels {px(half['lossless_mips'])}")
        check(px(half["flat_2d"]) == "1024x1024", "half, 3D only: a texture without mipmaps must stay")
        check(px(half["normal_2d"]) == "1024x1024", "half, 3D only: a normal map without mipmaps must stay")
        check(px(half["keep_me"]) == "1024x1024", "keep_me must stay")
        check(px(half["force_eighth"]) == "128x128", f"force_eighth must be an eighth: {px(half['force_eighth'])}")
        check(px(half["folder/excluded"]) == "512x512", "half: folder/excluded is not excluded in this export")
        for k in orig:
            check(half[k][0] == orig[k][0], f"half: {k} reports {half[k][0]} instead of {orig[k][0]}")
        check(
            int(half["vram_mips"][3]) < int(orig["vram_mips"][3]) * 0.4,
            "half: vram_mips file should be about a quarter",
        )
        check(
            "Lower Texture Resolution" in log or "textures stored smaller" in log, "the report is missing from the log"
        )

        # Quarter, all textures, with an exclude list: 2D ones are re-encoded smaller, the normal map stays unit length.
        quarter_pack, log_q = export("quarter", {"godot_noa/texture_scale": 2, **ALL})
        quarter = read(quarter_pack)
        check(px(quarter["flat_2d"]) == "256x256", f"quarter: flat_2d pixels {px(quarter['flat_2d'])}")
        check(px(quarter["normal_2d"]) == "256x256", f"quarter: normal_2d pixels {px(quarter['normal_2d'])}")
        check(px(quarter["small"]) == "128x128", "quarter: a texture below the minimum size must stay")
        check(px(quarter["folder/excluded"]) == "1024x1024", "quarter: excluded folder must stay")
        check(px(quarter["keep_me"]) == "1024x1024", "quarter: keep_me must stay")
        check(px(quarter["force_eighth"]) == "128x128", "quarter: per-texture setting wins")
        check(px(quarter["vram_mips"]) == "256x128", f"quarter: vram_mips pixels {px(quarter['vram_mips'])}")
        for k in orig:
            check(quarter[k][0] == orig[k][0], f"quarter: {k} reports {quarter[k][0]} instead of {orig[k][0]}")
        unit = float(quarter["normal_2d"][4])
        check(unit > 0.95, f"quarter: normal map must stay unit length (share {unit})")

        # A maximum size.
        max_pack, _ = export(
            "max", {"godot_noa/texture_scale": 4, "godot_noa/texture_max_size": 256, "godot_noa/texture_min_size": 64}
        )
        mx = read(max_pack)
        check(px(mx["vram_mips"]) == "256x128", f"max 256: vram_mips pixels {px(mx['vram_mips'])}")
        check(px(mx["lossless_mips"]) == "256x256", f"max 256: lossless_mips pixels {px(mx['lossless_mips'])}")
        check(px(mx["small"]) == "128x128", "max 256: a small texture must stay")

        # The second export of the all-textures case comes from the cache and must give the same file.
        quarter2, _ = export("quarter2", {"godot_noa/texture_scale": 2, **ALL})
        check(
            quarter_pack.read_bytes() == quarter2.read_bytes(), "the export from the cache differs from the first one"
        )
        nocache, _ = export("nocache", {"godot_noa/texture_scale": 2, "godot_noa/texture_scale_cache": "false", **ALL})
        check(quarter_pack.read_bytes() == nocache.read_bytes(), "the export without cache differs")

        # Off again: the same bytes as the very first export.
        again, _ = export("again", {})
        check(orig_pack.read_bytes() == again.read_bytes(), "option off must give the same pack as before")

        check(tree_hash(project) == before, "the project files were changed by the export")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("\nAll texture scale checks passed.")


if __name__ == "__main__":
    main()
