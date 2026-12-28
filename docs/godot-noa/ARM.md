# Godot-Noa on ARM (arm64)

This page says which ARM platforms of Godot-Noa build, and what was tested and what was only built. "Built" means the compiler and linker finished without errors. "Tested" means it ran and the checks passed. Nothing here ran on real ARM hardware yet: all runs were in an emulator (qemu) on an x86_64 computer.

| Platform | Built | Tested | How |
|---|---|---|---|
| Linux arm64, editor and templates | yes | yes, in qemu | cross compiler `aarch64-linux-gnu-g++` (Ubuntu 24.04, GCC 13) |
| Android arm64 (`arm64-v8a`), engine library | yes (template_debug) | no | NDK 29.0.14206865, `scons platform=android arch=arm64` |
| Windows arm64, templates | yes (template_debug) | no | llvm-mingw 20251202 (clang), `use_mingw=yes use_llvm=yes` |
| macOS arm64 (Apple Silicon) | no | no | needs a Mac or the Apple SDK, which we cannot download in the cloud |
| iOS, visionOS | no | no | same |

Godot's own build files already supported all of these processors. The work for Godot-Noa was to build every Godot-Noa module on them, run the tests, and fix what broke.

## What was tested (Linux arm64, qemu-aarch64 user mode, `-Os`, 2026-12-26)

- The whole unit test suite (`--test`, 2298 test cases, 608 487 assertions) with the arm64 editor: 2297 test cases passed. The one failure is `[IP] resolve_hostname`, which expects the name `localhost` to resolve to IPv6 `::1`; the container has no IPv6 entry, so this has nothing to do with the processor. 3 cases are skipped as on x86 (no embedding mock server). The x86_64 editor gives the same count (2297 of 2298, same failure).
- `@native` functions (`--test-case="*native functions give*"`): the library is built for `aarch64-linux-gnu` once with the cross `gcc` (as `cc` on the `PATH`) and once with `zig` (the package of the package manager), loaded into the arm64 editor, and gives the same results and errors as the script VM, 126 assertions each. Under qemu a plain `cc` is the x86 compiler of the host, so the test only means something with one of these two on the `PATH`; on a real ARM computer the system `cc` is an arm64 compiler. The same C file also compiles with `zig cc -target aarch64-windows-gnu` (a Windows arm64 DLL; not run).
- Same results as x86_64: `tools/godot-noa/test_arch_compare.py` runs one script on two binaries and compares the lines. It covers PackedMath (every group, with and without threads), the math functions of the C library, noise, a 3D curve and 300 steps of GodotPhysics3D with 40 bodies. All 15 result lines were equal between the x86_64 editor (natively) and the arm64 editor (qemu).

## Why results are the same

All platforms build with `-ffp-contract=off` (Linux, Windows, Android, macOS, iOS; MSVC uses `/fp:precise`), so the compiler never fuses `a * b + c` into one instruction, which x86 and ARM would round differently. `PackedMath` also fixes the order of its sums. The result is the same on the same operations, but the physics engines are not promised to be bit-identical across processor types; the comparison script shows where we stand.

## NEON (vector instructions)

`packed_math` has plain loops. GCC 13 at `-O3` turns the float loops into NEON instructions on arm64 (`fadd v0.4s ...`), checked in the object code for add, sub, mul, div, min, max, lerp, clamp, abs, sum, dot and the Vector3 and Vector2 groups. So no hand-written NEON code was added: it would not do anything the compiler does not do already, and we cannot measure speed without a device. If a measurement on a real device shows a loop that stays scalar, that loop gets a NEON version then. x86 was not touched.

## What does not exist on ARM

- DLSS (NVIDIA ships its SDK for x86 Windows and x86_64 Linux only). The Streamline code is left out of Windows arm64 builds (`SConstruct`).
- XeSS: not looked at here; it belongs to the upscaler packages (thread "DLSS und FSR als Pakete anbieten"), which also checks Arm's own upscaler. On ARM GPUs (Mali, Adreno, Apple) FSR 3.1 (built in, `scons fsr3=no` turns it off) is the upscaler for now.
- Path tracing needs Vulkan ray tracing or ray query. Some newer phone GPUs (Mali Immortalis, Adreno 7xx) offer it, but nothing here ran on one, so the ray tracing code is only built for ARM, not tested.
- The Android SDK tool the editor downloads (`android` command line tool) exists for Linux x86_64 only; an arm64 Linux editor cannot set up the Android SDK itself (the Java part picks the arm64 JDK already).

## What was fixed because of this

- The module `content_packs` did not compile for any Windows build (Windows defines the macro `STATUS_PENDING`). The C++ name is now `STATUS_WAITING`; scripts still see `ContentOperation.STATUS_PENDING`.
- The `@native` differential test always built an x86_64 library, so on an ARM computer it was skipped. It now follows the processor of the computer.
- The example files of the server export (`write_example_files`) named the Linux server `game.x86_64` also for arm64 exports; they now use the architecture of the export preset.
- A first arm64 editor build with `optimize=none` failed to link ("relocation truncated"): arm64 direct calls reach 128 MB and an unoptimised editor is bigger. Optimised builds (`speed`, `size`) are fine. A debug build of the editor for ARM therefore needs `optimize=size` or `speed_trace`.

## Build recipes

`tools/godot-noa/build_arm_cross.sh` has the commands (`linux`, `android`, `windows`). On an arm64 computer (a Raspberry Pi 5, an Apple Silicon Mac, a Snapdragon laptop) build as usual with `scons platform=<linuxbsd|macos|windows> target=editor`; `arch` is chosen from the computer.

## Still to do (needs a device)

1. Run the editor and a template on a real arm64 Linux computer or a phone: start, a scene with 3D and 2D, export and run, compare with `test_arch_compare.py`.
2. Android: build the template with Gradle, install on a phone, run the benchmark in `tools/godot-noa/bench` (Noa offered a phone test later).
3. Measure PackedMath, `Parallel` and the worker pool on a big.LITTLE phone (8 cores of different speed); the worker pool uses all cores today, like upstream Godot.
4. macOS arm64 build on a Mac.
