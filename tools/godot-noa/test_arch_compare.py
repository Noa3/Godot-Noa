#!/usr/bin/env python3
"""Runs tools/godot-noa/tests/arch_compare with two or more editor binaries and compares the results.

The script prints hashes of PackedMath results, math functions, noise, a curve and a GodotPhysics3D run. The lines
must be the same on x86_64 and arm64 (the "arch" line is left out). A binary can be started through an emulator
by writing the emulator in front, for example for an arm64 build on an x86_64 computer:

    python3 tools/godot-noa/test_arch_compare.py \
        bin/godot.linuxbsd.editor.x86_64 \
        "qemu-aarch64 -L /usr/aarch64-linux-gnu bin/godot.linuxbsd.editor.arm64"

Exit code 0 when all results are equal.
"""

import os
import shlex
import subprocess
import sys

PROJECT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tests", "arch_compare")


def run(command):
    args = shlex.split(command) + ["--headless", "--path", PROJECT, "-s", "compare.gd"]
    result = subprocess.run(args, capture_output=True, text=True, timeout=1200)
    lines = [line for line in result.stdout.splitlines() if line and not line.startswith(("Godot Engine", "Vulkan", "OpenGL"))]
    if result.returncode != 0 or not lines:
        print(f"{command}: failed (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
        sys.exit(2)
    return lines


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    runs = [(command, run(command)) for command in sys.argv[1:]]
    base_name, base = runs[0]
    base_values = [line for line in base if not line.startswith("arch ")]
    ok = True
    for name, lines in runs[1:]:
        values = [line for line in lines if not line.startswith("arch ")]
        for expected, got in zip(base_values, values):
            if expected != got:
                ok = False
                print(f"DIFFERENT\n  {base_name}: {expected}\n  {name}: {got}")
        if len(base_values) != len(values):
            ok = False
            print(f"{name}: {len(values)} lines, {base_name}: {len(base_values)} lines")
    print("equal" if ok else "NOT equal", f"({len(base_values)} lines, {len(runs)} binaries)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
