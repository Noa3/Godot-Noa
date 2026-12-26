#!/bin/bash
# Compares the light that a moving red object throws back with the same box as static geometry (what SDFGI lights itself).
# usage: [FRAMES=100] compare_bounce.sh <godot binary> [objpos x,y,z] [sun energy]   (run from the repository root, needs python3 with PIL and numpy)
# Pictures go to /tmp/bblight_cmp_*.png. The result lines:
#   dyn    = (moving box, bounce_light on) - (moving box, bounce_light off): the light the moving box throws back
#   static = (static red box) - (static black box): the same for geometry that SDFGI lights itself
# Both are averages of the red channel (0..255) over pixels that do not belong to the box. They should be close to each other.
godot=$1; pos=${2:-1.8,1.0,4.8}; sun=${3:-0.5}
run() { # name, extra args
	"$godot" --path tests/bblight --rendering-method forward_plus -- --door --cam=out --sun=$sun --objpos=$pos --objsize=2,2,2 --bb=1 --quality=3 --frames=${FRAMES:-100} --out=/tmp/bblight_cmp_$1.png "${@:2}" > /dev/null 2>&1
}
run nob --dyn=1 --auto=1 --bounce=0 --objcol=1,0.05,0.05
run bounce --dyn=1 --auto=1 --bounce=1 --objcol=1,0.05,0.05
run ref --ref=2 --objcol=1,0.05,0.05
run refblack --ref=2 --objcol=0,0,0
python3 - <<'PY'
from PIL import Image
import numpy as np
def load(n): return np.asarray(Image.open(f'/tmp/bblight_cmp_{n}.png').convert('RGB')).astype(float)
nob, b, r, rb = load('nob'), load('bounce'), load('ref'), load('refblack')
box = (r[:, :, 0] - r[:, :, 1]) > 120  # the red box itself
m = ~box
sat = (r.max(2) < 235) & (nob.max(2) < 235) & (b.max(2) < 235)  # burnt-out pixels hide the difference
m &= sat
dyn = (b - nob)[:, :, 0][m].mean()
stat = (r - rb)[:, :, 0][m].mean()
print(f'pixels used: {m.mean():.2f} of the image')
print(f'light thrown back, red channel: dyn {dyn:.3f}   static {stat:.3f}   ratio {dyn / stat if stat else 0:.2f}')
PY
