#!/usr/bin/env python3
"""Godot-Noa: check that the engine still compiles and links with a minimal build profile.

New modules and features must be switchable (SCons option or module_<name>_enabled plus #ifdef guards),
otherwise slim exports break. This script builds a template from the profile of an EMPTY project
(everything optional is disabled) and reports the compile and link errors, so missing guards show up
before they reach the users.

Usage:
  python3 tools/godot-noa/check_slim_build.py --editor bin/godot.linuxbsd.editor.x86_64 [--platform linuxbsd] [-- extra scons args]

Exit code 0 = builds fine, 1 = errors found, 2 = setup problem.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ERROR_RE = re.compile(r"(error:|undefined reference|undefined symbol|unresolved external|ld returned|\*\*\* \[)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary (used to generate the minimal profile).")
    ap.add_argument("--platform", default={"win32": "windows", "darwin": "macos"}.get(sys.platform, "linuxbsd"))
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("scons_args", nargs="*", help="Extra SCons arguments, e.g. vulkan=no")
    args = ap.parse_args()

    scons = shutil.which("scons")
    if not scons:
        sys.exit("scons not found (pip install scons).")

    with tempfile.TemporaryDirectory() as tmp:
        project = Path(tmp)
        (project / "project.godot").write_text('config_version=5\n\n[application]\nconfig/name="slim-check"\n')
        profile = project / "profile.json"
        print("Generating minimal profile from an empty project...", flush=True)
        r = subprocess.run([args.editor, "--headless", "--path", str(project), "--detect-build-profile", str(profile)])
        if r.returncode != 0 or not profile.exists():
            print("Could not generate the build profile.")
            return 2

        cmd = [
            scons,
            f"-j{args.jobs}",
            f"platform={args.platform}",
            "target=template_release",
            f"build_profile={profile}",
            "optimize=none",
            "debug_symbols=no",
            "lto=none",
            "disable_advanced_gui=yes",
            *args.scons_args,
        ]
        print("+", " ".join(cmd), flush=True)
        p = subprocess.Popen(
            cmd, cwd=REPO, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace"
        )
        errors = []
        for line in p.stdout:
            if ERROR_RE.search(line):
                errors.append(line.rstrip())
            elif line.startswith("Compiling") or line.startswith("Linking"):
                print(line.rstrip(), flush=True)
        p.wait()

    if p.returncode == 0:
        print("\nOK: the engine builds with a minimal profile.")
        return 0
    print(f"\nFAILED ({len(errors)} error lines). Most likely a missing #ifdef guard for a disabled module/feature:")
    for e in errors[:60]:
        print("  " + e)
    if len(errors) > 60:
        print(f"  ... {len(errors) - 60} more")
    return 1


if __name__ == "__main__":
    sys.exit(main())
