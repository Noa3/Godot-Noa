#!/bin/bash
# Builds the NVIDIA DLSS package and checks it on a machine with an NVIDIA RTX GPU: Super Resolution, then Ray Reconstruction.
# Usage: tools/godot-noa/dlss_package_check.sh <godot-noa-editor> --accept-nvidia-license [--skip-build] [--dev-runtime] [--validation] [--variants]
#   --accept-nvidia-license  you accept https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt (build.py downloads NVIDIA's SDK, ~700 MB)
#   --skip-build             reuse the package from an earlier run
#   --dev-runtime            install NVIDIA's development runtime libraries (more logging, a debug overlay on Ctrl+Alt+F12). Test only.
#   --variants               run only the Ray Reconstruction variants (the debugging switches of the package, one at a time)
#   --validation             run with the Vulkan validation layers (needs them installed, for example vulkan-validation-layers)
# Needs: git, python3, scons, a C++ compiler, network access to github.com, a Vulkan driver of an NVIDIA RTX GPU, a display.
# Everything goes to packages/nvidia-dlss/build/pc_test (ignored by git); nothing of NVIDIA's is committed.
# Phases: sr (1080p, all scales), presets (which DLSS model presets give a picture), rr (path tracing with Ray Reconstruction).
# Output: the CHECK and INFO lines, the log files (also NGX's own log) and the png files in the output folder; exit code 1 if a check failed.
set -u
GODOT="$(realpath "$1")"
shift
ACCEPT=""
BUILD=1
DEV=""
VALIDATION=""
VARIANTS=""
for a in "$@"; do
	case "$a" in
		--accept-nvidia-license) ACCEPT="--accept-nvidia-license" ;;
		--skip-build) BUILD=0 ;;
		--dev-runtime) DEV="--dev-runtime" ;;
		--validation) VALIDATION="--gpu-validation" ;;
		--variants) VARIANTS=1 ;;
	esac
done
HERE="$(cd "$(dirname "$0")" && pwd)"
PKG="$HERE/../../packages/nvidia-dlss"
WORK="$(realpath -m "$PKG/build/pc_test")"
OUT="$WORK/out"
mkdir -p "$WORK" "$OUT"

write_project() { # raytracing enabled? (the renderer only has the path tracer when it is). Ray Reconstruction is off by default in the package: the rr phase switches it on.
	cat > "$WORK/project.godot" <<PROJ
config_version=5

[application]
config/name="dlss-package-check"

[display]
window/size/viewport_width=1920
window/size/viewport_height=1080

[rendering]
renderer/rendering_method="forward_plus"
raytracing/enabled=$1
scaling_3d/plugin="dlss"
scaling_3d/dlss/log_level=1
scaling_3d/dlss/ray_reconstruction=$1
scaling_3d/debug/dump_plugin_inputs_readable=$1
PROJ
}
cp "$HERE/dlss_package_check.gd" "$WORK/check.gd"

if [ "$BUILD" = 1 ]; then
	python3 "$PKG/build.py" --godot "$GODOT" $ACCEPT $DEV --install "$WORK" 2>&1 | tee "$OUT/build.log" | tail -15
	[ "${PIPESTATUS[0]}" = 0 ] || { echo "RESULT FAIL: the package did not build (see $OUT/build.log)"; exit 1; }
fi
mkdir -p "$WORK/.godot"
echo "res://addons/nvidia_dlss/nvidia_dlss.gdextension" > "$WORK/.godot/extension_list.cfg"
echo "Files in addons/nvidia_dlss:"
ls "$WORK/addons/nvidia_dlss" 2>/dev/null

rc=0
PHASES="sr presets rr"
[ -n "$VARIANTS" ] && PHASES="rrvariants"
for phase in $PHASES; do
	log="$OUT/$phase.log"
	echo "=== phase $phase (log: $log)"
	case "$phase" in rr|rrvariants) write_project true ;; *) write_project false ;; esac
	PHASE=$phase OUT_DIR="$OUT" "$GODOT" --rendering-driver vulkan $VALIDATION --path "$WORK" -s res://check.gd > "$log" 2>&1
	grep -E "^(registry|---|CHECK|INFO|MAD|RESULT|DLSS package|Look at|UPSCALER DUMP|The inputs|The output)" "$log"
	grep "^NGX:" "$log" > "$OUT/ngx_$phase.log"
	echo "--- NGX log lines about problems (all NGX lines are in $OUT/ngx_$phase.log):"
	grep -i -E "error|fail|warn|invalid|unsupported" "$OUT/ngx_$phase.log" | sort | uniq -c | sort -rn | head -20
	if [ -n "$VALIDATION" ]; then
		echo "--- Vulkan validation messages (first 30 distinct):"
		grep -i -E "validation|VUID" "$log" | sort | uniq -c | sort -rn | head -30
	fi
	echo "--- warnings and errors of the engine and the package:"
	grep -E "^(WARNING|ERROR)" "$log" | sort | uniq -c | sort -rn | head -20
	# The engine falls back to FSR 2 with this warning when the package does not run: always a failure here.
	if grep -q "Falling back to FSR 2" "$log"; then echo "CHECK $phase: no fallback to FSR 2 FAIL"; rc=1; fi
	if grep -q "^CHECK .* FAIL" "$log"; then rc=1; fi
	if grep -q "^ERROR: DLSS package" "$log"; then echo "CHECK $phase: no DLSS package errors FAIL"; rc=1; fi
	case "$phase" in rr|rrvariants) want="Ray Reconstruction" ;; *) want="Super Resolution" ;; esac
	if grep -q "DLSS package: created $want feature" "$log"; then
		echo "CHECK $phase: $want feature was created PASS"
	else
		echo "CHECK $phase: $want feature was created FAIL"
		rc=1
	fi
	# In the rr phase Super Resolution is created as well (stage pt_dlss_sr_067), in the other phases Ray Reconstruction must not be.
	if [ "$phase" != rr ] && [ "$phase" != rrvariants ] && grep -q "DLSS package: created Ray Reconstruction feature" "$log"; then
		echo "CHECK $phase: no Ray Reconstruction feature outside path tracing FAIL"
		rc=1
	fi
done
echo "Pictures: $OUT/*.png"
[ "$rc" = 0 ] && echo "ALL PASS" || echo "SOME CHECKS FAILED"
exit $rc
