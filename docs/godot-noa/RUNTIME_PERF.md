# Runtime speed, memory and loading time

How we measure and what we found (2026-12-25). Rule from Noa: never convert the user's systems. Work goes
into the engine (no change needed in the game) and into the export (the exported copy only).

## Measuring

| Tool | What it measures | Needs |
| --- | --- | --- |
| `tools/godot-noa/bench/runtime/run.py` | CPU cost of nodes, scripts, physics, spawning, freeing, scene and script loading, RAM | any build, headless |
| `tools/godot-noa/bench/gpu/run_gpu.py` | Video memory, frame time, draw calls, GPU time, hitches while warming up (shader and pipeline compiles) | a window and a GPU |

```
python3 tools/godot-noa/bench/runtime/run.py --godot <bin> --out before.json
python3 tools/godot-noa/bench/gpu/run_gpu.py --godot <bin> --out gpu_before.json
# same with the changed build, then:
python3 tools/godot-noa/bench/runtime/run.py --compare before.json after.json
python3 tools/godot-noa/bench/gpu/run_gpu.py --compare gpu_before.json gpu_after.json
```

`run.py --scenarios order_check` must print the same `order_hash` before and after a change that only
makes things faster (it hashes the exact `_process` order after random adds, frees, moves and priority
changes). Engine tests: `tests/scene/test_scene_tree_process_order.cpp`.

## Findings: runtime

- Per node the engine is already cheap (empty `_process` ~57 ns, a small script ~230 ns). Little to win there.
- Adding and removing many nodes was expensive: the process list was re-sorted whenever a node was added and
  removed nodes were searched linearly (quadratic when a big scene is freed). Fixed in PR 63: freeing 20 000
  processing nodes 167 -> 55 ms, a spawner with 20 000 live nodes 10.9 -> 7.7 ms per frame.
- A node costs about 1 KB of RAM (`Node` 680 B, `Node2D` 1064 B, `Sprite2D` 1120 B); shrinking that is a large
  change for a small gain.

## Findings: loading

What loading a big scene consists of, with measured CPU parts (release build, one core):

| Part | Measured | Notes |
| --- | --- | --- |
| Reading the file | not measured | from a PCK it is one sequential read per resource |
| Parsing the scene | `.tscn` 388 ms vs binary `.scn` 35 ms for 20 000 nodes | the export already converts text resources to binary (`editor/export/convert_text_resources_to_binary`, on by default) |
| Creating the nodes | 31 ms per 20 000 nodes (~1.5 us each) | cheap |
| Scripts | 5.4 ms per 400 line script (100 scripts: 0.54 s), +~0.14 MB RAM each | callgrind: parse 49% (tokenizing only 15%), analyze 24%, compile 16%. Binary tokens (default in exports) can save at most the tokenizing part. The threaded loader only gains ~8% because script compilation is serialized. |
| Textures | needs the editor import, not measured here | VRAM compressed textures need no decode (only upload); lossless/WebP textures are decoded on the CPU |
| Shaders and pipelines | only visible with a GPU (`hitch_max_warmup_ms` in the GPU benchmark) | first use compiles; the shader baker (`shader_baker/enabled` in the export preset, off by default) precompiles them into the export |

## What the export could prepare (proposals, not built)

1. Scripts are the biggest measured CPU cost of loading and nothing caches the analyzed result. A cache of
   compiled scripts written at export fits the thread "Skripte beim Export zu nativem Code"; coordinate there.
2. Turn on the shader baker by default for release exports on Vulkan, D3D12 and Metal (check size and export time first).
3. Pack resources in the order a typical start loads them (record once in a run, store the order in the
   export) so the first seconds read sequentially. Needs a measurement on a slow disk first.
4. Texture formats per target at export: choose VRAM compressed instead of lossless where the user allows it
   (optional switch, quality changes). The GPU benchmark has `textures_uncompressed` and `textures_bptc` to measure the gain.
