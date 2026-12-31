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

## Which tool for which loop

Three tools do array work faster than a script loop. Pick the first row that fits:

| The work per element is... | Use | Why |
|---|---|---|
| one of the `PackedMath` operations (add, scale, clamp, lerp, distance, transform, sum, ...) | `PackedMath` | One call, no function to write, same result on every machine and core count, chooses by itself whether threads pay off. |
| your own formula, a few lines, numbers and packed arrays only | `@native` function, called in a loop | About 30 times faster than the script loop on one thread (see `NATIVE_FUNCTIONS.md`). No job needed below roughly 100 000 elements. |
| your own formula that is heavy (many steps per element), or more than about 100 000 elements | `Parallel.collect` with a `@native` function as the body | The job adds a further factor of about 3 on 4 threads; measured together 88 times faster than the script loop (1 million elements, 20 steps each). |
| your own formula that uses engine calls, nodes or objects | `Parallel.collect` / `for_range` with a normal script function | `@native` cannot call the engine. Declare what the job reads and writes, so conflicts are reported. |

Example: a `@native` function as the job body. The function gets a range and returns the results for that range as a packed array; `collect` joins them in order, so the result is the same for any number of cores.

```gdscript
@native
func heat(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		var acc := 0.0
		for k in range(20):
			acc += data[i] * 0.001 * k - acc * 0.01
		out[i - from] = acc
	return out

func update(data: PackedFloat32Array) -> PackedFloat32Array:
	return Parallel.collect(data.size(), heat.bind(data)).wait()
```

With one multiplication per element the job gains little (7 to 9 ms for the script job and 1.2 to 1.7 ms for `@native` at 1 million elements, against 22 ms and 1.7 to 2.0 ms for the plain loops), because handing out batches and copying the result then costs as much as the work. Measure with `tools/godot-noa/bench/native-jobs`. A `@native` function that only uses its own arguments and local arrays shares no state with other calls, so it is safe on many threads; one that writes members of its object is not.

## Measuring

`tools/godot-noa/bench/parallel` (use an optimised build). Container run on 4 cores with a debug build, small work per item: x2.6 at 10000 items, x3.4 at 1 million items.

## Use in the engine and with `@native`

Editor work (import, terrain, procedural textures) can call `Parallel` from C++ through `WorkerThreadPool` directly; `Parallel` is for scripts. A function marked `@native` is a normal `Callable` and can be the body of a job. Its locals are private to each call, so the same rules apply.
