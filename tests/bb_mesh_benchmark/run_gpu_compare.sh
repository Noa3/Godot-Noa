#!/bin/sh
# Frame time and GPU time of the BBMesh benchmark scene in six configurations: plain meshes, BBMesh on the CPU,
# BBMesh on the GPU without culling, with frustum + normal cone culling, and with two-pass Hi-Z on top. Run on a machine with a real GPU, in a
# release/template build (dev builds are about 6x slower on the CPU side), from this folder:
#   GODOT=/path/to/godot ./run_gpu_compare.sh [instances]
# Writes bench_*.json and prints one line per configuration.
GODOT=${GODOT:-godot}
N=${1:-120}
cd "$(dirname "$0")" || exit 1
run() {
	name=$1
	shift
	"$GODOT" --rendering-method forward_plus --path . -- --instances="$N" --out="bench_$name.json" "$@" > "bench_$name.log" 2>&1
	python3 - "$name" <<'PY'
import json, sys
n = sys.argv[1]
try:
    d = json.load(open(f"bench_{n}.json"))
except Exception as e:
    print(f"{n:22s} FAILED ({e}), see bench_{n}.log")
    sys.exit(0)
f, g = d["frame_ms"], d.get("gpu_ms", {})
print(f"{n:22s} frame {f['mean']:7.2f} ms (p95 {f['p95']:7.2f})  gpu {g.get('mean', 0):7.2f} ms (p95 {g.get('p95', 0):7.2f})  bbmesh cpu {d.get('bbmesh_cpu_ms', {}).get('mean', 0):6.2f} ms  gpu-path instances {d.get('gpu_active_instances', 0)}  {d['gpu']}")
PY
}
run normal --mode=normal
run bbmesh_cpu --mode=bbmesh
run bbmesh_gpu_nocull --mode=bbmesh --gpu=1 --gpu-culling=0
run bbmesh_gpu_cull --mode=bbmesh --gpu=1 --gpu-culling=1
run bbmesh_gpu_hiz --mode=bbmesh --gpu=1 --gpu-culling=1 --gpu-occlusion=1
run bbmesh_gpu_hiz_fallback --mode=bbmesh --gpu=1 --gpu-culling=1 --gpu-occlusion=2
