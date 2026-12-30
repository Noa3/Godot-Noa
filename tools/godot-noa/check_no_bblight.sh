#!/bin/bash
# Checks that the Forward+ GI shaders compile in a build without BBLight (scons bblight=no), with SDFGI on and off.
# usage: tools/godot-noa/check_no_bblight.sh <godot binary built with bblight=no> [extra godot arguments]
# The shaders are compiled when the renderer starts, so a name that is only defined inside a BBLight block shows up as shader errors, and the
# engine can crash at exit (an empty shader version). The check fails on any error line (except the harmless global script cache one) or exit code.
# Needs xvfb-run and a Vulkan driver (lavapipe is enough). Run it from the repository root.
bin=$1; shift
status=0
for gi in "SDFGI on|" "SDFGI off|--nogi"; do
	name=${gi%%|*}; arg=${gi#*|}
	out=$(xvfb-run -a -s "-screen 0 1280x720x24" "$bin" "$@" --path tests/bblight --rendering-driver vulkan --rendering-method forward_plus -- --bb=0 --frames=10 --cam=in $arg --out=/tmp/check_no_bblight.png 2>&1)
	code=$?
	errors=$(echo "$out" | grep -a "ERROR\|SHADER ERROR\|SCRIPT ERROR" | grep -av 'Condition "status < 0"\|Could not load global script cache' | head -5)
	if [ $code -ne 0 ] || [ -n "$errors" ]; then
		echo "FAIL ($name): exit code $code"
		echo "$errors"
		status=1
	else
		echo "PASS ($name)"
	fi
done
exit $status
