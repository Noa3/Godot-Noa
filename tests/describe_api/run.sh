#!/usr/bin/env bash
# Tests --describe: class, member, inherited member, bare member name, enum, wrong names (exit code 1 plus suggestions),
# JSON, no BBCode left in the text. Needs an EDITOR binary (the class reference is only in editor builds).
#   tests/describe_api/run.sh <godot editor binary>
set -u
BIN=${1:?usage: run.sh <godot editor binary>}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
# --describe needs no window, no project and no display.
d() { "$BIN" --describe "$@" > "$TMP/out" 2>&1; echo $? > "$TMP/code"; }
code() { cat "$TMP/code"; }
has() { if grep -qF -- "$2" "$TMP/out"; then echo "PASS $1: $2"; else echo "FAIL $1: missing '$2'"; sed -n 1,12p "$TMP/out"; fail=1; fi; }
hasnot() { if grep -qF -- "$2" "$TMP/out"; then echo "FAIL $1: unexpected '$2'"; fail=1; else echo "PASS $1: no '$2'"; fi; }
exitis() { if [ "$(code)" = "$2" ]; then echo "PASS $1: exit code $2"; else echo "FAIL $1: exit code $(code), wanted $2"; fail=1; fi; }

d Node3D
exitis class 0
has class "Node3D  (inherits Node < Object)"
has class "Properties:"
has class "position: Vector3"
has class "void look_at(target: Vector3, up: Vector3 = Vector3(0, 1, 0), use_model_front: bool = false)"
has class "Signals:"
hasnot class "[param"
hasnot class "[code]"

d Node3D.look_at
exitis method 0
has method "Node3D.look_at  [method]"
has method "void look_at(target: Vector3"
hasnot method "[param"
hasnot method "[codeblock"

d Node3D.name
exitis inherited 0
has inherited "inherited from Node"
has inherited "name: StringName"

d look_at
exitis bare 0
has bare "Node3D.look_at"
d lerp
exitis global 0
has global "@GlobalScope.lerp"

d Node.ProcessMode
exitis enum 0
has enum "PROCESS_MODE_INHERIT"

d Node3D.positon
exitis typo 1
has typo "No member 'positon' in Node3D"
has typo "Node3D.position"

d Nod3D
exitis classtypo 1
has classtypo "Nothing named 'Nod3D'"
has classtypo "Node3D"

d Node3D.look_at --describe-json
exitis json 0
python3 - "$TMP/out" <<'PY' || fail=1
import json, sys
line = [l for l in open(sys.argv[1]).read().splitlines() if l.startswith("{")][-1]
d = json.loads(line)
assert d["found"] is True and d["kind"] == "method", d
assert d["member"]["name"] == "look_at" and d["member"]["return_type"] == "void", d["member"]
assert [a["name"] for a in d["member"]["arguments"]][:1] == ["target"], d["member"]
print("PASS json: method structure")
PY
d Nope.Nothing --describe-json
exitis jsonmiss 1
python3 - "$TMP/out" <<'PY' || fail=1
import json, sys
line = [l for l in open(sys.argv[1]).read().splitlines() if l.startswith("{")][-1]
d = json.loads(line)
assert d["found"] is False and d["kind"] == "search", d
print("PASS json: not found")
PY

d
exitis noname 1
[ $fail = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $fail
