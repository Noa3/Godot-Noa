# CPU instruction sets

One executable runs on every CPU of its platform. Hot loops that gain from wider vectors exist several times and the right one is picked when the program starts. The result of every variant is identical.

## What the build assumes today (Godot 4.9-dev, checked 2026-12-26)

| Part | Instruction sets |
| --- | --- |
| Engine code, x86-64 | Built for SSE 4.2 + POPCNT (`SConstruct`). No AVX/AVX2: the compiler never uses them. |
| Engine code, arm64 | NEON (part of every arm64 CPU). Nothing to pick. |
| Jolt Physics | Built with `-msse4.2` (`modules/jolt_physics/SCsub`), so its AVX2/AVX-512 code is not used. It decides at compile time, no run-time switch. |
| Embree (`raycast`) | Only the SSE2 target is built (`EMBREE_TARGET_SSE2`, lowest ISA), no AVX2 variants. |
| WebP, zstd, basis_universal | Choose by themselves at run time (WebP has SSE2/SSE4.1/AVX2/NEON files, zstd uses BMI2 when present). |
| astcenc | Decode only, plain C++. |

## What this adds

- `CPUFeatures` (`core/os/cpu_features.h`): CPUID and XGETBV detection (the operating system must save the AVX/AVX-512 registers too). Levels: `baseline` (what the build uses), `avx2`, `avx512` (F, VL, DQ, BW).
- Cap the level: `--cpu-level <auto|avx512|avx2|baseline>`, environment variable `GODOT_CPU_LEVEL`, `PackedMath.cpu_level` from a script, `CPUFeatures::set_max_level()` from C++. A level the CPU does not have is never used. `--verbose` prints the detected features.
- `modules/packed_math/kernels_*.cpp`: the loops of `PackedMath` that gain (sum/dot, clamp, min/max, vector length and distance, vec2/vec3 transform) built three times from `packed_math_kernels.inc`, with `-mavx2` / `-mavx512*` (`/arch:AVX2`, `/arch:AVX512` on MSVC) in `SCsub`. Only on x86-64; elsewhere there is only the baseline build.

## Same result on every CPU

- `-ffp-contract=off` and `-mno-fma` for every build of the loops: no fused multiply-add, so a product and a sum are rounded as in the baseline. (FMA changes the last bits; it would make multiplayer results differ between machines.) Checked with `objdump`: no `vfmadd` in any variant.
- Sums keep one fixed order (8 running sums per block of 4096, blocks added in order), whatever the vector width.
- Tests (`--test --test-case="*PackedMath*"`) run every loop at every level this CPU has, with and without threads, and compare bit for bit; the baseline is compared with the engine's own `Vector3`/`Transform` functions.

## Rules for adding a loop

1. Put it into `packed_math_kernels.inc` and the table in `packed_math_kernels.h`. Plain types, `<cmath>`, nothing from the engine's headers: a shared inline function compiled with different flags in two files can be merged by the linker into the AVX2 copy, which then crashes on a CPU without AVX2.
2. Same operations in the same order as the engine's function it replaces. No `fmaf`, no `-ffast-math`.
3. Measure it first (`tools/godot-noa/bench/packed-math/bench_levels.gd`, optimised build). Many loops over big arrays are limited by memory and gain nothing.
4. Only for single precision builds; `REAL_T_IS_DOUBLE` uses the generic code.

## Measured (container Xeon, AVX-512 full width, g++ 13 `-O3`, ns per element, cache-sized arrays of 16384)

| loop | baseline | avx2 | avx512 |
| --- | --- | --- | --- |
| sum | 0.201 | 0.120 | 0.099 |
| dot | 0.201 | 0.123 | 0.123 |
| clamp | 0.164 | 0.131 | 0.122 |
| vec3_distance_to | 0.554 | 0.343 | 0.301 |
| vec3_transform | 0.779 | 0.684 | 0.287 |
| vec2_transform | 0.282 | 0.255 | 0.229 |
| min / vec2_length | 0.103 / 0.217 | 0.127 / 0.212 | 0.130 / 0.230 |

For 1 million elements (not in cache) most loops are limited by memory and the three levels are within 10 % of each other; `sum` still gains 1.45x and `vec3_transform` 1.1x with AVX-512. Honest summary: wider vectors help compute-heavy loops on data in the cache, not plain passes over big arrays. AVX-512 on AMD Zen 4 runs 512-bit operations as two 256-bit ones, so expect less than the table there; the PC measurement decides whether the `avx512` level stays for each loop.

## Not done here

- NEON: nothing to pick on arm64 (it is the baseline). Other ARM extensions (dot product, SVE) go with the ARM work.
- Culling, skinning, particles, audio mixing, physics: not measured yet. Jolt would need a second build (compile-time choice) to use AVX2; Embree would need its AVX2 targets built.
