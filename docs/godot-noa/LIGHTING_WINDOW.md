# Lighting window

Project > Tools > Lighting... opens a dock (default: next to the Inspector, like Unity's Lighting window). It edits the
`LightmapGI` node of the open scene in one place and tells what the settings cost.

- **Node:** picks one of the `LightmapGI` nodes of the scene; if there is none, one button adds it.
- **Presets:** Fast preview (low quality, 1 bounce), Balanced (medium, 3 bounces), Final (high, 4 bounces). One undo step.
- **Settings:** quality (with the rays per texel from the project settings), bounces, Indirect Intensity
  (`bounce_indirect_energy`), resolution scale (`texel_scale`), directional, supersampling, max lightmap size, denoiser
  on/off and method (JNLM or OIDN, the project setting; OIDN comes from the Package Manager, the window says when it is missing), denoiser range, light probes, interior. Every change is an undo step
  of the node, so the Inspector shows the same values.
- **What takes part:** meshes with GI mode Static that have UV2 and normals, baked lights, probes. A warning names the static
  meshes that are skipped because they have no UV2 (the usual reason "nothing is baked").
- **Cost:** atlas texels and graphics memory while baking (exact per texel: 76 bytes, 124 with directional lightmaps, times
  the square of the supersampling factor), and the time.
- **Bake Lightmaps** runs the same bake as the button in the 3D toolbar.

Light Overview (a table of all lights) is a different tool (`LIGHT_OVERVIEW.md`), like Unity's Light Explorer.

## The time estimate

Time is a model with one cost unit per phase:

| Phase | Unit |
|---|---|
| direct light | texels x baked lights |
| indirect light | texels x rays per texel x path segments (the expected number of rays of one path, Russian roulette makes it flatten out) |
| denoising | texels x filter taps (JNLM) or texels (OIDN) |
| other | texels (read-back, saving), meshes, a fixed part |

The speed of the computer is learned: after every bake the editor folds the measured phase times into
`lightmap_bake_calibration.json` in the editor config folder (new numbers weigh 60 %, old 40 %, so one odd bake does not
spoil it). Before the first bake on a computer the window shows no seconds, only the cost ratio, because a guess would be
wrong by a factor of ten between a laptop and a desktop card. The atlas packer wastes texels (power-of-two sizes, padding);
that overhead is learned the same way (15 % before the first bake).

Bounces: the baker ends a path early with Russian roulette (`trace_indirect_light` in `lm_compute.glsl`), so the expected number
of rays per path is a series that flattens out (`LightmapBakeEstimate::path_segments`, survival 0.75): 1 bounce is 1.0 rays,
2 bounces 1.75, 3 bounces 2.3, 6 bounces 3.7. The window shows what one more bounce costs. Measured on the software Vulkan
device (small scene, dominated by per-dispatch cost) the indirect time was flat from 1 to 6 bounces (6.2 s, 6.4 s, 6.3 s,
5.9 s for 1, 2, 4, 6), and it grew linearly with the ray count (16 times the rays, 16 times the time). A real GPU with a
large scene should show the bounce dependence; the PC numbers decide whether the 0.75 needs changing.

## Code

- `scene/3d/lightmap_bake_estimate.*`: scene scan, memory, estimate and calibration (no editor code, usable from scripts of
  tools).
- `modules/unity_api/editor/lighting_window.*`: the dock.
- `editor/scene/3d/lightmap_gi_editor_plugin.*`: stores the calibration after a bake and lets the dock start a bake.
- Test: `godot --editor --path tools/godot-noa/tests/lightmap_bake -- mode=window` bakes once, checks that the estimate for
  the same settings is within 30 % of the measured time and prints `RESULT: PASS`. It writes screenshots to `/tmp`.

## Unity values

The Unity importer does not carry GI values yet (`Light.m_Lightmapping`, `m_BounceIntensity`, static flags, the lighting
settings asset). The target properties are `LightmapGI.bounces`, `bounce_indirect_energy`, `texel_scale`,
`Light3D.light_bake_mode`, `light_indirect_energy`, `GeometryInstance3D.gi_mode` and `gi_lightmap_texel_scale`.

## Baking in the background

With the editor setting `filesystem/tools/lightmap_gi/bake_in_background` (on by default) the bake no longer blocks the
editor. Only the lightmapper runs on its own thread; the two parts that touch the scene (reading meshes, lights and
probes at the start, writing the textures and the light data at the end) run on the main thread between frames, so
the scene can be edited, orbited and saved while the bake works. The Bake button of the Lighting window and the
toolbar button of a selected `LightmapGI` turn into Cancel Bake while it runs, with a progress bar and the name of the
step. Cancelling stops at the next step boundary of the lightmapper (about a second in the test) and keeps the old
lightmaps. The old modal dialog is still there when the setting is off.

What the scene looked like when the bake started is what is baked: edits made during the bake show up in the next one.
The bake settings are copied when the scene is read, so changing quality or directional mode during a bake cannot
mix two sets of settings in the result. When the bake ends, the result is checked against the scene again:

- The scene was closed, or the node deleted: nothing is written, a warning says so.
- The scene was switched away from (the node is not in the tree): the result is discarded with a warning.
- Meshes, lights or probes were moved or changed meanwhile: the result is applied, a warning says it may not match
  the scene and a new bake is advised.
- The editor is quit: the bake is cancelled and the thread joined before anything is freed.
- The `LightmapGI` node is deleted (scene closed) while the bake runs: the node waits in its pre-delete step for the bake
  thread to stop (the lightmapper checks for it at every step, so about a second at most, during which the editor
  pauses) and the main thread jobs of that bake are answered as aborted. The thread uses the node until `bake()`
  returns, so it must never be freed earlier. The editor counts the bake in on the main thread before it starts the
  thread (`acquire_background_bake`).

### Picture improves step by step

For Quality High and Ultra a background bake first runs quick passes (Low, for Ultra also Medium; at most 2 bounces, no
probes, no shadowmask) and shows each result in the viewport as soon as it is ready, while the Lighting window still
reads "Preview: ...". The final pass then replaces it. The preview exists only in memory (`LightmapGI.preview_data`,
not the node's `light_data`), so saving the scene during a bake never stores it and cancelling brings back the old
lightmaps. The atlas layout does not depend on the quality, so the final textures drop into the same places. Each pass
repeats the lightmapper's setup, so Medium and Low bakes (which finish in about the time a preview needs) skip it.
Editor setting `filesystem/tools/lightmap_gi/bake_preview` (on) turns it off. The preview time is not part of the
phase statistics that the time estimate learns from, except as one "Quick preview" step.

Measured in the cloud (software Vulkan, quality High, 0.5 resolution scale): first picture after 8 s, whole bake 68 s
instead of 62 s (+10 %). On Medium the same preview cost 19 s of 68 s, which is why it is limited to High and up.

Test: `mode=preview` (screenshots while baking; `preview=0|1` switches the setting), `mode=window` (prints `BACKGROUND frames_during_bake=...`), `mode=cancel`, and `mode=edit|close|switch|quit` (change the
scene while the bake runs; use `quality=3 texel=3 pillars=12 change_after_ms=3000` on a fast GPU so the bake is still running; the exit code counts) in `tools/godot-noa/tests/lightmap_bake`.

## Is the lighting still up to date?

The top of the scene information says whether the baked light still matches the scene: "not baked yet", "up to date",
or "out of date: 3 meshes moved or changed, 1 light changed, bake settings changed". A bake stores a hash per static
mesh (position, mesh, texel scale, material overrides), per baked light (position, energy, colour, range, bake mode),
the probe positions and the bake settings (quality, bounces, denoiser, environment, ...) in the light data
(`LightmapGIData.bake_inputs`, internal). The window compares the scene against it every time it refreshes.

What it does not do: bake only the changed objects. The lightmapper solves one atlas for the whole scene and the
bounces connect all objects, so a moved box also changes the light on its neighbours; a partial bake would give a
picture that differs from a full one without anyone noticing. The window therefore tells *what* changed and a bake
recomputes everything. Not tracked: changes inside a material (albedo texture, emission) and sky textures, only the
identity of the material and the sky resource is. Light data baked by an older version has no hashes; the window says
so and tracks changes after the next bake.

Test: `mode=stale` in `tools/godot-noa/tests/lightmap_bake` (screenshots `stale_0..2`, prints the saved hashes).

## Parts that only touch: thin lines at seams

A wall that stands exactly on a floor can show a thin line of wrong (sky-tinted) light along the seam in the baked
picture. Test scene (`mode=stale`, wall height 6 m, texel 0.2 m): without overlap the line is clearly visible, a wall
that reaches 0.1 m into the floor shows it faintly, 0.5 m removes it, a gap of a few centimetres instead shows a dark
band. The cause is not fully pinned down: the texels at the wall base lie half inside the floor body, rays that start
inside a solid leave through its back faces and see the sky. Tried and **not** helping: a larger ray bias (0.02),
skipping the dilation of valid texels, and marking texels whose rays mostly start inside a solid as invalid and filling
them from their neighbours (Unity-style texel validity, tested on this branch and dropped: the line stays and the
filled footprints under pillars turn into visible squares).

So the window warns instead. It lists how many pairs of meshes only touch (bounds meet within 1 cm, shared area at
least 0.5 m long and 5 cm wide, so small props on a floor are not counted) and names one example. The fix for the
developer is to let the parts overlap by a few centimetres. The check uses the bounds of the meshes, so it is exact
for walls, floors and slabs and approximate for rotated meshes; scenes with more than 3000 static meshes are skipped.
Test: `mode=window pillars=0 overlap=0` reports 8 pairs, `overlap=0.3` 4 (the wall tops against the ceiling).
