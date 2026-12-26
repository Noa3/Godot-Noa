# Thread scaling benchmark

Shows how engine work scales with the number of worker threads (1, 2, 4, 8, 16, 32 ...). Use it to
compare commits and to find where extra cores stop helping (Amdahl limit, lock waits, wake-up cost for
small groups, false sharing).

```
python3 tools/godot-noa/bench/threads/run.py --godot <binary> --threads 1,2,4,8,16,32 --repeat 3 --out master.json
python3 tools/godot-noa/bench/threads/run.py --godot <binary> --threads 1,2,4 --pin    # behave like a 2 / 4 core PC
python3 tools/godot-noa/bench/threads/run.py --godot <binary> --scenarios physics_3d_stacks,physics_3d_pile_big --physics3d "Jolt Physics"   # Jolt instead of GodotPhysics (editor build or a build with module_jolt_physics_enabled=yes)
```

The binary is an editor build or a template build compiled with `disable_path_overrides=no`
(recipe: see `tools/godot-noa/bench/runtime/README.md`, a CPU-only build is enough). Everything is
headless, so the GPU is not measured. The pool size of each run is set through
`threading/worker_pool/max_threads` in a temporary copy of the project; `--pin` also limits the CPUs
with `taskset`. Numbers are the best of `--repeat` runs, in microseconds per frame (or per call for
`pool_*`). A scaling column of 3.8x at 4 threads is almost perfect, 1.0x means no gain, below 1.0x means
the extra threads made it slower.

| Scenario | What it shows |
| --- | --- |
| `pool_group_big`, `pool_group_light` | One group task with 100000 script elements (about 1.7 µs / 70 ns each) |
| `pool_group_small`, `pool_group_tiny` | Many tiny groups (8 / 2 elements): cost of waking threads |
| `pool_tasks` | 2000 separate tasks per round: submit and wait cost, lock contention |
| `main_group`, `thread_groups`, `thread_groups_few` | 64 / 4 sibling groups of 50 script nodes; main thread vs `Sub Thread` groups |
| `anim_main`, `anim_threaded` | 200 AnimationPlayers with 80 tracks each, main thread vs sub-thread groups |
| `physics_3d_islands`, `physics_3d_pile`, `physics_3d_pile_big`, `physics_3d_stacks`, `physics_2d_islands` | 1000 / 2000 independent islands (they fall asleep quickly), one pile of 600 / 3000 boxes, 4000 boxes in 1000 stacks that never sleep (many active islands) |

Native microbenchmark of the pool itself (needs a build with `tests=yes`):

```
godot --headless --test --test-case="*Group task scaling*" --no-skip
```

It prints microseconds per group for 2 to 200000 cheap elements and 1, 2, 4 ... tasks.
