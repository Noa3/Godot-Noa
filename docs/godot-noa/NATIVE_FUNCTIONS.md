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
(`sqrt`, `sin`, `abs`, `min`, `max`, `clamp`, ...) and a few Vector functions. Everything else is reported.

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
