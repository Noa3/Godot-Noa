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
echo
[ "$FAIL" = 0 ] && echo "all good" || echo "failures"
exit $FAIL
