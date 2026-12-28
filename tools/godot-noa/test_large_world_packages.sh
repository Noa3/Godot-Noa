#!/bin/bash
# Runs tests/large_world/packages/package_shift_test.gd: Spline Kit and Decal Kit across a FloatingOrigin shift.
# Usage: tools/godot-noa/test_large_world_packages.sh path/to/godot   (an editor build with the module large_world)
set -e
GODOT="${1:?path to the godot editor binary}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/addons"
cp -r "$ROOT/misc/noa/packages/spline_kit/addons/spline_kit" "$TMP/addons/"
cp -r "$ROOT/misc/noa/packages/decal_kit/addons/decal_kit" "$TMP/addons/"
cp "$ROOT/tests/large_world/packages/package_shift_test.gd" "$TMP/"
printf 'config_version=5\n[application]\nconfig/name="package shift test"\n' > "$TMP/project.godot"
"$GODOT" --headless --path "$TMP" --import > /dev/null 2>&1 || true
"$GODOT" --headless --path "$TMP" -s package_shift_test.gd 2>&1 | grep -vE "ALSA|^$|Godot Engine"
