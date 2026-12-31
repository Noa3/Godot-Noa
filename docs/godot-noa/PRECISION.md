# Normal or double precision

Godot computes positions, rotations and physics with `float` (32 bit). With `scons precision=double` it computes with 64 bit. This is a **build switch**, not a run-time switch: the size of `Vector3`, `Transform3D` and everything that contains them changes. So a double precision game needs a **double precision editor and double precision export templates**, and every GDExtension has to be built with `precision=double` as well. Both in one file is not possible.

## Recommendation

1. **Default: normal precision plus `FloatingOrigin`** (module `large_world`, see `LARGE_WORLDS.md`). This covers worlds far beyond 100 km at no extra cost, with the normal templates and all third-party extensions.
2. **Double only when one physics world has to run far from the origin all the time and the world can't be shifted.** Typical: the server of a game whose players are far apart (one origin can't be near all of them), or a simulation that spans thousands of kilometres. The client of the same game stays normal (see "Mixing" below).
3. For space games and very small worlds (a bug inside a spaceship) `WorldSpace3D` is a better answer than double: every level computes with small numbers.

| Game | Precision |
|---|---|
| World up to about 10 km around the origin | normal (do nothing) |
| Big world, the player travels far (100 km and more), physics only near the player | normal + `FloatingOrigin` |
| Space, planets, several scales | normal + `FloatingOrigin` + `WorldSpace3D` |
| Server with widely spread players in one physics world | server double, clients normal |
| One simulation with many bodies that must run together far from the origin | double (editor, templates, extensions) |
| Lots of network traffic with vectors, phones, games that rely on third-party extensions | normal |

## What double costs (measured)

Cloud VM (4 cores), both `template_release` builds with **all** modules of the fork (without C#), same code, `tools/godot-noa/precision_bench.sh` (lowest or mean of 5 runs):

| Measurement | normal | double | Difference |
|---|---|---|---|
| GDScript: Transform3D and Vector3 loop (300 000 steps) | 32.4 ms | 36.3 ms | +12 % |
| GDScript: fill and read a PackedVector3Array (2 million) | 73 ms | 80 ms | +10 % |
| GDScript: AABB and Quaternion (200 000) | 22.9 ms | 25.1 ms | +10 % |
| GodotPhysics3D, 600 bodies that never sleep, one tick | 5.55 ms | 5.76 ms | +4 % |
| Jolt Physics, 600 bodies that never sleep, one tick | 1.74 ms | 2.00 ms | +15 % |
| Memory: `PackedVector3Array` with 2 million points | 22.9 MB | 45.8 MB | ×2 |
| Memory: `Array` with 1 million numbers (the Variant gets bigger) | 22.9 MB | 38.1 MB | +66 % |
| Memory: 200 000 `Transform3D` in Variants | 14.6 MB | 27.0 MB | +85 % |
| Memory: 20 000 `Node3D` | 24.8 MB | 29.6 MB | +19 % |
| Template file | 93.08 MB | 93.77 MB | +0.7 % |
| Network and saving: `var_to_bytes` of a list with vectors, a transform and an array | 116 bytes | 196 bytes | +69 % |

Not measured: frame time on a real GPU (the cloud has only software Vulkan; the double renderer computes the model matrices camera-relative on the CPU, which costs some CPU per visible object), a real game, phones.

## What double gives (measured)

A body without gravity and damping moving at 0.2 m/s should travel 2327 mm in 698 ticks (`precision_bench.sh`, case `jitter`):

| Distance from the origin | GodotPhysics normal | Jolt normal | both double |
|---|---|---|---|
| 0 km | 2327 mm | 2327 mm | 2327 mm |
| 100 km | **0 mm** (stands still) | **0 mm** | 2327 mm |
| 1000 km | **0 mm** | **0 mm** | 2327 mm |

The step of 3 mm per tick disappears in the rounding error from 100 km on with normal precision. With `FloatingOrigin` the player is always near the origin and the problem doesn't occur at all. See also the measurements in `LARGE_WORLDS.md` (step size 1 mm at 10 km, 8 mm at 100 km, 62 mm at 1000 km).

## Do our modules, packages and shaders run with double?

- **Compiling:** the whole fork builds with `precision=double` without errors (all modules except C#, Forward+, Mobile and Compatibility; 17:45 min on 4 cores, the same as normal). Jolt already has `JPH_DOUBLE_PRECISION` in its SCsub.
- **Our modules:** the review of the modules in master (post process, BBMesh, atmosphere, surface layers, weather, quality levels, `large_world`) found nothing that copies `Vector3`, `Transform3D` or `real_t` raw into a GPU buffer; push constants are `float`, material parameters go through Variants, the particle shift of `large_world` uses `float[3]`. New modules with their own GPU buffers have to take care of this (no `memcpy` of `Vector3`).
- **Picture:** atmosphere sky and `SurfaceLayerMaterial` (pattern by world position) on a 400 m plane, camera moved by 1 m (Forward+, software Vulkan, `precision_bench.sh` case `render`): normal and double give **the same picture** at 0 km and 100 km (0 pixels differ above the threshold), at 1000 km 79 of 64 000 pixels (the world position inside the shader stays `float`; the double renderer makes only the matrices exact, not the pattern coordinates). So patterns by world position get slightly stepped with double too, from about 1000 km; whoever needs them there uses the `shader_parameter` of `FloatingOrigin` (`LARGE_WORLDS.md`).
- **GDScript packages** (wind, spline, decal, cloth, ...): plain GDScript working with `Vector3`; they run in both builds.
- **WorldPosition** has the same byte format in both builds (29 bytes). A double server and normal clients can send each other positions.
- **Mixing on the network:** double writes `Vector3` and its relatives with 64 bit, both builds read both formats (measured with `var_to_bytes` / `bytes_to_var` between the two templates). A double server with normal clients (and the other way round) works; only the packets get bigger (see the table).

## Building and installing

```
scons platform=linuxbsd target=editor precision=double
scons platform=linuxbsd target=template_debug precision=double
scons platform=linuxbsd target=template_release precision=double
```

The files are named `godot.<platform>.<target>.double.<arch>`. The version string contains `.double` (`4.9.dev.double.custom_build...`) and so does the folder of the export templates (`4.9.dev.double`): a double editor never finds the normal templates and the other way round. There are no official double templates to download, they have to be built.

## The project knows its precision, the project manager picks the editor

A project remembers the choice: `config/features` contains `"Double Precision"` as soon as it was saved in a double editor.

- **Put the two editors in one folder** (`godot.linuxbsd.editor.x86_64` and `godot.linuxbsd.editor.double.x86_64`, or any name where the double one is the same name with `double` added as an own word, separated by `.`, `_` or `-`, anywhere in the name or at its end: `godot-noa-linux` + `godot-noa-double-linux`, `godot-b63-opt` + `godot-b63-opt-double`). When you open or run a project in the project manager, the editor with the project's precision is started; the other one stays closed. A project made by a normal editor (no flag) opens in the normal editor, a flagged one in the double editor.
- **If the double editor is missing** the project manager says so in one sentence together with its usual warning ("No double precision editor was found next to this one (looked for ...)"). Nothing is downloaded.
- **Editor Settings > Project Manager > Godot Noa:** `Other Precision Editor` is a path for editors that live elsewhere; `Open With Matching Precision` turns the whole thing off (every project then opens in the editor that runs the project manager, as before).
- A project made by a normal editor can be moved to double by opening it with the double editor on purpose (switch the setting off, or start the double editor directly); saving there adds the flag.
- Not covered: macOS (two `.app` bundles), the web editor.

`--check-project-compat <project>` prints the same decision ("The project manager opens it with ...") for scripts and for checking a setup.

Opening a double project in a normal editor without a double editor next to it, or a normal project in a double editor, still works as before and still warns (the project manager dialog, `--check-project-compat`).

## GDExtensions

A GDExtension has to be built with the precision of the game (godot-cpp: `precision=double`). In the `.gdextension` file the entry for it carries the word `double`:

```
[libraries]
linux.debug.x86_64 = "bin/libfoo.linux.template_debug.x86_64.so"
linux.debug.double.x86_64 = "bin/libfoo.linux.template_debug.double.x86_64.so"
```

A double build takes the entry with `double` (it has more words and wins). New: if it has to pick an entry **without** `double`, it warns when loading (and the project check warns earlier), because a library built for normal precision assumes the wrong sizes for `Vector3` and so on. A normal build recognises extensions that only have `double` entries and says so instead of "no library for this platform".

## Measure it yourself

```
tools/godot-noa/precision_bench.sh <godot normal> <godot double> [runs]
```

Both files can be editors or export templates (templates can't take `--path`, so the script packs the test project with `tools/godot-noa/make_test_pck.py` into a PCK beside a copy of the file). The test project is `tests/large_world/precision_bench`; the cases `math`, `memory`, `physics`, `jitter` and `marshal` run without a window, `render` needs a window (Xvfb is enough) and `--rendering-method forward_plus`.
