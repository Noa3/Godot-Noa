# Runtime benchmarks

Small headless benchmarks for the engine's CPU cost at runtime, plus memory and load time. They compare
commits (before/after a change); they do not measure the GPU.

```
python3 tools/godot-noa/bench/runtime/run.py --godot <binary> --out before.json   # all scenarios
python3 tools/godot-noa/bench/runtime/run.py --godot <binary> --out after.json
python3 tools/godot-noa/bench/runtime/run.py --compare before.json after.json
```

`--quick` runs 10x smaller sizes, `--scenarios a,b` selects some, `--repeat N` keeps the best of N runs
(the cloud and a busy PC are noisy; run before and after one after the other).

The binary is an editor build or a template build compiled with `disable_path_overrides=no`. A small
CPU-only build for the cloud (10 minutes on 4 cores):

```
scons platform=linuxbsd target=template_release optimize=speed disable_path_overrides=no tests=no \
  vulkan=no opengl3=no x11=no wayland=no modules_enabled_by_default=no module_gdscript_enabled=yes \
  module_godot_physics_2d_enabled=yes module_godot_physics_3d_enabled=yes module_text_server_fb_enabled=yes
```

| Scenario | What it shows |
| --- | --- |
| `process_script`, `process_empty` | Cost per node that has a `_process` (script and dispatch) |
| `transform_2d`, `sprites_2d`, `meshes_3d` | Moving many nodes: transform propagation and server calls |
| `physics_2d`, `physics_3d` | Many rigid bodies (use `--godot-arg=--physics-engine=Jolt` to compare engines) |
| `instantiate` | Instantiate, add and free a 60 node scene (microseconds each) |
| `churn` | Spawner: 20000 live scripted nodes, 50 (`rate=`) die and 50 are spawned every frame |
| `teardown`, `teardown_grouped` | Build, enter, free and queue_free 20000 nodes (level change), with/without a group |
| `load_scene` | Load time and RAM of a big scene as `.tscn` and as binary `.scn` |
| `signals_groups` | Signal emits and `call_group` over 5000 nodes |
| `order_check` | Not a benchmark: hash of the exact `_process`/`_physics_process` call order after random adds, frees, reparents and priority changes. Must be identical before and after a speed-only change. |

Every result also has `rss_mb` (process memory) and object counts. Video memory needs a windowed run on a
GPU and is not covered here yet.
