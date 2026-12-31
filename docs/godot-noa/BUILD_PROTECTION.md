# Protecting your own exported game

This protection is for developers who want to protect **their own** exported game from casual inspection of source code and assets. It does **not** make a game uncrackable: anyone determined enough can extract the key from the exported binary. That is true of every client-side encryption, in Godot or elsewhere.

## Starting point (4.9-dev, unchanged)

- Godot can encrypt the PCK (resources) and GDScript files with AES-256.
- The key is compiled into the export template's executable as 32 fixed bytes (`script_encryption_key`).
- For the export (editor) and the template (binary) to use the same key, you previously had to compile **your own** export template with `SCRIPT_AES256_ENCRYPTION_KEY`.
- GDScript is exported as compressed binary tokens by default; identifiers and strings stay readable (see Step 3 for renaming).

## Step 1: one-click key without a custom template

`core/io/script_encryption_key_markers.h` defines two fixed 16-byte markers. At build time `core/core_builders.py` places the key (zero-filled by default) **contiguously** between these markers (`core/object/script_language.h` now points to it).

At export, `EditorExportPlatformPC::_patch_script_encryption_key()` (Windows, Linux/BSD; shared base in `editor_export_platform_pc.cpp`) searches the already copied official template file for exactly this byte sequence and writes the project-specific key into it, **without** building a custom template.

Usage: the "Generate & Protect" button next to the key field in the export dialog ("Encryption" tab). It generates a random 256-bit key (`CryptoCore::generate_random`), enables "Encrypt Exported PCK" and, on Windows/Linux, the new export option `binary_format/auto_protect_script_key` (default: **off**). If the preset already has a key, the button asks before replacing it (default: Cancel), because the old key cannot be restored afterwards and shipped builds and patch packs need it. Back the key up outside the project folder (password manager / CI secret `GODOT_SCRIPT_ENCRYPTION_KEY`).

Limits:
- Windows and Linux/BSD only (shared `EditorExportPlatformPC` base). macOS/iOS/Android/Web use other export paths and are not yet connected.
- If the marker block is not found in the template (an older template, or one already compiled with its own key), **nothing** is patched automatically; the export log shows a warning instead of a silent failure.
- Mods/DLC added after the export are not automatically encrypted with the same key (this was already the case before).

## Step 2: do not store the key in plain text

`res://.godot/export_credentials.cfg` is already outside version control, but used to hold the key as 64 plain hex characters. `editor/export/editor_export.cpp` now encrypts the stored value with AES-256-CFB and a random IV; the key for that is compiled into the editor (`OBFUSCATION_PEPPER`).

**This is obfuscation, not real secrecy:** the obfuscation key is in the open source code of this fork and anyone with the code can undo it in seconds. It only prevents casually reading the key from the file (for example during screen sharing or when accidentally sharing the file), not a targeted attack.

Old presets with a plain-text key are migrated automatically at the next save.

## Step 3: rename local names

New export option `gdscript/obfuscate_local_names` (default: **off**), implemented in `modules/gdscript/editor/gdscript_identifier_obfuscator.h/.cpp` and hooked into `GDScriptExportPlugin::_export_file()` (`modules/gdscript/register_types.cpp`), before tokenising/writing the export file, for all three script export modes (text, binary tokens, compressed binary tokens).

Only these are renamed: local variables, function parameters, `for` loop variables and `match` pattern binds (also inside lambdas). Member variables, functions, class names and local constants stay unchanged. This level needs **no exclusion list**, because GDScript has no string-based access to local names (no `get()`/`set()`/`call()` equivalent for locals), so the renaming cannot change behaviour.

Mechanism: the script is parsed and analysed a second time (`GDScriptParser` + `GDScriptAnalyzer`, the same classes the compiler uses). Every candidate declaration is identified through Godot's own resolved pointers (the same pointer the analyzer uses to trace a use back to its declaration), never by name text. Every occurrence of a declaration is then checked against the actual source text (exact string at the position the parser reports); if even one occurrence does not match, that whole declaration is skipped, never renamed partially. The parser tags every identifier whose name matches a local in scope as a use of that local, including some that are not (the attribute after a dot as in `v.x += x`, the callee of `super.name()`, the key of a Lua-style dictionary `{ name = 1 }`, type names and declarations); these are recognised from the parser's own node list and never renamed (found by running the Godot runtime test scripts with and without the option: `parameter_shadowing.gd` had broken). Functions marked `@native` are not touched, because their code is translated separately from the original file into native libraries.

A mapping file (`locals_mapping.txt`, old name → new name → line) is written so that an error report can be translated back. It goes **not** next to the exported file (it could be shipped or uploaded by accident) and not into a cache folder that can be emptied at any time, but into the editor's **data folder** (`EditorPaths::get_data_dir()/build_protection_reports/<project>/<preset>_<version>_<export time>/`), a separate subfolder per export, so that the mapping file of an earlier export is never overwritten by a later one: a developer may still need it months later to read an error report from a shipped version. The exact path appears in the export log on every export.

Tested with a script covering all target kinds (variables, parameters, loops, `match` with `when` guards, lambdas with capture, shadowing names, a string literal with the same text as a local variable, a member variable with a similar name) and the real test project `tests/server_export/project` (typed variables, `@onready`, `await`, physics/navigation): behaviour before and after renaming is exactly equal in all three script export modes (`diff` on the game output).

### Private function renaming: deliberately not built

Renaming method names with a leading underscore would be different: method names **can** be reached through a string (`call()`, `Callable(obj, "name")`, signal connections in `.tscn` files, method tracks in `AnimationPlayer` resources), and whether a rename is safe can be decided only project-wide, not per file. Static call sites could be resolved through parser/analyzer pointers, and string literals in `.gd` files are easy to search. But Godot's own resource format (partly binary, partly nested text) cannot be parsed with full certainty for scene connections and animation method tracks: a missed special case would silently break a renamed method only at run time. And one gap would remain that no text search can close: native Rust/C#/GDExtension code can call a GDScript method through a hard-coded name string that appears nowhere as text in the project.

**Decision (2026-12-28): not built.** The gain (obscuring a few underscore names) is out of proportion to the risk of a game that silently breaks at run time. This section stays as the rationale so nobody starts it again without this background.

## Step 3b: hide string literals

New export option `gdscript/obfuscate_strings` (default: **off**), implemented in `modules/gdscript/editor/gdscript_string_obfuscator.h/.cpp` and hooked into `GDScriptExportPlugin::_export_file()` right after the local-name step, for all three script export modes. It can be combined with `gdscript/obfuscate_local_names`.

What it does: a string literal inside a function body, for example `"Game over"`, is written into the exported script as `__gdnoa_s("...")`, where the argument is scrambled text. When the game runs, the engine turns it back into exactly the same value (`GDScriptStringCodec`, `modules/gdscript/gdscript_string_codec.*`). `&"name"` becomes `__gdnoa_n(...)` and `^"path"` becomes `__gdnoa_p(...)`. The three helpers are ordinary GDScript utility functions, registered but hidden from code completion and syntax highlighting. They are deliberately **not** marked constant, so the analyzer never folds the scrambled text back into a plain constant. Each scrambled text is decoded once and then looked up in a cache (thread-safe), so a literal inside a per-frame function costs one hash lookup per use, not a decode.

**Behaviour never changes**, by construction:
- Facts come from Godot's own parser (the flat node list `GDScriptParser::list`, like the local-name step), not from a walker of our own.
- Every literal is tokenized **again** from the source text at the position the parser reports and must give back the same value; otherwise it stays as it is.
- Only literals inside function and lambda **bodies**. Class-level code is never touched (`@export` defaults, enum values, `const`, signal declarations, member initializers).
- Never where the compiler needs a constant: local `const`, `match` patterns, annotation arguments (including `@warning_ignore("...")`), `preload()` paths, Lua-style dictionary keys, and a bare string used as a comment.
- Never inside a function marked `@native` (its code is translated from the original file).
- Strings passed straight to calls that look something up **by name** stay readable (`call`, `get`, `set`, `connect`, `emit_signal`, `has_method`, `get_node`, `find_child`, `tr`, `play`, `is_action_pressed`, group and meta functions, theme lookups, `Callable`/`Signal` constructors, ...). At run time a scrambled string would give the same value, so this is a deliberate safety margin, not a technical need; it also means the common `dict.get("key")` stays readable, because the parser cannot tell a Dictionary from an Object there.
- Strings shorter than 3 characters are not touched.
- After the change the script is parsed and analyzed again. A replacement the analyzer objects to is dropped, and if it still objects, the **whole script is left unchanged**.
- Line numbers never change (only single-line literals), so error messages still point at the right line.

**Report:** `strings_report.txt` in the same data-folder subfolder as the local-name mapping (`EditorPaths::get_data_dir()/build_protection_reports/<project>/<preset>_<version>_<export time>/`), never in the export folder. It lists how many literals were hidden, how many stayed readable and why (counts per reason), and every readable literal of 3 or more characters with its script and line, so a developer can review the risky cases. The summary also appears in the export log.

**Precompiled scripts:** precompiled data (`gdscript/precompiled_scripts`) is made from the script on disk and would contain the plain strings, so a script whose strings were hidden is exported **without** precompiled data (the export log says so).

**Honest limits, please read:**
- This is a hurdle, **not secrecy**. The method is in the open source of this fork: anyone who knows it can undo it with a few lines of code, and the engine itself must decode every string while the game runs, so a memory dump or a debugger shows them in the clear.
- A large language model usually handles scrambled code **better** than a human does: it can recognise the `__gdnoa_s(...)` pattern, or simply run the game and watch. Do not count on this against an AI-assisted analysis.
- It hides text from `strings`, from a casual look into the `.pck` and from search tools. It does not hide logic, structure, function names or the order of operations. For real secrecy (keys, anti-cheat decisions, paid content), keep the logic on a server or in a native extension.
- A fraction of the strings always stays readable (see the report); in a typical script that is class-level text, dictionary `get()` keys, signal and node names, and very short strings.

Tested with `tests/string_obfuscation/run.sh <editor binary>`: a small project covering dictionary keys, `match` patterns and guards, node paths and `$` paths, printed and formatted text, `==` comparisons, non-ASCII text, escapes, raw and triple-quoted strings, `StringName` and `NodePath` literals, signals and calls by name, autoloads, constants, defaults, getters, statics, lambdas, annotations, a hot loop and threads. It exports with and without the option in all three script export modes, runs both packs and requires **identical output**, and checks that the hidden strings are no longer found in the pack while the strings that must stay readable are.

## Step 4: tamper detection for the PCK

The same marker principle as Step 1, but for a 32-byte SHA-256 instead of the key: `core/io/pck_integrity_markers.h` defines its own markers, and `core/core_builders.py` places a zero-filled 32-byte field (`pck_integrity_hash`) between them at build time.

At export (new export option `binary_format/auto_detect_tamper`, default: **off**), `EditorExportPlatformPC::_patch_pck_integrity_hash()` computes the SHA-256 of the already written `.pck` file and writes it into this marker block of the exported binary.

At game start, `ProjectSettings::_load_resource_pack()` (`core/config/project_settings.cpp`) checks this hash against the actually loaded `.pck`, but only if the field is not zero-filled. For every other build (the normal case) this is a single comparison with 32 zero bytes, otherwise nothing happens. If the hash does not match, the engine reports it clearly and exits at once (`exit()`, since this happens very early in start-up, before most engine systems exist; harmless "Pages in use" messages from PagedAllocator can appear because the normal clean-up path is skipped; the game itself does not start in this case, which is intended).

Limits:
- Only a **separate** `.pck` file next to the executable (`binary_format/embed_pck=false`, the default). With an embedded PCK (`embed_pck=true`) **nothing** is checked or patched (the hash would have to exclude its own location in the same file, which this first version does not do), with a warning in the export log.
- This is tamper **detection**, not prevention: whoever also recomputes and patches the hash gets past it. Never call it uncrackable.
- Not suitable for projects that deliver content later by replacing the `.pck` file (own DLC/patches directly through the main PCK): the game would reject the new file as tampered. Godot's own PCK loading (`ProjectSettings.load_resource_pack()`, for example for weekly updates or content loaded on demand) is **not** affected: only the main `.pck` loaded automatically at start is checked; an additional pack loaded later by script is never hashed or checked.
- It stops only casual changes to the `.pck` file. Anyone prepared to patch the executable itself can change the expected hash there as well.

## Step 5: strip symbols from Rust/C++ extensions

This concerns the developer's **own** native GDExtension libraries (Rust or C++, referenced through a `.gdextension` file), not the engine binary itself (the existing option `debug/export_debug_symbols` covers that, unchanged).

New file `editor/export/gdextension_symbol_stripper.h/.cpp`, hooked into `GDExtensionExportPlugin::_export_file()` (`editor/export/gdextension_export_plugin.h`) directly before the existing `add_shared_object()` call. New export option `binary_format/strip_extension_symbols`, default **off**.

Flow per library found, when the option is on:
1. Only a **temporary copy** is touched, never the file in the project.
2. `objcopy --only-keep-debug` extracts the debug information; if that fails (format not recognised, e.g. macOS/iOS, or already symbol-free), the library stays unchanged: no error, just no gain.
3. `strip --strip-debug --strip-unneeded` on the copy. Plain `strip` on a shared library does **not** remove the dynamic symbol table (the public ABI, including the GDExtension entry point), only local symbols and debug information.
4. `objcopy --add-gnu-debuglink` links the stripped file to its debug file (for `gdb`/`addr2line` with a later crash report).
5. **A probe instead of an assumption:** the `entry_symbol` named in the `.gdextension` file is searched again with `nm -D` in the stripped copy (exact symbol name, not just a substring). If it is missing, the stripped copy is discarded and the original file is exported unchanged.
6. Only on success is the stripped copy exported. The removed debug information lands as `<library>.debug` **not** next to the exported binary and not in the `.pck`, but, like the mapping file from Step 3, in the editor's **data folder** (`EditorPaths::get_data_dir()/build_protection_reports/<project>/<preset>_<version>_<export time>/`), one subfolder per export, so it can neither be shipped by accident nor overwritten by a later export. The exact path appears in the export log.

If `objcopy`/`strip`/`nm` is missing on the building machine, or any step fails, that library is exported unchanged; this never breaks the export. Static archives (`.a`) and Apple frameworks are skipped (their own linker/signing path).

Tested with a real build: a small C GDExtension (compiled with debug info) exported with and without the option. With the option on, the library shrinks (17.8 KB → 14.1 KB in this tiny example), the entry point remains in the dynamic symbol table (`nm -D` still shows it; `nm` without `-D` shows "no symbols", so only local/debug symbols are gone), the `.debug` file lies in the editor's data folder instead of the export folder, and the exported, stripped game runs and behaves identically to the unstripped one (apart from the header line, the whole program output is the same). Also checked: a deliberately broken or foreign "library" (not a real ELF file) is passed through unchanged at export instead of crashing the export.

## Testing

All steps were checked on a real, self-built Linux editor and export template. Before relying on them in production, also check on a PC:

1. Open the export dialog, click "Generate & Protect", export.
2. Actually start the exported game with the encrypted PCK.
3. Export without "Generate & Protect" (the old way with a custom template + `SCRIPT_AES256_ENCRYPTION_KEY`) must still work.
4. Export with tamper detection, then change the `.pck` file by hand and check that the game refuses to start.
5. Export with `gdscript/obfuscate_local_names` on and off on real projects and compare the game output (must be identical); check that the mapping file lands in the editor's data folder (not in the export folder, not in the cache folder), that its path is in the export log, and that a second export gets its own new subfolder instead of overwriting the first.
6. Export a project with a real Rust or C++ GDExtension with symbol stripping enabled, actually start the game (does the extension still load?) and check that the `.debug` file lands in the editor's data folder (not in the export folder), that its path is in the export log, and that a second export gets its own subfolder.
