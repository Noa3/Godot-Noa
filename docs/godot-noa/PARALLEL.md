# Parallel jobs (module `parallel`)

`Parallel` spreads a calculation over all CPU cores with one call and gives back a `ParallelJob` that can be waited for. It is built on `WorkerThreadPool` and does not change it. The module is left out of slim builds when a project does not use `Parallel` or `ParallelJob` (`module_parallel_enabled=no` does it by hand).

```gdscript
# Every call gets a range and returns the results for it. The arrays are joined in order.
var job := Parallel.collect(positions.size(), func(from, to):
    var out := PackedFloat32Array()
    for i in range(from, to):
        out.append(positions[i].length())
    return out)
var lengths: PackedFloat32Array = job.wait()   # or: await job.finished
```

| Call | Use |
| --- | --- |
| `Parallel.collect(count, f(from, to), options)` | Results as one array. No shared writes, so nothing can go wrong. Same result on every machine. |
| `Parallel.for_range(count, f(from, to), options)` | The function writes itself, into data listed in `writes`. |
| `Parallel.for_each(count, f(index), options)` | Like `for_range`, one call per index (more overhead per item). |
| `Parallel.run(f, options)` | One background task. `job.get_result()` is its return value. |

Options: `batch_size`, `high_priority`, `description`, `reads`, `writes`, `exact_size` (collect only). See the class reference.

## Safety rules

- `collect` never shares writes. The result does not depend on core count or batch size.
- `reads` / `writes` name data (Object, Array, Dictionary, Packed array). Any number of jobs may read the same data; a writer is alone. A job that would break this does not start: `is_failed()` is true, `get_error()` names the job in the way, and an error is printed. Claims end when the last batch is done, not later.
- Packed arrays are copy-on-write, so a job cannot fill one in place. Fill an `Array`, or use `collect`.
- Not detectable: a function that changes data it did not list. List it, or keep the function free of shared state.
- A job never runs the scene tree. The engine refuses node changes from other threads.
- The `finished` signal always comes later on the main thread (also for a job that did not start), once. `await job.finished` right after making the job; a job that has already ended will not send it again (check `is_done()`).
- An error in a batch (also a wrong argument count of the function) stops the other batches and marks the job failed.

## Pool behaviour that matters

`WorkerThreadPool` lets ordinary tasks use only about 30 % of the threads, so loading and importing keep going. A job over many items is made for all cores, so `collect`, `for_range` and `for_each` are high priority by default. `run` is an ordinary task by default. Both can be changed with `high_priority`.

## When it pays off

Splitting has a fixed cost (waking threads, joining) plus one call of the function per batch. PC measurement, 32 threads, tiny function per item: below about 3000 items a plain loop is faster; 100 000 items about 6x, 1 million about 6-11x. The more work an item is, the earlier it pays off. For plain arithmetic on arrays use `PackedMath` (module `packed_math`), which chooses by itself. The number of tasks is never larger than the number of batches.

## Measuring

`tools/godot-noa/bench/parallel` (use an optimised build). Container run on 4 cores with a debug build, small work per item: x2.6 at 10000 items, x3.4 at 1 million items.

## Use in the engine and with `@native`

Editor work (import, terrain, procedural textures) can call `Parallel` from C++ through `WorkerThreadPool` directly; `Parallel` is for scripts. A function marked `@native` is a normal `Callable` and can be the body of a job. Its locals are private to each call, so the same rules apply.
