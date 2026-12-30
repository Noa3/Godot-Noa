#!/bin/bash
# Builds the NVIDIA DLSS package and checks it on a machine with an NVIDIA RTX GPU: Super Resolution, then Ray Reconstruction.
# Usage: tools/godot-noa/dlss_package_check.sh <godot-noa-editor> --accept-nvidia-license [--skip-build] [--dev-runtime] [--validation] [--variants] [--retry]
#   --accept-nvidia-license  you accept https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt (build.py downloads NVIDIA's SDK, ~700 MB)
#   --skip-build             reuse the package from an earlier run
#   --dev-runtime            install NVIDIA's development runtime libraries (more logging, a debug overlay on Ctrl+Alt+F12). Test only.
#                            The overlay text is drawn into the output, so a variant then only counts as a picture when the picture
#                            has real content (mean brightness), not just the overlay.
#   --variants               run only the Ray Reconstruction variants: ONE PROCESS PER VARIANT (the debugging switches of the package
#                            and the model presets, one at a time), then a summary of which ones give a picture
#   --retry                  the one last Ray Reconstruction run: 16-bit float normals, static and moving camera (3 processes), PASS or FAIL
#   --validation             run with the Vulkan validation layers (needs them installed, for example vulkan-validation-layers)
# Needs: git, python3, scons, a C++ compiler, network access to github.com, a Vulkan driver of an NVIDIA RTX GPU, a display.
# Everything goes to packages/nvidia-dlss/build/pc_test (ignored by git); nothing of NVIDIA's is committed.
# Phases: sr (1080p, all scales), presets (which DLSS model presets give a picture), rr (path tracing with Ray Reconstruction).
# Output: the CHECK, INFO and VARIANT lines, the log files (also NGX's own log) and the png files in the output folder; exit code 1 if
# a check failed. A Ray Reconstruction run counts as a picture only when the engine says that the plugin wrote one
# ("UPSCALER DUMP <id> output verdict"): UNCHANGED, BLACK, not-a-number values and a failed feature creation are failures.
set -u
GODOT="$(realpath "$1")"
shift
ACCEPT=""
BUILD=1
DEV=""
VALIDATION=""
VARIANTS=""
RETRY=""
for a in "$@"; do
	case "$a" in
		--accept-nvidia-license) ACCEPT="--accept-nvidia-license" ;;
		--skip-build) BUILD=0 ;;
		--dev-runtime) DEV="--dev-runtime" ;;
		--validation) VALIDATION="--gpu-validation" ;;
		--variants) VARIANTS=1 ;;
		--retry) RETRY=1 ;;
	esac
done
HERE="$(cd "$(dirname "$0")" && pwd)"
PKG="$HERE/../../packages/nvidia-dlss"
WORK="$(realpath -m "$PKG/build/pc_test")"
OUT="$WORK/out"
mkdir -p "$WORK" "$OUT"

# Ray Reconstruction variants: name|value of rr_debug|value of rr_render_preset|NGX log level (empty = 1). Every one runs in its own process.
# (The HDR flag is not a variant: NGX refuses Ray Reconstruction without it, "HDR Color required".)
VARIANT_LIST=(
	"base||"
	"base_ngx_verbose|||2"
	"no_matrices|no_matrices|"
	"matrices_transposed|matrices_t|"
	"matrices_gpu|matrices_gpu|"
	"no_specular_mv|no_spec_mv|"
	"depth_not_inverted|depth_inverted=0|"
	"mv_not_low_res|no_mv_low_res|"
	"frame_time_16ms|frame_time=16.7|"
	"reset_every_frame|reset|"
	"jitter_negated|jitter_neg|"
	"jitter_zero|no_jitter|"
	"pre_exposure_2|pre_exposure=2|"
	"exposure_scale_2|exposure_scale=2|"
	"preset_D||D"
	"preset_E||E"
	"preset_F||F"
)

write_project() { # $1: raytracing enabled? (the renderer only has the path tracer when it is), $2: NGX log level, $3: extra line for [rendering]. Ray Reconstruction is off by default in the package: the rr phases switch it on.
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
scaling_3d/dlss/log_level=${2:-1}
scaling_3d/dlss/ray_reconstruction=$1
scaling_3d/debug/dump_plugin_inputs_readable=$1
${3:-}
PROJ
}

# output_verdict <log> <dump id>: prints "<class>|<mean brightness>" where class is picture, overlay (a picture with only the dev
# overlay in it), BLACK, UNCHANGED, NONFINITE or NOVERDICT.
output_verdict() {
	local log="$1" id="$2" line verdict mean
	verdict="$(grep "^UPSCALER DUMP $id output verdict" "$log" | tail -1)"
	line="$(grep "^UPSCALER DUMP $id output [0-9]" "$log" | tail -1)"
	mean="$(echo "$line" | sed -n 's/.*ch0\[min [-0-9.]* max [-0-9.]* mean \([-0-9.]*\)\].*/\1/p')"
	[ -z "$mean" ] && mean="?"
	case "$verdict" in
		*"wrote a picture"*)
			if [ "$mean" != "?" ] && awk "BEGIN{exit !($mean < 0.005)}"; then echo "overlay|$mean"; else echo "picture|$mean"; fi ;;
		*BLACK*) echo "BLACK|$mean" ;;
		*UNCHANGED*) echo "UNCHANGED|$mean" ;;
		*"not numbers"*) echo "NONFINITE|$mean" ;;
		*) echo "NOVERDICT|$mean" ;;
	esac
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

if [ -n "$RETRY" ]; then
	# The one last Ray Reconstruction run (see packages/nvidia-dlss/README.md, "The last retry"). Three processes, one question: does
	# Ray Reconstruction give a picture once the normals buffer has the format the shaders declare (RGBA16F) and, in the second
	# run, with a moving camera (the earlier runs had a static scene: velocity exactly 0)? The third run is the old 8-bit format
	# with a moving camera, only to tell which of the two changes mattered.
	# PASS = at least one of the first two runs wrote a picture. FAIL = none did: the search is closed for good.
	declare -a retry_list=(
		"retry_f16_static|0||0"
		"retry_f16_moving|0|1|0"
		"retry_snorm8_moving|1|1|0"
	)
	id=200
	passes=0
	for entry in "${retry_list[@]}"; do
		IFS='|' read -r name snorm move _ <<< "$entry"
		log="$OUT/$name.log"
		extra="pathtracing/debug/dlss_rr_normals_snorm8=$([ "$snorm" = 1 ] && echo true || echo false)"
		write_project true 1 "$extra"
		echo "=== $name (normals $([ "$snorm" = 1 ] && echo 8-bit SNORM || echo RGBA16F), camera $([ "$move" = 1 ] && echo moving || echo static), dump id $id; log: $log)"
		PHASE=rrvariant VARIANT_NAME="$name" RR_DEBUG="" RR_PRESET="" MOVE="$move" DUMP_ID="$id" OUT_DIR="$OUT" "$GODOT" --rendering-driver vulkan $VALIDATION --path "$WORK" -s res://check.gd > "$log" 2>&1
		grep "^NGX:" "$log" > "$OUT/ngx_$name.log"
		grep -E "^(DLSS package: (created|first)|UPSCALER DUMP $id)" "$log" | cut -c1-400
		result="NO FEATURE (Ray Reconstruction was not created)"
		if grep -q "DLSS package: created Ray Reconstruction feature" "$log"; then
			IFS='|' read -r cls mean <<< "$(output_verdict "$log" "$id")"
			case "$cls" in
				picture) result="picture (mean brightness $mean)" ;;
				overlay) result="BLACK (only NVIDIA's dev overlay, mean $mean)" ;;
				BLACK) result="BLACK (DLSS wrote zeros)" ;;
				UNCHANGED) result="UNCHANGED (DLSS wrote nothing)" ;;
				NONFINITE) result="NOT A NUMBER values" ;;
				*) result="NO VERDICT (needs a debug editor with the input dump)" ;;
			esac
		fi
		echo "RETRY $name: $result"
		case "$name:$result" in retry_f16_*:picture*) passes=$((passes + 1)) ;; esac
		cp -f "$OUT/${id}_output.png" "$OUT/${name}_output.png" 2>/dev/null
		id=$((id + 1))
	done
	if [ "$passes" -gt 0 ]; then
		echo "RESULT PASS: Ray Reconstruction gave a picture with 16-bit float normals ($passes of 2 runs). Send $OUT/retry_*_output.png and the logs."
		exit 0
	fi
	echo "RESULT FAIL: no picture with 16-bit float normals, static or moving. The Ray Reconstruction search is closed. Send the three retry_*.log files."
	exit 1
fi

if [ -n "$VARIANTS" ]; then
	# One process per variant. The first line of the list is the base variant; everything else is compared with it.
	write_project true 1
	declare -a picture_variants=() bad_variants=()
	base_class=""
	id=100
	for entry in "${VARIANT_LIST[@]}"; do
		IFS='|' read -r name debug preset loglevel <<< "$entry"
		log="$OUT/variant_$name.log"
		write_project true "${loglevel:-1}"
		echo "=== variant $name (rr_debug '$debug', rr_render_preset '${preset:-package default}', NGX log level ${loglevel:-1}, dump id $id; log: $log)"
		PHASE=rrvariant VARIANT_NAME="$name" RR_DEBUG="$debug" RR_PRESET="$preset" DUMP_ID="$id" OUT_DIR="$OUT" "$GODOT" --rendering-driver vulkan $VALIDATION --path "$WORK" -s res://check.gd > "$log" 2>&1
		grep "^NGX:" "$log" > "$OUT/ngx_variant_$name.log"
		grep -E "^(DLSS package: (created|first)|DLSS package: Ray Reconstruction matrices|UPSCALER DUMP $id)" "$log" | cut -c1-400
		result="NO FEATURE (Ray Reconstruction was not created)"
		if grep -q "DLSS package: created Ray Reconstruction feature" "$log"; then
			if grep -q "NGX could not create the DLSS feature" "$log"; then
				result="CREATE FAILED (NGX refused this combination)"
			else
				IFS='|' read -r cls mean <<< "$(output_verdict "$log" "$id")"
				case "$cls" in
					picture) result="picture (mean brightness of the output $mean)" ;;
					overlay) result="BLACK (only NVIDIA's dev overlay is in the output, mean $mean)" ;;
					BLACK) result="BLACK (DLSS wrote zeros)" ;;
					UNCHANGED) result="UNCHANGED (DLSS did not write the output at all)" ;;
					NONFINITE) result="NOT A NUMBER values in the output" ;;
					*) result="NO VERDICT (is the editor a debug build with the input dump compiled in?)" ;;
				esac
			fi
		fi
		[ "$name" = base ] && base_class="$result"
		echo "VARIANT $name: $result"
		case "$result" in picture*) picture_variants+=("$name") ;; *) bad_variants+=("$name") ;; esac
		cp -f "$OUT/${id}_output.png" "$OUT/variant_${name}_output.png" 2>/dev/null
		id=$((id + 1))
	done
	echo "--- summary: variants that give a picture: ${picture_variants[*]:-none}"
	echo "--- summary: variants that do not: ${bad_variants[*]:-none}"
	case "$base_class" in
		picture*) echo "RESULT PASS: Ray Reconstruction gives a picture with the package's defaults" ; rc=0 ;;
		*) echo "RESULT FAIL: Ray Reconstruction gives no picture with the package's defaults (base: $base_class)"; rc=1 ;;
	esac
	echo "Pictures: $OUT/*.png  (variant_<name>_output.png is what DLSS wrote)"
	exit $rc
fi

PHASES="sr presets rr"
for phase in $PHASES; do
	log="$OUT/$phase.log"
	echo "=== phase $phase (log: $log)"
	case "$phase" in rr) write_project true 1 ;; *) write_project false 1 ;; esac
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
	case "$phase" in rr) want="Ray Reconstruction" ;; *) want="Super Resolution" ;; esac
	if grep -q "DLSS package: created $want feature" "$log"; then
		echo "CHECK $phase: $want feature was created PASS"
	else
		echo "CHECK $phase: $want feature was created FAIL"
		rc=1
	fi
	# In the rr phase Super Resolution is created as well (stage pt_dlss_sr_067), in the other phases Ray Reconstruction must not be.
	if [ "$phase" != rr ] && grep -q "DLSS package: created Ray Reconstruction feature" "$log"; then
		echo "CHECK $phase: no Ray Reconstruction feature outside path tracing FAIL"
		rc=1
	fi
	if [ "$phase" = rr ]; then
		# What DLSS wrote, judged by the engine (dump id 1: Super Resolution, 2: Ray Reconstruction). Only "picture" passes: a black
		# or unchanged output is a failure even when the picture on the screen looks bright.
		for pair in "1:Super Resolution" "2:Ray Reconstruction"; do
			id="${pair%%:*}"
			IFS='|' read -r cls mean <<< "$(output_verdict "$log" "$id")"
			if [ "$cls" = picture ]; then
				echo "CHECK rr: DLSS output of $id (${pair#*:}) is a picture, mean $mean PASS"
			elif [ "$cls" = NOVERDICT ]; then
				echo "INFO rr: no output verdict for ${pair#*:} (the editor has no input dump, release build?)"
			else
				echo "CHECK rr: DLSS output of $id (${pair#*:}) is a picture, but the verdict is $cls (mean $mean) FAIL"
				rc=1
			fi
		done
	fi
done
echo "Pictures: $OUT/*.png"
[ "$rc" = 0 ] && echo "ALL PASS" || echo "SOME CHECKS FAILED"
exit $rc
