#!/bin/bash
# usage: run.sh <binary> <on|off> [args after --]
# Runs the test with the setting rendering/shading/translucent_ambient/enabled switched on or off (a copy of the project, the setting needs a restart).
bin=$1; mode=$2; shift 2
d=$(mktemp -d)
cp -r "$(dirname "$0")"/{main.gd,main.tscn,project.godot} "$d"/
if [ "$mode" = "on" ]; then sed -i 's/translucent_ambient\/enabled=false/translucent_ambient\/enabled=true/' "$d/project.godot"; fi
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
timeout 600 xvfb-run -a -s "-screen 0 1280x720x24" "$bin" --path "$d" --rendering-driver ${DRIVER:-vulkan} --rendering-method ${RM:-forward_plus} -- "$@" 2>&1 | grep -a "MEAN_\|RENDER_MS\|ERROR: [^C]\|SCRIPT"
rm -rf "$d"
