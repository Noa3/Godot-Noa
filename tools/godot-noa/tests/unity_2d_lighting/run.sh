#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# Renders a grey (128) sprite lit like URP's 2D renderer and checks the centre pixel against the hand calculation:
#   Global light 0.3:               128 * 0.3          = 38
#   Global 0.3 + white point light: 128 * (0.3 + 1.0)  = 166
# Needs an editor built with x11=yes opengl3=yes, xvfb and Mesa's software GL.  Usage: run.sh /path/to/godot
set -euo pipefail
GODOT=${1:?path to a godot editor binary built with x11 and opengl3}
DIR=$(mktemp -d)
here=$(cd "$(dirname "$0")" && pwd)
python3 "$here/make_project.py" "$DIR"
cp "$here/render.gd" "$DIR/render.gd"
"$GODOT" --headless --path "$DIR" --import >/dev/null 2>&1
OUT=$(xvfb-run -a -s "-screen 0 800x600x24" "$GODOT" --path "$DIR" --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 320x240 -s res://render.gd 2>&1 | grep RESULT)
echo "$OUT"
echo "$OUT" | grep -q "Global center=(38, 38, 38)" && echo "$OUT" | grep -q "GlobalPoint center=(166, 166, 166)" && echo "unity_2d_lighting: ALL OK" || { echo "unity_2d_lighting: FAILED"; exit 1; }
rm -rf "$DIR"
