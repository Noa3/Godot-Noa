#!/bin/bash
# Builds the NVIDIA DLSS package and checks it on a machine with an NVIDIA RTX GPU: Super Resolution, then Ray Reconstruction.
# Usage: tools/godot-noa/dlss_package_check.sh <godot-noa-editor> --accept-nvidia-license [--skip-build]
#   --accept-nvidia-license  you accept https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt (build.py downloads NVIDIA's SDK, ~700 MB)
#   --skip-build             reuse the package from an earlier run
# Needs: git, python3, scons, a C++ compiler, network access to github.com, a Vulkan driver of an NVIDIA RTX GPU, a display.
# Everything goes to packages/nvidia-dlss/build/pc_test (ignored by git); nothing of NVIDIA's is committed.
# Output: the CHECK lines, the log files and the png files in the output folder; exit code 1 if a check failed.
set -u
GODOT="$(realpath "$1")"
shift
ACCEPT=""
BUILD=1
for a in "$@"; do
	case "$a" in
		--accept-nvidia-license) ACCEPT="--accept-nvidia-license" ;;
		--skip-build) BUILD=0 ;;
	esac
done
HERE="$(cd "$(dirname "$0")" && pwd)"
PKG="$HERE/../../packages/nvidia-dlss"
WORK="$(realpath -m "$PKG/build/pc_test")"
OUT="$WORK/out"
mkdir -p "$WORK" "$OUT"

cat > "$WORK/project.godot" <<'PROJ'
config_version=5

[application]
config/name="dlss-package-check"

[display]
window/size/viewport_width=960
window/size/viewport_height=540

[rendering]
renderer/rendering_method="forward_plus"
raytracing/enabled=true
scaling_3d/plugin="dlss"
PROJ
cp "$HERE/dlss_package_check.gd" "$WORK/check.gd"

if [ "$BUILD" = 1 ]; then
	python3 "$PKG/build.py" --godot "$GODOT" $ACCEPT --install "$WORK" 2>&1 | tee "$OUT/build.log" | tail -15
	[ "${PIPESTATUS[0]}" = 0 ] || { echo "RESULT FAIL: the package did not build (see $OUT/build.log)"; exit 1; }
fi
mkdir -p "$WORK/.godot"
echo "res://addons/nvidia_dlss/nvidia_dlss.gdextension" > "$WORK/.godot/extension_list.cfg"
echo "Files in addons/nvidia_dlss:"
ls "$WORK/addons/nvidia_dlss" 2>/dev/null

rc=0
for phase in sr rr; do
	log="$OUT/$phase.log"
	echo "=== phase $phase (log: $log)"
	PHASE=$phase OUT_DIR="$OUT" "$GODOT" --rendering-driver vulkan --path "$WORK" -s res://check.gd > "$log" 2>&1
	grep -E "^(registry|---|CHECK|MAD|RESULT|DLSS package|Look at)" "$log"
	echo "--- warnings and errors in the log:"
	grep -E "WARNING|ERROR|Falling back|could not create a context" "$log" | sort | uniq -c | head -20
	# The engine falls back to FSR 2 with this warning when the package does not run: always a failure here.
	if grep -q "Falling back to FSR 2" "$log"; then echo "CHECK $phase: no fallback to FSR 2 FAIL"; rc=1; fi
	if grep -q "^CHECK .* FAIL" "$log"; then rc=1; fi
	[ "$phase" = sr ] && want="Super Resolution" || want="Ray Reconstruction"
	if grep -q "DLSS package: created $want feature" "$log"; then
		echo "CHECK $phase: $want feature was created PASS"
	else
		echo "CHECK $phase: $want feature was created FAIL"
		rc=1
	fi
done
echo "Pictures: $OUT/*.png"
[ "$rc" = 0 ] && echo "ALL PASS" || echo "SOME CHECKS FAILED"
exit $rc
