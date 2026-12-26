#!/bin/bash
# Runs compare_bounce.sh for several positions of the box a few centimeters apart and averages. A single position says little: how the box
# lies on the voxels (cells of 0.2 m here) changes the result of the moving and of the static box by +-30 %.
# usage: [FRAMES=100] compare_bounce_sweep.sh <godot binary> [sun energy]   (from the repository root; the probe lines need a debug or editor build)
godot=$1; sun=${2:-0.5}
positions="1.8,1.0,4.8 1.87,1.03,4.83 1.93,0.97,4.77 1.83,0.99,4.87 1.91,1.05,4.79 1.77,0.95,4.91 1.85,1.01,4.75 3.5,1.0,5.0"
out=$(mktemp)
for pos in $positions; do
	echo "== $pos"
	"$(dirname "$0")"/compare_bounce.sh "$godot" "$pos" "$sun" 2>&1 | grep -E "^light thrown back|^probes cascade 0" | tee -a "$out"
done
python3 - "$out" <<'PY'
import re, sys
img, probe = [], []
for line in open(sys.argv[1]):
    m = re.search(r'dyn ([\d.]+)\s+static ([\d.]+)', line)
    if not m:
        continue
    (probe if line.startswith('probes') else img).append((float(m.group(1)), float(m.group(2))))
for name, v in (('image', img), ('probes cascade 0', probe)):
    if v:
        d = sum(a for a, _ in v) / len(v)
        s = sum(b for _, b in v) / len(v)
        print(f'average over {len(v)} positions, {name}: dyn {d:.3f}  static {s:.3f}  ratio {d / s:.2f}')
PY
