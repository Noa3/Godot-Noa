#!/usr/bin/env bash
# Runs tests/renderer_budget in every renderer and scenario and prints one table.
# Usage: tools/godot-noa/renderer_budget.sh <godot-binary> [renderers] [count] [extra godot args]
#   renderers: comma list, default "forward_plus,mobile,gl_compatibility"
#   count: objects per scenario, default 2000
#   BUDGET_ARGS: extra arguments for the test scene, e.g. BUDGET_ARGS="--frames=300 --warmup=120"
# On Noa's PC run it without extra arguments. In the cloud with software Vulkan use
#   xvfb-run -a env VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json tools/godot-noa/renderer_budget.sh <binary>
# (only the counts and CPU times are meaningful there, not the GPU time).
set -u
BIN="${1:?usage: $0 <godot-binary> [renderers] [count] [extra godot args]}"
RENDERERS="${2:-forward_plus,mobile,gl_compatibility}"
COUNT="${3:-2000}"
shift $(( $# > 3 ? 3 : $# ))
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
PROJECT="$HERE/tests/renderer_budget"
SCENARIOS=(many_meshes same_mesh moving transparent multimesh lights lights_moving shadow_lights)
printf '%-16s %-14s %7s %8s %8s %8s %6s %7s %9s %8s\n' renderer scenario count wall_ms cpu_ms gpu_ms draws objects prims sh_draws
IFS=',' read -ra RS <<< "$RENDERERS"
for r in "${RS[@]}"; do
  for s in "${SCENARIOS[@]}"; do
    n="$COUNT"
    [[ "$s" == lights* ]] && n=$(( COUNT / 40 > 16 ? COUNT / 40 : 16 ))
    [ "$s" = shadow_lights ] && n=$(( COUNT / 250 > 4 ? COUNT / 250 : 4 ))
    line="$("$BIN" --rendering-method "$r" --path "$PROJECT" "$@" -- --scenario="$s" --count="$n" ${BUDGET_ARGS:-} 2>&1 | grep '^BUDGET' | tail -1)"
    if [ -z "$line" ]; then
      printf '%-16s %-14s %s\n' "$r" "$s" "no result (renderer not available or crashed)"
      continue
    fi
    get() { sed -n "s/.* $1=\([^ ]*\).*/\1/p" <<< "$line"; }
    printf '%-16s %-14s %7s %8s %8s %8s %6s %7s %9s %8s\n' "$r" "$s" "$(get count)" "$(get wall_ms)" "$(get cpu_ms)" "$(get gpu_ms)" "$(get draws)" "$(get objects)" "$(get prims)" "$(get shadow_draws)"
  done
done
