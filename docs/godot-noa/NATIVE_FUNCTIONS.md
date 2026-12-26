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
- An export may translate the marked functions to C and compile them (a later step). The exported copy gets the
  faster version, the project files stay as they are.
- A function that cannot be translated keeps running in the VM. The editor says why, at the function.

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
