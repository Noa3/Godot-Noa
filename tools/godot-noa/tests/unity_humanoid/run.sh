#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# Imports two self-made humanoid rigs with Unity-style .meta files (animationType Humanoid + humanDescription) and plays
# the clip of one on the other. Needs an editor build with module_unity_import, gltf and (for FBX) fbx enabled.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${GODOT:-$HERE/../../../../bin/godot.linuxbsd.editor.x86_64}"
OUT="${OUT:-/tmp/unity_humanoid}"
rm -rf "$OUT"; mkdir -p "$OUT"
python3 "$HERE/make_rigs.py" "$OUT"
cp "$HERE/check.gd" "$OUT/"
printf 'config_version=5\n[application]\nconfig/name="Humanoid"\n\n[unity_import]\nsource_unity_version="2022.3.10f1"\n' > "$OUT/project.godot"
"$GODOT" --headless --path "$OUT" --import 2>&1 | grep -v "^$" | tail -15 || true
"$GODOT" --headless --path "$OUT" --script res://check.gd 2>&1 | tail -20
