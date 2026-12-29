# Scene loading: order, priority and threads

How a scene gets from disk to the tree, what decides the order, and the three things GodotN adds:
the project setting `application/run/parallel_scene_loading`, the loader's task priority, and a pack that follows
the order the game asks for its files (`--record-load-order`, export option `Load Order File`).

## How it works (master, before this change)

- A `.tscn` lists its external resources (`[ext_resource]`) in the order of **first use** when the editor saved it.
  The loader asks for them in that order, then waits for them in the order they are used. Nothing sorts by
  importance, size or distance to the camera. (Streaming modules that do sort: `WorldStreamer3D` by distance to the
  player, texture streaming by mip level.)
- `ResourceLoader.load()`, `SceneTree.change_scene_to_file()` and the start of the main scene load **on the calling
  thread, one resource after the other**. Only `load_threaded_request(path, hint, use_sub_threads = true)` spreads the
  references over the worker pool.
- Every loader task is a **low priority** pool task. Low priority tasks may use only
  `threading/worker_pool/low_priority_thread_ratio` (0.3) of the pool: on 4 cores that is one thread, so
  `use_sub_threads = true` gained nothing at all in the measurement below, on 32 cores it is about nine threads.
  That limit is right for loads in the background (the frame stays smooth) and wrong when the main thread waits.
- GDScript compiles one script at a time, so a scene that mostly consists of scripts gains little from threads.
- In an export the files lie in the pack in the order of the editor's file tree, not in the order the game reads them.

## Project setting `application/run/parallel_scene_loading`

Off in the engine (existing projects behave as before), on in projects created in the editor.
When on, `SceneTree.change_scene_to_file()` and the start of the main scene use `ResourceLoader.load_parallel()`: the
scene and everything it references load on all pool threads at **normal priority**, the calling thread waits and helps
(it runs queued loader tasks itself). Same scene as before; only order and threads of the work differ.
`load()`, `preload()` and `ResourceLoader.load()` are untouched.

What can differ for a project (and why the engine default is off):

| Thing | Serial | Parallel |
| --- | --- | --- |
| `_init()` of a `Resource` script, `@tool` code that runs on load | main thread | a worker thread: must not touch the scene tree or other main-thread-only APIs |
| script `ResourceFormatLoader._load()` | main thread | a worker thread; it may be called one extra time for the same file |
| order of side effects between resources | file order | not defined |
| errors (missing dependency, cyclic scene) | same answer, same messages | same answer; messages may come in another order |

Upstream has had hangs and crashes with `use_sub_threads` (godotengine/godot issues 78734, 84012, 111202; the last one
fixed in 4.7 by PR 118824). 84012 (4.1 to 4.3, scenes with autoload references, `preload`) was still open when this was
written. Our test below does not reproduce a hang, but it is a small scene; the PC stress run is the real check, and the
setting is the way out for a project that has a problem.

## Load order file

`godotn --record-load-order order.txt` (game or editor run, written when the program quits) saves the order in which
the ResourceLoader got its first request for each `res://` file, one per line. The export option
`Godot Noa > Load Order File` (`godot_noa/load_order_file`, empty by default) makes the exporter write the files named in
it **first, in that order**, then all others in the order they always had. The directory of the pack stays sorted
as before, so every GodotN and Godot build reads such a pack. Same project plus same order file gives the same bytes.
It works with Compress Files (the files wait in order for the parallel compressor) and for patch packs (changed files
only, in order). Without the option the export is byte-identical to before (the test checks that).

Why: on a hard disk, a network drive or a cold phone flash every jump in the pack is a seek. On a fast SSD it matters
little; measure before you rely on it (`pck_locality.py`).

## Tests and tools

| What | Command |
| --- | --- |
| Same result, errors, change_scene, stress (300 scenes at once, three rounds) | `godotn --headless --path tools/godot-noa/tests/parallel_scene_load --import` once, then `godotn --headless --path tools/godot-noa/tests/parallel_scene_load` (prints `RESULT: PASS`) |
| Pack order, reproducibility, Compress Files, packs start | `python3 tools/godot-noa/tests/load_order_export/run.py --godot <editor binary>` |
| How long a big scene takes, serial / parallel / change_scene, warm and cold, by resource type | `python3 tools/godot-noa/bench/scene_load/run.py --godot <editor binary> --out /tmp/sl [--renderer window]` |
| How well a pack matches a load order | `python3 tools/godot-noa/bench/scene_load/pck_locality.py game.pck order.txt --project <dir>` |

`run.py` builds its own test project (96 textures of 512x512, 48 meshes of ~12 000 triangles, 96 scripts of 300 lines,
96 materials, 24 sub scenes, one main scene that references all of them) and imports it. It needs the editor binary.
The cloud build is headless (no GPU): the numbers cover reading, decoding, script compiling and building resources, not
uploads to the GPU. On a PC use `--renderer window` so that `instantiate` and `two frames` include uploads and the first
draw.

## Measured (cloud, 4 cores, headless, 5 runs, median)

Whole scene, load until the scene is in the tree:

| | serial `load()` | `load_threaded_request(.., true)` (low priority) | `change_scene_to_file`, setting off | `change_scene_to_file`, setting on |
| --- | --- | --- | --- | --- |
| warm file cache | 818 ms | 828 ms | 815 ms | **555 ms (1.47x)** |
| cold file cache | 953 ms | 953 ms | 947 ms | **582 ms (1.63x)** |

By resource type, serial warm: textures 262 ms (55 MB), scripts 442 ms, meshes 16 ms (43 MB), reading the raw
files 37 ms and 10 ms. With ratio 1.0 instead of 0.3 the old API gained 20% too (820 to 650 ms), which is the same
effect as the normal priority. The part that does not parallelise is script compiling.

Pack order (test project at scale 0.3, 144 reads in load order): without the option 95 jumps (2.7 GB of summed jump distance in a 74 MB pack);
with it 1 jump; with Compress Files on 1 jump.
