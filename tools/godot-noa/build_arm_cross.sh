#!/bin/bash
# Cross builds of Godot-Noa for ARM64 on an x86_64 Linux computer (Ubuntu/Debian names, see docs/godot-noa/ARM.md).
#
#   tools/godot-noa/build_arm_cross.sh linux   [editor|template_debug|template_release] [extra scons arguments]
#   tools/godot-noa/build_arm_cross.sh android [template_debug|template_release]        (needs ANDROID_HOME with NDK 29.0.14206865)
#   tools/godot-noa/build_arm_cross.sh windows [template_debug|template_release]        (needs llvm-mingw, MINGW_PREFIX=<its folder>)
#
# Needs: g++-aarch64-linux-gnu (for linux), scons, python3-zstandard (pip install zstandard).
# Run the result with:  qemu-aarch64 -L /usr/aarch64-linux-gnu bin/godot.linuxbsd.editor.arm64 ...
set -e
cd "$(dirname "$0")/../.."
platform=${1:-linux}
target=${2:-template_debug}
shift 2 || true
jobs=${JOBS:-$(nproc)}
case "$platform" in
linux)
	exec scons -j"$jobs" platform=linuxbsd arch=arm64 target="$target" \
		CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ \
		use_sowrap=yes x11=yes wayland=no fontconfig=no speechd=no dbus=no pulseaudio=no alsa=no udev=no \
		optimize="${OPT:-size}" debug_symbols=no "$@"
	;;
android)
	: "${ANDROID_HOME:?ANDROID_HOME must point to an Android SDK with ndk/29.0.14206865}"
	exec scons -j"$jobs" platform=android arch=arm64 target="$target" optimize="${OPT:-size}" debug_symbols=no "$@"
	;;
windows)
	: "${MINGW_PREFIX:?MINGW_PREFIX must point to the llvm-mingw folder}"
	exec scons -j"$jobs" platform=windows arch=arm64 use_mingw=yes use_llvm=yes mingw_prefix="$MINGW_PREFIX" \
		target="$target" optimize="${OPT:-size}" debug_symbols=no d3d12=no "$@"
	;;
*)
	echo "unknown platform: $platform (linux, android, windows)" >&2
	exit 2
	;;
esac
