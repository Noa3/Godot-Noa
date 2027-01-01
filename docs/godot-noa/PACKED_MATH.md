# PackedMath (module `packed_math`)

`PackedMath` does one calculation for every element of a `PackedFloat32Array`, `PackedVector2Array` or `PackedVector3Array` in native code. It replaces loops of thousands of iterations in a script. The module is left out of slim builds when a project does not use `PackedMath` (`module_packed_math_enabled=no` does it by hand).

```gdscript
var distances := PackedMath.vec3_distance_to(enemy_positions, player.global_position)
var moved := PackedMath.vec3_transform(local_points, node.global_transform)
var weighted := PackedMath.mul_add(values, weights, offsets)   # a * b + c
```

Groups (all return a new array and leave the arguments unchanged):

- Float arrays: `add`, `sub`, `mul`, `div`, `min`, `max`, `add_scalar`, `mul_scalar`, `mul_add`, `lerp`, `clamp`, `abs`, `sqrt`; reductions `sum`, `dot`, `min_value`, `max_value`.
- Vector3 and Vector2 arrays (`vec3_*`, `vec2_*`): `add`, `sub`, `scale`, `scale_each`, `lerp`, `normalize`, `transform`, `length`, `length_squared`, `dot`, `distance`, `distance_to`, `distance_squared_to`; `vec3_cross`.
- Threads: large arrays are split over the worker threads automatically, from 500 000 elements (MultiMesh buffers from 1 000 000; `sum` and `dot` never, they gained nothing in the measurement; one table `AUTO_THREAD_THRESHOLD` in `packed_math.cpp`). PC measurement, 32-thread processor, time with threads divided by time on one thread: `add` 0.95 at 100 000 elements and 0.73 at 1 million, `vec3_distance_to` 1.59 and 0.74, `vec3_transform` 3.03 and 0.71, `sum` 1.00 and 1.01. So threads lose at 100 000 and win about 27 % at 1 million, because these operations are limited by memory. The knee between the two was not measured; 500 000 is a safe value. `parallel_threshold` = 0 (default) is this automatic mode, `-1` never uses other threads, a value above 0 forces that size for every operation (tests, measurements).

## Same result on every machine

- The module is compiled with `-ffp-contract=off` (`/fp:precise` on MSVC), so the compiler never turns `a * b + c` into a fused multiply-add on its own. `mul_add` is two roundings by definition.
- Elementwise results are plain IEEE operations: identical on every processor, and identical for any thread count or threshold.
- `sum` and `dot` use a fixed order: 8 running sums over blocks of 4096 elements, the blocks added in order, in double precision. This does not depend on the thread count. The result can differ in the last digits from a plain loop in a script.
- Vector functions call the engine's own functions per element (`normalized`, `lerp`, `xform`), so the value equals the same call in a script. The tests check this element by element, with and without threads.
- Not defined: NaN inputs to `min`, `max`, `min_value`, `max_value`, `clamp`.

## Many similar objects (swarms, bullets, crowds)

For thousands of objects of one kind, keep the data in Packed arrays instead of one node with a script each, change it with `PackedMath`, and draw it with one `MultiMesh`:

```gdscript
# positions, velocities: PackedVector2Array; multimesh: a 2D MultiMesh with instance_count = positions.size()
positions = PackedMath.vec2_add(positions, PackedMath.vec2_scale(velocities, delta))
multimesh.buffer = PackedMath.multimesh_buffer_2d(positions)   # optional: angles, scales, colors
```

`multimesh_buffer_2d` / `multimesh_buffer_3d` make the buffer of `MultiMesh.buffer` (transform, then color if given). Measured per frame (`tools/godot-noa/bench/mass-objects`, container, 4 cores, unoptimised build, nothing drawn): 1000 objects 0.70 ms as nodes with `_process`, 0.12 ms as arrays in a script loop, 0.02 ms with `PackedMath`; 10 000 objects 6.6 / 1.2 / 0.19 ms; 100 000 objects 68 / 12 / 0.9 ms. Building the MultiMesh buffer in a script loop costs 2.7 ms for 10 000 objects, `multimesh_buffer_2d` 0.29 ms. The gain is there from about 1000 objects and grows evenly; there is no threshold below which it does not pay. The price: these objects are not nodes (no physics bodies, no signals, no per-object scenes). That is why it is a package for masses and never replaces nodes. The layout of the buffer was taken from the engine's MultiMesh code and checked with tests; checking it against a real drawn MultiMesh is part of the PC test.

## Use in the editor

C++ code of the editor calls `WorkerThreadPool` directly; `PackedMath` is the script interface. Together with `Parallel` (module `parallel`) a script can first cut work into ranges and then use `PackedMath` inside each range.

## Measuring

`tools/godot-noa/bench/packed-math` (use an optimised build; a debug build also makes the native code slow). Container run, 4 cores, unoptimised build: `add` 40x faster than the loop, `sum` 28x, `vec3_distance_to` 5x on one thread and 18x with all four threads at 1 million items.

## When PackedMath is not enough

If your formula is not one of these operations, write it as a `@native` function and, for large or heavy arrays, run it with `Parallel.collect`. `PARALLEL.md` ("Which tool for which loop") has the rule of thumb and an example.
