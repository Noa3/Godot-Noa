# Translating scripts to native code at export

Status: stage 1 is built, stage 2 (benchmark) is waiting for a run on a PC, stage 3 is only planned.

## Goal

The choice of scripting language should matter as little as possible for the performance of the finished game. This cannot be fully reached: dynamically typed code keeps running through `Variant`, and in most games rendering, physics and engine calls (Godot's own C++) dominate.

## Stage 1: typing report (built)

```
godot --headless --path <project folder> --gdscript-typing-report <project folder>
```

Prints per `.gd` file how many variables, parameters, return types and expressions are statically typed and how many dynamic calls and property accesses (base of type `Variant`) there are, plus a total. The higher the share, the more a script gains from the VM fast paths and later from native code. The report only reads the analysed syntax tree and changes nothing. Code: `modules/gdscript/editor/gdscript_typing_report.*` (editor build only).

Still open: a display in the editor (a panel with the same numbers).

## Stage 2: benchmark (project ready)

Project: `tools/godot-noa/bench/native-script/`. It measures the same work typed, untyped and engine-heavy.

1. Check the licence of every candidate (Grit, GDNC, gdpp) yourself before anything is built or adopted. Only MIT-compatible licences (MIT, BSD, Apache-2.0, zlib, MPL-2.0 as a separate file) qualify. Do not adopt anything if there is no licence in the repository.
2. Reference run with the normal VM: `godot --headless --path tools/godot-noa/bench/native-script -s bench.gd`. Save the output (per test `name: ms` plus a JSON line).
3. Per candidate, export/compile the same project with its compiler and repeat the run. Add the procedure and results (times, errors, build duration, binary size) to this file under "Results".
4. For every script in your own project, also run the typing report.

Decision rule: continue only if a candidate clearly speeds up the compute-heavy tests (`typed_math`, `typed_vector`, `typed_array`, `particles`), does not make `engine_calls` worse, all tests stay correct and the licence fits.

## Stage 3: export module (design only, after the benchmark)

- Optional, off by default, switchable per project (export preset). When off, none of it is in the build.
- An `EditorExportPlugin` translates the typed scripts to C++/GDExtension at export and builds them for the target platform. Scripts or functions the compiler cannot handle run unchanged in the VM.
- The project's original files are never changed. Everything generated lies in a cache folder (`.godot/native_cache/`, already excluded from version control).
- Cache key: hash of script source, script dependencies, compiler version, target platform and architecture, build variant and Godot version. Unchanged input gives a hit on the second export without a rebuild.
- Not supported (stays VM): scripts created at run time, `@tool` scripts, hot reload, untyped code.
- Needs a C++ compiler at export time (for web, Android and iOS the matching toolchain each).
- Shared groundwork with the Rust support: both use GDExtension (build button, toolchain detection, including the library in the export).

## Results

None yet.
