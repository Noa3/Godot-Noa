# Rust in GodotN

Rust is **not built into the engine**. It runs as a normal GDExtension with [godot-rust (gdext)](https://github.com/godot-rust/gdext). This keeps Godot updates simple, and games without Rust contain nothing of it.

## What the fork adds

The module `modules/rust_support` is included **in the editor only** (`env.editor_build`). Export templates and games contain none of it.

- **Project > Tools > Set Up Rust Project...** creates `res://rust/`: `Cargo.toml`, `src/lib.rs` (example class `RustHello`), `.gitignore` and a `.gdextension` file for Linux, Windows and macOS. Existing Rust projects are never overwritten.
- **Rust Build** (a button in the editor bar, visible only if `res://rust/Cargo.toml` exists) starts `cargo build` in the background. The editor stays usable.
- **Project > Tools > Build Rust Project (Release)** builds with `--release`.
- Compiler errors and warnings appear in the editor's output panel, and a message shows the result.
- After a successful build the library is reloaded (hot reload). On the very first build it is loaded if the editor can do so without a restart; otherwise a notice asks for a restart.
- `res://rust/target/` gets a `.gdignore` so the editor does not scan the build folder.

## Requirements

- Rust and Cargo ([rustup.rs](https://rustup.rs)). The editor looks for `cargo` in `PATH` and in `~/.cargo/bin`.
- The template uses `godot = "0.4"` and `compatibility_minimum = 4.2`.

## When Rust is worthwhile

- **Yes:** CPU-heavy code such as path finding, world generation, simulations, custom physics or data processing.
- **No:** ordinary game code (input, UI, flow). Rust brings little there, and compiling makes changes slower than in GDScript.

## Export

The export bundles the `.gdextension` file and the library listed there for the target platform. The matching library must be built (release build) before export. Android, iOS and web are still experimental in gdext and are not listed in the template.

## Licence

godot-rust is under the **MPL-2.0**. Game code that uses it can stay commercial and closed. Changes to godot-rust itself must be published under the MPL-2.0. The template includes godot-rust only as a Cargo dependency and copies no code into this repository.

## Known limits (first version)

- Not tested on a PC. Only checked that the module compiles and the template builds with `cargo build` (godot 0.4.5).
- No Rust syntax highlighting and no jump from errors to the file in the editor.
- The template uses fixed paths under `res://rust/`.
