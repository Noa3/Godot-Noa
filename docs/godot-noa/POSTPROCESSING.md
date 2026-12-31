# Post-processing and visual effects

Goal: effects such as vignette, chromatic aberration or film grain can be clicked together in the editor and blended per volume in the scene. Custom effects, shaders and particles are built in a visual editor. Whatever a game does not use stays out of the build.

## What Godot has today (checked against the code, 4.9-dev)

| Building block | State |
|---|---|
| `Environment`, `CameraAttributes` | Tonemapping, glow, SSAO, SSIL, SSR, depth of field, exposure, colour correction. Deep in the renderer (`servers/rendering/renderer_rd/effects`). |
| `CompositorEffect` | Script hook on the RenderingDevice (five places in the frame), Forward+ and Mobile only. No ready-made effects, no blending of several sources. |
| `VisualShader` (`modules/visual_shader`) | Modes Spatial, CanvasItem, Particles, Sky, Fog. No mode for post-processing. The editor is already a usable shader graph (groups, parameters, varyings). |
| Particles | `GPUParticles2D/3D`, `CPUParticles`. Particle nodes in VisualShader: box, ring, sphere and mesh emitters, cone velocity, acceleration, emit (sub-emitter), random. |
| Volumes | None (only `FogVolume`). |

## Where the boundaries lie

| Layer | Content | Why there |
|---|---|---|
| **Engine core** | Interface (`CompositorEffect`), tonemapping, anti-aliasing, upscaling, exposure, glow, SSAO/SSR | Sits deep in the renderer and runs in every 3D game. A module for it would cut the renderer apart. |
| **Module `post_process`** (can be disabled) | Volumes, profiles, the built-in effects (vignette, chromatic aberration, film grain, more later) | Games without these effects build with `module_post_process_enabled=no`: then there are neither classes nor shaders in the export. |
| **Built by the user** | Custom effects, shaders, particle systems | Visual editor, as resources in the project. The export contains only what the project uses. |

Rule for new effects: what only post-processes an image and needs no renderer internals goes into the module. What changes the renderer's flow (for example a new G-buffer) belongs in the core.

## What the module provides

1. **Volumes and built-in effects:** `PostProcessVolume3D` (global or box with blending, priority, weight), `PostProcessProfile` with `PostProcessVignette`, `PostProcessChromaticAberration` and `PostProcessFilmGrain` (plus `PostProcessLocalExposure`, `PostProcessMotionBlur` and `PostProcessDepthOfField`, see below). One compute pass as a `CompositorEffect` after the transparent objects, before tonemapping. A singleton `PostProcess` switches them on and off (a game's options menu).
2. **Editor preview and gizmo:** a "Post-Processing" switch in the 3D view toolbar (on or off, remembered per project). The scene's volumes then act in the editor's 3D views, not only in the game. `PostProcessVolume3D` shows its box, the blend-out area and handles for resizing.
3. **Custom effects built visually:** `PostProcessShaderEffect` in the profile. The effect is a shader of the new kind `post_process` (VisualShader mode "PostProcess" or text with `shader_type post_process;`). It runs as a per-pixel compute pass after everything, also after glass, water and particles, before tonemapping. `COLOR` is the image so far (linear, HDR) and is written back. Also readable: `UV`, `SIZE`, `TIME`, `DEPTH`, `LINEAR_DEPTH`, `VIEW_POSITION`, the matrices and `COLOR_TEXTURE`/`DEPTH_TEXTURE` (can be sampled anywhere, for blur and outlines). Several effects run one after the other in profile order and each sees the result of the previous one (ping-pong between two buffers). `intensity` blends between the image before and after the shader. A new effect in the editor contains a VisualShader that passes `COLOR` through; the user builds the effect between the "Color" input and the "Color" output. Parameters are blended between volumes by weight.
   Why a new shader kind: the first attempt (a spatial shader as a full-screen quad) read the screen copy Godot makes before the transparent objects. Glass, water and particles were overwritten, and several effects did not build on each other (confirmed in code and test). The core change is small and follows the `texture_blit` example: one entry in the shader lists, one line per renderer table; the template and driver live in the module. The quad method was removed.

Planned: more particle graph nodes (turbulence and noise fields, collision, trails, force nodes, templates for fire, smoke, sparks); downloadable profile templates ("Cinema", "Retro", "Dream"); `RenderQuality` switching expensive effects off at low levels.

## Local exposure (`PostProcessLocalExposure`)

For images with a very large brightness range (dark room next to a sunny street): bright areas are darkened and dark ones brightened, depending on how bright their surroundings are compared with the average of the whole image. This is local tonemapping, only without changing the renderer, so it lives in the module.

- Flow (all compute, before tonemapping, before the other effects): 1) the image is reduced to a map of log2 brightness (one texel per 8×8 pixels), 2) the map is blurred twice (horizontal, vertical), where texels of strongly different brightness count less (edge protection against halos), 3) a reference value (average of the map) is formed, 4) each pixel is exposed by `-(local - reference) * strength` stops, limited to `max_stops`. The map has only one texel per 8×8 pixels; when reading per pixel, the four nearest texels count by their similarity to the pixel's own brightness (bilateral upsampling with the unsmoothed map). So an edge between light and dark stays pixel-sharp, and no bright line 5 to 6 pixels wide appears along walls and roof edges. Measured on the test image (ratio with/without the effect along the edge): about 8 pixels of transition before, 0 now. `edge_preserve`=0 reads the map as a simple bilinear filter again.
- Settings: `shadows` (how strongly dark areas are lifted), `highlights` (how strongly bright areas are darkened), `max_stops`, `blur_radius` (reach of the "surroundings" as a fraction of image height), `edge_preserve`. Defaults are mild. `intensity` fades the effect in and out (and across volumes).
- Off while no volume with this effect reaches the camera. Existing projects look unchanged. Intensity 0 costs nothing (no pass runs).
- Darker than 2^-7 (about 0.008) no longer counts towards the average, so pure black (empty sky, letterbox) does not pull the reference down.
- Measured in the cloud (lavapipe, 960×540, test image with a bright and a dark area, same stripe pattern): mean bright/dark without the effect 244/41, with default values 226/60, with `shadows`=`highlights`=1 and `max_stops`=4 139/133. At these extremes a halo is visible at the edge (wide without edge protection, only a narrow line with `edge_preserve` 0.6). Frame time cannot be measured (software Vulkan); measure on a PC.
- Mobile renderer: works (intermediate images, `luminance_multiplier`); the exposure reads and writes in colour-buffer units like the other effects (the gain cancels out; only the brightness map scales up). Checked on software Vulkan, test image as above: Forward+ 226/60, Mobile 225/56 (Mobile holds no values above 2, so very bright areas are already clipped before the effect; that is the small difference).
- Flicker: the reference value is the mean over every texel of the map (no grid a small bright spot could slip through). Measured: a bright spot (0.4 units, brightness 30) travels through the image over 120 frames; a fixed image region changes by at most 0.01 stop (8 bit) from frame to frame, in Forward+ and Mobile. Temporal smoothing was therefore not needed.
- Banding in Mobile: Mobile's colour buffer has 10 bit linear (Forward+: 16-bit float). In the dark its steps are about three 8-bit steps wide after the sRGB curve; when the effect lifts shadows they become visible (diamond pattern, especially at 2.5× brightening). The effect therefore adds noise of half a buffer step (triangular distribution, new each frame) before the gain, only in Mobile and only where it brightens; where nothing is brightened, the image is unchanged. This blurs the step edges (test gradient: 10 instead of 59 distinct values without noise against 50 with), but does not make the gradient as smooth as in Forward+ (36 values), because noise after quantisation can only hide the steps. A real fix needs a more precise colour buffer in Mobile (affects the whole engine, not part of this effect).
- Limits: the reference value is the average of the whole image, not the camera's exposure (`CameraAttributes`). The two can be combined; automatic exposure acts afterwards. There is no temporal smoothing: at a camera cut the effect acts at once (intended). Compatibility renderer: no compositor effects, the effect is skipped.

## How to use it

1. Put a `PostProcessVolume3D` in the scene and set `profile` to "New PostProcessProfile".
2. Add the effects you want in `overrides` (every effect has `active` and `intensity`).
3. Custom effect: add a `PostProcessShaderEffect` to `overrides`. Its `material` points to a VisualShader (mode PostProcess) that passes `COLOR` through; in the shader editor insert nodes between the "Color" input and the "Color" output. As text: `shader_type post_process; void process() { COLOR.rgb = 1.0 - COLOR.rgb; }`.
4. For an area instead of the whole scene, turn `global` off and set `size` and `blend_distance`. The camera blends in softly at the edge over `blend_distance`. If volumes overlap, the higher `priority` wins.

```gdscript
var volume := PostProcessVolume3D.new()
var profile := PostProcessProfile.new()
var vignette := PostProcessVignette.new()
vignette.intensity = 0.5
profile.add_override(vignette)
volume.profile = profile
add_child(volume)
```

Player option: `PostProcess.enabled = false`. For the whole project: project setting `rendering/post_process/enabled`.

## Limits

- The built-in effects and `post_process` shaders need Forward+ or Mobile (the Compatibility renderer has no compositor effects). There they are skipped, with a warning. A replacement for Compatibility would be a separate path through `canvas_item` and is not promised.
- Depth (`DEPTH`) is the raw depth-buffer number, `LINEAR_DEPTH` the distance in front of the camera. Transparent objects write no depth; the depth behind them applies. Normals are not available in version 1.
- Editor preview only in the 3D views (not in the 2D tab, not in material previews).
- The effects run before tonemapping (linear, HDR). That suits these three effects; film grain after tonemapping is noted for later.
- There are deliberately no duplicates of `Environment` effects (glow, DoF, colour correction).
- The Mobile renderer deliberately creates its colour buffer without storage support (this is not due to the graphics card). The passes there therefore work in two own intermediate images and draw the result back into the colour buffer with a raster copy at the end. Mobile also stores colour divided by a factor (`luminance_multiplier`, usually 2, because the format holds no values above 1); the shaders scale up when reading and down when writing, so `COLOR` is the real colour in both renderers. Checked on software Vulkan: the same values as Forward+ (difference at most 1/255).
- XR/multiview is planned through a per-view loop, but untested.

## Interaction with other work

- **Path and ray tracing:** compositor effects run on the finished colour image. A denoiser must run before them, otherwise film grain is not noise but gets smeared.
- **Quality levels** (`RenderQuality`): effects are to be attached to the levels; until then the game controls it itself.
- **Slim export:** the module can be disabled like any other. An entry in the build profile (detection "project uses no volumes") comes once the classes are fixed.

## Ambient occlusion in a volume (`PostProcessAmbientOcclusion`)

The occlusion itself stays in the renderer (SSAO and GTAO, `Environment.ssao_*`, Forward+ only); only the control moves into post-processing. A volume can then change method, radius, strength, power and direct-light share, for example tight, strong occlusion in a cave and none outdoors. Blending and priority as with the other overrides.

- Mechanics: while a volume with this override reaches the camera, the camera renders with a copy of its `Environment` (from `Camera3D.environment`, otherwise from the world). In the copy, the occlusion values are shifted from the `Environment` value towards the override value by `intensity` times the volume's weight, volumes with low priority first. The copy is set directly on the RenderingServer (`camera_set_environment`); nothing changes on the camera node and nothing is saved. A volume with the override turns occlusion on if the `Environment` has it off. Changes to the `Environment` and a change of `Camera3D.environment` are followed.
- The method is not blended: that of the volume with a share of 0.5 or more applies.
- Without a volume reaching the camera, everything is as before; Mobile and Compatibility have no screen-space occlusion, so nothing happens there. Without an `Environment` (neither on the camera nor in the world) there is a warning and no effect.
- Measured (Forward+, cloud, `tests/ao_volume`, white floor at a white wall, occlusion on the floor at 0.25 / 0.5 / 1.0 / 2.0 m from the wall): set directly on the `Environment` 0.659 / 0.781 / 0.921 / 0.991, a volume with the same values exactly equal, volume box outside the camera 1.000, camera with its own `Environment` 0.659 / … equal, `Environment` set to ambient energy 0.5: 0.330 / 0.389 / 0.460 / 0.491 (the copy follows, exactly half), volume removed again 1.000. With intensity 0.5 the values lie halfway (radius 1.5, power 1.25): 0.645 / 0.804 / 0.952 / 0.991.
- Cost: one `Environment` copy per camera while the override acts, and six comparisons per frame; nothing extra is computed.

## Motion blur (`PostProcessMotionBlur`)

Camera and per-object blur from the renderer's motion vectors, as an override in a volume. **Off by default**: it acts only when a volume with this override reaches the camera and `intensity` is above 0.

| Property | Meaning |
|---|---|
| `intensity` | Scales the blur length; 0 switches it off (like Unity's override). |
| `shutter_angle` | 0 to 360 degrees. The blur length is the movement during one frame times `shutter_angle / 360`; 180 is the film standard. |
| `max_blur_length` | Longest blur as a fraction of the screen height (default 0.05). Also bounds the cost. |
| `quality` | `AUTOMATIC` follows `RenderQuality` (Low 6, Medium 10, High 16, Ultra 24 samples along the blur; Custom or no `RenderQuality` means Medium), or a fixed level. |
| `camera_motion`, `object_motion` | Blur caused by the camera / by moving and animated objects. |

Player switches: `PostProcess.motion_blur_enabled` (only blur) and `PostProcess.enabled` (all effects); project setting `rendering/post_process/motion_blur/enabled` for the whole project.

- **Order in the frame:** transparent objects, post-transparent effects, then temporal anti-aliasing or upscaling (TAA, FSR 2/3, MetalFX, DLSS), then motion blur, then depth of field, glow and tonemapping. The blur works on the final, upscaled colour at the output resolution, so it does not break the temporal accumulation. It uses a new `CompositorEffect` callback, `EFFECT_CALLBACK_TYPE_POST_UPSCALE`.
- **Method:** after McGuire et al. 2012. A prepare pass turns velocity and depth into a blur vector in pixels, two tile passes and a neighbour pass find the longest vector around each pixel, and a gather pass samples along it. Samples are weighted by depth (a sharp object in front of a blurred background keeps its edge, the background does not bleed over it) and jittered with interleaved gradient noise. Pixels without a valid velocity (sky, the invalid marker) get the camera motion rebuilt from depth and the previous frame's matrices.
- **Forward+:** camera and object blur. The velocity buffer is requested only while the effect is active and `object_motion` is on. Skinned meshes are included, since their velocity comes from the previous bone pose; the result matches a rigid mesh (tested).
- **Mobile:** camera blur only, from depth and the camera matrices. The Mobile renderer has no velocity buffer, so moving objects stay sharp. With MSAA the effect is skipped with a warning, because Mobile does not resolve the depth buffer.
- **Compatibility:** no effect. The renderer has no compositor effects, so nothing is blurred (and nothing is drawn for it).
- **Camera cuts:** the effect remembers the previous frame's camera. If another camera becomes current, a camera is new, or it is the first frame, that frame is not blurred. A teleport of the *same* camera cannot be told from a very fast move; call `PostProcess.reset_motion_blur()` for it.
- **Unity import:** a URP `Motion Blur` override becomes `PostProcessMotionBlur` (Camera Only / Camera And Objects, quality, clamp). Unity's intensity is kept, the shutter is fully open, so the look is close but not identical.
- **Limits:** transparent objects write no velocity and are blurred as the background behind them. The blur length depends on the frame time (a fixed shutter angle, like a film camera). Blur happens before depth of field and glow. XR is untested. Cost was not measured on a real GPU (the cloud has only software Vulkan); the PC test list covers it.

## Depth of field in a volume (`PostProcessDepthOfField`)

The blur is still the renderer's own depth of field; the override only moves its values per volume (a shallow focus in a dialogue room, none outdoors). Mechanics are the same as for the occlusion override: while a volume with the override reaches the camera, the camera renders with a copy of its `CameraAttributes` (from the camera, otherwise the world) with only the depth of field changed. Exposure is untouched, the original resource is not changed, nothing is saved.

- **Physical mode:** `focus_distance`, `focal_length`, `aperture`. The same lens model as `CameraAttributesPhysical` (36 x 24 mm sensor), without its side effects on field of view and exposure.
- **Range mode:** far and near blur between distances, like `CameraAttributesPractical`.
- `intensity` scales the blur; blending between volumes is as for all overrides (numbers mix, the mode steps at half the weight).
- Forward+ and Mobile. The Mobile renderer ignored the physically based blur until now (its raster path never read the lens values); that is fixed together with this override. Compatibility has no depth of field.
- Unity import: a URP Depth Of Field override becomes this override (Bokeh = physical, Gaussian = range with a far blur). Blade count, curvature and rotation are not applied.
- The blur size of the physical mode keeps the renderer's scale (the same arbitrary factor as `CameraAttributesPhysical`), so discs are small. For a cinematic look choose the layered method below.

### Layered method (`method = LAYERED`)

`method` is `RENDERER` by default, so existing projects and imports look as before. `LAYERED` replaces the renderer's blur with one done by the post-processing module (the renderer's own depth of field is switched off for that camera, so nothing blurs twice).

| Property | Meaning |
|---|---|
| `max_blur_radius` | Largest radius as a fraction of the image width (default 0.025, 48 px at 1920). The renderer stops at 64 px (32 with a physical lens). |
| `quality` | Samples per pixel: Low 20, Medium 32, High 48, Ultra 80. `AUTOMATIC` follows `RenderQuality` like motion blur does. |
| `blade_count`, `blade_curvature`, `blade_rotation` | The lens opening: 0 is round, 4 to 16 blades make a polygon whose sides are bent towards a circle by `blade_curvature` (0 straight, 1 round). The shape has the area of the circle, so the blur keeps its strength. Blades are used from High quality (Unreal does the same: round of equal area on lower settings). |
| `highlight_discs`, `highlight_threshold`, `highlight_intensity` | Small bright spots are spread as discs of the opening's shape (see below). Default on, threshold 4, intensity 1. |

- **Near and far field:** the image is reduced to half resolution with a signed circle of confusion (CoC) in alpha. Tile passes find the largest far and near radius around each pixel (the same tile and neighbour passes as motion blur, shared in `post_process_tiles_inc.glsl`). A gather pass blurs each field on its own: far samples are weighted by their own CoC so a sharp object in front does not bleed into the background, near samples spread over what is behind them and leave a soft coverage value. The composite puts far, then the sharp image, then near on top, at full resolution, so a sharp object keeps its edge. Pixels with a CoC below about two pixels get only a small blur, which keeps the in-focus area clean.
- **Physical mode** uses the real circle size: `0.5 * f² / (N * (s - f))` on the 36 mm sensor, scaled to the image width. A wide-open 85 mm lens therefore blurs clearly more than the renderer's scaled-down version. Range mode maps `blur_amount` to the same pixel scale as the renderer.
- **Order in the frame:** after upscaling (TAA, FSR, DLSS), before motion blur (the lens focuses first, the shutter smears), glow and tonemapping. A new `CompositorEffect` base class (`PostProcessScreenEffect`) carries the callback and the per-frame buffer handling that motion blur and this effect share.
- **Highlight discs:** a gather cannot turn one bright pixel into a disc: the samples hit it by chance, so it vanishes or flickers (without the discs a lamp of brightness 30 left 4 % of its light, measured). So small bright spots are taken out of the half resolution image first (bright, out of focus by at least two half-resolution pixels, and at least three times brighter than a ring around them; larger bright areas stay in the gather). Each spot becomes a sprite (position at the centroid of its 3 x 3 pixels, its light, its signed radius) in a list of up to 256 / 512 / 1024 / 2048 entries by quality; more are dropped. One work group per sprite then adds the disc, in the shape of the opening, to an integer accumulation buffer with atomics (fixed point, 12 bits fraction), a resolve pass turns that into two images (behind and in front of the focus) and clears the buffer, and the composite adds them: discs behind the focus are hidden where something sharp is in front, discs in front always show. The light is conserved (the spot's light divided by the disc area), so a small lamp gives a dim disc unless `highlight_intensity` raises it. No sort or tile list is needed because the sum does not depend on the order.
- **Blades:** the gather samples the polygon (a polar mapping with the radius of the polygon in each direction, so the density stays even) and tests the coverage against the same polygon, mirrored because a sample covers a pixel if the pixel is inside the opening around the sample. Highlight discs use the exact shape. The corners reach `scale` times further than a circle of the same area (1.13 for a hexagon), which the tile size takes into account.
- **Mobile:** works (the effect gathers from depth). With MSAA it is skipped with a warning, because the Mobile renderer gives effects no depth then; the renderer's own method still works there. The Mobile colour buffer is 10 bit unsigned (0 to 1, or 0 to 2 with a luminance multiplier), so a lamp is cut off there: highlight discs exist, but with only the light the buffer holds. The threshold is lowered to what the buffer can show, and `highlight_intensity` makes up for the clipped light. **Compatibility:** no effect, no compositor.
- **Limits:** half-resolution gather, so very thin sharp structures in the blurred field can lose a pixel of detail. Highlight discs are not sorted by depth: a disc behind the focus is hidden by sharp things in front, but not by blurred things in front of it. Transparent objects have no depth, so they take the blur of what is behind them. XR is untested. The cost was not measured on a real GPU (the cloud has only software Vulkan); the PC test list covers it.
