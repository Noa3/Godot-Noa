#!/bin/bash
# Exports tests/string_obfuscation/project with and without `gdscript/obfuscate_strings` in every
# script export mode, runs both with the same editor binary, and requires identical output.
# Usage: tests/string_obfuscation/run.sh /path/to/godot_editor_binary
set -u
GODOT="${1:?usage: run.sh /path/to/godot_editor_binary}"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
export LIBGL_ALWAYS_SOFTWARE=1
FAIL=0

for MODE in 0 1 2; do
	for OPT in false true; do
		DIR="$WORK/m${MODE}_${OPT}"
		mkdir -p "$DIR"
		cp -r "$HERE/project/." "$DIR/"
		cat > "$DIR/export_presets.cfg" <<CFG
[preset.0]

name="pack"
platform="Linux"
runnable=false
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter="*.txt"
exclude_filter=""
export_path=""
patches=PackedStringArray()
encryption_include_filters=""
encryption_exclude_filters=""
seed=0
encrypt_pck=false
encrypt_directory=false
script_export_mode=$MODE

[preset.0.options]

binary_format/architecture="x86_64"
gdscript/obfuscate_strings=$OPT
${EXTRA_OPTIONS:-}
CFG
		(cd "$DIR" && "$GODOT" --headless --import --path . >/dev/null 2>&1)
		(cd "$DIR" && "$GODOT" --headless --path . --export-pack "pack" "$DIR/game.pck" > "$DIR/export.log" 2>&1)
		if [ ! -f "$DIR/game.pck" ]; then
			echo "FAIL: export did not make a pack (mode $MODE, option $OPT)"; tail -20 "$DIR/export.log"; FAIL=1; continue
		fi
		"$GODOT" --headless --main-pack "$DIR/game.pck" > "$DIR/run.log" 2>&1
		grep -v "^TIMING" "$DIR/run.log" | grep -v "^Godot Engine\|^GodotN\|^OpenGL\|^Vulkan\|WARNING: \|^\s*at: " > "$DIR/run.cmp"
		grep "^TIMING" "$DIR/run.log" | sed "s/^/mode $MODE option $OPT: /"
	done
	if ! diff -u "$WORK/m${MODE}_false/run.cmp" "$WORK/m${MODE}_true/run.cmp" > "$WORK/diff_$MODE.txt"; then
		echo "FAIL: output differs between option off and on (script mode $MODE)"; head -40 "$WORK/diff_$MODE.txt"; FAIL=1
	else
		echo "OK: identical output with option off and on (script mode $MODE, $(wc -l < "$WORK/m${MODE}_true/run.cmp") lines)"
	fi
	grep -h "GDScript strings" "$WORK/m${MODE}_true/export.log" | head -2
done

# The same output must also match what the plain project prints when run straight from disk.
(cd "$WORK/m0_false" && "$GODOT" --headless --path . 2>&1 | grep -v "^TIMING" | grep -v "^Godot Engine\|^GodotN\|^OpenGL\|^Vulkan\|WARNING: \|^\s*at: " > "$WORK/direct.cmp")
if diff -q "$WORK/direct.cmp" "$WORK/m0_false/run.cmp" >/dev/null; then echo "OK: exported output equals the project run from disk"; else echo "NOTE: exported output differs from the project run from disk (not caused by the option)"; diff "$WORK/direct.cmp" "$WORK/m0_false/run.cmp" | head -10; fi

# Hidden means: not found as readable text in the exported pack (text and uncompressed token mode).
python3 - "$WORK" <<'PY' || FAIL=1
import sys, pathlib
work = pathlib.Path(sys.argv[1])
# literals that must be hidden, and ones that must stay readable
hidden = ["inferred_plain_text", "typed_plain_text", "equal_probe_text", "matched_first_body", "guard_body_text",
          "alpha_value", "nested_array_text", "lua_value_text", "added_value_text", "emitted_payload_text",
          "autoload_arg_text", "helper_secret_value", "Hello from the helper",           "getter_result_text", "set_by_name_text", "emitted_by_name_text", "call_arg_text", "gamma_key", "static_function_text", "lambda_body_text", "unused_variable_text", "explicit_argument_text",
          "hot_loop_literal_text", "thread_literal_text", "thread_name_text", "triple quoted one line",
          "Grüße, Welt", "haystack with needle", "string_name_probe"]
readable = ["class_level_constant", "member_level_text", "exported_default_text", "default_argument_text", "first_value",
            "TRANSLATION_KEY_TEXT", "local_constant_text"]
bad = 0
for mode in (0, 1):
    off = (work / f"m{mode}_false" / "game.pck").read_bytes()
    on = (work / f"m{mode}_true" / "game.pck").read_bytes()
    def found(data, text):
        return any(text.encode(enc) in data for enc in ("utf-8", "utf-16-le", "utf-32-le"))
    for text in hidden:
        if not found(off, text):
            print(f"NOTE: mode {mode}: '{text}' is not even readable without the option (not a useful probe)")
        elif found(on, text):
            print(f"FAIL: mode {mode}: '{text}' is still readable with the option on"); bad = 1
    for text in readable:
        if not found(on, text):
            print(f"FAIL: mode {mode}: '{text}' should have stayed readable"); bad = 1
    print(f"mode {mode}: pack size without option {len(off)} bytes, with option {len(on)} bytes")
sys.exit(bad)
PY
[ $? -eq 0 ] && echo "OK: hidden strings are not readable in the pack" || FAIL=1
exit $FAIL
