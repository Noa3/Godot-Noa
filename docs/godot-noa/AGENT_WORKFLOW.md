# What makes an agent good at building in GodotN

Written after reading the public documentation of Clay Engine (closed source, TypeScript on a three.js-like API) and the
demo "anime-meadow" built with it (MIT). Nothing of Clay's code was used; this lists what its workflow offers an agent,
what GodotN has, and what was added.

## Gaps, ranked by benefit for an agent

| # | What Clay gives an agent | GodotN before | Now / planned |
|---|---|---|---|
| 1 | `clay test`: scripted play with input, step N frames, screenshot plus a JSON dump of named objects, baseline compare with exit code, contact sheets, seeded random | `--still`, editor MCP | `Playtest` in the `test_framework` package (PR 1053) |
| 2 | `clay check --json`: all errors with location and suggested fix | `--check-only` per script | planned: one command for all scripts/shaders/scenes, JSON, exit code |
| 3 | Type and API lookup inside the project | XML class docs, `--dump-extension-api` | planned: `--describe Class.member` |
| 4 | Generated, version-matched agent guide in each project | `docs/godot-noa/AGENTS.md` in the fork only | planned: written into new projects only, switch in the project manager |
| 5 | Models from code (extrude, sweep, boolean, paint, bake) | primitives in Stage Kit, `level_kit` | later: script API on `level_kit` |
| 6 | Reload on save | editor only | skipped, low value for agents who use stills |

## Where an agent got stuck building the meadow (Meadow Kit)

Everything below was met while building `meadow_kit` with only `--script`/`-s`, `Playtest` and pictures. Each line is a
place where time was lost, and what would have helped.

1. **Built-in variables are not visible inside shader functions.** `INV_VIEW_MATRIX` in a helper in the shared include gave
   `Unknown identifier` for every material (the same message 14 times). Pass such values in as parameters. Candidate fix:
   a line in `SHADERS_ALL_RENDERERS.md` (done below) and, later, a hint in the shader error text.
2. **`:=` on a value from an untyped loop variable.** `var radius := 330.0 + 120.0 * ring` with `ring` from `for ring in dict["x"]`
   is a parse error ("Cannot infer the type"), and the script then fails to load, so every later line is a cascade of
   `Nonexistent function 'new' in base 'GDScript'`. Only the first message matters. `Playtest` now prints all engine errors
   at the end so the first one is easy to find; a "first error only" mode in the planned JSON check would help more.
3. **Global classes in a project that was never opened in the editor.** `class_name Meadow` is unknown until the editor wrote
   `.godot/global_script_class_cache.cfg`; `--import` hangs in the cloud container. The test scripts write that file
   themselves (same trick as `test_stage_kit.sh`). Candidate fix: build the class list on the fly when the file is missing
   (not done).
4. **Colour spaces.** Compatibility reads `ALBEDO` as sRGB. Solved once in `meadow_common.gdshaderinc` (everything computed
   linear, one `meadow_out()` at the end); with that the five test views differ by at most 3 of 255 between Forward+, Mobile
   and Compatibility. A shader written without reading `SHADERS_ALL_RENDERERS.md` first would have been wrong by a factor of 2.2.
5. **Per-frame cost cannot be seen in the container.** Software GL frame times are noise, so the quality steps (tufts, cards,
   MSAA) were chosen by counts, not by milliseconds. A real number needs the PC.
6. **The picture is the only judge.** The first full run was clean (exit 0, no errors) and still had petals the size of coins
   next to the camera. Contact sheets (`p.contact_sheet`) made it possible to see five views in one look; the brightness check
   in `tests/play_look.gd` catches black or blown-out pictures but not ugly ones.
7. **Waiting.** Every try is 15 to 60 s of software rendering. The `xvfb-run` hint to switch the render loop off between shots
   did not apply (Vulkan).

## Shader rule added

Built-in variables such as `INV_VIEW_MATRIX`, `TIME`, `VERTEX` cannot be used inside your own shader functions; pass them
as arguments (see `meadow_haze(col, world_pos, cam)` in `misc/noa/packages/meadow_kit/addons/meadow_kit/shaders/meadow_common.gdshaderinc`).
