# Benchmark: `@native` function as the body of a `Parallel` job

Compares one calculation over 1,000,000 elements, four ways:

1. a normal loop calling a script function once for the whole range,
2. `Parallel.collect` with the same script function,
3. the same loop with an `@native` function,
4. `Parallel.collect` with an `@native` function.

All four must give the same array (the script checks it and prints `results equal: true`).

Needs the modules `parallel` and the `@native` export. Run it exported, because only an export makes the native library:

1. Open the project in the editor, add a Linux preset (release template of your build, `Export all resources`).
2. Export with the option `gdscript/native_functions` on (default). Without a C compiler on the computer, install the
   tool `zig` in Project > Tools > Package Manager... > Extensions....
3. Run the exported game with `--headless`. It prints the best of 3 runs for each variant.

Use a release export template built with `optimize=speed` (the default for `target=template_release`). With
`optimize=none` the VM is slower than it really is.
