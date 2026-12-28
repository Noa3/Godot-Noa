# `@native`: single functions as native code

Write `@native` above a function that is a pure calculation on typed values. A normal
GDScript function, with the same result everywhere:

```gdscript
@native
func sum_squares(values: PackedFloat32Array) -> float:
	var total := 0.0
	for v in values:
		total += v * v
	return total
```

- In the editor, in debug builds and in any game without native code the function runs in the
  GDScript VM as always. Nothing about your project changes.
- The export translates the marked functions to C, compiles them and puts the result next to the game
  (`gdscript_native.so` or `gdscript_native.dll`). The exported copy gets the faster version, the project files stay
  as they are.
- A function that cannot be translated keeps running in the VM. The editor says why, at the function.
- Native and VM give the same result: integers wrap around at 64 bit like in the VM, `/` and `%` by zero and
  indices out of bounds give the same error message with the same line, and the function returns the default value.
  A test runs the same calls through both and compares results, error messages, lines and the state of the object.
  In release builds the VM goes on with 0 after printing "Division by zero error." or "Modulo by zero error." (once);
  native code does the same there. In debug builds both end the function with the message above and return the
  default value. `INT64_MIN / -1` gives `INT64_MIN` and `INT64_MIN % -1` gives 0 in both.

## Stock Godot cannot open these scripts

`@native` is an addition of Godot-Noa. Stock Godot (upstream) reports
`Unrecognized annotation: "@native"` and does not load the script. If scripts must stay usable
in stock Godot, do not use `@native`. Upstream has no annotation of this name (checked against the
annotation list of this version); if one appears, the name is defined in one place
(`GDScriptParser` constructor) and can be changed.

## The editor tells you at once

When you edit a script, every `@native` function is checked. If it cannot be translated, the script editor shows a
warning (`NATIVE_FUNCTION_NOT_TRANSLATABLE`) at the line that is the problem, with the reason, for example:

> Function "with_print" is marked @native but cannot be translated to native code: it calls a utility function
> such as print(), str() or randi() (only math functions are translated). It runs in the VM as usual.

The function keeps working in the VM, nothing is silently dropped. What can be translated: `int`, `float`, `bool`,
`Vector2`, `Vector3` and the packed arrays `PackedFloat32Array`, `PackedInt32Array`, `PackedVector2Array`,
`PackedVector3Array` as arguments and members; `if`, `while`, `for` over ranges and ints; math functions
(`sqrt`, `sin`, `cos`, `tan`, `acos`, `asin`, `atan`, `atan2`, `exp`, `log`, `pow`, `floor`, `ceil`, `absf`, `absi`,
`minf`, `maxf`, `clampf`, `lerpf`, `mini`, `maxi`, `clampi`) and a few Vector functions (`length`, `length_squared`, `dot`,
on Vector2 also `distance_to` and `normalized`). Not translated: `cross` and `normalized` of a Vector3 (write them out with
`.x`, `.y`, `.z`), calls of other functions (put the whole calculation into one function), `Color`, `Dictionary` and `&`/`|`. Everything else is reported.

## Arrays made by a function, and as the body of a job

A `@native` function can make a packed array, resize it, fill it and return it (`PackedFloat32Array`,
`PackedInt32Array`, `PackedVector2Array`, `PackedVector3Array`). This is exactly what a job body for `Parallel.collect`
looks like, so the same function can be handed to all cores:

```gdscript
@native
func squares(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = data[i] * data[i]
	return out

var result: PackedFloat32Array = Parallel.collect(data.size(), squares.bind(data)).wait()
```

How it behaves:

- A packed array that the function only reads is passed without a copy (the caller's array is shared, as it is
  in the VM). A packed array argument that the function writes is detached first, like in the VM: the caller's
  array stays as it was.
- `var b := a` makes a copy, as the value semantics of packed arrays require.
- `resize` works on arrays of the function itself (locals and arguments), not on members of the object. A negative
  size gives the same engine error as in the VM and the function goes on. New elements are 0.
- The memory of the arrays belongs to the call and is freed when it ends (also after an error). There is a limit of
  1 GiB per call; above it the function ends with an error.
- The result is copied into a new packed array when the function returns.
- A native function uses only its own arguments and local arrays. A function without members therefore shares no
  state with other calls and is safe to run on many threads at the same time (the test calls one from four threads).
  A function that uses members of the object reads and writes them like the VM does, without a lock: do not run such
  a function from a job unless the data is yours alone.

### Measurement

`tools/godot-noa/bench/native-jobs` makes the same array of 1,000,000 floats in four ways (exported release build,
`optimize=speed`, Linux x86_64, 4 threads in the container; best of 3 runs; all four results are identical):

| Work per element | Loop, script | `Parallel.collect`, script | Loop, `@native` | `Parallel.collect`, `@native` |
|---|---|---|---|---|
| 20 steps of float arithmetic | 448 ms | 114 ms | 15.1 ms | 5.1 ms |
| one multiplication | 22 ms | 7 to 9 ms | 1.7 to 2.0 ms | 1.2 to 1.7 ms |

So for the heavy case `@native` is about 30 times faster than the script loop on one thread and the job adds a
factor of about 3 on 4 threads; together 88 times. With very little work per element the time is dominated by
handing out the batches and copying the result, so the job adds little there. On a PC with more cores the
`Parallel` columns get faster still.

## Where it can be used

Only on functions (also static, also in inner classes). Not on abstract functions, and once per function.
The annotation by itself changes nothing in the compiled script.

## Visual script view

The graph view edits only the statements inside a function, so the line `@native` above it stays untouched
(covered by a test in `modules/graph_script`).

## Export

The export preset has two options (section GDScript):

| Option | Default | Meaning |
|---|---|---|
| `gdscript/native_functions` | on | Make the library. Has an effect only if the project uses `@native`. |
| `gdscript/native_compiler` | empty | Path of a C compiler. Empty: look for one (below). |

Which compiler is used, in this order: the one named in the option; the `zig` tool from the package manager
(installed once for the editor into its data folder, `tools/zig/<version>/`, never part of a game); `zig` on the `PATH`; the C compiler of this computer
(`cc`, `gcc`, `clang`), only when the game is for this computer's system and processor. zig is recommended: one
download compiles for Windows and Linux (x86_64 and arm64) from any of them.

The cache is `res://.godot/native_scripts/`, one folder per C source, compiler and target. The second export of an
unchanged project does not compile anything. It is project cache like `.godot/imported` and can be deleted.

What happens when something is missing, the export always works:

- No compiler: one warning in the export log (it says where to install the tool `zig`, Project > Tools > Package Manager... >
  Extensions..., and names the export option), all functions run in the VM. Nothing is downloaded without a click.
- Target without native code (macOS, Android, iOS, Web for now, 32-bit): one message, VM.
- The compiler fails: one message with the first lines of its output, VM.

At run time the game looks for the library next to the executable. A library whose engine version or script
does not match is ignored for that script. Other platforms get native code in later steps.
