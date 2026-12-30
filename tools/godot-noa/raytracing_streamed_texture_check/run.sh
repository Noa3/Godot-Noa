#!/bin/sh
# Usage: run.sh <godot binary> [work folder] [extra godot arguments, for example --rendering-driver vulkan]
# Makes a project with six streamed textures (streaming on, ray tracing enabled), imports it, runs check.gd and looks
# in the log for the bindless errors of note 24. Exit code 0 = PASS. Needs a GPU with ray tracing for the real test;
# without ray tracing support it checks the normal picture only.
GODOT="$1"
WORK="${2:-/tmp/rt_streamed_texture_check}"
[ $# -ge 2 ] && shift
shift
HERE="$(cd "$(dirname "$0")" && pwd)"
rm -rf "$WORK"
mkdir -p "$WORK"
cp "$HERE/make_project.gd" "$HERE/check.gd" "$WORK/"
cat > "$WORK/project.godot" <<'PROJ'
config_version=5

[application]
config/name="raytracing streamed texture check"

[rendering]
renderer/rendering_method="forward_plus"
raytracing/enabled=true
textures/streaming/enabled=true
textures/streaming/max_lod=3
PROJ
"$GODOT" --headless --path "$WORK" -s make_project.gd >/dev/null 2>&1
"$GODOT" --headless --path "$WORK" --import >/dev/null 2>&1
"$GODOT" --path "$WORK" --resolution 1280x720 "$@" -s check.gd >"$WORK/log.txt" 2>&1
grep -E "PASS|FAIL|reloads" "$WORK/log.txt"
if grep -E "is not a valid texture|Failed to create bindless uniform set" "$WORK/log.txt"; then
	echo "FAIL: bindless errors in the log ($WORK/log.txt)"
	exit 1
fi
grep -q "^PASS" "$WORK/log.txt"
