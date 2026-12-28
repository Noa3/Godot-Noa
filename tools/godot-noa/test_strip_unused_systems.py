#!/usr/bin/env python3
"""Godot-Noa: "Strip Unused Files" (Leave Out) must keep what the newer systems load without naming a path.

Exports tools/godot-noa/tests/strip_systems_project with the given editor binary (headless, no export templates
needed) as a player pack and as a dedicated server pack, with Leave Out and without Force, and checks that these stay
in the pack: files of content groups (only reached by address at run time), streamed textures (.stex), texture graph
recipes with their pictures and baked folders, world cells named by a template, files named in server.cfg, and the
server_only folder in the server pack. Real orphans must be left out. A preset from before the option existed (no
strip_unused_files key) must still export everything.

  python3 tools/godot-noa/test_strip_unused_systems.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import shutil
import sys
import tempfile
from pathlib import Path

import test_strip_unused as base  # noqa: E402  (same folder)

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "strip_systems_project"
UNITY_PROJECT = HERE / "tests" / "strip_unity_project"

# A project copied from Unity: what Unity's build and linker always keep.
UNITY_KEEP = {
    "res://main.tscn": "main scene",
    "res://Assets/Resources/hero.json": "folder Resources (loaded by name)",
    "res://Assets/Sub/Resources/ui.json": "folder Resources anywhere in the project",
    "res://Assets/StreamingAssets/data.json": "folder StreamingAssets",
    "res://Assets/Data/from_link.json": "named by a script whose type link.xml keeps",
    "res://Assets/Data/from_assembly.json": "named by a script of an assembly that link.xml keeps (My.Plugin)",
    "res://Assets/Data/from_preserve.json": "named by a script with [Preserve]",
    "res://Assets/Data/from_initializer.json": "named by a script with [RuntimeInitializeOnLoadMethod]",
}
UNITY_STRIP = {
    "res://Assets/Data/from_plain.json": "named only by a script that nothing keeps",
    "res://Assets/Other/unused.json": "nothing uses it",
}

KEEP_BOTH = {
    "res://main.tscn": "main scene",
    "res://main.gd": "script of the main scene",
    "res://art/streamed.png": "streamed texture (.stex) used by the main scene",
    "res://textures/wall.tres": "texture graph resource used by the main scene",
    "res://textures/wall.ptex": "recipe named by the texture graph (and exported through the include filter, as .ptex is not a listed file)",
    "res://art/input.png": "picture named inside the recipe",
    "res://textures/baked/albedo.png": "baked folder named by the texture graph",
    "res://world/cell_0_0_0.tscn": "world cell, named by a template with placeholders",
    "res://world/cell_1_0_0.tscn": "world cell, named by a template with placeholders",
    "res://ui/menu.tscn": "content group file with the Bundled delivery (only reached by address)",
    "res://server.cfg": "read by the server runtime without being named (exported through the include filter)",
    "res://server/extra_map.tscn": "named in server.cfg",
    "res://picker/a.tres": "named in a variable that main.gd gives to load(); this must not stop Leave Out",
}
SERVER_ONLY = {
    "res://game/server_only/arena.tscn": "main scene of the dedicated server (named in server.cfg)",
    "res://game/server_only/rules.gd": "script of the server scene",
    "res://game/server_only/arena_map.png": "picture of the server scene",
}
# Files of the Local and Remote content groups go to packs of their own, which the main export writes next to the game.
CONTENT_PACKS = {
    "res://levels/level1.tscn": "Remote content group folder (only reached by address)",
    "res://levels/level2.tscn": "Remote content group folder (only reached by address)",
    "res://bonus/gift.tscn": "Local content group folder (only reached by address)",
    "res://bonus/gift.png": "Local content group folder, used by the gift scene",
}
STRIP = {
    "res://picker/unused.tres": "nothing uses it",
    "res://orphans/unused.tscn": "nothing uses it",
    "res://orphans/unused.json": "nothing uses it",
    "res://orphans/unused.png": "nothing uses it",
    "res://art/streamed_unused.png": "streamed texture that nothing uses",
}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    def expect(label, found, keep, strip):
        for path, why in keep.items():
            if path not in found:
                failures.append(f"[{label}] MISSING in pack (must be kept: {why}): {path}")
        for path, why in strip.items():
            if path in found:
                failures.append(f"[{label}] STILL in pack (must be left out: {why}): {path}")

    with tempfile.TemporaryDirectory(prefix="godot-noa-strip-systems-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        base.run([editor, "--headless", "--path", project, "--import"])
        if not any((project / ".godot" / "imported").glob("streamed.png-*.stex")):
            sys.exit("Test setup error: art/streamed.png was not imported as a .stex.")

        def export(name, preset, edits=None):
            text = (PROJECT / "export_presets.cfg").read_text()
            for old, new in (edits or {}).items():
                text = text.replace(old, new)
            (project / "export_presets.cfg").write_text(text)
            out = work / name
            out.mkdir()
            pack = out / "game.pck"
            r = base.run([editor, "--headless", "--path", project, "--export-pack", preset, pack])
            log = r.stdout + r.stderr
            if not pack.exists():
                sys.stdout.write(log[-3000:])
                sys.exit(f"Export {name} did not produce a pack.")
            found = base.pack_files(editor, pack, work)
            extra = set()
            for extra_pack in sorted(out.glob("content/*.pck")) + sorted(out.glob("game.content-server/*.pck")):
                extra |= base.pack_files(editor, extra_pack, work)
            return found, extra, log

        # The files left out must not be the ones the engine needs.
        found, extra, log = export("player", "Linux")
        expect("player", found, KEEP_BOTH, STRIP)
        expect("player content packs", extra, CONTENT_PACKS, {})
        for path in SERVER_ONLY:
            if path in found:
                failures.append(f"[player] server_only file in the player pack: {path}")
        if "Left out" not in log:
            failures.append("[player] the export log has no 'Left out' line (Leave Out did not run).")

        found, extra, log = export("server", "Server")
        expect("server", found, {**KEEP_BOTH, **SERVER_ONLY}, STRIP)
        expect("server content packs", extra, CONTENT_PACKS, {})

        # A preset saved before the option existed has no strip_unused_* keys: nothing is left out.
        old = {
            'godot_noa/strip_unused_scripts=false\ngodot_noa/strip_unused_files=2\ngodot_noa/strip_unused_files_force=false\ngodot_noa/keep_files=""\n': ""
        }
        found, extra, log = export("old_preset", "Linux", old)
        for path in {**KEEP_BOTH, **STRIP}:
            if path not in found:
                failures.append(f"[old preset] missing although the preset has no Strip Unused keys: {path}")

        # A project copied from Unity.
        unity = work / "unity_project"
        shutil.copytree(UNITY_PROJECT, unity)
        base.run([editor, "--headless", "--path", unity, "--import"])
        pack = work / "unity.pck"
        r = base.run([editor, "--headless", "--path", unity, "--export-pack", "Linux", pack])
        if not pack.exists():
            sys.stdout.write((r.stdout + r.stderr)[-3000:])
            sys.exit("Export of the Unity test project did not produce a pack.")
        found = base.pack_files(editor, pack, work)
        expect("unity", found, UNITY_KEEP, UNITY_STRIP)
        if "Game.Missing.Nowhere" not in r.stdout + r.stderr:
            failures.append("[unity] the export log does not warn about the link.xml type that no script declares.")

        # The same files in a project that is not from Unity: the folder name means nothing there.
        shutil.rmtree(unity / "ProjectSettings")
        pack = work / "not_unity.pck"
        r = base.run([editor, "--headless", "--path", unity, "--export-pack", "Linux", pack])
        found = base.pack_files(editor, pack, work)
        for path in ("res://Assets/Resources/hero.json", "res://Assets/StreamingAssets/data.json"):
            if path in found:
                failures.append(f"[not unity] {path} is kept in a project that is not from Unity.")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("\nAll strip-unused system checks passed.")


if __name__ == "__main__":
    sys.path.insert(0, str(HERE))
    main()
