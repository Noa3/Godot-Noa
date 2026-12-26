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
- `parallel_threshold` (default 32768 elements, `-1` = never): from this size on, the work is split over the worker threads.

## Same result on every machine

- The module is compiled with `-ffp-contract=off` (`/fp:precise` on MSVC), so the compiler never turns `a * b + c` into a fused multiply-add on its own. `mul_add` is two roundings by definition.
- Elementwise results are plain IEEE operations: identical on every processor, and identical for any thread count or threshold.
- `sum` and `dot` use a fixed order: 8 running sums over blocks of 4096 elements, the blocks added in order, in double precision. This does not depend on the thread count. The result can differ in the last digits from a plain loop in a script.
- Vector functions call the engine's own functions per element (`normalized`, `lerp`, `xform`), so the value equals the same call in a script. The tests check this element by element, with and without threads.
- Not defined: NaN inputs to `min`, `max`, `min_value`, `max_value`, `clamp`.

## Use in the editor

C++ code of the editor calls `WorkerThreadPool` directly; `PackedMath` is the script interface. Together with `Parallel` (module `parallel`) a script can first cut work into ranges and then use `PackedMath` inside each range.

## Measuring

`tools/godot-noa/bench/packed-math` (use an optimised build; a debug build also makes the native code slow). Container run, 4 cores, unoptimised build: `add` 40x faster than the loop, `sum` 28x, `vec3_distance_to` 5x on one thread and 18x with all four threads at 1 million items.
