# C++20

Status: C++20 is the default. `scons cpp_standard=17` builds with C++17 as a fallback for compilers that cannot build C++20. C++17 stays the minimum accepted by `core/typedefs.h`; no existing code was converted to C++20 features.

Below: what the switch needed and what was measured (master 4cdc92990).

## What was needed (master 4cdc92990, GCC 13, Clang 18, mingw gcc 13, emsdk 6.0.12, NDK r29)

| Cause | Where | Fix |
| --- | --- | --- |
| `u8"..."` literals are `char8_t` in C++20 | `modules/gridmap/editor/grid_map_editor_plugin.cpp` (2 places) | plain literal, source is UTF-8 |
| `std::popcount` used when `__cplusplus >= 202002L` but `<bit>` not included | `thirdparty/amd-fsr3/FidelityFX/host/ffx_util.h` | `#include <bit>` |
| Deleted default constructor makes `GCHandleIntPtr` a non-aggregate, so `= { nullptr }` fails | `modules/mono/mono_gc_handle.h` (3 uses) | constructor taking `void *` |

Compiled without further errors: Linux editor with tests, Linux template, Windows mingw template (D3D12 off), Web template, Android arm64 template, Clang 18 syntax check of 9 core/scene/server files, Mono module syntax check.
Not covered: MSVC, Apple Clang, macOS/iOS, D3D12, Metal, the Mono glue build.

New warnings: none in our code. Three existing enum-arithmetic warnings change name (`-Wenum-conversion` to `-Wdeprecated-enum-*`), two more appear in `thirdparty/basis_universal`.

## Measurements (4 cores, same flags, GCC 13)

| | C++17 | C++20 |
| --- | --- | --- |
| Linux editor + tests, full build | 33 min | 38 min (noisy, other downloads ran meanwhile) |
| Linux template_release, full build | 19.5 min | 21 min |
| 20 representative files, 3 alternating rounds | 36.0 s | 38.1 s (about +6 %) |
| Editor binary | 206,914,224 B | 207,070,320 B (+0.08 %) |
| Template binary, stripped | 102,124,056 B | 102,198,168 B (+0.07 %) |
| Test suite | 2760 of 2761 pass | identical (same network test fails) |
| Runtime benchmarks (`bench/runtime`, 28 values, 3 alternating runs) | | geometric mean 0.98, within noise |

C++20 gives no speed-up by itself.
