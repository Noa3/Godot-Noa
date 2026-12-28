#!/bin/bash
# Runs the probe in Forward+, Mobile and Compatibility and compares them (Forward+ is the reference).
#   run_all.sh [godot-binary] [-- probe arguments]      e.g.  run_all.sh bin/godot... -- --shader=my.gdshader --param=color=0.5,0.5,0.5
# Cases whose Compatibility value differs from Forward+ by more than TOL (default 8 %, or 0.004 absolute) are marked DIFF and the exit code is 1.
# In the cloud (no GPU) set VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json and use xvfb-run.
GODOT="${1:-godot}"
shift
[ "$1" = "--" ] && shift
TOL="${TOL:-0.08}"
DIR="$(cd "$(dirname "$0")" && pwd)"
run() {
	"$GODOT" --path "$DIR" --rendering-method "$1" --rendering-driver "$2" -- "${@:3}" 2>&1 | grep -E "^PROBE "
}
if [ -n "$XVFB" ]; then PRE="xvfb-run -a -s '-screen 0 1000x1000x24'"; fi
fp=$(run forward_plus vulkan "$@"); mb=$(run mobile vulkan "$@"); gl=$(run gl_compatibility opengl3 "$@")
status=0
printf "%-28s %-22s %-22s %-22s\n" case forward_plus mobile compat
paste -d'|' <(echo "$fp") <(echo "$mb") <(echo "$gl") | while IFS='|' read -r a b c; do
	read -r _ name ar ag ab <<<"$a"; read -r _ _ br bg bb <<<"$b"; read -r _ _ cr cg cb <<<"$c"
	flag=$(python3 - "$ar" "$ag" "$ab" "$br" "$bg" "$bb" "$cr" "$cg" "$cb" "$TOL" <<'PY'
import sys
v=list(map(float,sys.argv[1:10])); tol=float(sys.argv[10])
ref=v[0:3]
bad=[]
for name,o in (("mobile",v[3:6]),("compat",v[6:9])):
    if any(abs(o[i]-ref[i])>max(0.004,tol*ref[i]) for i in range(3)): bad.append(name)
print("DIFF("+",".join(bad)+")" if bad else "ok")
PY
)
	printf "%-28s %-22s %-22s %-22s %s\n" "$name" "$ar $ag $ab" "$br $bg $bb" "$cr $cg $cb" "$flag"
	case "$flag" in DIFF*) echo 1 > /tmp/probe_status;; esac
done
[ -f /tmp/probe_status ] && { rm -f /tmp/probe_status; exit 1; }
exit 0
