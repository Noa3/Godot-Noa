# Photo look: realistic defaults for new 3D projects

New projects used to look like plain Godot, although GodotN has far shadows, BBLight, GTAO, a physical camera pipeline and the quality levels. Everything was off so that existing projects keep their picture. The photo look turns the pieces that belong together on for **new** projects only, and uses the quality levels so that a weak device is not given what it cannot carry.

Nothing here changes an existing project. A project that is opened, imported or converted keeps every setting it has.

## What changes for new projects

There are two parts, both written when the project is created.

### 1. Every new project (`EditorNode::get_initial_settings`)

The mechanism that already gives new projects automatic sun cascades, multi-bounce occlusion and the other new-project defaults. Four more settings:

| Setting | Value | Why |
|---|---|---|
| `rendering/lights_and_shadows/sdf_far_shadows/enabled` | on | The sun's shadow map ends at `directional_shadow_max_distance`; far shadows carry on from the SDFGI distance field. Draws only where the `Environment` turns SDFGI on, and only for pixels beyond the shadow distance, so it costs nothing in 2D, Mobile, Compatibility or a scene without SDFGI. See [BILDQUALITAET.md](BILDQUALITAET.md). |
| `rendering/global_illumination/bblight/enabled` | on | BBLight's probe visibility test: less light leaking through thin walls. Only acts with SDFGI. See [BBLIGHT.md](BBLIGHT.md). |
| `rendering/lights_and_shadows/contact_shadow/enabled` | on | Screen-space contact shadows for small occluders the shadow maps miss (Forward+ only, forces a depth pre-pass). The default was agreed with the contact shadow work (PR 1113), whose quality levels switch contact shadows off at Low and Medium and keep them at High, Ultra and Custom. Those levels are part of master. |
| `rendering/quality/gi_ladder_from_level` | High | With a quality level set, Low and Medium draw no SDFGI (and with it no far shadows and no BBLight); High and Ultra draw it with the GI cost ladder. While the level is `Custom` (the default) this does nothing. |

### 2. The "Photo look" box in the New Project dialog (Forward+ only)

A check box next to "Add an agent guide". It is ticked by default only if `RenderQuality.get_recommended_level()` for this computer is High or better (the editor itself draws the new environment with SDFGI, so a weak laptop should not start with it; the box can still be ticked by hand). It is grey for Mobile and Compatibility. When ticked:

| What | Value | Why |
|---|---|---|
| `rendering/quality/auto_level` | on | The quality level follows the hardware when the game starts. An integrated GPU gets Low (no SDFGI, no far shadows, no BBLight, no GTAO, FXAA), a mid card Medium, a strong card High or Ultra. See [DEVICE_TIERS.md](DEVICE_TIERS.md). |
| `rendering/quality/auto_level_step_down` | on | If the frame time misses the target, the level steps down by itself and is remembered for that device. |
| `rendering/environment/defaults/default_environment` | `res://default_env.tres` | An environment that every new 3D scene without its own gets: procedural sky as light and reflection source, SDFGI with occlusion, screen space reflections, SSIL, GTAO instead of the older SSAO, AgX tone mapping and a light glow. A template that brings its own default environment keeps it (the file is never replaced). |
| `rendering/pathtracing/max_diffuse_bounces` | 4 | Only read when path tracing is switched on (the preset never does that). The engine default of 2 leaves indoor indirect light 1 to 1.5 stops too dark against Cycles. |
| `pathtracing_samples_per_pixel` 8 and `pathtracing_max_bounces` 6 in the environment | | The same: path tracing converges from about 8 samples per pixel (1 to 2 samples give 40 to 65 % of the converged indirect light, 4 samples 80 %, 8 samples within 8 %). Engine defaults and every other project stay as they are. There is no per-level value: path tracing is not a quality level feature, and a weak GPU has neither ray tracing hardware nor the preset's SDFGI, so its cost never applies there. |

The environment text lives in `editor/project_manager/project_photo_look.cpp` (`get_environment_text`).

Because the level then drives the picture, the individual project settings for anti-aliasing, shadow size and screen-space effects are overridden by the level in the running game (the editor is not affected). To keep full control, untick the box, or set `rendering/quality/auto_level` to off and the level to `Custom`.

## What is deliberately not in it

- Path tracing and ray tracing stay off. They need a player switch and a ray tracing GPU. Only their starting values (samples, bounces) are set, see above.
- No local exposure, auto exposure or camera attributes: they live on a camera or a volume node of the scene, not in project settings.
- Motion blur, ray-traced reflections and shadows, virtual shadow maps and water or terrain are other work.

## Costs and what is not measured

- Far shadows measured +2.5 ms on an RTX 3080 in a test scene full of far geometry before the last refinement ([BILDQUALITAET.md](BILDQUALITAET.md)); an indoor scene has almost no pixels beyond the shadow distance. Not re-measured on the RTX 5090 or the iGPU.
- The level ladder values are estimates until the levels are measured on weak hardware ([DEVICE_TIERS.md](DEVICE_TIERS.md)).
- Whether the new default environment looks better in an empty scene than the old editor preview was judged by the comparison scene only (below), not by a person at the PC yet.

## Comparison scene: Foto-Raum

`tools/godot-noa/photo_room/` renders one room (sun through a window, a wood floor, a fabric block, a metal ball that reflects something outside the picture, towers far outside that cast shadows beyond the shadow distance) with Blender Cycles and with GodotN, and compares seven regions of the picture in stops. See its [README](../../tools/godot-noa/photo_room/README.md) for the commands and the licences (all textures CC0 from Poly Haven, downloaded by a script, not stored in the repository).

Results (picture compared with Cycles, seven regions, linear tonemapper; the colors of the scene were converted wrongly in a first version, so only numbers from this fix on count): on the PC the preset costs 1.3 ms on the RTX 5090 (automatic level High/Ultra) and about 45.6 ms on the AMD iGPU at 960x540 with the level forced to High (8.3 times the default's 5.5 ms), which is why the automatic level picks Low there and draws the plain look. A cloud function check with the corrected colors (software Vulkan, GI not converged, times meaningless): sun patch within 0.2 stops in both runs; the preset is within one stop in most regions (floor shade -0.9, wall +/-0.3, ceiling +0.06, ball +0.4, far shadow +0.1) and 1.7 stops too dark beside the cushion; `default` is 3 to 4 stops too bright in the shade, because it has no occlusion of ambient light. Numbers from the PC for the corrected scene: see the PR.

Runs: `default` (the new-project settings before the photo look), `preset` (everything above) and `pt` (path tracing, on a ray tracing GPU).

## Switching it off

- For a single project: untick the box when creating it, or remove `rendering/quality/auto_level` and `rendering/environment/defaults/default_environment` from the project settings.
- The four settings of part 1 can be turned off in the project settings under Rendering > Lights and Shadows > SDF Far Shadows, Contact Shadow, Global Illumination > BBLight and Quality.
- At build time: `scons bblight=no` leaves BBLight out, `module_render_quality_enabled=no` leaves out the levels.
