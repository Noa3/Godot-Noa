#!/usr/bin/env bash
# Builds the external platform template ("externalstub") as a small headless template, runs a script on it, and removes
# the link again. Needs only a C++ toolchain and SCons. Takes a few minutes on the first run.
# Usage: tools/godot-noa/test_external_platform_template.sh [extra scons arguments]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
TOOL="python3 $ROOT/tools/godot-noa/link_external_platform.py"
TEMPLATE="misc/external_platform_template/externalstub"
WORK="$(mktemp -d)"
trap '$TOOL remove externalstub >/dev/null 2>&1 || true; rm -rf "$WORK"' EXIT

$TOOL check "$TEMPLATE"
$TOOL add "$TEMPLATE"

scons platform=externalstub target=template_debug optimize=none debug_symbols=no \
	modules_enabled_by_default=no module_gdscript_enabled=yes module_regex_enabled=yes \
	disable_3d=yes disable_path_overrides=no -j"$(nproc)" "$@"

BIN="$ROOT/bin/godot.externalstub.template_debug.x86_64"
printf 'config_version=5\n[application]\nconfig/name="externalstub-test"\n' >"$WORK/project.godot"
cat >"$WORK/test.gd" <<'GD'
extends SceneTree

func _init():
	var ok := OS.get_name() == "ExternalStub" and OS.has_feature("externalstub")
	print("RESULT ", "PASS" if ok else "FAIL")
	quit(0 if ok else 1)
GD

cd "$WORK"
OUT="$("$BIN" --script test.gd 2>&1)"
echo "$OUT"
echo "$OUT" | grep -q "Not implemented" || { echo "RESULT FAIL: the stub did not report 'Not implemented'"; exit 1; }
echo "$OUT" | grep -q "RESULT PASS" || exit 1
echo "RESULT PASS (template builds, runs headless, reports 'not implemented')"
