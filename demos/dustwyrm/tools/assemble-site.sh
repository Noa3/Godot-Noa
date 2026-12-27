#!/bin/bash
# Assemble the static site (start page + Dustwyrm export with .gz copies) into a folder.
set -e
OUT=${1:?out dir}
export GODOTN_EDITOR=/mnt/Development/Godot-Noa/dustwyrm-tools/godotn-editor
export GODOTN_WEB_TEMPLATE=/mnt/Development/Godot-Noa/dustwyrm-tools/web_template_nothreads.zip
W=/mnt/Development/Godot-Noa/dustwyrm-wt
rm -rf "$OUT"; mkdir -p "$OUT/dustwyrm"
cp -r $W/site/. "$OUT/"
(cd $W/demos/dustwyrm && ./build.sh "$OUT/dustwyrm" >/dev/null 2>&1)
cd "$OUT/dustwyrm"
rm -f index.png.import
for f in index.wasm index.pck; do gzip -9 -k -n "$f"; done
touch "$OUT/.nojekyll"
find "$OUT" -type f | sort | xargs ls -la
