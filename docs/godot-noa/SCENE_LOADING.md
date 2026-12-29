# Scene loading: order, priority and threads

How a scene gets from disk to the tree, what decides the order, and the things GodotN adds:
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

Off in the engine and in new projects for now (see "Hang with `preload`" below). When on, `SceneTree.change_scene_to_file()` and the start of the main scene use `ResourceLoader.load_parallel()`: the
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

### Hang with `preload` (found and fixed; setting still off until the PC check)

Upstream has had hangs and crashes with `use_sub_threads` (godotengine/godot issues 78734, 84012, 111202; 111202 was
fixed in 4.7 by PR 118824, 84012 was still open when this was written). Issue 84012 (scripts that `preload`, scenes with
autoload references) reproduces here: `tools/godot-noa/tests/parallel_scene_load_hang/run.py` generates 40 scenes whose
scripts preload helper scripts and scenes and use two autoloads, and starts the game many times with one scene change each.
Cloud, 4 cores, counted per start (30 s limit):

| Project | Setting off | Setting on |
| --- | --- | --- |
| scripts `preload` in a ring, plus autoloads (first test) | 0 of 300 | 13 of 600 (2.2 %) |
| scripts `preload` without a ring, plus autoloads | not run | 13 of 300 (4.3 %) |
| the checked-in test (no ring, 90 starts) | 0 of 90 | 6 of 90 (6.7 %) |
| no `preload` at all, autoloads kept | not run | 0 of 200 |
| no autoload names in scripts, `preload` kept | not run | 6 of 200 (3 %) |

The old low priority `load_threaded_request(.., true)` did not hang in 200 starts of the same project, but it
also runs on one worker thread on 4 cores; the normal priority tasks use the whole pool and make the race likely.

**Cause (found with a debug build, stacks of all threads of a hanging start).** Two independent bugs, both in code
that was already in upstream's loader and worker pool; only the normal priority tasks made them likely:

1. A loader task waits for a task another thread is running by polling (`delay_usec(1000)`). While GDScript analyses a
   script that `preload`s a scene, the thread holds the `GDScriptCache` lock (inside an "unlock allowance zone", which
   the worker pool lifts only when a thread blocks in `yield` or `wait_for_task_completion`). The polling sleep did not
   lift it, and the scene it waited for needed the same lock for another script. Fix: the sleep now goes through
   `WorkerThreadPool::thread_sleep_unlocking_allowance_zones()`, which lets go of the registered locks like a yield.
2. `WorkerThreadPool` kept the "yield is over" flag per thread. A task run nested on a thread whose task is yielding
   (the pool does that while it waits) could take the notification meant for the yielding task, which then slept
   forever although the scene it waited for was loaded. Fix: the flag is per task.

After both fixes: 0 hangs in 1998 starts with the setting on (0 in 1998 off). With only fix 1: 17 of 999. With none:
13 of 300. The setting stays off by default until the same check has also run on the PC; flipping it for new projects
is the one line in `EditorNode::get_initial_settings()`.

## Scripts one after the other (`application/run/scripts_in_sequence_when_parallel`, experiment, off)

Scripts load slower in parallel than serially (cloud 4 cores 444 ms serial, 453 ms parallel; PC with 32 cores 277 ms serial,
461 ms parallel, warm), because their compilation is serialized by the `GDScriptCache` lock and the workers only wait for it.
With the setting on, a scene that loads with sub-threads (`parallel_scene_loading`, or `load_threaded_request` with
`use_sub_threads`) first hands all its other dependencies to the pool and then loads its `.gd`/`.gdc` scripts one after
the other on the loading thread. Off by default for every project; it goes into the engine for good only if the PC shows a
clear gain. Cloud, 4 cores, `change_scene_to_file` with `parallel_scene_loading` on, 7 runs, median: warm 547 -> 526 ms,
cold 566 -> 550 ms (about 4 %). Measure with
`python3 tools/godot-noa/bench/scene_load/run.py --godot <editor> --out /tmp/sl_a --renderer window --runs 7` and the same
with `--scripts-in-sequence` (compare the `chg_para` column, `total_ms` row). The hang check
(`parallel_scene_load_hang/run.py`) runs this variant as the third mode "on_seq".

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
| Hang check with scripts that `preload` (many starts, setting off and on; prints hangs per mode; 1000 or more runs) | `python3 tools/godot-noa/tests/parallel_scene_load_hang/run.py --godot <editor binary> --runs 200` |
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

## Found on the way: `CACHE_MODE_IGNORE_DEEP` with a cyclic scene

On unmodified master, `ResourceLoader.load_threaded_request(path, "", use_sub_threads, CACHE_MODE_IGNORE_DEEP)` of a
scene that instances itself in a cycle (A instances B, B instances A) crashes (segmentation fault with
`use_sub_threads` false, a hang at exit with true). `CACHE_MODE_REUSE`, `IGNORE`, `REPLACE` and `REPLACE_DEEP` are fine, and
the cycle error of the default mode is reported normally. Only the `_DEEP` modes pass their cache mode on to the
referenced files, so `parallel_scene_loading` (always `REUSE`) cannot reach it. Repeated `IGNORE_DEEP` loads of one scene
in a single process also fail from the second load on (script with `class_name`: "referenced non-existent resource").
The crash is fixed here: the cause was endless recursion (a load that ignores the cache never joins a running task for
the same path, so A started B started A ...). Such a load is now refused when one of its own parent tasks already loads
that path, with a warning, like the cyclic case with the cache on. The test is in `parallel_scene_load` (two children).
The repeated-load failure with scripts is the same on unmodified master and is not fixed here.
