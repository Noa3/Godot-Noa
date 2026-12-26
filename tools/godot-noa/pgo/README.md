# PGO release recipe

`pgo_build.py` builds an engine template with profile-guided optimization and checks the result.

```
python3 tools/godot-noa/pgo/pgo_build.py --out ~/pgo-run                 # your normal scons setup, add --scons-arg=...
python3 tools/godot-noa/pgo/pgo_build.py --out /tmp/pgo-run --minimal    # small CPU-only build, for a quick trial
```

It builds three times (baseline, instrumented, optimized), trains with the runtime benchmarks and compares
base and optimized binaries on every benchmark. It exits with 1 if any scenario is more than 3 % slower.

- Training mix: process/script/signal/tween/animation/instancing/loading benchmarks, GodotPhysics 2D and 3D,
  Jolt (3D, through a project copy with the Jolt setting), 2D and 3D areas and rays, containers (UI), and the
  dispatch micro benchmark. Add real games with `--train-project <folder>` (it runs headless for
  `--train-game-frames` frames).
- Hold-out: `--holdout` (default `churn,teardown,load_scripts`) are not trained; the table marks them, so you
  see what the profile does for code it did not see.
- LTO can be combined: `--lto=full`.
- GCC and Clang (`--compiler clang`, needs `llvm-profdata`). The instrumented binary is only a tool; ship only
  `godot_pgo`.
- Every export template (slim or not) has its own binary, so each one needs its own profile pass.
- The script builds with `disable_path_overrides=no` so the benchmark can run the binary in a project folder.
  For shipping, build once more with `disable_path_overrides=yes` and the same `-fprofile-use=<out>/profile`
  flags (the profile is read per source file; the option only changes one define).

Measured in the cloud (4 cores, minimal template, GCC): see `docs/godot-noa/RUNTIME_PERF.md`.
