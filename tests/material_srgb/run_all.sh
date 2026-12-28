#!/bin/bash
# Runs the test in Forward+, Mobile and Compatibility and compares (Forward+ is the reference; TOL default 10 %, or 0.006 absolute).
#   run_all.sh bin/godot.linuxbsd.template_debug.x86_64      (cloud: VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a ...)
GODOT="${1:-godot}"
TOL="${TOL:-0.10}"
DIR="$(cd "$(dirname "$0")" && pwd)"
run() { "$GODOT" --path "$DIR" --rendering-method "$1" --rendering-driver "$2" 2>&1 | grep -E "^MATSRGB "; }
fp=$(run forward_plus vulkan); mb=$(run mobile vulkan); gl=$(run gl_compatibility opengl3)
paste -d'|' <(echo "$fp") <(echo "$mb") <(echo "$gl") | python3 -c "
import sys
tol=float('$TOL'); bad=0
print('%-18s %-22s %-22s %-22s' % ('case','forward_plus','mobile','compat'))
for line in sys.stdin:
    parts=[p.split() for p in line.strip().split('|')]
    name=parts[0][1]; v=[list(map(float,p[2:5])) for p in parts]
    flags=[]
    for label,o in (('mobile',v[1]),('compat',v[2])):
        if any(abs(o[i]-v[0][i])>max(0.006,tol*v[0][i]) for i in range(3)): flags.append(label)
    bad+=bool(flags)
    print('%-18s %-22s %-22s %-22s %s' % (name,*['%.4f %.4f %.4f'%tuple(x) for x in v],('DIFF('+','.join(flags)+')') if flags else 'ok'))
sys.exit(1 if bad else 0)
"
