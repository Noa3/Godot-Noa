#!/bin/bash
# Checks the precision messages of the project check (--check-project-compat) for GDExtensions and projects.
# Usage: run.sh <godot editor, normal precision> <godot editor, double precision>
# Exit code 0 = all good.
set -u
SINGLE="$(realpath "$1")"
DOUBLE="$(realpath "$2")"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
FAIL=0

make_project() { # dir features gdextension-libraries
	local dir="$1" features="$2" libs="$3"
	mkdir -p "$dir/bin"
	printf 'config_version=5\n\n[application]\n\nconfig/name="t"\nconfig/features=PackedStringArray(%s)\n' "$features" > "$dir/project.godot"
	printf '[configuration]\nentry_symbol="foo_init"\ncompatibility_minimum="4.1"\n\n[libraries]\n%s\n' "$libs" > "$dir/foo.gdextension"
	for f in a b; do : > "$dir/bin/lib$f.so"; done
}

expect() { # name output pattern should-exist(1|0)
	local name="$1" out="$2" pat="$3" want="$4"
	if echo "$out" | grep -q -- "$pat"; then got=1; else got=0; fi
	if [ "$got" = "$want" ]; then echo "ok   $name"; else echo "FAIL $name (pattern: $pat)"; echo "$out" | sed 's/^/     /'; FAIL=1; fi
}

run_check() { "$1" --headless --check-project-compat "$2" 2>&1; }

# Project 1: library entries for normal precision only.
make_project "$WORK/p_normal" '"4.9"' 'linux.x86_64 = "bin/liba.so"'
# Project 2: normal and double entries.
make_project "$WORK/p_both" '"4.9"' 'linux.x86_64 = "bin/liba.so"
linux.double.x86_64 = "bin/libb.so"'
# Project 3: double entry only.
make_project "$WORK/p_double_only" '"4.9"' 'linux.double.x86_64 = "bin/libb.so"'
# Project 4: saved by a double editor.
make_project "$WORK/p_flag" '"4.9", "Double Precision"' 'linux.x86_64 = "bin/liba.so"
linux.double.x86_64 = "bin/libb.so"'

# The extension has to be found by the check: it scans the project for .gdextension files.
out=$(run_check "$SINGLE" "$WORK/p_normal");        expect "single editor, normal entry: no precision message" "$out" "double" 0
out=$(run_check "$SINGLE" "$WORK/p_both");          expect "single editor, both entries: no precision message" "$out" "double precision" 0
out=$(run_check "$SINGLE" "$WORK/p_double_only");   expect "single editor, only double entry: says so" "$out" "only has libraries for double precision" 1
out=$(run_check "$SINGLE" "$WORK/p_flag");          expect "single editor, project saved as double: warns" "$out" "uses double precision floats" 1
out=$(run_check "$DOUBLE" "$WORK/p_normal");        expect "double editor, normal entry only: warns" "$out" "has no \"double\" tag" 1
out=$(run_check "$DOUBLE" "$WORK/p_both");          expect "double editor, both entries: no library warning" "$out" "has no \"double\" tag" 0
out=$(run_check "$DOUBLE" "$WORK/p_normal");        expect "double editor, normal project: info about saving as double" "$out" "saved with normal precision" 1
out=$(run_check "$DOUBLE" "$WORK/p_flag");          expect "double editor, project saved as double: no info" "$out" "saved with normal precision" 0
# The editor with the other precision next to this one: the project manager opens a project with the matching editor.
# Hard links of the two editors are put into one folder under several naming styles.
BIN="$(mktemp -d -p "$(dirname "$SINGLE")")"
trap 'rm -rf "$WORK" "$BIN"' EXIT
pair() { # folder single-name double-name
	mkdir -p "$BIN/$1"
	ln "$SINGLE" "$BIN/$1/$2"
	ln "$DOUBLE" "$BIN/$1/$3"
}
pair dots godot.linuxbsd.editor.x86_64 godot.linuxbsd.editor.double.x86_64
pair underscores Godot_v4.9_linux.x86_64 Godot_v4.9_linux_double.x86_64
pair dashes godot-noa-linux godot-noa-double-linux
pair noext_dash godot-b63-opt godot-b63-opt-double
pair noext_underscore godot-b63-opt godot-b63-opt_double
pair noext_dot godot-b63-opt godot-b63-opt.double
pair ext_end Godot_v4.9_linux.x86_64 Godot_v4.9_linux.x86_64-double
mkdir -p "$BIN/alone" && ln "$SINGLE" "$BIN/alone/godot.linuxbsd.editor.x86_64"

out=$(run_check "$BIN/dots/godot.linuxbsd.editor.x86_64" "$WORK/p_flag");  expect "single editor + double next to it (dots): project manager uses it" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/underscores/Godot_v4.9_linux.x86_64" "$WORK/p_flag"); expect "single editor + double next to it (underscore): project manager uses it" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/dashes/godot-noa-linux" "$WORK/p_flag");             expect "single editor + double next to it (dash): project manager uses it" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/noext_dash/godot-b63-opt" "$WORK/p_flag");            expect "no extension, double at the end with a dash" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/noext_underscore/godot-b63-opt" "$WORK/p_flag");       expect "no extension, double at the end with an underscore" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/noext_dot/godot-b63-opt" "$WORK/p_flag");              expect "no extension, double at the end with a dot" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/ext_end/Godot_v4.9_linux.x86_64" "$WORK/p_flag");      expect "name with extension, double at the very end" "$out" "opens it with the double precision editor" 1
out=$(run_check "$BIN/noext_dash/godot-b63-opt-double" "$WORK/p_normal");    expect "double editor without extension finds the normal one" "$out" "The project manager opens it with the editor" 1
out=$(run_check "$BIN/noext_dot/godot-b63-opt.double" "$WORK/p_normal");     expect "double editor named .double finds the normal one" "$out" "The project manager opens it with the editor" 1
out=$(run_check "$BIN/alone/godot.linuxbsd.editor.x86_64" "$WORK/p_flag"); expect "single editor alone: says what is missing" "$out" "No double precision editor was found next to this one (looked for \"godot.linuxbsd.editor.double.x86_64\")" 1
out=$(run_check "$BIN/dots/godot.linuxbsd.editor.double.x86_64" "$WORK/p_normal"); expect "double editor + normal next to it: project manager uses it" "$out" "The project manager opens it with the editor" 1
out=$(run_check "$BIN/dots/godot.linuxbsd.editor.double.x86_64" "$WORK/p_flag"); expect "double editor, double project: stays" "$out" "opens it with" 0
echo
[ "$FAIL" = 0 ] && echo "all good" || echo "failures"
exit $FAIL
