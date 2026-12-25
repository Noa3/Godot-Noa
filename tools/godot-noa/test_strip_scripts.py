#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of "Strip Unused Scripts".

Exports the test project in tools/godot-noa/tests/strip_scripts_project to a .pck with the given
editor binary (headless, no export templates needed), lists the scripts inside the pack and compares
them with what must be kept and what must be left out.

  python3 tools/godot-noa/test_strip_scripts.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent

MUST_KEEP = {
    "res://scripts/main.gd": "main scene script (scene ext_resource)",
    "res://scripts/globals.gd": "autoload (project.godot)",
    "res://scripts/helper.gd": "preload() with a path",
    "res://scripts/enemies/enemy.gd": "global class name used in a script",
    "res://scripts/enemies/weapon.gd": "global class name used in a kept script",
    "res://scripts/levels/level_1.gd": "start of a path with a placeholder",
    "res://scripts/levels/level_2.gd": "start of a path with a placeholder",
    "res://scripts/loader/plugin_loader.gd": "preload() with a path",
    "res://scripts/loader/plugin_a.gd": "folder of a script that loads with a computed path",
    "res://addons/modkit/mod_entry.gd": "Keep Scripts pattern",
    "res://scripts/only_in_binary.gd": "named only inside a binary scene (levels/binary_level.scn)",
}
MUST_STRIP = {
    "res://scripts/orphans/old_experiment.gd": "nothing uses it",
    "res://scripts/orphans/cycle_a.gd": "only used by another unused script",
    "res://scripts/orphans/cycle_b.gd": "only used by another unused script",
    "res://scripts/orphans/unused_class.gd": "class name that nobody uses",
}


def run(cmd, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, **kw)


def pack_scripts(editor, pack, workdir):
    # A clean empty project so that nothing but the pack provides files.
    empty = workdir / "empty"
    empty.mkdir(exist_ok=True)
    (empty / "project.godot").write_text("config_version=5\n")
    r = run([editor, "--headless", "--path", empty, "--script", HERE / "tests" / "check_pack.gd", "--", pack])
    sys.stdout.write(r.stdout[-2000:])
    found = set()
    for line in r.stdout.splitlines():
        if line.startswith("PACK:ERROR"):
            sys.exit(line)
        if line.startswith("PACK:"):
            path = line[5:]
            # Scripts may be stored as .gdc (binary tokens) with a remap file.
            for suffix in (".gd.remap", ".gdc", ".gd"):
                if path.endswith(suffix):
                    path = path[: -len(suffix)] + ".gd"
                    break
            found.add(path)
    return found


def export_pack(editor, project, work, name, preset_edits):
    """Exports the project with the preset changed by `preset_edits` and returns (scripts in pack, log)."""
    presets = project / "export_presets.cfg"
    text = (HERE / "tests" / "strip_scripts_project" / "export_presets.cfg").read_text()
    for old, new in preset_edits.items():
        if old not in text:
            sys.exit(f"Test setup error: {old!r} not in export_presets.cfg")
        text = text.replace(old, new)
    presets.write_text(text)
    pack = work / f"{name}.pck"
    r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", pack])
    log = r.stdout + r.stderr
    sys.stdout.write(log[-1500:])
    if not pack.exists():
        sys.exit("Export did not produce a pack.")
    return pack_scripts(editor, pack, work), log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()

    with tempfile.TemporaryDirectory(prefix="godot-noa-strip-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(HERE / "tests" / "strip_scripts_project", project)

        # Scan the project (class cache, uids), add a binary scene that is the only link to one script, scan again.
        run([editor, "--headless", "--path", project, "--import"])
        r = run([editor, "--headless", "--path", project, "--script", HERE / "tests" / "make_fixtures.gd"])
        if "FIXTURE: binary scene saved, error code 0" not in r.stdout:
            sys.exit("Could not create the binary scene fixture:\n" + r.stdout[-1500:] + r.stderr[-1500:])
        run([editor, "--headless", "--path", project, "--import"])
        # Scripts as text, and as compressed binary tokens (the default of new presets).
        found_text, log = export_pack(editor, project, work, "text", {})
        found_binary, _ = export_pack(editor, project, work, "binary", {"script_export_mode=0": "script_export_mode=2"})
        # Option off: nothing may be left out.
        found_off, log_off = export_pack(
            editor, project, work, "off", {"strip_unused_scripts=true": "strip_unused_scripts=false"}
        )

    failures = []
    for label, found in (("text", found_text), ("binary tokens", found_binary)):
        for path, why in MUST_KEEP.items():
            if path not in found:
                failures.append(f"[{label}] MISSING in pack (must be kept: {why}): {path}")
        for path, why in MUST_STRIP.items():
            if path in found:
                failures.append(f"[{label}] STILL in pack (must be left out: {why}): {path}")
    for path in list(MUST_KEEP) + list(MUST_STRIP):
        if path not in found_off:
            failures.append(f"[option off] MISSING in pack, nothing may be left out: {path}")
    if "Left out" not in log:
        failures.append("Export log has no 'Left out' report lines.")
    if "loads with a computed path" not in log:
        failures.append("Export log has no warning about the computed load() path.")
    if "Left out" in log_off:
        failures.append("Option off, but the export log reports left out scripts.")

    print(f"\nScripts in pack: text {len(found_text)}, binary {len(found_binary)}, option off {len(found_off)}")
    if failures:
        print("\nFAILED:")
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("OK: strip analysis behaves as expected.")


if __name__ == "__main__":
    main()
