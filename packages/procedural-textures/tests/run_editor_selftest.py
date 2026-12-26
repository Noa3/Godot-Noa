#!/usr/bin/env python3
"""Runs one editor self test of the texture graph editor and says clearly what happened.

    python3 packages/procedural-textures/tests/run_editor_selftest.py nodes --godot /path/to/godot

Tests: edit, undo, preview, nodes, params (or the path of a .ptex file: opens it and takes a picture).
The editor needs the plugin switched on, so the script makes a small temporary project with a copy of the
package's addons folder and the plugin enabled; the package project itself is not touched.

Exit code: 0 the test passed, 1 it failed, 2 the editor did not start the test (plugin not loaded,
unknown test, import failed), 3 it did not finish in time. Nothing hangs: the editor has its own
timer (NOA_TEXTURES_SELFTEST_TIMEOUT) and this script stops it a little later if even that fails.
"""

import argparse
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

PACKAGE = Path(__file__).resolve().parent.parent
PLUGIN = "res://addons/noa_textures/plugin.cfg"
START_SECONDS = 120  # the editor must say "running" within this time, else the plugin is not loaded


def make_project(folder: Path, with_plugin: bool) -> None:
    """A copy of the package's project.godot with the plugin enabled, with a copy of the addons folder."""
    text = (PACKAGE / "project.godot").read_text()
    if with_plugin:
        if "[editor_plugins]" in text:
            text = text.replace("[editor_plugins]", f'[editor_plugins]\n\nenabled=PackedStringArray("{PLUGIN}")', 1)
        else:
            text += f'\n[editor_plugins]\n\nenabled=PackedStringArray("{PLUGIN}")\n'
    (folder / "project.godot").write_text(text)
    # A copy, not a link: the import writes .import and .uid files, which must not land in the package.
    shutil.copytree(PACKAGE / "addons", folder / "addons")


def with_display(command: list[str]) -> list[str]:
    """The editor needs a window: use a virtual screen when there is no display."""
    if sys.platform.startswith("linux") and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
        if shutil.which("xvfb-run"):
            return ["xvfb-run", "-a", "-s", "-screen 0 1600x900x24", *command]
    return command


def kill_tree(process: subprocess.Popen) -> None:
    try:
        os.killpg(os.getpgid(process.pid), signal.SIGKILL)
    except (ProcessLookupError, PermissionError, AttributeError):
        process.kill()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("test", help="edit, undo, preview, nodes, params, or the path of a .ptex file")
    parser.add_argument(
        "--godot", default=os.environ.get("GODOT", "godot"), help="the Godot editor (default: $GODOT or godot)"
    )
    parser.add_argument("--timeout", type=int, default=300, help="seconds the test may take (default 300)")
    parser.add_argument(
        "--screenshot", default="selftest.png", help="where the editor window picture goes (default selftest.png)"
    )
    parser.add_argument(
        "--without-plugin", action="store_true", help="for testing this script: do not enable the plugin"
    )
    args = parser.parse_args()

    godot = shutil.which(args.godot) or args.godot
    if not Path(godot).exists():
        print(f"ERROR: Godot not found: {args.godot} (use --godot or $GODOT)")
        return 2
    shot = str(Path(args.screenshot).resolve())
    print(f"Self test '{args.test}' with {godot}")

    with tempfile.TemporaryDirectory(prefix="noa_textures_selftest_") as temp:
        project = Path(temp)
        make_project(project, not args.without_plugin)
        print(f"Project: {project} (plugin {'off, on purpose' if args.without_plugin else 'enabled'})")

        # Class names (MMGenBase ...) exist only after one import.
        print("Importing ...")
        imported = subprocess.run(
            [godot, "--headless", "--path", str(project), "--import"],
            capture_output=True,
            text=True,
            timeout=600,
            check=False,
        )
        if imported.returncode != 0:
            print(imported.stdout[-2000:] + imported.stderr[-2000:])
            print(f"ERROR: the import step failed (exit code {imported.returncode}).")
            return 2

        env = dict(os.environ)
        env["NOA_TEXTURES_SELFTEST"] = f"{args.test}|{shot}"
        env["NOA_TEXTURES_SELFTEST_TIMEOUT"] = str(args.timeout)
        command = with_display([godot, "--editor", "--path", str(project), "--resolution", "1600x900"])
        started = time.time()
        process = subprocess.Popen(
            command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True
        )
        lines: list[str] = []

        def read() -> None:
            for line in process.stdout:
                lines.append(line.rstrip())

        reader = threading.Thread(target=read, daemon=True)
        reader.start()
        shown = 0
        said_running = False
        verdict = None
        while verdict is None:
            time.sleep(0.5)
            while shown < len(lines):
                line = lines[shown]
                shown += 1
                if "SELFTEST" in line or "NOA_TEXTURES" in line or "SCRIPT ERROR" in line or "Parse Error" in line:
                    print(line)
                if "NOA_TEXTURES_SELFTEST: running" in line:
                    said_running = True
            elapsed = time.time() - started
            if process.poll() is not None:
                reader.join(2)
                verdict = process.returncode
            elif not said_running and elapsed > START_SECONDS:
                kill_tree(process)
                print(f"ERROR: after {START_SECONDS} s the editor still had not started the test.")
                print("The plugin is probably not loaded. Check that [editor_plugins] in the project enables")
                print(f"  {PLUGIN}")
                print("and that the editor prints no script errors (see the lines above).")
                return 2
            elif elapsed > args.timeout + 60:
                kill_tree(process)
                print(
                    f"ERROR: no end after {args.timeout + 60} s, the editor was stopped (it did not obey its own timer)."
                )
                return 3
        for line in lines[shown:]:
            if "SELFTEST" in line or "NOA_TEXTURES" in line or "SCRIPT ERROR" in line:
                print(line)
        if not said_running:
            print("ERROR: the editor closed without running the test. Is the plugin enabled? Last lines:")
            print("\n".join(lines[-15:]))
            return 2
        mode = args.test if args.test in ("edit", "undo", "preview", "nodes", "params") else None
        ok_line = (
            any(f"SELFTEST {mode}: ok" in line for line in lines)
            if mode
            else any("NOA_TEXTURES_SELFTEST done" in line for line in lines)
        )
        if verdict == 0 and ok_line:
            print(f"OK: '{args.test}' passed ({time.time() - started:.0f} s). Picture: {shot}")
            return 0
        if verdict == 3:
            print(f"TIMEOUT: '{args.test}' did not finish within {args.timeout} s.")
            return 3
        if verdict == 2:
            return 2
        print(f"FAILED: '{args.test}' (exit code {verdict}).")
        return 1


if __name__ == "__main__":
    sys.exit(main())
