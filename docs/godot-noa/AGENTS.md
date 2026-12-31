# Building scenes from code with a coding agent

For agents (and people who like to work like one): make a small, good-looking GodotN demo from a single
script, check the picture, fix, repeat. No editor, no scene files, no imported assets.

## The loop

1. Write `project.godot` (11 lines, below) and one script that extends `SceneTree`.
2. Render one still and look at it:

   ```bash
   godotn --path <project> --still /tmp/shot.png          # needs application/run/main_script, see below
   godotn --path <project> --script res://main.gd --still /tmp/shot.png
   ```

   `--still` renders 4 frames (`--quit-after N` changes that), keeps only the last as the PNG and returns
   exit code 1 if any script, shader or engine error was printed. Without a GPU (cloud container):
   `xvfb-run` plus Mesa's software Vulkan, `VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json`
   (about 15 seconds per still); Compatibility: `--rendering-method gl_compatibility --rendering-driver opengl3`.
3. Open the PNG. Judge the picture, not the log: a clean run can still be black.
4. Change one thing, render again. Use `Stage` (package `stage_kit`) for the look so the first picture is already good.

```ini
config_version=5

[application]
config/name="demo"
run/main_script="res://main.gd"

[rendering]
renderer/rendering_method="forward_plus"
```

## Play a scene instead of only looking at it

For a game with input and state (not just a still), install the package `test_framework` and write a play script:
press keys or actions, wait frames, read named nodes as data and take pictures.

```bash
godotn --path <project> -s res://addons/test_framework/playtest_cli.gd -- --play=res://tests/play_x.gd [--scene=res://main.tscn] [--update-baselines]
```

`p.screenshot("name")` writes `name.png` and `name.json` (every node with class, position, screen position, text, groups),
`p.check_screenshot` compares with a baseline, the exit code says passed (0) or failed (1). It also fails when the engine
printed an error, and a watchdog kills a run that draws no frame for 30 s (a covered window is suspended by some desktops).
Details: the package README (`addons/test_framework/README.md`); tested by `tools/godot-noa/test_playtest.sh`.

## Look up the API instead of guessing

```bash
godotn --describe Node3D               # one class: parents, brief, then every own property, method, signal, enum
godotn --describe Node3D.look_at       # one member, full text (also inherited ones: Node3D.name says "inherited from Node")
godotn --describe look_at              # a bare member name: every class that has it, with the signature
godotn --describe Node.ProcessMode     # an enum with its values
godotn --describe Node3D.look_at --describe-json    # one JSON line: found, kind, member{signature, arguments[], description}
```

The text comes from the class reference of the same build, so it matches the engine you run (GodotN classes
included), with the BBCode removed and C# examples left out. Exit code 0 if the name exists, 1 if not; then the
output lists the nearest names (`Node3D.positon` prints `Node3D.position`). It needs no project, no window and
no display, and it exists only in the editor binary: exported games carry no class reference.

## A guide inside new projects

The New Project dialog has a box "Add an agent guide (AGENTS.md)", off by default. If ticked, the new project gets a short
`AGENTS.md` written for the GodotN version that created it: how to check the project, look up the API and take a
screenshot, and the mistakes that cost the most time. It is only ever written when a project is created, never into an
existing project, and never over a file that is already there. The engine does not read it and exports do not include it.
The text is `editor/project_manager/project_agent_guide.cpp`; keep it short and keep it true: when a command named there
changes, change the text.

## Modelling from a script

Package `level_kit` (1.2.0): `LevelModel` builds editable polygon meshes with a chain of calls and picks faces by direction;
`level_model_cli.gd` checks the model (JSON, exit code: open edges, flipped faces, duplicate vertices) and takes four pictures
plus a sheet. Read the package README, section "Modelling from a script".

## Three demos that act as tests

`misc/noa/packages/stage_kit/addons/stage_kit/demo/` has a product shot (metal, glass, car paint), a galaxy
(150 000 points, 4 000 rocks, glow) and an island (terrain, clouds, water, aerial perspective). Each is
15 to 37 lines. `tools/godot-noa/test_stage_kit.sh <godotn binary>` runs all three, fails on errors or empty
pictures and prints `RESULT: PASS`. Run it after any change to rendering defaults, tonemapping, glow or sky.

## Check the whole project in one command

```bash
godotn --path <project> --check-project            # text: file:line: error: message (+ hint)
godotn --path <project> --check-project --check-json   # one JSON line (the last line of the output): ok, errors[], checked{}, skipped[]
```

Loads every script (parse and analysis errors), every `.gdshader` (compile errors, so it needs a renderer: not with `--headless`,
under `xvfb-run` it works), every scene and resource, checks `project.godot` (main scene, main script, autoload paths) and builds
the C# project when a `.csproj` is in the project folder and `dotnet` is installed. Exit code 1 if there is an error, 0 if not.
Errors that only follow from another error (`Failed to compile depended scripts`) are marked `cascade` and hidden in the text, so the
first error is the one to fix. A project that was never opened in the editor has no class list (`.godot/global_script_class_cache.cfg`):
the check writes it and runs again. `--check-no-shaders`, `--check-no-csharp` skip parts. Test: `tests/check_project/run.sh <binary>`.

## Pitfalls (each cost an hour once)

| Symptom | Cause | Fix |
| --- | --- | --- |
| Project does not start: "no main scene defined" | Scene-less project | Set `application/run/main_script` (a script extending `SceneTree`) or start with `--script`. |
| "Node not inside tree" from `look_at` in `_initialize` | The camera is not in the tree yet | Add it first, then `look_at_from_position(pos, target)`; `Stage.camera` does this. |
| Sky is black or one flat colour with fog on | `fog_sky_affect` is 1.0, fog paints the sky | `env.fog_sky_affect = 0.0` (Stage does it). |
| Sky does not light the scene after hiding it with `background_energy_multiplier` | The multiplier also scales ambient and reflected light | Use `BG_COLOR` as background and keep `env.sky` set with ambient and reflection from the sky. |
| Glass looks milky | `refraction_enabled` is only a normal-map offset | `Stage.material("glass")` (screen texture, thickness, IOR, tint). |
| Shapes in a sky shader are missing | `smoothstep(a, b, x)` with `a > b` is undefined | Write `1.0 - smoothstep(b, a, x)`. |
| `Stage` is unknown in a headless run | A project nobody opened has no global class cache | Open the project once in the editor, or `preload("res://addons/stage_kit/stage.gd")`. |
| Compatibility looks different | No SSR, no volumetric fog, glow works on a smaller range | Judge it separately; Stage already compensates glow gain and point brightness. |

## Engine defaults that were bad for everyone

These are handled in the engine instead of only in this list:

- Scene-less projects: `application/run/main_script` (this change).
- Agents could not tell "ran" from "ran correctly": `--still` returns the error state.

Candidates not changed yet (a behaviour change for existing projects, so each is its own decision):
`Environment.fog_sky_affect` default (1.0 hides the sky when fog is turned on),
`Node3D.look_at` before the node is in the tree.
