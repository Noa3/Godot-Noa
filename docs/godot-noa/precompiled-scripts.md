# Precompiled scripts in the export

Rule: the user's project is never rebuilt or modified. Only the exported copy is optimised, and only when the developer turns it on.

## Problem (measured, see `RUNTIME_PERF.md`)

A 400-line script takes about 5.4 ms to load: 49 % parser, 24 % analysis, 16 % compile. The binary tokens in the export save at most the tokenising (15 %). For games with many scripts this is the largest measured CPU share at load time.

## Idea

At export every script is compiled once as usual. The finished result (bytecode, constants and class state) is written to a cache file and packed into the export. The game reads the file and skips parser, analysis and compiler. If anything does not match, the game loads the script the normal way.

## What a cache file contains and what it depends on

A compiled `GDScriptFunction` contains raw pointers that cannot be stored (`Variant::ValidatedOperatorEvaluator`, setters and getters, `MethodBind`, built-in methods, constructors, utility functions). They are therefore stored as a description (e.g. "operator +, type int, type float" or "class Node2D, method set_position") and resolved again at load. For this, the bytecode generator remembers a description for each entry of its tables (only when the cache is enabled).

Added to that is the state of the `GDScript` object (members, constants, signals, inner classes, static variables, base class, RPC configuration). Constants that point to other scripts or resources (e.g. `preload`) are stored as a path and loaded again at load time.

## Protection against stale or wrong caches

Header of every file: magic, cache format version, Godot version with hash, platform/architecture, hash of the script source and the hashes of the scripts it depends on. If anything differs, the file is ignored (no error). Any function that cannot be serialised (lambdas with special features, unknown opcodes) leaves the whole script without a cache entry. The export reports this in its log.

### Damaged or tampered files

The loader checks in this order, and any deviation leads to normal compilation from source (no crash):

1. Header: magic, format version, pointer size, Godot version, number of opcodes, variant types and operators, hash of the script text, length. In addition a SHA-256 checksum over all data. Every single changed or truncated byte is detected (the test tries every byte and every length).
2. Structure: all numbers and lengths lie within the data, counters are limited, names and tables are unique.
3. Bytecode verifier (`GDScriptFunctionSerializer::_verify`), also against files with a recomputed checksum: every opcode is on a list with its exact operand form (whitelist; unknown opcodes reject the function); every address points to an existing stack, constant or (only where allowed) member slot; every table index lies in its table; argument counts match; runtime cache fields are 0; every jump target and every default-argument entry point is the start of an instruction; the function ends with `END`; `AWAIT` is followed by `AWAIT_RESUME`.

Limit: the verifier ensures that the VM touches no data outside its tables and stack and does not jump into the middle of an instruction. It cannot prove that the types fit the "validated" instructions (that would be a second type analysis). Someone who deliberately creates valid but malicious bytecode is not stopped. That is the same attacker who could also replace the scripts themselves. For this reason the files in the export lie in the PCK and inherit its encryption and tamper protection ("Protect your own game at build time").

## Switch

Export option `gdscript/precompiled_scripts` in every export preset (the "Options" tab), default: off. When off, nothing about the export changes. The project itself stays untouched: the data (`<script>.gdc.gdpc`, for text export `<script>.gd.gdpc`) is placed only in the export.

Flow per export: the editor takes the script as it compiled it (without reloading it from disk, so unsaved changes are not lost). If the text in the editor differs from the file or something cannot be saved, that script is exported normally and named in the log. The game loads `.gdpc` only if Godot version, format, pointer size, precision (`real_t`) and the hash of the script text match; otherwise it compiles as before.

Cache: `res://.godot/precompiled_scripts/` (like the imported files, can be deleted at any time). File name: hash of the script path, then a key from path, Godot version, format, pointer and real size, script hash and the digest of **all** `.gd` files of the project. If any script changes, all entries are rebuilt. This is slower than tracking individual dependencies, but never wrong (base classes, inlined constants of other scripts). Damaged entries are detected (checksum) and rebuilt; old entries of the same script are deleted after the export. The log says how many scripts came from the cache, were rebuilt or were exported normally.

Measurement on the author's PC (60 scripts, optimised Linux release template, loading all scripts): 21.3 / 22.0 / 21.7 ms without, 14.2 / 13.7 / 14.6 ms with precompiled data, about 1.55 times faster. The PCK grew from 89512 to 205560 bytes (zstd-compressed). Since format 4 the data is smaller (property and method infos are stored compactly instead of as a dictionary with repeated key names, zstd level 19 when saving; loading is equally fast): in the container test the cache for 60 scripts fell from 166.8 KB to 140.6 KB. The PC numbers with the new format still need to be measured again.

Engine singletons (`Time`, `OS`, `Engine`, `ProjectSettings`, `Input`, ...) are stored as names and looked up at load. Editor-owned and user-created singletons are rejected (the script is then exported normally). Autoloads that the editor sees as a "named global constant" are rewritten when saving into the access the game uses (same instruction size, name resolved at load); if the autoload is missing in the game, the script is compiled normally.

Not yet precompiled: scripts with objects as constants (except singletons) and with Callable constants (e.g. a utility function as a `Callable`). They are exported normally and named in the log with the reason.

What the check protects: the file is secured by a SHA-256 checksum over all stored content, the headers are compared with the expected values, and the bytecode verifier rejects content that could crash the VM. A damaged or truncated archive is therefore rejected 100 % (tested with every single changed byte). Someone who knows the format and recomputes the checksum can build a *valid* but different content (e.g. a different constant); this does not crash, but it is no protection against tampering. PCK encryption is for that (the files are in the PCK).

Limits: 32-bit targets are skipped. The export template must be built from the same source state as the editor (version hash), otherwise the game silently ignores the files. Indices into the global array (autoloads, singletons) differ from process to process and are therefore stored as names and resolved again at load; if a name is missing, it compiles normally. `assert()`/`breakpoint` are in the debug bytecode and have no effect in release templates, as before.

## Package size and "Compress Files"

Measurement (cloud machine, editor from master with PR 118, `--export-pack`, default script mode compressed tokens, Compress Files level Strong; pack size in bytes, from the public godot-demo-projects):

| Project (scripts) | nothing | + precompiled | Compress Files only | both |
| --- | --- | --- | --- | --- |
| 2d/physics_tests (32) | 167 100 | 227 644 (+60 544) | 126 412 | 186 956 (+60 544) |
| 3d/physics_tests (32) | 524 332 | 572 856 (+48 524) | 236 908 | 285 432 (+48 524) |
| 2d/finite_state_machine (19) | 200 296 | 218 796 (+18 500) | 178 904 | 197 404 (+18 500) |
| 2d/role_playing_game (14) | 524 784 | 541 212 (+16 428) | 424 192 | 440 620 (+16 428) |
| audio/rhythm_game (12) | 2 810 676 | 2 828 800 (+18 124) | 2 802 692 | 2 820 816 (+18 124) |
| 3d/voxel (12) | 163 904 | 182 636 (+18 732) | 132 496 | 151 228 (+18 732) |

- Precompiled scripts cost about 1 to 2 KB per script (16 to 61 KB in total in these projects), because the package holds the normal script files (as a fallback if the template does not match) **and** the precompiled data.
- **Compress Files does not make the precompiled data smaller**: the increase is byte-for-byte the same with and without Compress Files. The data is already packed with Zstd 19, and the option stores only files that become at least 10 % smaller, so it leaves them unchanged. Compress Files is worthwhile for the rest of the package (scenes, textures, audio; here 0.3 % to 55 %), not for the scripts.
- Rule of thumb: for a game with 500 scripts that is roughly 0.5 to 1 MB more. That is small for games with textures and audio, visible for a tiny game. If you need every kilobyte, leave "Precompiled scripts" off; load time then does not change, but the package stays small.
- Not measured: load time with Compress Files and precompiled scripts together (the script data stays uncompressed, so there is no extra unpacking step for it).

## Proof that nothing runs differently

A test mode (debug build only, environment variable) sends every compiled script through save and load before it is used. The complete GDScript test run (`--test --test-case="*GDScript*"`) must produce the same output as without.

## Not done yet

- Finer dependency tracking in the cache.
- Removing parser and analysis from the game (bonus). This works only if the developer guarantees that no scripts are created from text at run time. Still needing them: `GDScript.source_code = ...` with `reload()`, re-creating lambdas on hot reload (editor only), `get_global_class_name`, and scripts without a cache entry.
