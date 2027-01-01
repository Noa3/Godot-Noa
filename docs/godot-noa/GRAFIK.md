# Better graphics out of the box: quality levels and project templates

## Why does Godot look bad "out of the box"?

Checked against the 4.9-dev code:

- **No picture without your own work.** A new 3D scene has no light source, no sky and no `Environment`. The 3D editor only shows a *preview* sun and preview sky that are not in the game, so the scene is grey or dark when played. This is the biggest reason for the "looks bad" impression.
- **Everything visual is off by default.** MSAA 3D, FXAA/SMAA and TAA are off. A new `Environment` uses linear tonemapping (flat colours) and has SSAO, SSIL, SSR, SDFGI and glow off.
- **Already on, but little known:** 4x anisotropic filtering, soft shadows (level "Low") and the roughness limiter.
- **Real gaps** (not solvable by settings): very detailed models (see BBMesh), dynamic global illumination and path tracing (see their own pages), and few ready-made materials and example scenes.

## 1. Quality levels (`RenderQuality`)

Module `modules/render_quality`. Four levels plus `Custom`:

| Level | Antialiasing | 3D resolution | Shadows | Screen effects |
|---|---|---|---|---|
| Low | FXAA | 67 % (FSR 1.0) | hard, 2048 | none, no glow |
| Medium | SMAA | 100 % | soft (low), 4096 | SSAO, glow |
| High | MSAA 2x + SMAA | 100 % | soft (medium), 4096 | SSAO, SSIL, SSR, glow, volumetric fog |
| Ultra | MSAA 4x + SMAA + TAA (Forward+ only) | 100 % | soft (high), 8192 | everything, also SDFGI (64 rays without the GI ladder, if the environment asks for it), SSAO/SSIL/SSR at full resolution |

The levels also set anisotropic filtering (2x to 16x), the mesh LOD threshold and the quality of SSAO, SSIL, SSR, subsurface scattering, SDFGI and volumetric fog. The light shafts of the post-processing module (`PostProcessGodRays`) follow the level too: Low switches them off, Medium uses a cheap setting (see GOD_RAYS.md).

- Choose the level in the project settings (`rendering/quality/level`) or from a script, also at run time:

  ```gdscript
  RenderQuality.set_level(RenderQuality.LEVEL_ULTRA)
  ```
- An effect is on when the `Environment` wants it **and** the level allows it. What the developer set in the `Environment` is kept and returns when the level is raised again.
- **`Custom` (the default) does nothing.** Existing and imported projects keep their look. Only projects made from the templates start with a level, and new Forward+ projects that keep the "Photo look" box ticked start with the automatic level ([PHOTO_LOOK.md](PHOTO_LOOK.md)).
- Works in the running game only, not in the editor. The Compatibility renderer ignores what it cannot do.
- The module can be left out (`module_render_quality_enabled=no`); the class is then missing in the game.
- The levels are deliberately cautious (SDFGI only on Ultra unless the project sets `rendering/quality/gi_ladder_from_level`; measured in the `3d_high` example at 1280x720: Ultra costs about 1.2 ms on an RTX 5090 and about 3.1 ms on an RTX 3080, so there is room). The exact values are in `modules/render_quality/render_quality.cpp` and are easy to change there if measurements on other hardware show something different.

## 2. Project templates

The templates are **not in the editor**. They live in this repository under `templates/<Godot version>/<id>/` and are downloaded only when someone picks one in the *New Project* dialog.

- **In the editor:** only the empty project entry and the download code, so templates do not make the editor bigger.
- **Flow:** the dialog loads `templates/<version>/index.json` from `raw.githubusercontent.com` (only when the editor's network mode is "Online"). When creating a project, missing files are downloaded, checked against the SHA-256 sums from the index and stored in the editor cache (`<cache>/project_templates/<version>/`). Each template is downloaded once.
- **Offline:** the last loaded index and templates already downloaded stay usable. Otherwise the dialog shows a clear note, and the empty project always works.
- **Versions:** the folder name is the Godot version (`4.9`). An editor reads only the folder of its own version.
- **Safety:** paths in the index must not contain `..`, absolute paths or hidden files, and only known extensions are allowed (`tscn`, `tres`, `gd`, `png`, `import`, ...). Existing files in the target folder are never overwritten. The source can be changed with the editor setting `project_manager/template_source_url` (for example for your own fork).

### Included templates

| id | Renderer | Content |
|---|---|---|
| `3d_high` | Forward+ | Courtyard with a wooden pergola, brick and plaster walls, tiled floor, mirror plinth and metal, ceramic and glass objects (own textures); sun through the pergola and windows shows shadows, reflections, ambient occlusion, haze and scattered light; quality level High; keys 1 to 4 switch levels in game; a landscape of hills, a path, rocks, bushes, conifers, oaks and birches, a textured meadow and flowers lies around the courtyard; SDFGI lighting from High on (GI ladder set in the template), Ultra adds more rays, TAA and full-resolution effects |
| `3d_light` | Mobile | the same courtyard and landscape with 512 px textures, cheaper settings, level Medium, no screen effects (the Mobile renderer has none, so the game only offers Low, Medium and High); for weak hardware and phones |
| `2d` | Mobile | 2D scene at sunset with parallax mountains, readable platforms, glowing gems, lights, fireflies and a character with squash and stretch; HDR 2D, glow; no 3D in the project, so the slim export leaves 3D out |
| `3d_third_person` | Forward+ | Starter for a third-person game: character built from basic shapes (easy to swap for your own model), orbit camera on a SpringArm3D (does not clip into walls), mouse and controller look, walking, sprinting, jumping (coyote time), a ramp, a platform, stepping stones, crates, collectible orbs, a pause menu with the graphics level; input actions are set up in the Input Map |
| `3d_first_person` | Forward+ | The same level from the first-person view: mouse and controller look, walking, sprinting, jumping, head bob, a flashlight (F) with shadows, collectible orbs, a pause menu with the graphics level |
| `2d_platformer` | Mobile | A short platformer level at sunset: a character with a forgiving jump (coyote time, jump buffer, variable jump height), squash and stretch, a smoothly following camera, a moving platform, spikes, checkpoint flags, gems with a counter, a goal flag; keyboard and controller through the Input Map; no 3D in the project; new export presets start with Compress Files on |

Each template also brings fitting project settings (main scene, suggested renderer, antialiasing, shadow filter, window size and so on). The renderer is only a suggestion and can be changed in the dialog. 3D templates set a default `Environment` (`default_env.tres`) so that every *new* 3D scene in the project looks good too.

Ray tracing and path tracing are off in all templates (the default). Whether a game contains 2D lighting, 3D, physics and so on is decided by the slim export ([SLIM_EXPORT.md](SLIM_EXPORT.md)) from the project's content: a 2D template contains no 3D, so 3D is missing from the export.

### Testing the download without a window (`--test-templates`)

```
godot --headless --test-templates <id|all> <target folder>
```

Downloads the template (or all of them) from the template source, checks the SHA-256 sums, installs it into the target folder (one subfolder per template for `all`) and exits. Each stage prints a `TEMPLATE-TEST: ...` line; exit code 0 means success, 1 an error (unknown template, wrong checksum, source unreachable without a cache). The editor's network mode is ignored because the download is requested explicitly. Editor builds only.

### Adding or changing a template

1. Create a folder `templates/<version>/<id>/` with the project files (`main.tscn`, scripts, ...) and a `template.json` with `name`, `description`, `renderer` and `settings`. Settings use the text format of `project.godot`, for example `"rendering/quality/level": "3"` or `"application/run/main_scene": "\"res://main.tscn\""`.
2. Optionally put a `preview.png` (for example 384x216) next to it.
3. Run `python3 tools/godot-noa/make_template_index.py` and commit `index.json` too. `python3 tools/godot-noa/make_template_index.py --check` writes nothing and exits with 1 if an `index.json` no longer matches the template folders (a stale size or checksum makes the template download be refused).

### Sources and licences

All templates are original work. The textures are generated by scripts (`tools/godot-noa/template_assets/`, Python with numpy and Pillow) and the scenes are built from Godot primitives. There are no photographed or downloaded assets, models or textures. They are under this repository's licence. Templates or assets from Unity or Unreal are not used. If templates with third-party content are added later, licence and source must be listed here per asset.

## Open

- The preview images (`preview.png`) were made with a software renderer and can be redone with a real GPU.
- Measurements (frame time per level on different GPUs): `tools/godot-noa/bench_quality.gd` measures each level and Ultra with single settings turned back (usage is in the script). On a busy GPU the numbers jump; close other GPU programs first.
