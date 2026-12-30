#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of "Strip Unused" (scripts and other files).

Exports the test project in tools/godot-noa/tests/strip_unused_project to a .pck with the given editor
binary (headless, no export templates needed) in several settings, lists the files inside the pack and
compares them with what must be kept and what must be left out.

  python3 tools/godot-noa/test_strip_unused.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# The export log is searched for English lines, so the editor must not pick up the language of the machine.
os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "strip_unused_project"

KEEP_SCRIPTS = {
    "res://scripts/main.gd": "main scene script (scene ext_resource)",
    "res://scripts/globals.gd": "autoload (project.godot)",
    "res://scripts/helper.gd": "preload() with a path",
    "res://scripts/enemies/enemy.gd": "global class name used in a script",
    "res://scripts/enemies/weapon.gd": "global class name used in a kept script",
    "res://scripts/levels/level_1.gd": "start of a path with a placeholder",
    "res://scripts/levels/level_2.gd": "start of a path with a placeholder",
    "res://scripts/loader/plugin_loader.gd": "preload() with a path",
    "res://scripts/loader/plugin_a.gd": "folder of a script that loads with a computed path",
    "res://scripts/mods/mod_entry.gd": "Keep Files pattern",
    "res://scripts/only_in_binary.gd": "named only inside a binary scene",
}
STRIP_SCRIPTS = {
    "res://scripts/orphans/old_experiment.gd": "nothing uses it (only an unused scene does)",
    "res://scripts/orphans/cycle_a.gd": "only used by another unused script",
    "res://scripts/orphans/cycle_b.gd": "only used by another unused script",
    "res://scripts/orphans/unused_class.gd": "class name that nobody uses",
}
KEEP_FILES = {
    "res://scenes/main.tscn": "main scene (project.godot)",
    "res://resources/theme.tres": "used by the main scene",
    "res://levels/level_1.tscn": "start of a path with a placeholder",
    "res://levels/level_2.tscn": "start of a path with a placeholder",
    "res://data/levels.json": "plain res:// path in a script",
    "res://data/fragment_1.json": "name fragment 'data/fragment_' in a script",
    "res://data/enemy_a.json": "relative file name in a script",
    "res://data/keepme.json": "Keep Files pattern",
    "res://default_bus_layout.tres": "loaded by the engine without being named",
    "res://addons/modkit/readme.json": "addons are always kept",
    # Made by tests/make_fixtures.gd: formats whose references are inside the file.
    "res://levels/binary_level.scn": "binary scene, loaded by a literal path",
    "res://art/tex_scene.png": "texture used only inside a binary scene",
    "res://resources/mat.material": "binary material, loaded by a literal path",
    "res://art/tex_material.png": "texture used only inside a binary material",
    "res://models/ship.gltf": "glTF model, loaded by a literal path",
    "res://models/textures/ship_tex.png": "external texture named only inside the glTF file",
    "res://models/crate.obj": "OBJ model, loaded by a literal path",
    "res://models/textures/crate_tex.png": "texture used by the OBJ model (named in its MTL file)",
    "res://data/blob.bin": "file in an unknown format, exported through the include filter",
    "res://data/hidden_ref.json": "path found among the readable strings of an unknown file",
}
STRIP_FILES = {
    "res://scenes/unused.tscn": "nothing uses it",
    "res://resources/old.tres": "nothing uses it",
    "res://data/unused.json": "nothing uses it",
    "res://art/tex_unused.png": "nothing uses it",
    "res://data/only_in_unused_blob.json": "named only inside a file that is left out",
}


def run(cmd, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, **kw)


def pack_files(editor, pack, workdir):
    # A clean empty project so that nothing but the pack provides files.
    empty = workdir / "empty"
    empty.mkdir(exist_ok=True)
    (empty / "project.godot").write_text("config_version=5\n")
    r = run([editor, "--headless", "--path", empty, "--script", HERE / "tests" / "check_pack.gd", "--", pack])
    found = set()
    for line in r.stdout.splitlines():
        if line.startswith("PACK:ERROR"):
            sys.exit(line)
        if line.startswith("PACK:"):
            path = line[5:]
            # Converted files are stored as .gdc / .remap entries and imported files as .import entries;
            # map them back to the project path.
            for suffix in (".remap", ".gdc", ".import"):
                if path.endswith(suffix):
                    path = path[: -len(suffix)] + (".gd" if suffix == ".gdc" else "")
                    break
            found.add(path)
    return found


def export_pack(editor, project, work, name, preset_edits):
    """Exports with the preset changed by `preset_edits`; returns (files in pack, export log)."""
    text = (PROJECT / "export_presets.cfg").read_text()
    for old, new in preset_edits.items():
        if old not in text:
            sys.exit(f"Test setup error: {old!r} not in export_presets.cfg")
        text = text.replace(old, new)
    (project / "export_presets.cfg").write_text(text)
    pack = work / f"{name}.pck"
    r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", pack])
    log = r.stdout + r.stderr
    if not pack.exists():
        sys.stdout.write(log[-3000:])
        sys.exit("Export did not produce a pack.")
    return pack_files(editor, pack, work), log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()

    everything = {**KEEP_SCRIPTS, **STRIP_SCRIPTS, **KEEP_FILES, **STRIP_FILES}
    failures = []

    def expect(label, found, keep, strip):
        for path, why in keep.items():
            if path not in found:
                failures.append(f"[{label}] MISSING in pack (must be kept: {why}): {path}")
        for path, why in strip.items():
            if path in found:
                failures.append(f"[{label}] STILL in pack (must be left out: {why}): {path}")

    def expect_all(label, found):
        for path in everything:
            if path not in found:
                failures.append(f"[{label}] MISSING in pack, nothing may be left out here: {path}")

    with tempfile.TemporaryDirectory(prefix="godot-noa-strip-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        # Scan the project, make the files that cannot be kept in the repository (images, glTF, binary
        # scenes), import again, then export.
        run([editor, "--headless", "--path", project, "--import"])
        fixtures = HERE / "tests" / "make_fixtures.gd"
        for stage in ("1", "2"):
            r = run([editor, "--headless", "--path", project, "--script", fixtures, "--", stage])
            if f"FIXTURE: stage {stage} done" not in r.stdout and "error code 0" not in r.stdout:
                sys.stdout.write((r.stdout + r.stderr)[-3000:])
                sys.exit(f"Test setup error: fixture stage {stage} failed.")
            run([editor, "--headless", "--path", project, "--import"])

        # 1. Scripts and files left out (forced, because the test project has a computed load()).
        found, log = export_pack(editor, project, work, "both", {})
        expect("scripts+files", found, {**KEEP_SCRIPTS, **KEEP_FILES}, {**STRIP_SCRIPTS, **STRIP_FILES})
        for needle in ("Left out file:", "Left out script:", "loads with a computed path"):
            if needle not in log:
                failures.append(f"[scripts+files] export log has no '{needle}' line.")

        # 2. Scripts as compressed binary tokens (the default of new presets).
        found, _ = export_pack(editor, project, work, "binary", {"script_export_mode=0": "script_export_mode=2"})
        expect("binary tokens", found, {**KEEP_SCRIPTS, **KEEP_FILES}, {**STRIP_SCRIPTS, **STRIP_FILES})

        # 3. Only scripts: files must all stay.
        # (The unused scene stays, so the script it uses stays too.)
        only_scripts = {k: v for k, v in STRIP_SCRIPTS.items() if "old_experiment" not in k}
        keep = {
            **KEEP_SCRIPTS,
            **KEEP_FILES,
            **STRIP_FILES,
            "res://scripts/orphans/old_experiment.gd": "used by a kept scene",
        }
        found, _ = export_pack(editor, project, work, "scripts_only", {"strip_unused_files=2": "strip_unused_files=0"})
        expect("scripts only", found, keep, only_scripts)

        # 4. Leave Out without Force: the computed load() makes it a report only.
        found, log = export_pack(
            editor, project, work, "noforce", {"strip_unused_files_force=true": "strip_unused_files_force=false"}
        )
        expect_all("leave out, no force", found | set(STRIP_SCRIPTS))
        for path in STRIP_FILES:
            if path not in found:
                failures.append(f"[no force] file left out although a computed load() makes that unsafe: {path}")
        if "only reported" not in log:
            failures.append("[no force] export log does not say that files are only reported.")

        # 5. Report Only: nothing left out, but the list is in the log.
        found, log = export_pack(
            editor,
            project,
            work,
            "report",
            {"strip_unused_files=2": "strip_unused_files=1", "strip_unused_scripts=true": "strip_unused_scripts=false"},
        )
        expect_all("report only", found)
        if "Unused file: res://scenes/unused.tscn" not in log:
            failures.append("[report only] export log does not list res://scenes/unused.tscn as unused.")

        # 6. Everything off: everything stays, no strip messages.
        found, log = export_pack(
            editor,
            project,
            work,
            "off",
            {"strip_unused_files=2": "strip_unused_files=0", "strip_unused_scripts=true": "strip_unused_scripts=false"},
        )
        expect_all("off", found)
        if "Left out" in log or "Unused file" in log:
            failures.append("[off] the log reports left out files although everything is off.")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("\nOK: strip analysis behaves as expected in all 6 settings.")


if __name__ == "__main__":
    main()
