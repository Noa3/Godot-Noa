# Using many CPU cores

Status of the work on making GodotN use more cores at runtime (the editor side is handled in the
"background work in the editor" work). PCs get more and more cores, so the question is what still runs on
one core, and what does not get faster when threads are added.

## How to measure

`tools/godot-noa/bench/threads` (see its README) runs scenarios with 1 to 32 pool threads. The pool
microbenchmark is a hidden doctest: `--test --test-case="*Group task scaling*" --no-skip`.
Tests: `--test --test-case="*WorkerThreadPool*"`. Run the thread sanitizer with
`scons ... use_tsan=yes use_llvm=no tests=yes` (gcc; the clang in the cloud has no tsan headers).

## What runs where today (upstream 4.9-dev)

| Part | Cores used |
| --- | --- |
| Node `_process` / `_physics_process` | Main thread. Only subtrees set to `Sub Thread` (process thread group) run in the pool, one task per group. Main group and sub-thread groups never overlap. |
| Animation (`AnimationPlayer`, `AnimationTree`), skeleton update | Main thread unless the owner node is a `Sub Thread` group. |
| GodotPhysics 2D/3D | Constraint setup and island solve in the pool. Force integration, broadphase update, island building, pre-solve, velocity integration are serial. A single big island is serial by nature. |
| Jolt | Own job system on the pool, one pool task per Jolt job. |
| Culling (instances, visibility) | Pool. Instance updates, render list building: main thread. |
| Command recording | Secondary command buffers in the pool. |
| Navigation | Map build async, avoidance in the pool. |
| CPU particles | Main thread. |
| Audio mixing | Audio thread, serial over buses. |
| Resource loading | Pool, instancing on the main thread. |

## Findings (cloud, 4 cores, release build)

* A pool **group task** claimed its elements one by one with an atomic counter and counted every finished
  element with a second atomic on the same cache line. With cheap elements the threads fought over it:
  200000 elements of about 25 ns took 6.7 ms on one task, but **28 ms on two and 24 ms on four tasks**.
  After batching: 4.6 / 2.4 / 1.3 ms for 1 / 2 / 4 tasks. With 1000 elements 4 tasks took 160 µs (59 µs
  on 1), now 75 µs. This path is used by physics, culling, navigation, shader compilation and `SceneTree`.
* Every group woke **all** threads, even with 2 elements. Now never more tasks than elements.
* Waking threads is expensive: a group costs about 24 µs with one task and 40 to 45 µs with four,
  whatever it does. On 32 cores this grows with the thread count (to be measured on the 32 core PC).
* Sub-thread process groups scale well (3.6x with 4 threads on 200 script nodes per group) and
  animation 2.4x (the rest is serial frame work), but only when the developer sets `Sub Thread`.

* **`ObjectDB::get_instance` took one global lock.** Every call through a `Callable` (a group element, a task,
  a signal, a script calling a node) looks the object up by its ID, and all threads took the same spin lock.
  A bench of 64 IDs, repeated lookups (`--test --test-case="*ObjectDB lookups*" --no-skip`, cloud, debug build):
  24 ns per lookup on 1 thread, 189 ns on 2, 627 ns on 4, 1770 ns on 8. This is why a group of tiny script
  elements was slowest with many threads on the 32 thread PC. Lookups now read the slot without the lock
  (slots in fixed chunks that never move, validator read before and after the object). Same bench: 45 ns on 1, 2
  and 4 threads. In an optimized build of the same two algorithms: 10 ns / 254 ns (1 / 4 threads) before,
  2 ns / 4 ns after. Adding and removing objects still takes the lock.

### 32 thread PC (AMD 7950X3D, 16 cores in two chiplets, 32 threads)

`tools/godot-noa/bench/threads/run.py`, microseconds per frame (or per round), best of 3. "975 only" is the
automatic group width and gradual wake-up, "with #1016" is the same plus the lock-free object lookup.

| Scenario | 975 only, 8 / 16 / 32 threads | with #1016, 8 / 16 / 32 threads |
|---|---|---|
| `pool_group_light` (100000 script elements) | 9300 / 43142 / 43480 | 4870 / 7845 / 8007 |
| `pool_group_big` (100000 elements, 100 steps each) | 27707 / 19636 / 21575 | 26928 / 14867 / 15218 |
| `anim_threaded` (200 characters) | 297 / 1661 / 1752 | 319 / 262 / 286 |
| `pool_tasks` (2000 tasks per round) | 3600 / 4236 / 5314 | 3060 / 3902 / 3953 |
| `pool_group_small` | unchanged | unchanged |

Moving the group fields onto separate cache lines (a variant tried on top of #1016) changed nothing within noise
and was dropped.

What is left: `pool_group_light` is 1.6x and `pool_tasks` 1.27x slower at 16 threads than at 8. Part of it is the
crossing between the two chiplets: on one chiplet with 16 threads `pool_group_light` takes 5572, `pool_group_big`
25232 and `pool_tasks` 3832. A fixed cap of 8 tasks per group (`threading/worker_pool/max_group_tasks`) only trades:
`pool_group_light` 5999 but `pool_group_big` 27071, so the big groups lose what they gain from 16 threads. No cap is
set by default.

## Synchronous group tasks (`run_native_group_task`)

Physics steps add a group, then wait for it at once. The waiting thread used to sleep on a semaphore
while every pool thread was woken one by one (one system call each, all from the calling thread).
`WorkerThreadPool::run_template_group_task()` / `run_native_group_task()` do the same work, but:

* the calling thread takes part in claiming elements, so it never sleeps while work is left;
* only one pool thread is woken by the caller, and every thread that picks up a task wakes two more while
  tasks are waiting (`unnotified_tasks`, doubling per step: 32 threads are up after 5 steps instead of 31
  system calls from the main thread);
* tasks nobody has started yet are taken out of the queue when the caller has claimed the last element,
  so small groups cost no wake-ups at all.

Elements also run on the calling thread, with that thread's state (it is not a pool thread: no `Node`
thread guards are reset), so the call is only for plain computation. Used by GodotPhysics 2D and 3D
(constraint setup, island solve). Not used where elements touch scene nodes (`SceneTree` thread groups)
or where the caller must not block (`add_group_task` for scripts).

Cloud, 4 cores (microseconds per group, async / synchronous): 2 elements 24 / 13, 1000 elements on 4 tasks
77 / 47, 200000 elements on 4 tasks 1533 / 1274. GodotPhysics 3D pile of 600 boxes on 4 pool threads:
1075 to 885 µs per frame; 1000 independent islands 357 to 308; 2D 2000 islands 550 to 492.

See the pull requests for the step by step changes and the measured tables.

## Group width and gradual wake-up (32 logical cores)

Measured on the author's PC (16 physical cores, two chiplets, 32 logical, about 12 background tasks, best of 3, microseconds per frame; threads 1/2/4/8/16/24/32): a group of cheap script elements 5561 / 4183 / 7636 / 10714 / 44747 / 56512 / 64778, 200 threaded animation players 1781 / 878 / 453 / 294 / 1975 / 2230 / 2471, 100000 expensive elements 214021 down to 21602 at 16 threads and then 53747 / 65296 at 24 / 32. More workers than cores that do real work, or woken for work that is too short, make a group slower.

Two changes, both without a different result (only the order and the threads of the elements differ):

* **Width.** A group started with the automatic task count (`tasks_needed = -1`, the default of `add_group_task`) gets at most as many tasks as the machine has physical cores (`OS.get_physical_processor_count()`: sysfs on Linux, `GetLogicalProcessorInformationEx` on Windows, `hw.physicalcpu` on macOS; Android, iOS, the web and BSD use the logical count, which on phones is the core count anyway). Performance and efficiency cores both count. Windows and macOS were compiled and the record walk tested on Linux, but not run on a machine of that kind. `threading/worker_pool/max_group_tasks` overrides it (`0` = physical cores). A group with its own task count is not limited.
* **Gradual wake-up.** Such a group posts 2 tasks. Each task times its first few elements and wakes more (at most as many as are running, so 2, 4, 8, ...) only while every worker would get at least `threading/worker_pool/group_wake_min_work_us` (200) microseconds of the remaining work. A group of 8 cheap elements stays on one or two threads; a group of 2000 elements of 100 µs ramps up in a few steps. `0` wakes all at once as before.

Cloud (4 logical cores, cannot show the 32 core effect): groups of 8 / 64 cheap elements 33 / 46 µs against 42 / 54 µs when all four tasks are posted at once, 1000 elements and 200000 elements unchanged (110 µs, 5.5 ms). Compare on the 32 core PC with `tools/godot-noa/bench/threads/run.py --threads 1,2,4,8,16,24,32 --repeat 3` for the new default, `--group-tasks 32 --wake-us 0` for the old behaviour, and `--group-tasks 8|16|32` or `--wake-us 50|200|1000` to find the best values. The microbenchmark `--test --test-case="*Group task scaling*" --no-skip` prints the automatic count as `auto` and with 1 or 2 start tasks.

## Small synchronous groups run on the caller

On the 32 thread PC even the synchronous group cost more than the work for small physics steps (the wake cascade
needs 5 steps to bring 32 threads up). `run_native_group_task()` / `run_template_group_task()` therefore take an optional
`WorkerThreadPool::GroupCostHint` that belongs to one call site (GodotPhysics 2D/3D keep one for constraint setup and
one for the island solve). The hint stores the average cost of an element. When `elements x cost` is below
`threading/worker_pool/sync_group_inline_us` (20 µs) the group runs on the calling thread alone and wakes nothing;
it goes back to the pool at twice that, and an estimate that was too low (one huge island among many small ones)
keeps the next 60 calls on the pool so a step does not flip between the two. Results are identical; `0` turns the
cutoff off. `--test --test-case="*Group task scaling*" --no-skip` prints `sync_hint_us_per_group` next to
`sync_us_per_group`.

## Pool size: physical cores

The 32 thread PC (7950X3D, 16 cores) showed that SMT siblings add nothing for the work the pool runs: a big group
scales 13x at 16 threads and 13x at 32; small and medium work gets slower with every thread added past 2 to 4
because waking threads and handing over the pool lock cost more than they save (`pool_tasks` 0.39x at 32 threads,
`pool_group_light` 0.67x at 16). So `OS::get_default_thread_pool_size()` is now the number of **physical** cores
(`OS::get_physical_processor_count()`), but never fewer than `min(logical, 4)`, so a 2 core / 4 thread laptop still
gets 4 and a phone or the web (which have no SMT, or report their own count) is unchanged. A project that wants every
logical core back sets `threading/worker_pool/max_threads`. The editor uses the same default.
Also checked: pinning to one chiplet gives nothing (the V-cache chiplet was 5 to 10 % slower at one thread), so the
pool does not pin threads.
