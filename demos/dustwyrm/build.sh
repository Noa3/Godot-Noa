#!/bin/bash
# Exports the Dustwyrm demo for the web with a GodotN editor and web template.
# Usage: GODOTN_EDITOR=/path/to/editor GODOTN_WEB_TEMPLATE=/path/to/web_template.zip ./build.sh [out_dir]
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
out="${1:-$here/../../build/dustwyrm}"
editor="${GODOTN_EDITOR:?set GODOTN_EDITOR to a GodotN editor binary}"
template="${GODOTN_WEB_TEMPLATE:?set GODOTN_WEB_TEMPLATE to a GodotN web template zip (no threads)}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
cat > "$here/export_presets.cfg" <<CFG
[preset.0]

name="Web"
platform="Web"
runnable=true
advanced_options=true
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter=""
exclude_filter="build.sh, *.md, tools/*"
export_path="$out/index.html"
encryption_include_filters=""
encryption_exclude_filters=""
seed=0
encrypt_pck=false
encrypt_directory=false
script_export_mode=2

[preset.0.options]

custom_template/debug=""
custom_template/release="$template"
variant/extensions_support=false
variant/thread_support=false
vram_texture_compression/for_desktop=true
vram_texture_compression/for_mobile=false
html/export_icon=true
html/custom_html_shell="res://shell.html"
html/head_include=""
html/canvas_resize_policy=2
html/focus_canvas_on_start=true
html/experimental_virtual_keyboard=false
progressive_web_app/enabled=false
progressive_web_app/ensure_cross_origin_isolation_headers=false
CFG
cd "$here"
rm -f "$out"/index.*
"$editor" --headless --path "$here" --import >/dev/null 2>&1 || true
"$editor" --headless --path "$here" --export-release "Web" "$out/index.html"
rm -f "$here/export_presets.cfg"
ls -la "$out"
