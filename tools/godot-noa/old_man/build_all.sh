#!/usr/bin/env bash
# Builds every asset of the old-man benchmark from CC0 sources. Needs: python3.13 (venv with bpy numpy scipy pillow),
# a checkout of https://github.com/makehumancommunity/mpfb2 (CC0 data, only src/mpfb/data is read).
# Usage: build_all.sh <mpfb2 checkout> <out dir> [texture size, default 4096]
set -euo pipefail
MPFB=${1:?mpfb2 checkout}
OUT=${2:?out dir}
SIZE=${3:-4096}
HERE=$(cd "$(dirname "$0")" && pwd)
PY=${PYTHON:-python3}
DATA="$MPFB/src/mpfb/data"
mkdir -p "$OUT"
$PY "$HERE/build_head_base.py" "$DATA" "$OUT"
$PY "$HERE/build_character.py" -- "$OUT/head_base.npz" "$OUT"
$PY "$HERE/eyetex.py" "$OUT/tex"
$PY "$HERE/texgen.py" "$OUT/head_subdiv.npz" "$DATA" "$OUT/tex" --size "$SIZE"
echo "assets in $OUT (old_man.glb, tex/*.png). Point the project at it with --assets=$OUT"
