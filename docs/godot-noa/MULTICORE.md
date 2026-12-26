# Using many CPU cores

Status of the work on making Godot-Noa use more cores at runtime (the editor side is handled in the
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
