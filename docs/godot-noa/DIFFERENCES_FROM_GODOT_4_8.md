# GodotN: differences from Godot 4.8

This is the living list of what GodotN does differently from the official **Godot 4.8** (stable, released 2026-12-10). Upstream does not mark 4.8 as an "LTS" release, so this page says "Godot 4.8". It is kept by hand, one short entry per change, and every pull request that adds or changes something users can see adds its own line (see [How to keep this file current](#how-to-keep-this-file-current)).

The root `README.md` is a separate, later piece of work. This page is the detailed list.

## How to read this page

**Base.** GodotN follows upstream `master`, which is **4.9-dev** (`version.py`), not the 4.8 branch. Upstream `master` is merged in, never rebased ([FORK.md](FORK.md)). So a GodotN build contains two kinds of difference from 4.8:

1. **Upstream's own 4.9-dev work.** It is not ours and is not listed here. Look at upstream's changelog for it. Everything that is already in 4.8 (for example `Trail3D`, texture streaming, the `net10.0` / C# 14 move) is upstream's too.
2. **GodotN's work**, which is what this page lists. A few entries are ported upstream pull requests or third-party code, and they say so.

**What counts as "available".** Only what is merged into `master` of `Noa3/Godot-Noa` at the time of writing (head `79330e2ff7`, 2026-12-29) is listed in the main sections. Work that is still in an open pull request is only named in [In testing](#in-testing-not-in-master-yet). Merged does not mean tested on every platform, see [Known limits](#known-limits).

**Status tags**

| Tag | Meaning |
|---|---|
| **default** | Active in a normal build or project without doing anything. |
| **new projects** | A project setting that is off for existing projects and on for projects created with GodotN. Existing projects keep their look. |
| **option** | Off until the developer switches it on (project setting, export option or a script call). |
| **module** | An engine module that does nothing until a scene or script uses its classes. Where noted it is left out of slim exports when unused, and it can be removed at build time with `scons module_<name>_enabled=no`. |
| **package** | Optional. It is installed into a project or the editor and is not part of the engine. |
| **tool** | Editor only. It is not in exported games. |

Documents under `docs/godot-noa/` are linked where they exist. Several of them are still in German (the code and this page are English).

## Fork basics

- **Name and versions.** Releases are named `GodotN_<godot version>-<counter>` (for example `GodotN_4.9-1`). No release has been tagged yet. [FORK.md](FORK.md)
- **Updates from upstream.** `tools/godot-noa/sync_upstream.sh` merges upstream; the fork's own code lives in new files and folders where possible to keep merges small. [FORK.md](FORK.md)
- **No GitHub CI.** The inherited workflows only run when started by hand (`workflow_dispatch`). Builds and tests run locally. [FORK.md](FORK.md)
- **Licence.** Upstream code stays MIT. Material newly written for GodotN carries extra terms that forbid using it to train AI models ([LICENSE-NOA.md](../../LICENSE-NOA.md)). The file is marked as a draft, not reviewed by a lawyer. Code from Blazium and NVIDIA stays under its own MIT licence and cannot be covered by this clause.
- **Look.** Dark grey editor with a gold accent (`#FFC445`) and a new cat-head logo. The original blue is still available as the editor theme preset **Godot Blue**. [BRANDING.md](BRANDING.md)
- **Own editor translations.** Texts added by the fork are in `editor/translations/godot_noa/` (German so far) and never touch upstream's `.po` files. [TRANSLATIONS.md](TRANSLATIONS.md)
- **Community fixes.** Upstream pull requests that were rejected or are still open were ported in batches (PRs #12, #24, #31). Batch 1 was tested, batches 2, 4 and 5 are marked "untested" in their pull requests. Each commit names the original upstream PR. Later "port check" commits (PRs #331, #335) restore upstream changes that a merge had lost.

## Editor

The editor has a Unity-like UI mode (the default) next to the original Godot UI, so people coming from Unity find their way around. It is a familiar arrangement and workflow, not a copy of Unity: most components are built from scratch for Godot's nodes, and no Unity assets are used. [UI-REWORK.md](UI-REWORK.md), [UNITY_GAPS.md](UNITY_GAPS.md)

![Project window, two-column layout](images/changes/project-window-two-column.png)

- **Layout** (**default**). Panels are named Hierarchy, Project and Console, the run bar is centred, and Step was added. Layout presets "2 by 3", "Tall" and "Wide" are in the Layout menu.
- **Keyboard shortcuts** (**default**). A Unity shortcut preset is applied at start; Godot's own shortcuts stay available through the editor setting `interface/keyboard_shortcuts/preset`. Some Unity commands have no Godot equivalent yet, the list is in [UI-REWORK.md](UI-REWORK.md).
- **Hierarchy.** Create menu, instanced scenes in blue, a prefab breadcrumb with a back arrow, and **H / Shift+H** to hide or isolate nodes in the viewports. Hiding is editor-only: the node's `visible` property and the scene file are not changed.
- **Inspector.** Header with name and tag, component blocks (Active, Move, Remove), Transform block on top with Godot's base classes folded (switchable), a lock button and extra Inspector windows.
- **Prefabs.** Variants, Revert and Apply, an Overrides dialog with Apply and Revert per entry, an Overrides button on selected instances, overrides on child nodes, and removed nodes of an instance are saved.
- **Project window.** One-column or two-column layout (menu), two-column with breadcrumb, size slider and thumbnails. Create menu with in-place naming, `t:` type filter, asset labels with an `l:` filter, an Assets root and saved searches under Favorites.
- **Lighting window and lightmap baking** (module `unity_api`, **tool**). Window > Lighting gathers the `LightmapGI` bake settings (quality, bounces, indirect intensity, resolution, denoiser, probes) with presets and a time and memory estimate that learns from your bakes; `LightmapGI.get_last_bake_stats()` gives the time of each bake phase; GPU passes are queued in batches (`rendering/lightmapping/bake_performance/max_submit_time_ms`, same result). The OIDN denoiser installs from the package manager, which now also reads `.tar.gz`. The baked viewport shows a progressive preview while a bake runs and marks lightmaps that are out of date, closing the scene or quitting the editor during a bake no longer crashes, and the window warns about meshes that only touch, which leave thin light lines at seams (PRs #557, #584, #632). [LIGHTMAP_BAKING.md](LIGHTMAP_BAKING.md), [LIGHTING_WINDOW.md](LIGHTING_WINDOW.md)
- **Project Checker** (module `project_checker`, **tool**). Project > Tools > Project Checker looks through the project for things that cost size or speed or are broken, with the console checks of PR #497 and a hint when objects lie so far from the origin that a project without FloatingOrigin would jitter (PR #536); `godot --headless --editor --check-project` runs it from a build script. [PROJECT_CHECKER.md](PROJECT_CHECKER.md)
- **Donate button.** The editor's Donate button opens a small menu: support the Godot Engine project or Noa, who makes GodotN.
- **Main script and `--still`** (**option**). A project can start from a script instead of a scene (`application/run/main_script`), and `--still <file.png>` renders a few frames, writes the last one as a PNG and exits (a script error gives a non-zero exit code). Meant for tests and for agents that check a picture. [AGENTS.md](AGENTS.md)
- **Console.** Identical messages are collapsed even when not adjacent, and **Error Pause** is in Project > Tools > Console.
- **Tags, layers, components.** `NodeTags` (one tag per node), a layer collision matrix, and `GetComponent` / `AddComponent`-style helpers for nodes (module `unity_api`, which also adds a `Mathf` class). [UNITY_GAPS.md](UNITY_GAPS.md)
- **Timeline** (module). `TimelineAsset` and a `Timeline` node with an editor panel, audio and signal tracks. The Animator parameter panel and script API use the same names as Unity so that imported projects keep working.
- **Visual graph view of scripts** (module `graph_script`, **tool**). Right-click a `.gd` file and choose **Open as Visual Graph**. The `.gd` file stays the only source; the graph is a second view of the same file, with flow wires, collapsed values and a minimap. [VISUAL_SCRIPT.md](VISUAL_SCRIPT.md)

![Script shown as a graph](images/changes/visual-script-graph.png)

- **Shader graph editor** (**tool**). `VisualShader` gets a floating Blackboard, Graph Inspector and Main Preview, a search popup and error marks, organised like other shader graph tools. [GRAPH_EDITOR.md](GRAPH_EDITOR.md)

![Graph editor panels](images/changes/graph-editor-panels.png)

- **Background work** (**default**, **tool**). A Background Tasks window shows work on worker threads; the import after a file change runs in the background without the blocking dialog (setting `editor/import/background_import`, on by default), and Play and Export wait for it. Scene import processes meshes and several glTF scenes in parallel (see [Performance](#performance)). [BACKGROUND_TASKS.md](BACKGROUND_TASKS.md), [MULTICORE_EDITOR.md](MULTICORE_EDITOR.md)
- **Stall log** (**option**, **tool**). `interface/editor/performance/log_blocking_operations_ms` prints every operation that blocks the main thread longer than the given time. [STALL_LOG.md](STALL_LOG.md)
- **Opening older projects.** "Back Up Project First" is pre-selected, and "Check Compatibility" reports classes and API that this build does not know. The file formats are unchanged, so a project that opens in upstream 4.9 opens here. [COMPATIBILITY.md](COMPATIBILITY.md)
- **Share Project** writes a clean ZIP and warns about older editor versions. **GDExtensions** can be disabled per project (`gdextension/disabled_extensions`), and an export leaves disabled libraries out.
- **Quality levels and project templates** (**default** for new projects from a template). See [Rendering](#rendering).
- **Rust** (**package**). Not built into the engine: the editor-only `rust_support` module adds Project > Tools > Set Up Rust Project (a [godot-rust](https://github.com/godot-rust/gdext) GDExtension template) and a background Rust Build button. [RUST.md](RUST.md)

## Rendering

The rule for everything below that changes how a picture looks: it is an **option** or **new projects**, so an existing project looks the same after switching to GodotN. Fixes of plain bugs are listed separately at the end.

### Quality, lighting and materials

- **Quality levels** (module `render_quality`, **option**). `RenderQuality` offers Low, Medium, High, Ultra and Custom (setting `rendering/quality/level`, also changeable at run time by script so players can pick). Custom, the default, changes nothing. Templates for new projects start with a level. `RenderQuality.get_recommended_level()` suggests a level from the graphics card, memory, renderer and platform, and the option `rendering/quality/auto_level` (off) applies it at start; `rendering/quality/auto_level_step_down` (off) also lowers it when the GPU keeps the frames below `rendering/quality/target_fps`, and dynamic resolution and the BBLight budget judge from the frame time when the driver gives no GPU time. The Low level caps the sun's shadow distance at 100 m (`RenderQuality.shadow_distance_cap`; 0.5 to 0.9 ms of a 12 ms frame on a weak iGPU). [GRAFIK.md](GRAFIK.md), [DEVICE_TIERS.md](DEVICE_TIERS.md)
- **Downloadable project templates.** Templates live in the repository under `templates/` and are downloaded only when chosen in the New Project dialog, so the editor stays small. [GRAFIK.md](GRAFIK.md)
- **Ray tracing and path tracing** (**option**). Ported from [NVIDIA's path tracer](https://github.com/NVIDIA-RTX/godot) (MIT) on top of 4.9-dev. The master switch `rendering/raytracing/enabled` is off by default; modes are Off, Ray tracing (preview) and Path tracing, and `allow_player_switch` lets a game offer the choice to players. A built-in denoiser works on any GPU that has Vulkan ray-tracing pipelines; NVIDIA's DLSS Ray Reconstruction is NVIDIA-only. Light selection with ReSTIR DI and a radiance cache (stage 1) are in. Other render passes (probe baking, the light baker) can request the scene acceleration structure while path tracing is off; nothing is built unless a pass asks, and frame times are unchanged otherwise (raster 2.80 vs 2.76 ms, path tracing 6.78 vs 6.72 ms on an RTX 5090, PR #559). Custom shaders that use `dFdx`, `dFdy` or `fwidth` of `VERTEX`, `UV` or `UV2` get real values in path tracing (rebuilt from the ray's pixel footprint), and transmittance depends on the thickness of the object like the rasterizer's subsurface term. Shader resources are freed at exit (no leak) and a failed shader compile falls back to a visible colour (PR #538). Path tracing also has a strand hair lobe for `StrandHairMaterial` (with contrast inputs), subsurface scattering as an energy-neutral wrap, baked AO like the rasterizer, and derivative helpers for swizzled built-ins (PRs #624 to #629, #633, #637). Material coverage in path tracing now includes clear coat (also reflecting the sky at 0 bounces and on flat colour), detail layers, heightmap, rim, anisotropic specular for direct light, alpha hash with a per-material scissor threshold, real glass for `BaseMaterial3D` refraction (Fresnel reflection or refraction, no absorption by thickness yet), and default `source_color` uniforms in linear colour like the rasterizer; a map table and check script compare path tracing against the raster picture row by row (PRs #548, #550, #552, #553, #564, #569, #575, #576, #620, #631). The page itself still says "work in progress". [RAYTRACING.md](RAYTRACING.md)

![Raster, ray tracing and path tracing](images/changes/path-tracing-modes.jpg)

- **GTAO** (**option**). `Environment.ssao_method` can be set to Ground-Truth AO in Forward+; ASSAO stays the default. An ambient-occlusion override can also be placed in a post-processing volume. [GTAO.md](GTAO.md)
- **Automatic sun shadow splits** (**new projects**). `DirectionalLight3D.directional_shadow_split_mode` (Project Default, Manual, Automatic) and the project setting `rendering/lights_and_shadows/directional_shadow/automatic_splits`: the cascade distances are computed from the camera's near plane, the shadow distance and the number of splits, never change while the camera moves, and always blend. Existing projects keep their manual distances. [SHADOW_CHECKS.md](SHADOW_CHECKS.md).
- **Photo look** (**new projects**). New projects have SDFGI far shadows, BBLight, contact shadows and the GI ladder from High turned on (far shadows and BBLight draw only where an `Environment` uses SDFGI), and the New Project dialog has a "Photo look" box for Forward+ (ticked by default only on a computer that can carry it) that adds the automatic quality level and a default environment with SDFGI, GTAO, screen space reflections and AgX. Existing projects are never changed. Not measured on the RTX 5090 or integrated GPUs yet; the comparison scene `tools/godot-noa/photo_room/` (Cycles reference, CC0 textures) is for that. [PHOTO_LOOK.md](PHOTO_LOOK.md).
- **BBLight** (**option**, off by default). Real-time indirect light built on SDFGI instead of a new system: probe visibility against light leaks, a quality ladder with a time budget, moving objects that occlude and bounce light through SDF proxies (`SDFShadowProxy3D`, capsules for figures), distance fields for meshes that are not boxes, and ray traced probes with direct shading (stages 1 to 3c, PRs #151, #154, #319, #325, #329, #334, #354, #359, #371, #378, #385, #394, #551, #636). A project without the new settings renders identically. [BBLIGHT.md](BBLIGHT.md), [SDF_PROXIES.md](SDF_PROXIES.md)
- **SDF far shadows**. Sun shadows continue beyond the directional shadow distance from the SDFGI distance field, and moving objects cast them through SDF proxies (PRs #61, #270). [SDF_PROXIES.md](SDF_PROXIES.md)
- **Large shadow casters in sun cascades** (**bug fix**). A big caster, for example a roof, no longer leaves the ground lit in the far cascades (PR #621, tested at 200 and 400 m in Forward+ and Mobile).
- **Compatibility HDR look** (**new projects**, **option**). `rendering/gl_compatibility/hdr_look` keeps the sky light above 1.0 (floating point radiance), offers seven glow levels and a glow threshold on linear brightness, so the web and low-end path looks closer to Forward+. The project manager turns it on for new Compatibility projects; existing projects keep the old look. [COMPAT_HDR_LOOK.md](COMPAT_HDR_LOOK.md)
- **Compatibility spot light shadow bias** (**bug fix**). Shadow-casting spot lights no longer cause dark rings on smooth shiny objects in the Compatibility renderer; `shadow_bias` now acts like in Forward+ and Mobile. [COMPAT_SPOT_SHADOW.md](COMPAT_SPOT_SHADOW.md)
- **Material and shadow corrections** (**new projects**). Each of these is a project setting that is off for existing projects: whiteout blending of detail normal maps (`rendering/textures/detail_normal/whiteout_blend`) and of triplanar normals (`rendering/textures/triplanar/whiteout_normal_blend`), texture derivatives of height mapped materials taken before the parallax offset (`rendering/textures/height_map/explicit_derivatives`, see [PARALLAX.md](PARALLAX.md)), height-correlated specular occlusion in the DFG table (`rendering/reflections/specular_dfg/height_correlated`), specular occlusion relative to the environment (`rendering/reflections/specular_occlusion/relative_to_environment`), a wider blend of soft sun shadow splits (`rendering/lights_and_shadows/directional_shadow/narrow_split_blend`), multi-bounce AO now also in Mobile and Compatibility (`rendering/lights_and_shadows/multi_bounce_occlusion/enabled`), and energy-conserving Burley diffuse (`rendering/shading/burley_diffuse/energy_conserving`). The ranked list with the reasons is in [MATERIAL_CHECKS.md](MATERIAL_CHECKS.md); each setting has its own page, for example [DETAIL_NORMALS.md](DETAIL_NORMALS.md) and [BURLEY_DIFFUSE.md](BURLEY_DIFFUSE.md).
- **Height map self-shadow** (**option**, per material, off by default). `BaseMaterial3D.heightmap_self_shadow` marches a short ray from every pixel towards the sun through the height map, so grooves shade themselves; it uses two new spatial shader built-ins, `SUN_DIRECTION` and `SUN_SHADOW`, that custom shaders can use as well. Materials and shaders that do not use it get no extra code. A global switch (`rendering/textures/height_map/self_shadow_allowed`, and the Low quality level) turns it off for all materials at the cost of "off", and cheap early outs and a distance fade keep the march short. See [PARALLAX.md](PARALLAX.md).
- **Auto exposure measures the whole picture** (**new projects**). `rendering/camera/auto_exposure/measure_whole_picture`: the Forward+ reduction used to drop the remainder at every step of 8 and measured only about 80 % of the width and 71 % of the height at 1280×720, which made pictures at a resolution scale below 1 darker or brighter than at full size. With the setting the whole picture is measured. Existing projects keep the old measurement. [AUTO_EXPOSURE.md](AUTO_EXPOSURE.md)
- **Mobile and Compatibility renderers.** Multiple-scattering specular compensation, a cheap subsurface wrap light (`rendering/environment/subsurface_scattering/wrap_light`, **option**), and a switch for adding the first shadowed light in linear space (**option**). [COMPAT_LIGHT_SUM.md](COMPAT_LIGHT_SUM.md)
- **AtmosphereSkyMaterial** (module `atmosphere`). A physically based sky with multiple scattering (Rayleigh, Mie, ozone), after the published model of Hillaire (2020), with optional light colouring and aerial perspective. [ATMOSPHERE.md](ATMOSPHERE.md)

![Sky through the day](images/changes/atmosphere-times-of-day.jpg)

- **SurfaceLayerMaterial** (module `surface_layers`). Moss, dirt, dust or snow laid over any material by surface direction, noise and height, triplanar, no UVs needed. [MATERIAL_LAYERS.md](MATERIAL_LAYERS.md)

![Surface layers in three renderers](images/changes/surface-layers.png)

- **SurfaceWeather** (module `weather`). One node makes all meshes below it wet or snowy, with puddles and ripples; `transition_to()` fades between states. [WEATHER.md](WEATHER.md)

![Dry, wet and snow](images/changes/surface-weather.jpg)

- **Material types** (module `material_types`). `SheenMaterial` (cloth), `IridescentMaterial`, `SkinMaterial`, `HairMaterial` and an eye material. Nothing changes until one is assigned. [MATERIAL_TYPES.md](MATERIAL_TYPES.md)
- **StrandHairMaterial** (module `material_types`). Hair as thin ribbons with per-strand lighting, a minimum width in pixels (with a coverage fix for sRGB blending in Compatibility), per-strand variation and baked occlusion (both off by default). `HairMaterial` is unchanged. [STRAND_HAIR.md](STRAND_HAIR.md) (PRs #624, #635, #639)
- **EyeMaterial lids** (module `material_types`, all off by default). Lid shading, corner tint, a wet edge and Snell refraction on the cornea; existing eye materials render pixel-identical. [EYE_LIDS.md](EYE_LIDS.md) (PR #634)
- **SkinMaterial v2 layers** (module `material_types`, all off by default). Region pores, an oil lobe and veins on top of `SkinMaterial`; existing skin materials render exactly as before. [SKIN_MATERIAL_V2.md](SKIN_MATERIAL_V2.md) (PR #630)

![Sheen, iridescent, skin, hair and eye](images/changes/material-types.png)

- **Translucent materials.** `TranslucentMaterial` presets with transmittance in centimetres, and a leaf preset that uses a back light instead of shadow-map thickness.
- **Post-processing** (module `post_process`). Volumes and profiles with vignette, chromatic fringe, film grain, local exposure and the ambient-occlusion override, custom effects written as shaders with an editor preview, Forward+ and Mobile. Nothing is drawn unless a volume reaches the camera. [POSTPROCESSING.md](POSTPROCESSING.md)

![Post-processing volumes](images/changes/post-process-volumes.jpg)

### Geometry and visibility

- **BBMesh** (module, **default** on). A cluster level-of-detail system for large static meshes, built on meshoptimizer (MIT). It can be turned off with `rendering/bb_mesh/enabled`; automatic use on big meshes (`auto_apply`) stays off. Limits: selection runs on the CPU, static triangle meshes only. A GPU version is only a design note so far. [BBMESH.md](BBMESH.md), [BBMESH_GPU.md](BBMESH_GPU.md)
- **Rooms and portals** (module `room_culling`, **option**: only active with a `RoomCulling3D` node). `Room3D` boxes and `Portal3D` doors; hidden rooms are skipped when culling, which cooperates with occlusion culling. [ROOM_CULLING.md](ROOM_CULLING.md)
- **Dynamic resolution** (module, **option**, off by default). `DynamicResolution` follows the GPU time with a minimum and maximum scale; project setting `rendering/scaling_3d/dynamic_resolution/enabled`.
- **Upscaler plug-in interface** (**default**, no vendor code). A small interface so DLSS, FSR 4 or XeSS can be added as packages. No NVIDIA or AMD code or binary is in the repository. [UPSCALER_PACKAGES.md](UPSCALER_PACKAGES.md)
- **Indirect draws with a GPU-side count** in `RenderingDevice` (PR #316), the base for GPU-driven rendering.

### Bug fixes found while checking

Not switchable, they only remove wrong results: NaN in box-projected reflections along an axis (#406), a wrong filter step of the reflection probe at roughness 1.0 (#400), a division by zero in bent-normal specular occlusion (#184), the subsurface-scattering blur that bled over depth edges (#311), and invalid ray-tracing hit groups (#180, VUID 07999).

![Subsurface scattering, before and after the fix](images/changes/sss-leak-before-after.png)

## 2D

- **Sorting Layers** (**default**, no effect until used). Named layers and `order_in_layer` on every `CanvasItem` (project setting `rendering/2d/sorting/layers`), as in Unity. Scenes without them draw as before. [SORTING_LAYERS.md](SORTING_LAYERS.md)
- **Large objects and sun shadows** (**bug fix**). A very large shadow caster, for example a 200 m roof, no longer leaves the ground below it lit in the near cascades of a directional light. Pancaking (the default `directional_shadow_pancake_size` of 20 m) used to clamp the depth per vertex, which distorts triangles with far-away vertices. In Forward+ and Mobile the clamp is now done per fragment by the hardware depth clamp where the GPU supports it, and the old vertex clamp stays as the fallback. Checked with `tests/large_shadow_caster` on a software Vulkan driver only; real GPUs and the exact shadow bias are not checked yet, upstream Godot has the same bug (not built here to confirm).
- **CanvasGroup colours in Compatibility** (**bug fix**). A colour error of 2D CanvasGroups in the Compatibility renderer, caused by the back buffer handling, is corrected; a 3D scene renders pixel-identical (PR #540). Nested CanvasGroups no longer show a grey opaque fill around the group in Forward+, Mobile and Compatibility; scenes without nesting render pixel-identical to before (PR #566).
- **Nested CanvasGroups** (**bug fix**, all three renderers). A `CanvasGroup` inside another `CanvasGroup` (or inside an item that clips its children) used to draw its shape as an opaque rectangle into the outer group, which showed as a flat patch around the content, and its own effect (clip, material, alpha) was lost. Every group now has a back buffer of its own, one per nesting level, created when a scene nests and reused between frames; the inner group is drawn into the buffer of the group around it. Up to 4 levels are supported (`RSE::CANVAS_GROUP_MAX_DEPTH`); a deeper group is drawn as part of the group around it, with a warning once and an editor warning on the node. Pictures without nesting are unchanged, and the cost is only paid by scenes that nest. A figure of the Puppeteer package inside a `CanvasGroup` (to fade it out as a whole) keeps its occlusion and masks. `tools/godot-noa/tests/nested_canvas_groups` and `misc/noa/packages/puppeteer/tests/run_occlusion.gd` check it.
- **Light maps in the Inspector** (module `look_2d`, **tool**). `Sprite2D` shows a Light Maps block with Normal Map and Specular Map slots and a one-click setup. [LOOK_2D.md](LOOK_2D.md)

![Light maps block in the Inspector](images/changes/light-maps-inspector.png)

- **SpriteSheet and SpriteSlice** (module `sprite_sheet`). Named regions on a texture with pivot, 9-slice border and outline. [SPRITE_SHEET.md](SPRITE_SHEET.md)
- **Rule tiles** (module `rule_tiles`). The counterpart of Unity's Rule Tile for `TileMapLayer`: `TileRule` (3x3 neighbour conditions: any, this, not this; rotated or mirrored; single or random output), `TileRuleSet` and a `TileRuleResolver` node that re-resolves changed cells and their neighbours while painting. The inspector shows the neighbours as a 3x3 button grid. `TileMapLayer` gets a `cells_updated` signal that is only emitted when something is connected, so other projects behave as before. [RULE_TILES.md](RULE_TILES.md)
- **NavigationMover2D.** See [Navigation](#navigation).
- **Tile map scale check.** Measured numbers for `TileMapLayer` with Unity-sized scenes, no engine change. [TILEMAP_SCALE.md](TILEMAP_SCALE.md)

## Particles and effects

- **ParticleSystem3D** (module `particle_system`). A Unity-style timeline on `GPUParticles3D`: duration, looping, loop count, bursts, rate curve. [PARTIKEL.md](PARTIKEL.md), [UNITY_PARTICLES.md](UNITY_PARTICLES.md)
- **Emission shapes.** Cone, hemisphere, circle, edge and rectangle, with direction from the shape (`ParticleProcessMaterial`).
- **Particles in the shader editor.** Force nodes, templates and a "VFX block" set (Gravity, Drag, Turbulence, age, colour over life) as `VisualShader` nodes with an editor preview. [VFX_GRAPH_BLOECKE.md](VFX_GRAPH_BLOECKE.md)

![Particle timeline cases](images/changes/particle-system-timeline.png)

## Audio

- **Audio mixer** (module `audio_mixer`). Snapshots with timed blending, named parameters so scripts need no bus numbers, and `AudioEffectDuck` (lower a bus while another is loud). Nothing happens until a script calls it. [AUDIO_MIXER.md](AUDIO_MIXER.md)
- **AudioShapePlayer3D / 2D** (module `spatial_audio`). One voice for a stream, road or forest: it plays from the point of its shape that is nearest to the listener. [SPATIAL_AUDIO.md](SPATIAL_AUDIO.md)
- **AudioOcclusion3D / 2D.** Walls between source and listener damp the sound, with a per-frame query budget (`audio/occlusion/max_queries_per_frame`, default 64).
- **Many sources, cheaper.** Virtual loops and a voice limit (new projects get virtual loops), measurements in [AUDIO_MESSUNG.md](AUDIO_MESSUNG.md).
- **Speaker and headphone modes.** `audio/driver/speaker_mode` (default Automatic) for stereo, 3.1, 5.1 and 7.1, centre and LFE level per source, and a binaural headphone mode (`audio/general/3d_binaural_headphones`, **option**).
- **Streaming audio from disk** (MP3 and Ogg Vorbis, import option **Load Mode**, **option**, default In Memory). Long music or ambience is decoded ahead on a worker thread and read from the file instead of living in RAM; the audio thread never waits for disk. [AUDIO_STREAMING.md](AUDIO_STREAMING.md)

## Physics and navigation

- **Jolt limits raised.** Default `max_bodies` 10240 → 65536, `max_body_pairs` 65536 → 262144, `max_contact_constraints` 20480 → 102400 (PR #441). The effect on memory use was not measured.
- **Godot Physics 2D.** `Cast Shape` stops fast bodies with CCD (PR #438).
- **Stable 2D joints** (**option**). `physics/2d/solver/substeps` (default 1) steps the 2D simulation N times per tick, and `physics/2d/solver/joint_split_impulse` (default off) lets `PinJoint2D` correct its position error without adding energy to the velocity. The single switch `physics/2d/solver/stable_joints` (default off) turns on the split impulse and at least two substeps, but only in ticks where an active body has a joint. Measured in the cloud (4 cores, physics benchmark of PR #437), a swinging 30-link chain had a largest joint gap of 57 px by default and 0.96 px with two substeps and the split impulse; scenes without joints cost the same (7.5 vs 7.1 ms with a pile of bodies). `GrooveJoint2D` is not changed. (PR #479)
- **Unity-style physics queries** (module `unity_api`). `PhysicsQueries` (3D) and `PhysicsQueries2D` wrap `PhysicsDirectSpaceState3D/2D` with the calls Unity users know: `raycast`, `linecast`, sphere/box/capsule casts, overlaps, `check_*` and `closest_point`. They work with Jolt and Godot Physics; layer masks are plain bit masks, and hits are dictionaries. Nothing existing changes. `ComputePenetration` is not included. [UNITY_PHYSICS_QUERIES.md](UNITY_PHYSICS_QUERIES.md)
- **Physics debugger** (module `physics_debugger`, **option**, **tool**: built for the editor and debug templates only, so release exports do not contain it). `PhysicsDebugger` colours collision shapes by body state, draws a velocity line for awake rigid bodies, and shows object counts, pairs, islands and step time. It warns about fast bodies without continuous collision detection, about reaching the Jolt body limit and about bodies far from the origin. It is off until `debug/physics/debugger/enabled` is set or the node is added, and it never changes the simulation. [PHYSICS_DEBUGGER.md](PHYSICS_DEBUGGER.md)

![Physics debugger overlay](images/physics_debugger.png)

- **Unity physics import** (module `unity_import`). Rigidbodies, colliders, joints and physics materials of Unity scenes are converted to Godot nodes; the 2D half is called by the 2D import. [UNITY_PHYSICS_IMPORT.md](UNITY_PHYSICS_IMPORT.md)

- **Integer division by zero.** `int / 0`, `% 0` and the `Vector*i` forms crashed release templates with SIGFPE because the guard existed only in debug builds. They now report an error and give 0 in release builds too (PR #211).

### Navigation

- **NavigationMover3D / NavigationMover2D** (module `navigation_mover`). A node that walks its parent to a target along the navigation path, like Unity's NavMesh Agent. `NavigationAgent3D` alone only computes a path.
- **Agent types and areas.** `NavigationSurface3D` with `agent_type`, area costs, per-agent costs and run-time carving. [NAVIGATION.md](NAVIGATION.md)

## Gameplay systems (modules)

All of these do nothing until a project uses their classes.

- **Input** (module `input_system`). `InputManager` (named axes and buttons like Unity's Input Manager), action assets (`.inputactions` with an editor, maps, bindings, composites, interactions), `InputPlayer` / `InputPlayerManager` for local players and control schemes, rebinding, and button glyphs. Godot's own `Input` and `InputMap` stay as they are. [INPUT.md](INPUT.md)
- **Save games** (module `savegame`). Slots with thumbnails, safe writes with backups and a recovery path, versions with upgrade steps, background saving, and a `PlayerPrefs` look-alike for ported Unity projects. Loading never runs code from the file. [SAVEGAME.md](SAVEGAME.md)
- **Netcode** (module `netcode`). Shared clock, interpolation, compact state replication, prediction with correction, lag compensation for shots, and optional rollback for fighting games; exact world positions for large worlds; a connection simulator and the example project "Netcode Arena". Built on Godot's multiplayer API, not replacing it. [NETCODE.md](NETCODE.md)
- **Turn based multiplayer** (module `turn_match`). For card and board games: the server checks every move with the game's own rules script, hidden information (hands, deck order) never reaches the wrong player, moves are numbered and safe to resend, a player can leave and come back with the events they missed, turn timers with a time bank, matches that can be saved and restored (also after days), spectators, replay and a fairness check of the shuffle. Optional; costs nothing in games that do not use it. [TURNMATCH.md](TURNMATCH.md)
- **Large worlds** (module `large_world`). `FloatingOrigin` keeps the player near zero, `WorldPosition` stays exact, plus `WorldAnchor3D`, `ProjectileTracer3D`, nested `WorldSpace3D`, and cell streaming around the player. The page says from which distance jitter starts (about 2 km in the 32-bit build). [LARGE_WORLDS.md](LARGE_WORLDS.md)

![Camera jitter with and without FloatingOrigin](images/large-worlds-jitter.png)

- **Content Packs** (module `content_packs`). Loading parts of a game by address, packs downloaded when needed, live updates and background download on Android. This is the counterpart to Unity's Addressables, including an importer of a Unity Addressables setup. A project without `content_groups.tres` exports exactly as before. [CONTENT_PACKS.md](CONTENT_PACKS.md)
- **Dedicated servers** (module `server_runtime`). `ServerRuntime` for a clean stop, console commands and a log file (text or JSON lines). See also [Export](#export). [SERVER_RUNTIME.md](SERVER_RUNTIME.md)
- **Parallel and PackedMath** (modules). `Parallel.collect` spreads a calculation over all cores; `PackedMath` runs one calculation over a whole `Packed*Array`, including MultiMesh buffers from position arrays. [PARALLEL.md](PARALLEL.md), [PACKED_MATH.md](PACKED_MATH.md)
- **`@native`** (GDScript annotation). A pure calculation on typed values is compiled to machine code **at export** (the project files stay unchanged) and runs with the same result as the script. The compiler (zig) is a downloadable tool package. [NATIVE_FUNCTIONS.md](NATIVE_FUNCTIONS.md)

## Platform services and console preparation

GodotN contains no console SDK, header, document or code derived from them, and builds no console port. It only adds a neutral layer that a developer with a console manufacturer's licence can fill in. The public facts, with sources and date, and the differences to upstream that could affect a port are in [CONSOLES.md](CONSOLES.md).

- **PlatformServices** (module `platform_services`, **module**). One interface for what a platform adds around the game: users and sign-in, controller-to-user binding with controller-lost handling, suspend and resume, save limits (they feed `savegame/max_size_mb`), achievements, presence, on-screen keyboard, language, content restrictions and permissions. Without a provider it behaves like a PC with one local, signed-in user. A provider (script or GDExtension) implements only what its platform has; the rest is reported once as "not implemented". Slim exports leave it out when unused. (PR #485)
- **Console simulator** (module `console_simulator`, **option**, **tool**: editor builds only, no export template contains it). Runs a game on a PC as if on a console: controller-only input, memory and video-memory limits, suspend and resume, several users with controller binding, controller unplug, a safe-area overlay, fixed resolutions and frame rates, denied permissions and content restrictions. Start it with `--console-profile=NAME_OR_FILE`, the project setting `console_simulator/profile` or `ConsoleSimulator.start()`. The built-in profiles `home_like`, `handheld_like` and `low_spec` use example numbers, not the specification of any device. It needs one small core hook, `Input::set_event_filter_function()` (null by default). (PR #493)

## Start-up

- **Animated boot splash** (project settings `application/boot_splash/*`, **option**, all off by default). A project that sets none of them looks and behaves exactly as before. `image` now also takes an SVG, rasterised at the real window size. With an `animation` (Fade In, Pulse, Reveal or Shimmer), a `progress_bar`, `fade_out_time` or a `custom_animation_script`, the splash stays up and keeps moving while the autoloads and the main scene load on a worker thread, then goes straight into the game. The editor and the project manager show their splash with a light shimmer (`--no-splash-animation` turns it off). The SVG module now initialises at core level because the splash is drawn before the scene level exists. An SVG splash gets a baked PNG fallback in exports. Tested in the cloud (software Vulkan); not tested on real GPUs, D3D12, Metal, Compatibility/OpenGL, Windows, macOS, Wayland, Android or iOS. [BOOT_SPLASH.md](BOOT_SPLASH.md) (PR #492)

![Boot splash phases (shown with the pre-rename logo)](images/changes/boot-splash-phases.png)

## Performance

Every number says where it was measured. Cloud means a 4-core container, "author's PC" means the author's Linux PC with Vulkan.

| Change | Result | Source |
|---|---|---|
| Per-mesh import work on the worker pool | 16 meshes of 4k triangles with lightmap UVs: 44 s → 24 s (cloud). Same mesh data. | [MULTICORE_EDITOR.md](MULTICORE_EDITOR.md) |
| glTF/GLB scenes imported in worker threads | 12 files of 20k triangles: 11.0 s → 4.3 s (cloud). Same data. | [MULTICORE_EDITOR.md](MULTICORE_EDITOR.md) |
| Object lookup by ID without a global lock | `ObjectDB::get_instance`, used by every `Callable` call: 4 threads 627 ns → 45 ns per lookup (cloud, debug build; 254 → 4 ns optimized). Same results; adding and freeing objects unchanged. | [MULTICORE.md](MULTICORE.md) |
| `@native` instead of a script loop | 1,000,000 floats, 20 arithmetic steps per element: 448 ms → 15.1 ms on one thread, 5.1 ms with `Parallel.collect` (exported release build, cloud). Little work per element gains much less. | [NATIVE_FUNCTIONS.md](NATIVE_FUNCTIONS.md) |
| Slim 2D export template | 56.1 MB → 37.3 MB, game starts (author's PC, Linux). | [SLIM_EXPORT.md](SLIM_EXPORT.md) |
| Radix sort for the render lists (Forward+, Mobile, Compatibility) | Same picture in Forward+ and Compatibility; one pixel differs in Mobile in a 3000-mesh scene, caused by a tie of equal sort keys. Render thread CPU time −13 % (Forward+), −9 % (Compatibility), 0 % (Mobile) in the author's test scene (author's PC, PC build 47) | PR #554 |
| Worker pool groups with the automatic task count use at most the physical cores and wake more workers gradually (`threading/worker_pool/max_group_tasks`, `group_wake_min_work_us`) | Cloud (4 cores): groups of 8 / 64 cheap elements 33 / 46 µs instead of 42 / 54 µs. 32 core numbers: [MULTICORE.md](MULTICORE.md) (to be measured) | this PR |
| Embree AVX and AVX2 kernels next to the SSE2 ones on x86_64 desktop (`embree_avx2=no` turns them off), picked at run time | Rays 18-27% faster on one thread, binary +3.7 MB (cloud). Only occlusion culling uses rays; results differ in the last bits between ISA levels (`--cpu-level baseline` gives SSE2 everywhere). Hits agree with SSE2 apart from edge rays (fused multiply-add). | [EMBREE_AVX2.md](EMBREE_AVX2.md) |

Also merged without a number on this page: imports scenes in the background and stepped per frame, scene groups updated in the background, thumbnails made only when the editor is idle, limit for scenes imported at once by memory, work for many changed scripts spread over frames and cores (see [MULTICORE_EDITOR.md](MULTICORE_EDITOR.md)).

Measuring tools: `tests/frame_cost` and `tools/godot-noa/bench/frame_cost/run.py` measure the cost of a frame (CPU and GPU split per pass) and back the frame reuse plan in [FRAME_REUSE.md](FRAME_REUSE.md). They are development tools, not part of exported games (PR #555).

## Export

Everything here changes only the exported copy, never the project files.

- **Slim templates** (**option**). The export preset option "Slim Template" builds a template with only the engine parts the project uses. `tools/godot-noa/build_slim_template.py` does the same from the command line. Fork modules that opt in (`can_disable_if_unused`) drop out when no class of theirs is used; projects with C# keep all of them. [SLIM_EXPORT.md](SLIM_EXPORT.md)
- **Strip Unused Scripts / Files** (**option**; "Leave Out" is the default for new presets). Leaves out `.gd` files and scenes, resources and assets that nothing can reach, with a "Report Only" mode. The analysis reads source text only, so paths built from parts are not followed (warning or "Keep"). [STRIP_UNUSED.md](STRIP_UNUSED.md)
- **Compress Files** (**option**, off). Lossless Zstandard compression inside the `.pck`, only for files that shrink by at least 10 %. Measured savings (author's PC, Zstd 3 / 19): 2 % / ~3 % for a small 3D demo, 37 % for a platformer, 26 % / 36 % for a texture-heavy demo, 75 % / 76 % for a pack of lightmaps. [PCK_COMPRESSION.md](PCK_COMPRESSION.md)
- **Lower texture resolution** (**option**). Per export preset (Original, Half, Quarter, Eighth) and per texture in the Import dock. The texture still reports its original size, so 2D drawing is unchanged. [TEXTURE_SCALE.md](TEXTURE_SCALE.md)
- **Export size report** (**default**). The export log names the ten biggest files and the size per file type. [EXPORT_BIGGEST_FILES.md](EXPORT_BIGGEST_FILES.md)
- **Build Size Inspector** (**default**, only reads). A window (and `--inspect-build`, and the MCP tool `inspect_build`) that opens a finished `.pck`, `.zip`, `.apk` or program and lists every file with its size in the build, before and after compression, source file, what uses it, files stored twice, and advice naming the export option or import setting that would help. [BUILD_INSPECTOR.md](BUILD_INSPECTOR.md)
- **Precompiled scripts** (**option**, off). GDScript is stored as compiled functions in the export. [precompiled-scripts.md](precompiled-scripts.md)
- **Dedicated server export** (**option**). Besides the upstream placeholders, sounds become silent clips of the same length, `server_only` folders stay out of the game, and `server.cfg`, start scripts, a systemd unit and a `Dockerfile` are written next to the program. [SERVER_EXPORT.md](SERVER_EXPORT.md)
- **Crash reports** (**default**, can be switched off). When the editor or an exported game crashes on Linux or Windows, a plain text file is written on that computer with the engine version, system and GPU, a backtrace as `module+offset` (so it helps in release builds without symbols), the modules with their build ids, GPU events such as a device loss, the script stack and the last log lines. The home folder and user name are replaced, nothing is sent anywhere. The editor says so at the next start. `tools/godot-noa/resolve_crash_report.py` adds function names later from the symbol file. Upstream only prints a backtrace to the terminal, and only in builds with debugging. [CRASH_REPORTS.md](CRASH_REPORTS.md)
- **Web.** The web template link was fixed for builds without a rendering device (PR #459).
- **C# export templates** (**tool**). `linux_builds.yml` already built the mono template; the Windows, Android (release) and macOS workflows now build one too (not run yet). The C# packages of the editor are also unpacked into NuGet's folders when the C# plugin starts, `tools/godot-noa/prepare_nuget.sh` does it headless, and `GODOTN_NUPKG_VERSION_SUFFIX` makes the package versions unique per build (off). [EXPORT_TEMPLATES.md](EXPORT_TEMPLATES.md)

## Packages and the package manager

- **Package manager** (**tool**). Project > Tools > Package Manager installs git or folder packages into `res://packages/` and records them in `packages.json`, with a shared store, lock data and headless restore. [PACKAGES.md](PACKAGES.md)
- **Extension catalog.** Downloadable extensions and tools with SHA-256 check, a consent text and no automatic activation. The default catalog is in `misc/noa/extensions/catalog/` and has entries for Steam (GodotSteam), Discord, Xbox, the zig compiler and our own packages. Nothing from those vendors is stored in the engine.
Wind Kit, Spline Kit and Decal Kit live in `misc/noa/packages/` and are offered through the extension catalog.

- **Wind Kit** (**package**). Shared wind for grass, trees, particles and water.
- **Spline Kit** (**package**). Ribbon lines and trails, meshes along a curve, `SplinePath3D` with junctions and curbs, skid marks, and 2D versions.

![Spline Kit river](images/changes/spline-kit-river.jpg)

- **Decal Kit** (**package**). Spawn decals by surface and weather, tyre tracks as a continuous ribbon, footprints, puddles that fill the hollows of the ground.

![Decal Kit in three renderers](images/changes/decal-kit-renderers.png)

- **Zoom Detail Kit** (**package**, PR #547). Stepless zoom into a cloth and a skin material: fibres, weave and pores appear as the camera gets closer, with anchored precision at tiny distances. Measured on an RTX 5090 at 1080p: cloth +0.1 to 0.2 ms, skin +0.6 to 0.7 ms over a standard material. GDScript and shaders only, no engine change. [ZOOM_DETAIL.md](ZOOM_DETAIL.md)

- **Physics Kit** (**package**). 2D effectors like Unity's (Area, Point, Buoyancy, Surface, Platform) and Distance, Fixed, Target and Friction joints on Godot's own 2D physics. GDScript only.

- **Vehicle Kit** (**package**). A wheel collider like Unity's: suspension, friction curves, motor and brake torque, steering and slip data for tyre tracks. GDScript only.

- **Stage Kit** (**package**, PR #568). A few calls build a good-looking 3D scene from code: look presets (studio, day with clouds, dusk, space), materials, meshes Godot lacks, instancing, glowing point clouds, terrain and water. GDScript and shaders only.

- **Puppeteer** (**package**, PR #482 and following). Animated 2D figures with an open format: layered art on meshes, sliders with key shapes, warp deformers, masks, spring physics, expressions and motions, plus a Puppeteer Studio editor window, PSD import, an Iki import and export, and an optional Live2D Cubism backend that only works with the SDK the user supplies. Layers can be hidden where other layers cover them (occlusion, with soft edges, cheaper in groups), also carried over from and to Iki files (PRs #533, #534, #540, #549). Figures can speak (lip track, cues, speaker) and idle calmly, and chain physics moves hair, skirts and tails, also bending one drawn strand (PRs #579, #581, #582, Puppeteer 0.15.0). A deformation check finds rigs that tear or fold, and a command line toolbox with a skill lets an AI agent the user chooses build and check figures from the shell; the engine and exported games contain no language model (PRs #585, #588, Puppeteer 0.17.1). Layers can be hidden where other layers cover them (occlusion, with soft edges), also carried over from and to Iki files (PRs #533, #534, #540). The one engine addition is `PackedMath.vec2_warp`, which the package replaces with a script loop when the build lacks it. [PUPPETEER.md](PUPPETEER.md)

- **Procedural textures** (**package** `noa_textures`). Texture graphs compatible with [Material Maker](https://github.com/RodZill4/material-maker) (MIT) with a graph editor; the game ships the recipe and builds the textures when loading. [PROCEDURAL_TEXTURES.md](PROCEDURAL_TEXTURES.md)

![Procedural texture examples](images/changes/procedural-textures.jpg)

## Importing from Unity

Only publicly documented behaviour is used, no Unity code or assets.

- **Unity project import** (module `unity_import`, **tool**). Scenes, prefabs, materials and the project folder; navigation agents, obstacles and off-mesh links; splines, `TrailRenderer` and `LineRenderer`; particle systems become `ParticleSystem3D`. Whatever cannot be converted is named in an import report. [UNITY_LINES_IMPORT.md](UNITY_LINES_IMPORT.md), [UNITY_PARTICLES_IMPORT.md](UNITY_PARTICLES_IMPORT.md)
- **C# compatibility.** Only a feasibility study and a first tested slice (`unity_compat/UnityEngine.Core`). Unity `MonoBehaviour` scripts do not run 1:1. [UNITY_CSHARP_COMPAT.md](UNITY_CSHARP_COMPAT.md)
- **C# runtime.** .NET 10 / C# 14 are already in upstream; this repository documents the runtime per platform. [DOTNET.md](DOTNET.md)
- **C# fixes** (**bug fix**). The C# glue skips method and property aliases that would get the same C# name, writes infinite float defaults as `float.PositiveInfinity` and leaves out the unity_api `Mathf`, finds the bundled `Godot.NET.Sdk` without editing the user's NuGet config, and refreshes the cached GodotSharp packages when the bundled ones change (PRs #598, #599, #600, #606). A fresh settings folder no longer prints an error for the missing default project path (#601).

## AI and automation tooling (third party)

From [Blazium](https://github.com/blazium-games/blazium) (MIT, copyright headers kept; notes in [BLAZIUM.md](../../misc/noa/BLAZIUM.md)):

- Modules `dotenv`, `dotini`, `dotcsv`, `yaml` and `jwttool`, and further modules `goap`, `httpserver`, `semanticsearch`, `remote_control` and `assettags`.
- Nine more modules (PR #456, **module**): `sqlite3` (SQLite databases), `tiled_importer` (Tiled maps), `json_module` (JSON files), `clickertools` (big numbers for clicker games), `socketio`, `rcon`, `dragonbones` (animation), `trenchbroom` (map import) and `navimesh_export`. Seven of them opt in to being left out of slim exports when no class is used. `tiled_importer` and `navimesh_export` are editor-only by default. Their copyright notices are in `COPYRIGHT.txt`. Not every Blazium module is in; one rating document (#83) is still open.
- **JustAMCP and Autowork.** An MCP server in the editor that lets an AI agent or script drive the editor (scene tree, screenshots, input, export checks) plus test running by `--aw-*` options. It is only active when started with `--enable-mcp`. A stdio bridge (`godot --headless --quiet --mcp-stdio-proxy`) replaces Blazium's Go program, which is not used. [CLI_COMMANDS.md](../../misc/noa/CLI_COMMANDS.md), [MCP_TESTING.md](../../misc/noa/MCP_TESTING.md)

The engine, the editor and exported games contain no language model. The tools above only expose editor functions to an agent that the user runs.

## Merged on 2026-12-28 (test bundle 62)

About 180 pull requests were merged together as one tested bundle (#734; cloud suite 2596/2597 with the IPv6 name-lookup case failing only in the container, and 2597/2597 on a Linux PC with an RTX 5090). Each line gives the tag and the pull requests; details are in the PR text. The bundle also contains upstream Godot master as of `b729a56c89` (#679).

- **Rendering and lights.** Local exposure edge fix (#117), SDFGI "scroll at most one cascade per frame" option (#574), nearest lightmaps win above the limit (#665), Compatibility renderer: merged lightmapped objects (#650), reflection probe fix (#419), Iridescent/Eye/Hair like Forward+ (#664), wind and spline water back light (#663), cheaper HDR-look glow (#670), `area_show_surface` on `AreaLight3D` (#477), Neutral tonemapper (#486), BBLight spot lights in RT probes (#668), light beams (**module**, #153), fog zones (**module**, #157), light overview (**tool**, #130). Cloud checks use software Vulkan, which filters 3D textures differently, so SDFGI/fog numbers come from the PC only.
- **Upscaling and GPU.** FSR 3.1 temporal upscaler as a scaling mode (**option**, #197, MinGW build fix #722), DLSS package source (#189), upscaler packages can request Vulkan features (#448), Vulkan instead of D3D12 when ray tracing is on (#158), larger-memory GPU preferred (#159), three Vulkan validation fixes (#174), texture upscaling at load time (**package**, #231), path-tracing diagnostics and docs (#543, #546, #556, #623).
- **Materials.** Skin/hair/eye/sheen work from earlier rounds plus fixes for Compatibility (#664) and the sRGB probe docs (#661).
- **Editor.** UI Toolkit (UXML/USS) and UI Builder, stages 1 to 6 (**tool**/**module**, #412, #681, #684, #697, #705, #709, C# wrappers #706), Frame Debugger (**tool**, #209), memory profiler (**tool**, #232 content via the integration branch), IK posing 3D and 2D (**tool**, #124, #129), humanoid bone map in the import dialog (#125), graph-editor panels (#250), project-window marks (#256), crash backups of unsaved scenes (#144), safe file writes (**option**, #141), audio panel levels (#195), prefab variant overrides (#143), layer matrix (#146), hierarchy prefab menu names (#164), status line with the last console message (#115), two editor looks, Unity and Godot (#683, #704), German translations round 4 (#685), HDR calibration panel (#259), recorder (#481), faster editor start and start-up timeline (#490), MCP `render_snapshot` (#561).
- **Speed and memory.** WorkerThreadPool batches (#264, doc #727), faster spawning and freeing (#63), faster output log and tree clearing (#161, #175, #229), shared memory budget (**option**, defaults mean no budget, #436, clock fix #725), streamed MP3/Ogg audio (**option**, #596), compress-files chunks (#541), threaded navigation avoidance (#726), `max_fps_unfocused` (#449), physics interpolation in new 3D templates (#433).
- **Unity import.** Package report from `manifest.json` (#405), `.meta` settings as first-import defaults (#435), 2D scenes (#677), lighting (#560), WheelCollider (#539), imported scripts run with a UnityEngine C# layer (#678, #682, #686 to #688), uGUI import (#695, #696, #700 to #702), 3D clips and humanoid (#707, #710), open-source project measurements (#728). Still a subset; the importer reports what it skips.
- **Export and platform.** Windows DirectX 11 option (#165), Windows build fixes (#708, #723), ARM64 (#502), slim web/Android templates (#29, #577), gzip web export (#28), Steam export profile (**option**, #136), sprite atlas at export (#150), HDR texture hint (#453), Unity-aware stripping (#407).
- **Stability fixes** (**bug fix**). Damaged binary resources, bundled scenes, BMP, Tiled, VMF and Unity YAML no longer crash or loop (#698, #699, #703, #714 to #717), OpenXR inset viewport, BlitMaterial and TranslucentMaterial range fixes (#689 to #691), SQLite, BBMesh and atmosphere guards (#718 to #720, #721 for clouds).
- **Packages.** Thermal Kit (#414), LOD Kit (#565), Zoom Detail Kit 1.0.1 (#573), procedural textures tuned against CC0 scans (#567, #571), further package ZIPs rebuilt by the integration branches.
- **Untested or known gaps.** D3D12 changes (#708) were not compiled in the cloud; Windows editor/templates were built by the export thread. FSR 3 under MinGW is fixed by #722. Real-window checks of Unity import were done on the PC in both UI modes.

## Merged on 2026-12-28 (test bundle 63)

A second tested bundle (#763; Linux PC suite 2614/2614, cloud mono suite 2618/2619 with only the container's IPv6 lookup case failing, `scu_build=yes` editor build checked in the cloud).

- **Cameras.** Virtual cameras and a camera brain for 3D (**module**, #148) and 2D (#739), pixel-perfect 2D camera (#409), Model2D: 3D models among 2D nodes (**module**, #142).
- **Packages.** Aseprite Importer (#417), PSD Importer (#418) and Test Framework (#425) as optional **packages**; the package manager can write `packages.wanted.json` from a Unity import (#415) and the importer ships an overview and map of Unity packages (#402).
- **Unity import.** Console wording, quiet first-open autoload and YAML `.anim` files (#735). The Unity importers now do nothing in a project that was not converted from Unity (#748), so an ordinary Godot project gets no extra files.
- **Editor.** Recorder window (**tool**, #506), Sprite Editor undo/redo (#460), Check Compatibility lists deprecated calls (**tool**, #730), project manager opens each project with the editor of its precision (#447), Project Checker suggests texture streaming (#491), MCP `render_snapshot` options (#741).
- **Rendering and export.** FSR, FSR 2 and MetalFX keep truncating the internal 3D size as in Godot 4.8, measured pixel-identical on the PC (#732); FSR 3 rounds up like DLSS. Optional texture transform for Compress Files (**option**, #558). Hair check coverage rows (#733), DLSS check script (#738).
- **Audio, physics, build.** Encrypted-PCK fallback for audio streaming (#607), Jolt temporary memory raised from 32 to 64 MiB because our raised body-pair and contact limits needed it (#750; the engine default is 32 again and only new projects get 64, see "Changes from upstream 4.9-dev that existing projects can notice"), `scu_build=yes` repaired (#745), atlas measurements and a draw-call test (#736).

## Merged on 2026-12-28 (test bundle 64)

A third tested bundle (#769). On the Linux PC the suite passed 2619/2619 and the checks for the spot-light bounce, shared impostor batches, faster cold start, the icons and the toolbar passed; the cloud mono suite was 2623/2624 (only the container's IPv6 lookup case fails). **Only tested in the cloud so far, not on a PC:** the inspector prefab override look (#742), creating functions and variables from the visual script graph (#747) and the optional PCK tamper check (#758).

- **BBLight.** Spot, omni and area lights contribute to the RT probes again when they reach the outermost cascade (#752).
- **LOD Kit 1.1** (**package**, #740): full-sphere impostors, a shared side array, thin views, compression, parallax; shared build for forests (#749).
- **Editor.** Scene view toolbar (**tool**, #754), prefab override look and Apply to Prefab (#742), visual script: create functions and variables from the graph (#747), own SVG icons for the fork's classes (#753), "Upscale Textures..." tool (#743), faster first scan (#746), German translations (#757).
- **Start-up and shaders.** An editor shader cache that ships next to the binary, with a script that fills it (**option**, #751).
- **Smoke clouds** (#744): rough outline, floor layer, cloud shadow, no dither pattern.
- **Export.** Optional integrity check of a separate `.pck` at game start (**option**, off by default, #758). It detects accidental or crude changes; it is not copy protection, because anyone who patches the stored hash as well gets past it.

## Merged on 2026-12-29 (test bundle 65)

A fourth tested bundle (#786; Linux PC suite 2624/2624, cloud mono suite 2628/2629 with only the container's IPv6 lookup case failing, `scu_build=yes` editor build and Linux export template checked in the cloud). The "find double editors" part of #766 has not been tried with a real double-precision build.

- **Unity import.** The importers stay off in an ordinary Godot project and say so once, with an offer to turn them on (#748, #759). Object references set by prefab instances are kept (#761), 2D joints become Godot joints and work from C# (#756), the C# Input layer handles by-name keys, `anyKeyDown`, scroll delta and joystick names (#755), and API batch 2 adds platform symbols, checked on three public Unity projects (#762).
- **Build protection** (**option**). Local names (variables, parameters, loop variables) can be renamed on export; local names are never reachable by a string, so no exclusion list is needed (#760). The same file now documents why renaming private functions was deliberately not built.
- **Build protection: strings** (**option**). `gdscript/obfuscate_strings` hides string literals inside function bodies in exported scripts (scrambled text, same value at run time); constants, match patterns, annotations, class-level code and by-name lookups stay readable, and a report lists them. A hurdle against casual reading, not secrecy.
- **Packages and editor.** Test Framework as an optional **package** (#425). Check Compatibility also finds deprecated names that have no dot in front (#767). The project manager finds an editor named `<name>-double` as well as `<name>.double` (#766).
- **Benchmarks.** The physics/render benchmark timeout scales with the number of bodies (#764).

## Merged on 2026-12-29 (test bundle 66)

A fifth tested bundle (#797; Linux PC suite 2636/2636, cloud mono suite 2640/2641 with only the container's IPv6 lookup case failing, Unity test projects and Linux export template checked in the cloud). Open points: far impostors in the Compatibility renderer still draw nothing on NVIDIA in one test (#775), and the smoke vsync change was not measured.

- **Lighting.** BBLight probes that hit a surface now include area lights in their direct shading (an earlier head of #669; a newer head is still in testing).
- **Build tools.** Build Size Inspector for exported builds (#778). Build protection can strip symbols from GDExtension libraries on export (#774, earlier head; step 5).
- **Editor.** Visual script shows signals, constants, parameters and inherited members (#773). The texture upscale tool's FileSystem context menu entry works again (#776). German editor texts, round 3 (#772). Smoke measurement uses vsync settings (`smoke-measure-vsync`).
- **LOD Kit 1.1.1.** Impostors are drawn in the Compatibility renderer (#775); see the open point above.
- **Licence.** The Noa-Compression copy's licence is settled (#777).

## Merged on 2026-12-29 (test bundle 68)

A sixth tested bundle (#807; Linux PC suite 2638/2638 with 3 skipped, default look unchanged against build 66, Unity import and shutdown checked on the PC; cloud mono suite 2642/2643 with only the container's IPv6 lookup case failing, Linux export template and `scu_build=yes` editor build checked in the cloud). Not fixed or not confirmed: the late global texture (#783) still reads white on the RTX 5090; the web export template fails in `modules/surface_state` (an older break), so #791 is not confirmed on web; the dead window #787 guards against did not occur on the PC, so its forced exit was not exercised.

- **Ray tracing and path tracing (preview).** Ray tracing now defaults to Off; enabling it only offers it (#784). Adjustable matte bounces and diffuse transmission of indirect light for leaves and thin surfaces (#779), samples-per-pixel setting (#790). Non-2D textures are skipped in the bindless table instead of breaking every material (#781), uniform arrays of custom shaders are filled (#782), materials are captured again when a global texture parameter changes (#783, see above), instances with non-finite transforms stay out of the acceleration structure (#785). The game no longer waits for running shader compiles when it closes (#787). Warnings name the shader and the unsupported derivatives (#791).
- **Unity import.** Unity's generated project and solution files are left out of the project root and never move the project's own `.csproj` or `.sln` (#788).
- **Check Compatibility.** Warns about the C# `Parallel` ambiguity (#780).
- **Build.** The `scu_build=yes` editor build works again (two export files defined the same constant).

## Merged on 2026-12-29 (test bundle 71)

A seventh tested bundle (#826; Linux PC suite 2645/2645, default look unchanged, ray tracing checks, C# and Linux export and both editor UI modes checked on the PC with clean shaders; cloud mono suite 2649/2650 with only the container's IPv6 lookup case failing, Linux export template and `scu_build=yes` editor build checked in the cloud). **Not yet confirmed on hardware:** the LOD Kit change (#801), translucent ambient light (#796, #798), the visual script changes (#802, #804, #805), `switch_when_ready` (#794) and the DLSS package changes (#803).

- **Ray tracing and path tracing (preview).** Shaders that read the screen, depth or normal-roughness texture produce a named warning (#792). `RenderingServer.get_raytracing_pending_shader_count()` (#793) and the project setting `rendering/raytracing/switch_when_ready` (#794, default off) keep the normal picture until the hit shaders are compiled. Bindless texture slots survive a texture's GPU image being swapped, such as streamed textures (#811). `CUSTOM0` to `CUSTOM3` vertex streams are read in custom shaders (#812); the per-geometry record grew from 152 to 160 bytes. Late global textures are picked up (#809). BBLight probes include area lights in direct shading (#669).
- **Lighting.** Optional ambient and GI light through translucent (BACKLIGHT) surfaces (#796, #798; off by default).
- **Visual script.** Drag a wire out of a flow output into empty space to create statements at the start of a branch and `else`/`elif` (#802); drag a wire out of an input to choose what supplies the value (#804); the Add menu is the graph search popup (#805).
- **Build tools.** Build Size Inspector shows program and pack apart, the CLI option works without `--editor` and the last export is loaded (#806). Build protection: the symbol-stripping step for GDExtension libraries (#774) and the name mapping file land in the editor's data folder, not next to the export (#795).
- **Packages.** DLSS package: model preset choice, NGX log, 1080p check at all scales and presets (#803); the upscaler input dump is compiled out of release templates. LOD Kit 1.1.3 draws impostors in the Compatibility renderer and warns about atlases baked with dark normals (#801). German texts, round 4 (#800).
- **Build.** Clang fixes for the web and Android template builds (#810).

## Merged on 2026-12-29 (test bundle 72)

An eighth tested bundle (#852; Linux PC suite 2652/2652, default look identical to build 71, the Unity start menu appears, web export from the .NET editor works, `turn_match` passes locally and over the network, incremental builds after #824 are correct; cloud mono suite 2656/2657 with only the container's IPv6 lookup case failing, Linux export template and `scu_build=yes` editor build checked in the cloud). Known and older than this bundle: a build with `module_visual_shader_enabled=no` did not link because of the justamcp module (fixed later).

- **Multiplayer.** New module `turn_match` (#818) for turn based games: a server-checked match with rules, move log, hidden information per player, timers and save/load. Per-peer move rate, move size and spectator count are capped; a game that does not use it leaves the module out of the export.
- **Unity import.** More APIs (Scripting attributes, AudioMixer, EventTrigger, Navigation, Tilemap; #813), no exceptions from behaviours of an unloaded scene (#814), `.psd` textures are read (#815), the build step for big projects copes (#816), more uGUI/TMP package scripts are recognised (#817), UIDocument becomes a native Unity 6 component so menus of UI Toolkit projects work (#819), the import report names the Godot node class each Unity component became (#820), nested prefab overrides and material overrides are applied (#821).
- **Web export.** A project without C# can be exported to the web from the .NET editor (#825).
- **Build.** The generated shader headers are rebuilt when any nested include changes (#824); three glue functions return `Error` as a 32-bit int, as C# expects (#822).

## Merged on 2026-12-29 (test bundle 73)

A ninth tested bundle (#868; Linux PC suite 2655/2655, default look, ray tracing check scripts, C# web export, the Layout button, prefab apply and bar, visual graph debugging, BBLight test output and the German texts checked on the PC; cloud mono suite 2659/2660 with only the container's IPv6 lookup case failing, GraphScript tests 65/65). The visual script type inference (#833) is covered by unit tests only. DLSS Ray Reconstruction stays off by default: it gave a black picture on the PC, the remaining DLSS work concerns the package.

- **Web export with C#.** C# projects can be exported to the web (Mono WebAssembly; #823, first head; the template manager lists the C# web templates, #831). Newer commits on #823 are not in master yet.
- **Ray tracing and path tracing (preview).** `MODEL_MATRIX` of merged MultiMesh instances reaches custom shaders (#832); a merged MultiMesh of meshes without attributes no longer reads and writes one buffer in the same dispatch (#834).
- **Editor.** A Layout dropdown at the top right in the Unity UI mode (#835); prefab bar in the Inspector (#838); Apply to Prefab for children of an instance (#837).
- **Visual script.** The node where the debugger stopped lights up and there is a Breakpoint button (#836); inferred variable types filter the suggestions of the input menu (#833).
- **DLSS package.** Ray Reconstruction dump and NVIDIA-style matrices, switchable candidates, off by default (#830).
- **Tests and texts.** `tests/bblight` no longer depends on GPU speed (#829); German texts of rounds 5 and of builds 72 and 73 (#828, #839).

## Merged on 2026-12-29 (test bundle 74)

A tenth tested bundle (#874; Linux PC suite 2660/2660, particles, small object culling, ray tracing shader disk cache, lazy default ray tracing variant, crash reports on Linux and a build without the visual_shader module checked on the PC; cloud mono suite 2664/2665 with only the container's IPv6 lookup case failing, Linux export template, `scu_build=yes` editor build, a build without visual_shader and a Windows mingw template build with `d3d12=no` checked in the cloud). Crash reports (#863) are tested on Linux only: the Windows handler is only compile-checked and a real GPU loss is untested.

- **Rendering.** Small object culling skips objects below a pixel limit (#850; off by default, 1 px in the new 3D project templates). Camera range measurements, an optional float depth buffer for Mobile and near 0.1 in the `3d_light` template (#840). Particles: far systems can be thinned out and the whole game gets a limit (#846), only the used part of the frame parameters is uploaded (#853), `--gpu-profile` prints the CPU recording time per pass (#856), and a design note for merging many small systems (#857).
- **Ray tracing and path tracing (preview).** Ray tracing shaders are cached on disk and the pipeline cache is saved after each pipeline (#851), the unused default variant is no longer built at engine start (#860), and the check scripts wait by time instead of by frame count (#841).
- **Crash reports.** The editor and games write a local crash report when they crash (#863).
- **Unity import.** `LifecycleManagement`, Burst and NUnit scripts (#843), Input System game pads and the Newtonsoft package (#844), Volume, URP Light2D, CommandBuffer, AssetBundle and more (#845), class names in the report, zero scale and flipped tiles (#847).
- **Builds and tests.** A build with `module_visual_shader_enabled=no` links again (#842), the `turn_match` tests bind to 127.0.0.1 (#848).

## Merged on 2026-12-29 (test bundles 75 and 76)

An eleventh tested bundle (#884; Linux PC suite 2668/2668, Unity import, auto exposure, DLSS settings, C# web export and export order checked on the PC; cloud mono build, JustAMCP tests, `template_release` and single compilation unit build also passed). Windows builds with MinGW and `d3d12=yes` and the slim Forward+ export without BBLight were not part of it; both are fixed in the next bundle.

- **Unity import.** Further Unity APIs and import fixes (#849, #854, #858, #859, #862, #864, #865, #866, #870), including script and asset handling for imported projects.
- **Slim exports.** Slimmer export templates (#861). The slim 3D export in Forward+ without BBLight fails at run time in this build (older than this bundle); the fix comes in the next bundle. Mobile and Compatibility were fine.
- **Loading.** Parallel scene loading (`application/run/parallel_scene_loading`, #867) is **on in new projects** and off in existing ones. The hang it caused (two bugs in the resource loader and the worker thread pool) and a use-after-free at exit are fixed and passed the PC checks (999 starts each with the setting on and off, 0 hangs). On the PC a scene change with a cold file cache is about 1.5 to 1.6 times faster; warm is within noise.
- **C# web export.** The mono runtime is chosen per platform again (#823); the C# web export still needs a recheck on a real browser.
- **Auto exposure.** Existing projects keep auto exposure off (#865); only new projects get the new default.

## Merged on 2026-12-29 (test bundle 78)

A twelfth tested bundle (#893; Linux PC suite 2675/2675, slim exports in Forward+, Mobile and Compatibility, particles, ray tracing shader cache, crash reports, MCP script tool, fog zones and 999 parallel-loading runs per setting checked on the PC; cloud mono build, JustAMCP and Unity tests, `template_release`, single compilation unit build, a `bblight=no` build with ray tracing and Windows MinGW builds with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Particles.** Dead particles are no longer simulated, state and random sequence stay the same (#873, #877); the "living only" mode is documented in `PARTICLE_LIVING_ONLY.md`.
- **Ray tracing (preview).** Shader pipelines are created up front and a variant that blocks a frame is logged (#872).
- **Crash reports.** Faster symbol resolving, notes for files without symbols and a limit on kept reports (#876).
- **MCP.** A tool that runs one named EditorScript; off by default, refuses paths with `../` (#878).
- **Large worlds.** Fog zones and smoke clouds no longer jump when a FloatingOrigin shifts the world (#879).
- **Loading.** Fixes for hangs and a crash in parallel scene loading. The setting stays **off by default**, also for new projects; a use-after-free in the loader is still open.
- **Builds.** MinGW builds with `d3d12=yes` compile again (#880). The Forward+ GI shaders compile in a build without BBLight, so the slim 3D export in Forward+ no longer fails (#883).
- **Unity import.** More Unity APIs (#881) and first script stubs (#882).

## Merged on 2026-12-29 (test bundle 79)

A thirteenth tested bundle (#900; Linux PC suite 2681/2681, the Unity import with the private test project, web templates and crash handler checked on the PC; cloud mono build, JustAMCP and Unity tests, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Unity import.** Script stubs instead of left-out scripts, more Unity APIs and a more detailed import report (#882). A second UI document can still cover the menu's Start button; this is fixed in the next bundle.
- **Export templates.** The .NET editor lists the web templates, including Web C# (#886).
- **Crash reports.** The Linux crash handler no longer hangs after a heap abort (#887).
- **Particles.** Corrected profile labels and a cheaper pack pass in "living only" mode (#888).
- **UI Toolkit.** A use-after-free in `ListView` and `UIDocument` is fixed (#889).

## Merged on 2026-12-29 (test bundle 80)

A fourteenth tested bundle (#907; Linux PC suite 2683/2683, loader hang test with 999 runs per setting and no crash on exit, particles with a clear gain, ray tracing first pipeline and crash report resolver checked on the PC; cloud mono build, JustAMCP and Unity tests, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Loading.** A use-after-free in parallel scene loading is fixed. The setting stays **off by default**, also for new projects (an experiment with scripts loaded in sequence is not part of this bundle).
- **Ray tracing (preview).** The first ray tracing pipeline is created on a worker, so a cold start no longer freezes one frame for about 14 seconds (#895).
- **Particles.** "Living only" keeps a dense flags array for the dead-slot tests, a clear gain on the PC (#891).
- **Crash reports.** The resolver uses `llvm-addr2line` when it is installed, and falls back to `addr2line` otherwise (#890).
- **Unity import.** Components removed by a prefab instance are not built, and a second UI document no longer replaces the first (#897); more tests for script references in nested prefabs (#892). One menu problem with the Start button is fixed in the next bundle.

## Merged on 2026-12-29 (test bundles 81 and 82)

A fifteenth tested bundle (#913; it contains test bundle 81, which was not merged on its own because of a shutdown crash in converted Unity projects; Linux PC suite 2689/2689, all 32 scenes of a private Unity project exit cleanly, new and existing projects checked for parallel scene loading; cloud mono build, JustAMCP, Unity and UI Toolkit tests, a lifecycle test without leaks, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Loading.** Parallel scene loading is now **on for new projects** created in the editor. Existing projects keep it off unless they set it (#910).
- **Unity import.** Many fixes to the C# layer and the import for converted projects: GetComponent for 2D lights, overrides in deeply nested prefabs, freed nodes, audio sources, coroutines, additive scenes, DontDestroyOnLoad, finders by name and tag, the 2D camera, menus with background images and sprite borders, the reason why a script line was disabled (`unity_disabled_reasons.json`) and a clean shutdown (#898, #899, #902 to #906, #912).
- **Tests.** A background task test no longer depends on thread timing.
- **Known problem (fixed in the next bundle, see below).** In converted Unity projects, UI Toolkit buttons with a background image showed no text.

## Merged on 2026-12-29 (test bundle 83)

A sixteenth tested bundle (#920; Linux PC suite 2691/2691, a private Unity project imports without script errors, all 32 of its scenes load, no crash and no regression against bundle 82; cloud mono build, JustAMCP, Unity and UI Toolkit tests, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Unity import.** UI Toolkit buttons with a background image in converted projects show their text again, and more fixes to the C# layer and the menu import (#915, #916, #917). This fixes the known problem named under bundles 81 and 82.
- **Dropped.** Creating ray tracing hit group libraries in parallel (#911) brought no clear gain on the PC and is not part of the engine.

## Merged on 2026-12-29 (test bundle 84)

A seventeenth tested bundle (#923; Linux PC suite 2691/2691, all builds exit 0, the denoiser fix confirmed on an RTX 5090; cloud mono build, JustAMCP, Unity tests, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Path tracing denoiser.** A stable history for the denoiser keeps light from fading and darkening in dim areas of path traced scenes (#919). The setting `rendering/pathtracing/denoiser_stable_history` is off for existing projects, so their pictures stay as they were, and on for new projects.
- **Docs.** Design notes for batching small particle effects (#918); nothing is built from them yet.

## Merged on 2026-12-29 (test bundle 85)

An eighteenth tested bundle (#928; Linux PC suite 2694/2694, all builds exit 0, both denoiser checks behave as intended on an RTX 5090; cloud mono build, JustAMCP, Unity tests, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed). Not tested on a real Windows machine.

- **Unity import.** More of a converted project's C# API works and the importer handles more script statements and tilemap overrides (#922, #926).
- **Path tracing denoiser.** The two denoiser check scripts were fixed and the measured numbers were added to the ray tracing docs (#925).

## Merged on 2026-12-30 (test bundle 86)

A nineteenth tested bundle (#936; Linux PC suite 2696/2696, all builds exit 0, the fullscreen fix confirmed on a real Windows 11 machine; cloud mono build, JustAMCP, Unity tests, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed).

- **Windows fullscreen.** A fullscreen window no longer loses 2 pixels every time a window flag is set (#930). Borderless maximized windows are handled in the follow-up bundle.
- **Unity import.** Converted Unity 2D scenes follow an orthographic camera, tile overrides on empty tile maps work, and statements with attributes are blanked correctly so a converted game no longer stays in its menu (#927, #931, #932).

## Merged on 2026-12-30 (test bundle 87)

A twentieth tested bundle (#943; Linux PC suite 2698/2698, all builds exit 0, the Windows window change passed on a real Windows 11 machine with 131 of 131 checks; cloud mono build, JustAMCP, Unity tests, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build and a Windows MinGW build with `d3d12=yes` also passed).

- **Windows borderless maximized window.** A borderless maximized window now uses one shared border rule everywhere (size reports, mouse clip, window events). With a taskbar it is kept at exactly the usable area, without one it covers the screen as before (#935).
- **Unity import.** Unity Input System and `PlayerInput` support, more missing overloads in the C# layer, and correct tile list sizes in converted tile maps (#933, #939).

## Merged on 2026-12-30 (test bundle 88)

A twenty-first tested bundle (#954; Linux PC suite 2704/2704 with 3 skipped, all builds exit 0, a converted Unity game now starts, the player moves, walls stop it and the camera follows; cloud mono build, JustAMCP, Unity tests, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build, a Windows MinGW build with `d3d12=yes` and the web template also passed).

- **Unity import.** Tile maps and `PanelRenderer` from converted projects, stacked fixes to the C# layer (#940, #941, #942, #945, #946, #947), trace output for debugging a converted game (#948), and a camera that follows its target (#949).

## Merged on 2026-12-30 (test bundle 89)

A twenty-second tested bundle (#1002; Linux PC suite 2713/2713 with 3 skipped, editor and test projects, automatic quality level on both GPUs, the itch.io window, the web pages in Chromium and Firefox on the real GPU, a converted Unity game; cloud mono build, JustAMCP, Unity tests, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build, a Windows MinGW build with `d3d12=yes` and the web template also passed).

- **Quality level from the hardware** (option, off by default). `RenderQuality.get_recommended_level()` and an automatic level at start that picks a quality level from the graphics device (#959). The module compiles without a rendering device (web).
- **Documents in English.** The documents under `docs/godot-noa/` and `misc/noa/` are shortened and in English (#960).
- **Upload to itch.io** from Build Profiles (editor only, after a confirmation). It uses the `butler` tool, which is downloaded as a pinned, checksum-checked catalog tool; no login data is read by the editor (#962).
- **Unity import and runtime.** The stack #950 to #958 and #961 merged by #963 (a moving counter in `GameObject` so re-parenting no longer destroys objects).
- **Web page messages.** The web page now says in clear words why a game does not start (#967).

## Class names that can collide with your own classes

GodotN registers about 445 classes that upstream Godot does not have (`Timeline`, `InputManager`, `SaveSystem`, `PlayerPrefs`, `Mathf`, `SpriteSheet`, `InputAction`, `JWT`, `YAML`, `CSV`, ...). Upstream Godot does not know these names, so an existing project may already use one of them for its own `class_name`, C# class or autoload. **Your project's own class wins over a GodotN-only class, with a warning.** A project from upstream Godot keeps working as it did.

- **GDScript `class_name`** (and a C# `[GlobalClass]`) with the name of a GodotN class: the script compiles and the warning `SHADOWED_FORK_CLASS` is shown (project setting `debug/gdscript/warnings/shadowed_fork_class`, default Warn). In every script, `Timeline` now means your class, also in type hints (`var t: Timeline`), `extends Timeline`, `Timeline.new()` and `is Timeline`.
- **Inner class or script member** (`const SaveSystem = preload("save_system.gd")`, `var`, `func`, `signal`, `enum`) with the name: the same warning; inside that script the name means your declaration. This is the usual way to name a preloaded script, so it keeps working.
- **Autoload with the name of a GodotN class or singleton** (for example an autoload called `InputManager` or `SaveSystem`): the autoload is typed as your script, `InputManager.my_function()` works, and the warning is shown on the autoload script. The Autoload dialog accepts the name and shows a warning. The engine singleton is still reachable with `Engine.get_singleton(&"InputManager")`.
- **What still means the GodotN class:** scene and resource files (`[node type="Timeline"]` is created by the engine, not by your script), `ClassDB.instantiate(&"Timeline")`, `ClassDB.class_exists()`, C++ code and GodotN modules, and the GodotN packages that create these classes by string (the procedural-textures plugin uses `ClassDB.instantiate("GraphInspector")` and so on). A GDScript that names a GodotN class directly (for example the `PackedMath` calls of the puppeteer package) gets your class if your project defines that name.
- **Names of upstream Godot classes are unchanged:** `class_name Node2D` is still the error `Class "Node2D" hides a native class.`, and `const Node2D = preload(...)` is still an error. Only the names in the list below are affected.
- **Limits:** you cannot `extends` the GodotN class of the same name from your own `class_name Timeline` script (the name means your script; a cyclic base is an error). A GodotN function that returns or takes the shadowed class is typed as your class in scripts. The editor's Create Node dialog lists your class once and no longer offers the GodotN class of that name; scenes that already contain it still load. When you add a `class_name` in the running editor, scripts that were already compiled keep using the GodotN class until they are recompiled (edit and save them or restart the editor).
- **A C# class** in your own namespace is found before `using Godot;`, so a plain C# class with such a name compiles as it did. A C# `[GlobalClass]` is registered like a GDScript `class_name` and wins in GDScript. `using` both your namespace and `Godot` can still make a name ambiguous (CS0104); that is for the project to fix. `Parallel` (module `parallel`) is the exception that is likely: with `using Godot;` and `using System.Threading.Tasks;` the name `Parallel` is ambiguous, see [COMPATIBILITY.md](COMPATIBILITY.md).
- **GDExtensions** that register a class with one of these names (for example the godot-sqlite addon, whose class is also called `SQLite`) cannot register it: the editor prints `Class already registered` because the built-in class exists. Nothing in a script can change that.

The Project Checker (Project > Tools > Project Checker) lists every script class and autoload of a project that has one of these names (check `class_name_collision`, see [PROJECT_CHECKER.md](PROJECT_CHECKER.md)), so you can decide whether to rename. Renaming (for example to `GameTimeline`) is only needed if something expects the GodotN class under that name. Classes of a module that is left out of a build do not exist and do not collide.

The list is `core/object/fork_classes.h`, generated by `tools/godot-noa/gen_fork_classes.py <upstream godot checkout>` (run it after upstream merges and when a GodotN class is added; `--check` compares). It is the one list behind `ClassDB::is_class_fork_added()`, the GDScript rule and the Project Checker. A class that is missing from the list keeps the upstream behaviour (an error), so a stale list is safe.

The names that are also **global singletons** (usable as `Name.method()` in every script) are the most likely to meet an existing autoload: `AssetLabels`, `AudioMixer`, `ConsoleSimulator`, `ContentPacks`, `DragonBonesFactory`, `DynamicResolution`, `ENV`, `FrameDebugger`, `HTTPServer`, `InputManager`, `JWT`, `JustAMCP`, `JustAMCPMCPClientBridge`, `JustAMCPRuntime`, `MemoryProfiler`, `MovieCapture`, `NavimeshExporter`, `PackedMath`, `Parallel`, `PlatformServices`, `PlayerPrefs`, `PostProcess`, `RemoteControlRegistry`, `RemoteControlServer`, `RenderQuality`, `SaveSystem`, `ServerRuntime`, `SocketIOClient`, `UpscalerRegistry`.

<details>
<summary>All GodotN-only class names, by module (the list <code>core/object/fork_classes.h</code>)</summary>

- `assettags`: `AssetTagCoordinator`, `AssetTagManager`, `AssetTagRegistry`, `AssetTagRuntime`, `AssetTagsContextMenuPlugin`, `AssetTagsEditorPlugin`
- `atmosphere`: `AtmosphereSkyMaterial`, `CloudLayer`, `CloudShadows3D`
- `audio_mixer`: `AudioEffectDuck`, `AudioMixer`, `AudioMixerSnapshot`
- `autowork`: `Autowork`, `AutoworkCollector`, `AutoworkConfig`, `AutoworkDoubler`, `AutoworkE2EConfig`, `AutoworkE2EServer`, `AutoworkHookScript`, `AutoworkInputSender`, `AutoworkLogger`, `AutoworkRuntimeUI`, `AutoworkSignalHook`, `AutoworkSignalWatcher`, `AutoworkSpy`, `AutoworkStubParams`, `AutoworkStubber`, `AutoworkTest`, `AutoworkVSCodeDebugger`
- `bb_mesh`: `BBMeshData`, `BBMeshInstance`
- `clickertools`: `BlaziumBigNum`
- `console_simulator`: `ConsoleSimulator`, `ConsoleSimulatorOverlay`, `ConsoleSimulatorProvider`
- `content_packs`: `ContentDownloadScreen`, `ContentEntry`, `ContentGroup`, `ContentGroups`, `ContentOperation`, `ContentPacks`, `ContentUnityImport`
- `dotcsv`: `CSV`, `CSVAsyncTask`, `CSVChunkProcessor`, `CSVDialect`, `CSVExporter`, `CSVImporter`, `CSVIndex`, `CSVReader`, `CSVRowModel`, `CSVTable`, `CSVWriter`, `DSVExporter`, `DSVImporter`, `DSVReader`, `DSVWriter`, `ResourceImporterCSV`
- `dotenv`: `ENV`
- `dotini`: `DotIniFile`
- `dragonbones`: `DragonBonesAnimationRef`, `DragonBonesAnimationStateRef`, `DragonBonesArmature`, `DragonBonesArmatureDataRef`, `DragonBonesArmatureRef`, `DragonBonesBoneRef`, `DragonBonesEvent`, `DragonBonesFactory`, `DragonBonesResource`, `DragonBonesSkinRef`, `DragonBonesSlotRef`, `DragonBonesTransformRef`
- `drivers/streamline`: `Streamline`
- `dynamic_resolution`: `DynamicResolution`
- `editor`: `EditorBackgroundTask`, `EditorBackgroundTasks`, `EditorBackgroundTasksButton`, `EditorSupportMenu`, `GodotNoaStreamingConvertDialog`, `NodeHeader`
- `fog_zones`: `FogZone3D`
- `frame_debugger`: `FrameDebugger`
- `goap`: `BlaziumGoapAction`, `BlaziumGoapActionPlanner`, `BlaziumGoapAgent`, `BlaziumGoapGoal`, `BlaziumGoapWorldState`
- `graph_script`: `GraphScriptAddDialog`, `GraphScriptGraphEdit`
- `hdr_calibration`: `HDRCalibration`
- `httpserver`: `HTTPRequestContext`, `HTTPResponse`, `HTTPServer`, `SSEConnection`
- `humanoid_setup`: `HumanoidSetupButton`, `HumanoidSetupEditorPlugin`, `HumanoidSetupInspectorPlugin`
- `ik_posing`: `IKHandleGizmoPlugin`, `IKPosingContextMenu`, `IKPosingEditorPlugin`
- `ik_posing_2d`: `IKPosing2DContextMenu`, `IKPosing2DEditorPlugin`
- `input_system`: `InputAction`, `InputActionContext`, `InputActionMap`, `InputActionSet`, `InputActionsEditorPlugin`, `InputBinding`, `InputControlScheme`, `InputGlyphSet`, `InputGlyphs`, `InputManager`, `InputPlayer`, `InputPlayerManager`, `InputRebindOperation`
- `json_module`: `JSONFile`
- `justamcp`: `JustAMCPAIContextTools`, `JustAMCPAIControllerTools`, `JustAMCPAnalysisTools`, `JustAMCPAnimationTools`, `JustAMCPAssetTagsTools`, `JustAMCPAudioTools`, `JustAMCPBatchTools`, `JustAMCPDebuggerBridge`, `JustAMCPDebuggerTools`, `JustAMCPDocumentationTools`, `JustAMCPErgonomicsTools`, `JustAMCPExportTools`, `JustAMCPInputTools`, `JustAMCPLlamaCppTools`, `JustAMCPMCPAppsHost`, `JustAMCPMCPClient`, `JustAMCPMCPClientBridge`, `JustAMCPMcpSetupDialog`, `JustAMCPMultiuserTools`, `JustAMCPNodeTools`, `JustAMCPParticleTools`, `JustAMCPPhysicsTools`, `JustAMCPProfilingTools`, `JustAMCPProjectTools`, `JustAMCPPrompt`, `JustAMCPPromptAssetTaggingWorkflow`, `JustAMCPPromptBlaziumContext`, `JustAMCPPromptBlaziumWorkflow`, `JustAMCPPromptEditorState`, `JustAMCPPromptExecutor`, `JustAMCPPromptProjectInfo`, `JustAMCPResource`, `JustAMCPResourceExecutor`, `JustAMCPResourceProjectFile`, `JustAMCPResourceTools`, `JustAMCPResourceUI`, `JustAMCPRuntime`, `JustAMCPScene3DTools`, `JustAMCPSceneTools`, `JustAMCPScriptTools`, `JustAMCPSemanticSearchTools`, `JustAMCPServer`, `JustAMCPShaderTools`, `JustAMCPSherpaOnnxTools`, `JustAMCPSkillDialog`, `JustAMCPSpriteFramesTools`, `JustAMCPTaskManager`, `JustAMCPThemeTools`, `JustAMCPTileMapTools`, `JustAMCPToolCategoryBridge`, `JustAMCPToolExecutor`, `JustAMCPToolsetRegistry`
- `jwttool`: `DecodedJWT`, `JWT`, `JWTBuilder`
- `large_world`: `CellSource`, `FloatingOrigin`, `ProjectileTracer3D`, `WorldAnchor3D`, `WorldPosition`, `WorldSpace3D`, `WorldSpaceLayer3D`, `WorldStreamer3D`
- `light_beams`: `LightBeam3D`
- `look_2d`: `LightMapsPanel`, `SpotLight2D`
- `material_types`: `EyeMaterial`, `HairMaterial`, `IridescentMaterial`, `ShaderPresetMaterial`, `SheenMaterial`, `SkinMaterial`, `SkinSweat`, `StrandHairMaterial`, `TranslucentMaterial`
- `memory_profiler`: `MemoryProfiler`
- `model_2d`: `Model2D`
- `navigation_mover`: `NavigationAgentTypes`, `NavigationAreas`, `NavigationMover2D`, `NavigationMover3D`, `NavigationSurface3D`
- `navimesh_export`: `NavimeshExportTools`, `NavimeshExporter`
- `netcode`: `NetBitReader`, `NetBitWriter`, `NetClock`, `NetInterpolator`, `NetLagCompensator`, `NetPredictor`, `NetReplicator`, `NetRollback`, `NetSimulatedPeer`, `NetSnapshotBuffer`, `NetStateSchema`
- `packed_math`: `PackedMath`
- `parallel`: `Parallel`, `ParallelJob`
- `particle_effects`: `ParticleEffect`, `ParticleEffect3D`, `ParticleEffectEmitter`
- `particle_system`: `ParticleBurst`, `ParticlePool`, `ParticleSystem3D`
- `physics_debugger`: `PhysicsDebugger`, `PhysicsDebuggerCanvas2D`
- `platform_services`: `PlatformServices`, `PlatformServicesProvider`
- `post_process`: `PostProcess`, `PostProcessAmbientOcclusion`, `PostProcessChromaticAberration`, `PostProcessCompositorEffect`, `PostProcessFilmGrain`, `PostProcessLocalExposure`, `PostProcessOverride`, `PostProcessProfile`, `PostProcessShaderEffect`, `PostProcessVignette`, `PostProcessVolume3D`
- `project_checker`: `ProjectCheckerDialog`
- `rcon`: `RCONClient`, `RCONPacket`, `RCONServer`
- `recorder`: `LiveRecorder`, `MovieCapture`
- `remote_control`: `RemoteControlRegistry`, `RemoteControlServer`
- `render_quality`: `RenderQuality`
- `room_culling`: `Portal3D`, `Room3D`, `RoomCulling3D`
- `rule_tiles`: `TileRule`, `TileRuleNeighborGrid`, `TileRuleResolver`, `TileRuleSet`
- `savegame`: `PlayerPrefs`, `SaveCloudProvider`, `SaveLoadResult`, `SaveMarker`, `SaveSlotInfo`, `SaveSystem`, `SaveSystemHook`
- `scene`: `AudioSourceModifier2D`, `AudioSourceModifier3D`, `AudioStreamDiskFile`, `AudioStreamPlaybackDisk`, `RTProceduralInstance3D`
- `sdf_proxies`: `BBLightFieldsExportPlugin`, `SDFAutoProxies`, `SDFShadowProxy3D`
- `semanticsearch`: `EmbeddingBackend`, `LexicalTagBackend`, `SemanticAssetIndex`, `SemanticAsyncEmbedWorker`, `SemanticAsyncSearchWorker`, `SemanticSearchBackend`
- `server_runtime`: `ServerRuntime`
- `servers`: `UpscalerPlugin`, `UpscalerRegistry`
- `smoke_clouds`: `SmokeCloud3D`
- `socketio`: `SocketIOClient`, `SocketIONamespace`
- `spatial_audio`: `AudioOcclusion2D`, `AudioOcclusion3D`, `AudioShapePlayer2D`, `AudioShapePlayer3D`
- `sprite_sheet`: `SpriteEditorCanvas`, `SpriteEditorContextMenu`, `SpriteEditorWindow`, `SpriteSheet`, `SpriteSlice`
- `sqlite3`: `SQLite`, `SQLiteAccess`, `SQLiteBackup`, `SQLiteBlob`, `SQLiteColumnSchema`, `SQLiteDatabase`, `SQLiteQuery`, `SQLiteQueryResult`
- `surface_layers`: `SurfaceLayerMaterial`
- `surface_state`: `SurfaceStateMap`
- `texture_upscale`: `TextureUpscaleBatch`, `TextureUpscaleContextMenuPlugin`, `TextureUpscaleEditorPlugin`, `TextureUpscaleQueue`, `TextureUpscaler`
- `tiled_importer`: `TiledAnimation`, `TiledChunk`, `TiledClass`, `TiledEnumDefinition`, `TiledEnumValue`, `TiledFrame`, `TiledGrid`, `TiledLayer`, `TiledMap`, `TiledObject`, `TiledProject`, `TiledProjectData`, `TiledProjectFolder`, `TiledProjectPropertyTypes`, `TiledProperty`, `TiledTerrain`, `TiledText`, `TiledTile`, `TiledTileObject`, `TiledTileset`, `TiledTileson`, `TiledTransformations`, `TiledWangColor`, `TiledWangSet`, `TiledWangTile`, `TiledWorld`, `TiledWorldMapData`
- `timeline`: `Timeline`, `TimelineAsset`, `TimelineCanvas`, `TimelineClip`, `TimelineEditor`, `TimelineTrack`
- `trenchbroom`: `BlaziumFGDBaseClass`, `BlaziumFGDEntityClass`, `BlaziumFGDFile`, `BlaziumFGDModelPointClass`, `BlaziumFGDPointClass`, `BlaziumFGDPointClassDisplayDescriptor`, `BlaziumFGDSolidClass`, `NetRadiantCustomGamePackConfig`, `NetRadiantCustomShader`, `QuakeMapFile`, `QuakePaletteFile`, `QuakeWadFile`, `ResourceImporterQuakeMap`, `ResourceImporterQuakePalette`, `ResourceImporterQuakeWad`, `ResourceImporterQuakeWal`, `TrenchbroomDefaults`, `TrenchbroomEditorPlugin`, `TrenchbroomGameConfig`, `TrenchbroomLocalConfig`, `TrenchbroomMap`, `TrenchbroomMapSettings`, `TrenchbroomTag`
- `turn_match`: `TurnMatch`, `TurnRules`, `TurnSession`
- `ui_effects`: `UIBackdropEffect`
- `ui_toolkit`: `ListView`, `MinMaxSlider`, `PanelSettings`, `StyleSheet`, `TreeView`, `TreeViewToggle`, `UIBinding`, `UIBuilderDock`, `UIBuilderOverlay`, `UIDocument`, `UIElements`, `VisualElement`, `VisualTreeAsset`
- `unity_api`: `AnimatorParametersPanel`, `AnimatorTriggerReset`, `AnimatorVariables`, `Animators`, `AssetLabels`, `BuildProfilesDialog`, `BuildProfilesExportPlugin`, `ComponentBlock`, `ComponentPanel`, `Components`, `ExtensionCatalog`, `LayerMatrixDialog`, `LightOverview`, `LightOverviewPanel`, `LightingWindow`, `Mathf`, `NodeTags`, `PackageLock`, `PackageManager`, `PackageRestorer`, `PhysicsQueries`, `PhysicsQueries2D`, `ProjectShare`, `SteamExport`
- `unity_import`: `ResourceImporterUnityAsset`, `ResourceImporterUnityAudioMixer`, `ResourceImporterUnityMaterial`, `ResourceImporterUnityScene`, `UnityProjectImport`
- `virtual_camera`: `CameraBrain2D`, `CameraBrain3D`, `PixelPerfectCamera2D`, `VirtualCamera2D`, `VirtualCamera3D`
- `visual_shader`: `GraphBlackboard`, `GraphFloatingPanel`, `GraphInspector`, `GraphSearchPopup`, `VisualShaderNodeParticleAge`, `VisualShaderNodeParticleAttractPoint`, `VisualShaderNodeParticleDrag`, `VisualShaderNodeParticleForce`, `VisualShaderNodeParticleOverLife`, `VisualShaderNodeParticleTurbulence`, `VisualShaderNodeParticleVortex`, `VisualShaderNodeVFXBlock`, `VisualShaderNodeVFXCollisionPlane`, `VisualShaderNodeVFXCollisionSphere`, `VisualShaderNodeVFXConformToSphere`, `VisualShaderNodeVFXGravity`, `VisualShaderNodeVFXKillBox`, `VisualShaderNodeVFXKillSphere`, `VisualShaderNodeVFXLinearDrag`, `VisualShaderNodeVFXSetAlphaOverLife`, `VisualShaderNodeVFXSetColorOverLife`, `VisualShaderNodeVFXSetPositionBox`, `VisualShaderNodeVFXSetPositionCircle`, `VisualShaderNodeVFXSetPositionCone`, `VisualShaderNodeVFXSetPositionSphere`, `VisualShaderNodeVFXSetSizeOverLife`, `VisualShaderNodeVFXTurbulence`, `VisualShaderNodeVFXUpdateAge`, `VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical`
- `weather`: `SurfaceWeather`
- `yaml`: `EditorInspectorPluginYAML`, `ResourceImporterYAML`, `YAML`, `YAMLEditorPlugin`, `YAMLParseResult`, `YAMLResource`

</details>

## Merged on 2026-12-30 (test bundle 90)

A twenty-third tested bundle (#1028; Linux PC suite 2744/2744 with 3 skipped, every step that needs no mouse or Windows passed, a converted Unity game no worse than before; cloud mono build, JustAMCP, Unity tests, the camera stack test, a UI Toolkit compile test, a lifecycle test without leaks, `template_release`, single compilation unit build, a Windows MinGW build with `d3d12=yes` and the web templates, also WebGPU and C#, passed). Not checked on the PC: creating projects in the project manager, the package manager dialogs, the key overwrite question, the desktop-only texture warning, the step-down of the quality level, DLSS, the two-instance lag compensation check, online templates and the movie writer.

- **WebGPU web template** (#938, experimental, never the default). A separate web template with `webgpu=yes`; the export picks it for projects that use the WebGPU renderer.
- **Automatic step-down of the quality level** (option, off by default, #976) and **worker groups that wake fewer threads** (#975, with a fix for a rare free of a group that was still in use).
- **Camera stack** (#985, with its cost options) and the Unity import and runtime line up to #984 (#964 to #984).
- **Code review fixes.** Defaults for existing projects are back at the Godot 4.8 values (#992), the package update swaps the folder safely (#993), Strip Unused reads C# files (#990), remote control binds to loopback in the editor and MCP clients cannot change their own access settings (#994), the key overwrite question (#987), the lazy start of the input manager (#991), a class name check in the Project Checker (#996), smaller fixes (#977 to #981, #986, #988, #989, #998, #1000, #1005, #1006) and new Web presets with Compress Download on (#971).

## Merged on 2026-12-30 (test bundle 91)

A twenty-fourth tested bundle (#1044; Linux PC suite 2761/2761 with 3 skipped in three runs, async shaders, class names, lock-free object lookup, camera fixes and a converted Unity game checked on the RTX 5090 and the AMD iGPU; cloud mono build, JustAMCP, Unity tests, lifecycle and camera stack tests, single compilation unit build, a Windows MinGW build with `d3d12=yes`, web templates including WebGPU and C#). Not tested on the PC: a real slim web build with progress and cancel, the wrapped export notice, the `SHADOWED_FORK_CLASS` warning in the editor, GDScript using a C# `GlobalClass` of the same name, new projects through the project manager, browsers and Android for async shaders.

- **Async shader compilation and warm-up** (#1001, from #152, #173, #499, #512). Project setting `rendering/shader_compiler/async_compile/enabled`: off for existing projects (they behave as before), on with the Placeholder mode for new Forward+ and Compatibility projects. Includes the `ShaderWarmup` node and loading screen and PSO tracing.
- **Own classes win over fork-only classes** (#1003). A project's `class_name`, inner class, preloaded constant, C# `[GlobalClass]` or autoload with the name of a GodotN-only class wins and shows a warning. Names of upstream classes still give the error. The list is `core/object/fork_classes.h`, generated by `tools/godot-noa/gen_fork_classes.py`.
- **Lock-free object lookup** (#1016): `ObjectDB::get_instance` no longer takes a global lock, so threads that call through `Callable`s scale better.
- **Web templates.** Slim web templates carry a manifest and the export checks it against the project (#1007); the Web preset gets a Template Size option Auto / Full / Slim (#1009).
- **Camera.** A camera environment with a canvas background clears its target (#1008); 3D camera overlays can skip base lighting and use their own MSAA (#1013); long export dialog notices wrap (#1014).
- **Unity import and runtime line up to level 136**, including the camera stack trace and probe, Sprite Mask, mouse messages, quit order and coroutine rules, Animator controllers, canvas layers, TextMeshPro and Light2D settings.
- **Small fixes.** MCP "tool is disabled" messages name the setting that enables the tool, the build inspector test no longer depends on the system language, the single compilation unit build compiles again.

## Merged on 2026-12-30 (test bundle 92)

A twenty-fifth tested bundle (#1058; Linux PC suite 3 x 2774/2774, all builds and startup checks exit 0, the async shader safety net, the C# shutdown guard, the Low shadow cap and the camera probe checked, a converted Unity game no worse than before; cloud mono build, JustAMCP, Unity tests, lifecycle tests including windowed runs, single compilation unit build, a Windows MinGW build with `d3d12=yes`, web template). Not tested on the PC: native Wayland paths, a naturally mismatching GodotSharp set, async shader timings without foreign load.

- **Async shader safety net** (#1045). `rendering/shader_compiler/async_compile/timeout_seconds` (default 10, 0 = off): an object that waits longer than that in drawn time for its async shader is built as if its mode were Wait, with one warning naming the shader. `RenderingServer.get_pending_shader_info()` lists what is pending; `log_pending` prints it every 2 s.
- **Safe C# shutdown** (#1040). A GodotSharp that does not match the engine binary (missing wrapper classes) no longer crashes at shutdown; a warning names the class. The lifecycle test now also runs windowed.
- **Low quality level caps the sun shadow distance** at 100 m (#1036, `RenderQuality.shadow_distance_cap`).
- **Camera stack probe** shows the 3D view volume, layers and lights (#1046).
- **Unity import and runtime line up to level 146** (#1043, #1048).
- **Tools and tests.** `tools/godot-noa/check_fork_classes.sh` fails when `core/object/fork_classes.h` is stale (454 classes now); PlayerPrefs at quit test (#1041); frame cost variants (#1021); multicore docs (#1032).

## Merged on 2026-12-30 (test bundle 93)

A twenty-sixth tested bundle (#1097; Linux PC suite 3 x 2794/2794, all builds including the `disable_3d` template exit 0, camera stack in all renderers and 2D-only, templates windowed on the RTX 5090 and the AMD iGPU).

- **3D project templates and starters** (#48, #53), **new-project defaults** such as the ubershader setting (#1052, with a test), and a written **agent guide** for new projects (#1063).
- **Server/Docker export** (#1056): Dockerfile, Compose file and health check from the export. The container itself was not run on the PC.
- **Unity import and runtime line up to level 149** (#1057, #1054).
- **Meadow Kit fixes** (#1055), **warm-up and start-up changes** (#1050, #1053), project checks and `describe` output (#1060, #1062), physical core count on Windows and macOS (#1061, not run there), camera stack without 3D (#1064).
- **`disable_3d=yes` builds work again.** SCons no longer loops forever in `sort_module_list` (it raises an error that names the modules); `trenchbroom`, `shader_warmup` and `texture_upscale` are left out without 3D.
- **Tools and tests.** `core/object/fork_classes.h` regenerated; tests for the new-project defaults and the agent guide.
- **Known, not blocking:** Compatibility trees of the Meadow Kit are darker than in Forward+ (fix in #1096); the warm-up hold ends early at very high frame rates.

## Merged on 2026-12-31 (test bundle 94)

A twenty-seventh tested bundle (#1106; Linux PC suite 3 x 2806/2806, all builds including `disable_3d` and the C# editor exit 0, `check_slim_build.py`, Unity 159 and a second real Unity project without script errors).

- **Unity import and runtime line up to level 159** (#1090). Import errors are back at the pre-158 level and the collider change that was wrong in 158 is removed.
- **Puppeteer 0.26.1** (#1094, contains #1088, #1077, #1071, #1072): 23 test suites, mouth width presets, notes, motion preview, comparison window; only the newest ZIP is shipped.
- **Project Checker** (#1078, 14 cases), **terrain_layers** (#1074, checked in all renderers), **Level Kit 1.1.0**, **Meadow Kit 1.0.1** (#1096: Compatibility trees as bright as Forward+; the veil costs about 5 ms per frame in Compatibility on an AMD iGPU at 2560x1440).
- **Memory cleanup** (#461, C# part checked with the PlayerPrefs and lifecycle scripts), **community batch 6** (#1073), **start page source** (#1069).
- **Warm-up hold** ends at its time limit (about 3000 ms) at high frame rates too (#1099).
- **Not tested:** Docker container run, Windows and macOS, Adreno phones, gamepad, package install by click, the Forward+ veil cost.

## Merged on 2026-12-31 (test bundle 95)

- C++20 is now the default language standard (`cpp_standard=20`); `cpp_standard=17` remains as a fallback. Verified with GCC; clang 23 editor builds are not supported yet.
- Level Kit 1.2.0 (scripted modelling), thermal_kit 1.1.3, community batch 7 (VehicleWheel, glTF MultiMesh, Metal), test-run cleanup fix.
- Compatibility renderer: sRGB fixes (weather, decals, night sky, surface layers); strand hair: area lights and multiple scattering; raytracing fallback look.
- Mesh export codec, memory work (trim after scene change), packed_math per-operation thresholds, CPU feature levels (`--cpu-level`), VRAM compression for mobile export, BBMesh GPU select (desktop only), external platform template.

## Merged on 2026-12-31 (test bundle 96)

- Surface state and snow: a shared per-surface state map (wetness, snow depth) with GPU and CPU backends, off by default. Known limit: on weak GPUs a very long catch-up in one frame (1000+ `advance()` steps) can lose the Vulkan device; a fix that bounds the work per call follows.
- Terrain and foliage read the surface state map: `BBTerrain` and `BBTerrainFoliage` show prints, wet ground, water and snow, and plants lie down in trodden lanes, when a `SurfaceStateMap` is in the scene (`use_surface_state` on both nodes, default on; no map or no module means the old shader and the same picture).
- New optional packages: Precipitation Kit, Astronomy Kit, Water Flow Kit, Fluid Kit; Puppeteer 0.27.0, Meadow Kit 1.0.2; wind_kit 1.0.3 and decal_kit 1.2.5 follow the surface state changes.
- Terrain and water improvements; Docker server template with a glibc fallback.

## Merged on 2026-12-31 (test bundle 97)

- Sun shadows: optional receiver plane bias (off for existing projects), contact shadows per quality level (not at Medium), and an optional static shadow cache for lights and casters that do not move.
- Occlusion culling guard (pauses occlusion when it costs more than it saves), render lists built in parallel, path tracing radiance cache stage 2 (off by default).
- Nested CanvasGroups (a back buffer per nesting level); mobile fp16 switch (default unchanged); Docker compose fixes; Meadow Kit 1.0.3; COPYRIGHT notices.
- Known performance notes: the static shadow cache costs a little on integrated GPUs in light scenes, contact shadows are expensive at High on integrated GPUs.

## Merged on 2026-12-31 (test bundle 98)

- Surface state: `advance()` now bounds its GPU work (catch-up steps per frame, flush and read-back in slices), which fixes the Vulkan device-lost on integrated AMD GPUs during long catch-ups. BBTerrain and BBTerrainFoliage can read the surface state map (`use_surface_state`, default true; no map means the original shader).
- Clang 23 editor builds with tests work again (casts in the Unity import module, doctest `__COUNTER__` only when tests=yes).
- Export: pack method 5 puts small text-like files into shared blocks; optional GDScript string obfuscation (`gdscript/obfuscate_strings`).
- Puppeteer 0.28.5: own chain physics, speech cues, lip track and calm idle.

## Merged on 2026-12-31 (test bundle 99)

- Shadows: optional far directional split reuse (`reuse_far_splits`, off by default, works next to the static shadow cache); the static shadow cache now keys on the triangle count of static casters (limit 100000 per 512x512 pass), so cheap scenes stay off and heavy ones turn on.
- Light budget for many lights (off by default; at hundreds of small-range lights it can cost time on real GPUs), area light texture filter setting `accurate_texture`, God Rays and ambient occlusion post-process effects.
- Radiance cache probes up to 8 slots, which removes the empty cells seen on integrated GPUs.

## Merged on 2026-12-31 (test bundle 100)

- Clean-room rebuilds with their own tests replace the Blazium code of the bignum (clickertools), json_module, dotenv, jwttool, dotini, rcon, socketio, goap runtime, dotcsv and yaml modules; class names and interfaces are kept. DotCSV now reads numbers strictly, strips a BOM and writes null as an empty field. The goap editor debugger panel stays credited.
- CPU: the worker pool defaults to the number of physical cores (never fewer than min(logical, 4); `threading/worker_pool/max_threads` restores every logical core), small synchronous groups run on the calling thread (`threading/worker_pool/sync_group_inline_us`), PackedMath thresholds are set per operation class (sum/dot never thread on their own).
- Embree is built with AVX2 where the CPU supports it (+3.65 MB, 20 to 26 percent faster occlusion tracing; results of ISA levels can differ in the last bits, `GODOT_CPU_LEVEL=baseline` pins SSE2).
- Hardware: RenderQuality hardware summary (with `resizable_bar_reason`), `RenderQuality.get_memory_budget()` and a pipeline variant counter (`rendering/rendering_device/pipeline_cache/log_variant_stats`).
- Surface state: decal puddles read water from the map, a per-point wetness/snow query, a showcase scene; wet ground is slightly glossier only where a map exists. decal_kit 1.2.6. Opt-in photo preset with a photo room demo.

## Merged on 2026-12-31 (test bundle 101)

- BBMesh GPU culling (`rendering/bb_mesh/gpu`, off by default, Forward+ with a RenderingDevice): a compute shader picks the visible clusters and the color pass draws them with an indirect count draw; with the setting off nothing changes.
- Path tracing debug switches `rendering/pathtracing/debug/ignore_alpha_clip` and `dlss_rr_normals_f16` (both off by default), DLSS Ray Reconstruction documentation (the feature stays off), photo preset path tracing starting values, `device_allocated_bytes` in `RenderQuality.get_memory_budget()`.

## Merged on 2027-01-01 (test bundle 102)

- **Culling view** (**tool**). A second page "Culling" in the Frame Debugger tab counts per reason why objects were not drawn (layer mask, room culling, outside the view, far plane, visibility range, too small, occluded), draws the boxes of hidden objects in the colour of their reason, freezes the culling camera (and draws the frozen frustum) and shows the CPU occlusion buffer as a picture. Also scriptable as `CullingView`. Editor and debug builds only; nothing in exported release games. Works with all renderers. [CULLING_VIEW.md](CULLING_VIEW.md).
- **Realtime reflection probe budget** (**option**, off by default, on in new projects). Realtime probes (update mode Always) are redone in every frame in Godot. With `rendering/reflections/reflection_probe/realtime_budget_ms` and `realtime_max_per_frame` the engine renders the most important ones first (near the camera, long waiting) until the budget is used up, at least one per frame; `pause_in_path_tracing` stops them while ray or path tracing is on. In a software-rendered test with 7 probes a frame took 218 ms with all probes, 74 ms with 2 and 45 ms with 1 per frame (Forward+; Mobile and Compatibility scale the same); no GPU measurement yet. [PROBE_BUDGET.md](PROBE_BUDGET.md)
- **Reflection probe brightness matched to the local light** (**option**, off by default, on in new projects; Forward+ only). A probe shows the same brightness everywhere in its box. With `rendering/reflections/reflection_probe/match_local_light` a probe measures the ambient light around it when it is captured and dims its reflection where a surface receives much less light than that (a dark corner); mirror-like surfaces keep more than rough ones. In a software-rendered test a surface with an occlusion of 0.1 kept 0.10 of the reflection (before: 0.45 to 1.00, depending on the settings). Mobile and Compatibility are unchanged; SDFGI, BBLight and VoxelGI light is not part of a probe capture, so the match is skipped automatically on surfaces those light. [PROBE_LOCAL_LIGHT.md](PROBE_LOCAL_LIGHT.md)
- **Baked reflection probes** (**option**: new update mode Baked, nothing changes for existing probes; Forward+ and Mobile). A reflection probe can be baked in the editor (button **Bake Reflection Probe** in the 3D toolbar, or `ReflectionProbe.bake()`) and shipped as a file (`ReflectionProbeData`, BC6H 1.14 MB per probe for atlas 256 plus the phone size 128, or ASTC, or uncompressed). The file holds the already filtered roughness levels, so nothing is captured or filtered when the scene loads; it also stores the local light reference of `match_local_light`. The editor shows a hint when the bake is out of date. Compatibility captures instead; an atlas size without a baked variant captures too (a bake covers the desktop size and the mobile override). [PROBE_BAKED.md](PROBE_BAKED.md)
- **LOD Kit 1.2: tight impostor strips** (**package**, option on by default for atlases baked with 1.2). The impostor quad is drawn as eight strips that are only as wide as the silhouette of the object (baked per patch of four views; full width straight above or below, for tilted instances and below the horizon for hemisphere impostors). Only impostors of 64 px and more on the screen use the strips (`tight_min_pixels`); smaller ones keep the plain quad, because the strip mesh has 32 vertices. Cloud test on software Vulkan (pine, sparse canopy, floating island, 84 views filling a good part of the picture, Forward+, Mobile, Compatibility): the strips rasterize 43 % of the pixels of the full quad; against strips of the full width (same triangles) at most one pixel is lost. The first real-GPU run found single lost pixels that the cloud run had missed (silhouettes rendered too small for thin features); fixed. On the test PC (20000 trees, 1080p, Forward+) strips from 64 px take the iGPU from 68.2 to 62.5 ms and are not slower on the RTX 5090 (Forward+ 0.62 against 0.65 ms, Mobile 0.57 against 0.63 ms); 0 real cuts in 180 checks per renderer. `parallax_min_pixels` fades the parallax step for small impostors: automatic (24 px) for atlases baked with strips, off for older atlases so their scenes keep their picture; with it the iGPU is at 57.4 ms. Also: `show_area` and `debug_full_width_strips` debug switches and the `alpha_mips` option (off). The idea comes from the silhouette strips of a public article on tree impostors; no code was taken.
- **Parallax self shadow** (**option**, off by default; a quality level skips it on low). A parallax-mapped surface can shadow itself along the light direction. Measured worst case on an AMD iGPU with a fully lit wall at 1080p and 8 steps: about +2.2 ms in Forward+ and +1.6 ms in Mobile; negligible on an RTX 5090. Parallax mapping also uses derivatives now so the result is stable under minification.
- **Sun rays from the shadow map** (**option**): light shafts for the sun computed from the existing sun shadow map instead of a separate pass.
- **Android build fix.** Android builds below API 26 failed to compile because `mallopt()` is declared only from API 26; it is now looked up at run time, and memory trimming is kept on devices that have it.

## Merged on 2027-01-01 (test bundle 103)

- **Per pixel light of moving objects** (**option**: `rendering/lightmapping/lightmap_gi/per_pixel_probes`, off for existing projects, on for new ones; Forward+ only). Dynamic objects read the baked light probes of a `LightmapGI` per pixel from a 3D grid instead of one value at the centre of the object, so a long object or one on a light/shade border is lit differently along its body. [PROBE_GRID.md](PROBE_GRID.md)
- **Automatic lightmap probe placement** (**option**: `rendering/lightmapping/lightmap_gi/adaptive_probe_placement`, off for existing projects, on for new ones). Plain walls, floors and open space get probes twice as far apart as before (`adaptive_probe_plain_spacing`), corners and doorways finer (`adaptive_probe_levels`, default 2), every surface gets a probe a little in front of it, probes inside solid geometry are dropped and probes on surfaces are pushed off. Test scenes: 0.8x to 1.5x the classic probe count, ambient light in open space closer to a dense reference (error about halved). `adaptive_probe_max_count` (default 10000) stops a level from making too many probes and warns. [PROBE_PLACEMENT.md](PROBE_PLACEMENT.md)
- **Reflection probes tied to rooms** (**option**: `rendering/reflections/reflection_probe/room_isolation`, off for existing projects, on for new ones; Forward+, Mobile, Compatibility). With a `RoomCulling3D` in the scene, a reflection probe below a `Room3D` lights only the objects of its room, so it no longer shows through a wall into the next room. Rooms get 12 room bits that travel in the upper bits of the layer and reflection masks. [PROBE_ROOMS.md](PROBE_ROOMS.md)
- **BBMesh GPU path merges neighbouring clusters** (option `rendering/bb_mesh/gpu`, still off by default). Neighbouring selected clusters are drawn by one indirect draw instead of one each, which lowers the draw count; the CPU path stays the advice for strong GPUs and the GPU path for weak ones (measurements in BBMESH.md).
- **Cheaper sun rays** (**option**, off by default). The sun ray effect costs less per frame; see GOD_RAYS.md for the measured timings.

## Merged on 2027-01-02 (test bundle 104)

- **Puppeteer 0.28.7: own vowel detection** (**package**). The lip-sync vowel detector of the Puppeteer package was rewritten and is checked against the official test set; the docs say what it was checked on (one male voice, 3 of 5 vowels) and that women and children are untested. Older package versions stay in the catalog.
- **YAML parser fixes** (module `yaml`). The YAML reader follows the official YAML test suite more closely (tab rules, edge cases); the only known deviations are the cases Y79Y/000 and 565N.
- **Graphics level Low turns the per-pixel probe light off** (`rendering/lightmapping/lightmap_gi/per_pixel_probes`). With the level Low the option is skipped, so weak devices do not pay for it; a custom level keeps the project setting.

## Merged on 2027-01-02 (test bundle 105)

- **Supersample filter** (**option**). `rendering/scaling_3d/supersample_filter` replaces the bilinear downscale of a 3D scale above 1.0 with a four-tap rotated grid. Off by default. Measured on the test PC at scale 1.5: thin-wire shimmer (relative standard deviation of the summed wire darkness over 12 panning frames) 2.9 % to 1.6 %, wires about 48 % darker, cost +0.7 ms (Forward+) and +0.5 ms (Mobile) on an AMD iGPU at 1280x720 window. See [SUPERSAMPLE.md](SUPERSAMPLE.md).

## Known limits

- **Platforms.** Most work was built and checked on Linux (x86_64) with Vulkan, in a cloud container with software Vulkan (lavapipe) and on one Linux PC with an RTX 5090, an RTX 3080 and an AMD iGPU. Windows, macOS, Android, iOS and Web are mostly untested for the fork's own features; entries that say otherwise name their platform. ARM64 builds are not in `master`, and there is no console port, only the neutral layer described under [Platform services and console preparation](#platform-services-and-console-preparation).
- **Not yet tested in the GUI:** the "Slim Template" source path set in the export dialog and its Cancel button ([SLIM_EXPORT.md](SLIM_EXPORT.md)).
- **Path tracing** is documented as work in progress and needs Vulkan ray-tracing pipelines; DLSS parts are Windows-only and need NVIDIA's runtime files, which are not in the repository.
- **Community fix batches 2, 4 and 5** came in untested (see [Fork basics](#fork-basics)).
- **Visual script, import and graph tools** are first versions; the Unity importer converts a subset and reports the rest.
- Some documents in `docs/godot-noa/` are German and some still describe the state of an earlier stage.

## Changes from upstream 4.9-dev that existing projects can notice

- **LOD levels of imported meshes can differ from 4.8.** Upstream `master` added `SIMPLIFY_ERROR_CLAMPED` to the mesh simplifier call in `importer_mesh.cpp` (`simplify_options |= SurfaceTool::SIMPLIFY_ERROR_CLAMPED`), which 4.8 does not have. GodotN did not change it. The meshoptimizer library is the same version (1.3) as in 4.8. In one test project 176 of 491 surfaces got other LOD levels, with no visible damage. Games with a long view distance should be looked at once after the first import.
- **Imports rewrite `.import` files.** Every `.import` file of a texture gets the new line `export/lower_resolution=0` (GodotN's option "Lower texture resolution"), which shows up once as a change in version control.
- **Deprecated calls are listed before opening** (**default**, part of "Check Compatibility"). `.gd`, `.cs` and text scenes are searched for members the class reference marks as deprecated, shown with file and line as hints (not a type check). [COMPATIBILITY.md](COMPATIBILITY.md)
- **Defaults that were changed back to Godot 4.8 for existing projects.** `rendering/lightmapping/lightmap_gi/max_visible_lightmaps` is 8 (Godot 4.8 hard-codes 8); new Forward+ and Mobile projects created without a template and the two 3D project templates set 16 (the 2D template sets 8 explicitly, as 2D has no lightmaps; a new Compatibility project sets nothing). `physics/jolt_physics_3d/limits/temporary_memory_buffer_size` is 32 MiB; new projects set 64 MiB. `GPUParticles3D.distance_reduction` is off in the class, so a scene file without the property loads as off and the particle limit (`rendering/particles/budget/max_particles`, 1,000,000) cannot thin its systems; a `GPUParticles3D` added in the editor starts with it on (the distance reduction itself also needs `rendering/particles/distance_reduction/enabled`, which is off). With `debug/settings/crash_handler/write_report` off the game no longer creates `user://crash_reports` or deletes old reports at start. Still on for existing projects and not changed here: `rendering/particles/draw_living_only/enabled` (same picture), `rendering/limits/forward_mobile/merge_identical_instances`, the raised Jolt body, pair and constraint limits, `write_report` itself.
- **No way back.** A project opened with GodotN should not be opened with Godot 4.8 again. Settings of 4.8 such as the Android SDK path are not taken over.

## In testing (not in `master` yet)

Open pull requests that are not in the bundle above, for example hair multiple scattering (#672, #675), BBMesh/BBLight follow-ups, FSR rounding (#732), the next test bundle and some postponed work (RPG Maker import, #23 and #26, is postponed on purpose). They are **not** part of the list above, and nothing here is a promise. Find them under [Pull requests](https://github.com/Noa3/Godot-Noa/pulls).

- **C++20** (default, option; open pull request): the engine and bundled libraries build with C++20 instead of C++17; `scons cpp_standard=17` is the way back. Checked with GCC, mingw, emsdk and the Android NDK; not checked with MSVC or Apple Clang. No code uses C++20 features yet. Upstream has an open pull request for the same switch (godotengine/godot#100749). [CPP20.md](CPP20.md)
- **Parallel scene loading** (option, off in existing projects, on in new projects): project setting `application/run/parallel_scene_loading`. `change_scene_to_file()` and the main scene load with everything they reference on all worker threads at normal priority instead of one resource after the other; the loader's own tasks were low priority and could only use 30 % of the pool. Measured in the cloud on 4 cores without a GPU: 1.5x to 1.6x faster for a generated scene (96 textures, 48 meshes, 96 scripts); On the PC (32 cores, real window) a scene change is about 1.5 to 1.6 times faster with a cold file cache; warm is within noise. Resource scripts' `_init()` and script `ResourceFormatLoader`s then run on a worker thread. It used to hang in 2 to 7 % of starts when scripts `preload` scenes (cloud, 4 cores); the cause was two bugs in the resource loader and the worker thread pool, both fixed (0 hangs in 1998 starts in the cloud and in 999 on the PC); see [SCENE_LOADING.md](SCENE_LOADING.md).
- **Load order file for exports** (option; not merged yet): run a game with `--record-load-order <file>`, set the export option `Godot Noa > Load Order File`, and the pack stores the files in the order the game asked for them (test project: 95 jumps in load order down to 1). Without the option nothing changes. Helps slow disks; on an SSD the gain is small and not measured. See [SCENE_LOADING.md](SCENE_LOADING.md).
- **Asynchronous shader compilation** (option, off in existing projects, on in new Forward+ and Compatibility projects; open pull request, integration of #152, #173, #499, #512): project setting `rendering/shader_compiler/async_compile/enabled` is the master switch. With it off the engine compiles shaders as before in every renderer. With it on, `async_compile/mode` decides what a surface does while its shader compiles: wait (0, the default of the setting), hide it (1) or draw it with a plain placeholder material (2); `GeometryInstance3D.shader_compile_mode` overrides it per object. New projects get `enabled = true` and mode 2. The Compatibility renderer (desktop GL, GLES, WebGL 2) also hands all variants of a shader to the driver together when it has `GL_KHR_parallel_shader_compile`. Mobile ignores it. Measured only on the software driver (longest frame with an empty cache: Forward+ 11.7 s -> 1.5 s, Compatibility 12.6 s -> 0.8 s to 1.3 s); real GPUs, Android and Firefox/Safari are untested. Forward+ also has a safety net: an instance that stays hidden or a placeholder for longer than `async_compile/timeout_seconds` (default 10, 0 = off) waits for its shader like mode Wait and one warning names the shader, and `RenderingServer.get_pending_shader_info()` lists what each pending instance waits for (open pull request on top of the async shader integration). [ASYNC_SHADERS.md](ASYNC_SHADERS.md)
- **Shader warm-up and PSO trace** (module `shader_warmup`, option; same pull request): a `ShaderWarmup` node and a `ShaderWarmupScreen` loading screen draw one copy of everything the next scenes use in a hidden viewport and wait until the shaders and pipelines are ready; `PSOTrace` records what a game really used (`.psotrace`, debug and editor builds only) and the warm-up and the Shader Baker read it. `rendering/shader_compiler/shader_baker/leave_out_rare_variants` (off) leaves the rarely used shader group out of the baked pack. Measured on the software driver: first frame 57 s -> 66 ms (Forward+). Untested on real GPUs, in Compatibility, and in a release template. [SHADER_WARMUP.md](SHADER_WARMUP.md)
- **Web start-up and crash messages** (**default**; not merged yet). The web page now says what is wrong instead of staying on the progress bar or on a frozen canvas: a browser that cannot compile the game's WebAssembly (too old, or out of memory while starting), a crash after the start, a lost WebGL context (a reload button replaces `alert()`, which embedded pages block), and a thread-enabled export on a server without the isolation headers. Checked in Chromium, Firefox 162 and WebKitGTK in the cloud, plus a Chromium phone emulation; no real phone or Safari. [WEB_COMPAT.md](WEB_COMPAT.md)
- **Web export defaults** (**new projects**; not merged yet). New Web presets start with `Compress Download` on (gzip of the wasm and pck, unpacked by the page; presets saved earlier keep their value), and the export dialog warns when only desktop texture formats are set, because phones then decompress every texture on the CPU. Checked: the option runs in Chromium, Firefox 162 and WebKitGTK; the warning text only in the editor build. [EXPORT_SIZE.md](EXPORT_SIZE.md)
- **Web templates without LTO** (**default**; not merged yet). `lto=auto` now means none for the web platform (upstream: thin), and `build_slim_template.py` builds web templates without LTO. Measured on the web template (optimize=size, cloud, Chromium with software GL): thin 2.7 % larger than none and not faster, full 2.3 % smaller raw and equal after gzip/brotli, 3 more minutes of linking, no frame time difference in a sprite and a cube scene. Heavy native paths (physics, particles) and real GPUs are not covered. `lto=thin` and `lto=full` still work.
- **Camera stack** (**module** `camera_stack`; not merged yet). Unity's camera stacking in 2D and 3D: a `CameraStack` node under the base camera with a list of `CameraOverlay` entries. Each overlay is another camera with its own cull mask, field of view or zoom and (3D) environment, drawn on top of the base view in list order. Nothing is created without overlays. Imported URP stacks (`cameraStack`) become a `CameraStack`, and scripts can change the list at run time. Overlay depth is always cleared. [CAMERA_STACK.md](CAMERA_STACK.md)
- **Slim web templates carry a manifest; the export checks it** (**tool**; not merged yet). `build_slim_template.py` writes `godotn_template.json` into the web template zip (what the template leaves out). Exporting a Web preset with such a template scans the project and stops with the class, feature or part names when the project uses something the template lacks, instead of a page that fails in the browser. Stock templates are not checked. [SLIM_EXPORT.md](SLIM_EXPORT.md)
- **Web Template Size option** (**option**; not merged yet). The Web export preset has `Template Size`: Full (stock template; presets saved earlier), Slim (builds a template with only the engine parts the project uses, during the export, with source, SCons and Emscripten; kept in the editor cache) and Auto (new presets: uses a slim template already built, otherwise the stock one, never builds). Uses the same code and cache as the desktop Slim Template option; the manifest check of the previous entry applies. [SLIM_EXPORT.md](SLIM_EXPORT.md)

- **Ubershaders off on Adreno 6xx phones** (**new projects**, Mobile renderer). Upstream turns ubershaders off for one Adreno compiler version; new GodotN projects (setting `rendering/rendering_device/driver_quirks/ubershaders` = Auto) do it for the whole Adreno 6xx family (Galaxy A52 class), existing projects keep upstream's rule. For all projects: after 8 failed ubershader builds, or three starts in a row that ended during one (Qualcomm only), they are turned off for that GPU, driver and engine build, for 14 days. Their shader variants are then not compiled either. In a cloud test (lavapipe, 12 new materials) a 3D scene appeared in 8.0 s instead of 35.6 s, but changes of light or fog during play hitched longer (7 s instead of 0.5 s). Not measured on a phone. [ADRENO.md](ADRENO.md)
- **Camera background** (in testing; not merged yet). Unity's camera *Clear Flags* / URP *Background Type* as one setting on `Camera3D` and `Camera2D`: `background_mode` (Inherit, Sky, Color, Keep) and `background_color`. The default `Inherit` is the old behaviour. The Unity import sets it from `m_ClearFlags` and `m_BackGroundColor`. [CAMERA_BACKGROUND.md](CAMERA_BACKGROUND.md)

## How to keep this file current

Every pull request that adds, changes or removes something a user can notice adds or edits **one entry** here, in the same pull request:

1. Put it in the section that fits (or add a short section). One or two plain sentences, English.
2. Start with the **name in bold** and name the **status tag** (default, new projects, option, module, package, tool).
3. Link the page under `docs/godot-noa/` if there is one. Put the pull request number only where it helps to find the code.
4. State a number only with its conditions (where it was measured, what was compared) and link its source. No number without a source.
5. Say honestly what is untested, what is third-party code (and its licence), and what upstream already did.
6. Do not describe upstream's own 4.9-dev work as ours.
7. Work that is not merged yet goes to "In testing" and moves up when it is in `master`. Do not list something as available before.
8. Keep pictures small (about 1000 px wide, under 200 KB) in `images/changes/`, only from our own scenes, no screenshots of the desktop or of other people's projects. Name the picture after what it shows.
