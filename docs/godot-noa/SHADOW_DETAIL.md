# Fine, consistent shadows (the counterpart of Virtual Shadow Maps)

Goal: sun and local-light shadows that stay sharp and attached near the camera and far away, without flicker, at a cost
that a weak GPU can pay too. Unreal 5 does this with Virtual Shadow Maps (VSM). This document says what VSM gives, what the
fork has, what a cheaper design can reach, and in which order it gets built. Everything here is optional and off for
existing projects.

## What VSM gives, and what of it the fork already has

| Part of VSM | What it does | In the fork |
|---|---|---|
| 1. Resolution where pixels are | A huge virtual shadow map (16k x 16k per clip level), only the pages that visible pixels read are allocated and drawn: about one shadow texel per screen pixel everywhere | No. Four cascades of 2048 px each; see the table below |
| 2. Caching | Pages of static geometry stay between frames, only moved objects and newly visible pages are drawn | Only for omni/spot lights (static shadow cache, PR 452, not merged). The sun redraws every cascade every frame |
| 3. Fine contact detail and penumbra | Shadow-map ray tracing per pixel, so contact shadows are tight and penumbras widen with distance to the caster | Soft sun shadows with a blocker search (PCSS); screen-space contact shadows exist in the engine (`contact_shadow/enabled`) but are off |
| 4. Far shadows | Clip levels reach to the horizon | SDF far shadows (`sdf_far_shadows`, needs SDFGI) |
| 5. Tied to Nanite | Pages are filled by a GPU-driven culler, so thousands of page views cost no CPU | No. Shadow passes are culled and recorded on the CPU, one pass per cascade or light face. BBMesh GPU selection (PR 348) is the first step that goes this way |

Part 5 is why real VSM does not fit: a page-based design needs many small views per frame (hundreds in a busy scene),
and here each view is a CPU-culled pass with its own draw list. Without GPU-driven culling that is a draw-call explosion,
which Unreal itself warns about for scenes that do not use Nanite.

## Where the sun's shadows are blurry today

Pixels of the picture covered by one shadow texel (720p, 70 degree field of view, automatic splits, 4 cascades to 100 m;
1 is a texel per pixel, VSM aims at 1, below 1 is wasted resolution). Computed with the formulas of the automatic splits
(`SHADOW_CHECKS.md`); the first row matches the measured table there.

| Distance | 1 m | 2 m | 3 m | 5 m | 8 m | 12 m | 20 m | 30 m | 50 m | 80 m |
|---|---|---|---|---|---|---|---|---|---|---|
| Now: 4 cascades x 2048 | 5.7 | 2.8 | 1.9 | 1.1 | 1.7 | 1.1 | 1.6 | 1.1 | 1.5 | 1.0 |
| 4 cascades x 4096 (Ultra, 8192 map) | 2.8 | 1.4 | 0.9 | 0.6 | 0.8 | 0.6 | 0.8 | 0.5 | 0.8 | 0.5 |
| Camera-centred clip levels, 7 x 2048, 1.125 margin | 1.1 | 0.6 | 0.8 | 0.9 | 0.6 | 0.8 | 0.9 | 0.6 | 0.7 | 0.9 |

So beyond 3 m the current layout is already near one texel per pixel; the blur is in the first 3 m and in the filter
(bias, kernel). Up close a texel covers 3 to 6 pixels. More resolution only helps there, and it is the part contact
shadows and a better filter can cover at a fraction of the cost.

## Options, cost and gain

Cost is what the GPU or memory pays; "merge" is how much of the renderer a change touches, which decides how hard
taking Godot updates stays. Measured numbers are from the cloud (software Vulkan: tendency only); GPU times are a
PC task.

| Step | Visible gain | Cost | Merge | Status |
|---|---|---|---|---|
| A. Receiver plane depth bias in the sun filter | Clean slopes with 5 to 20 times smaller depth bias and 2 to 4 times smaller normal bias, so shadows stay attached to their casters | One dot product per filter tap, one normal transform per pixel; no memory | One shader function, 7 call sites, one UBO word | **This PR** (Forward+) |
| B. Contact shadows per quality level (on from High; the default for new projects is set with the photo preset) | Tight contact detail where the shadow map is coarse (first 3 m) | Forces the depth pre-pass, one compute pass; not measured on a GPU | One RenderingServer call, one quality-level flag | Engine feature exists; levels done (this branch) |
| C. Cached sun cascades | Pays for 4096 cascades (the middle row above): static casters are drawn once and copied, only moving ones are drawn per frame | Memory: one more map (64 MB at 4096 x 4096, 16 bit); saves most shadow draws while the camera is calm | Medium: sun pass loop, light storage; overlaps PR 452, so it stacks on it | Next, after A and B |
| D. More than 4 cascades (clip levels) | The bottom row: at most 1.1 pixels per texel everywhere | 7 passes, but the small ones hold few casters; 56 MB | Large: the shader's 4 matrices and split vector, the light uniform, SDFGI, volumetric fog, Mobile, Compatibility | Only if C and B are not enough |
| E. Real paged VSM | Part 1 completely | Page table, page marking pass, per-page passes; CPU cost grows with pages | Very large; needs GPU-driven shadow culling first | Not recommended now |

Why this order: A and B are small, reversible and visible at once. C turns resolution from a per-frame cost into a
one-time cost, which is what makes Ultra's 8192 map (or the middle row) affordable on a mid-range card. D is mostly a
mechanical change with a high merge cost; do it only if pictures show it is needed. E waits for BBMesh GPU selection.

## Step A: receiver plane depth bias (this change)

Project setting `rendering/lights_and_shadows/directional_shadow/receiver_plane_bias` (off in existing projects, on in
new ones). Forward+ only; Mobile and Compatibility keep the old filter.

- Problem: the soft-shadow filter takes several taps around the pixel's shadow-map position and compares each with the
  depth *at the pixel*. On a tilted surface the real depth changes along the filter, so the taps that lie "below" the plane
  think they are in shadow (acne). The usual cure is a depth bias and a normal bias, and both detach the shadow from its
  caster (peter-panning, light leaks under thin walls).
- Fix: every tap compares with the depth the receiver plane has at that tap. The slope comes from the surface normal and
  the cascade's matrix only (`directional_shadow_receiver_slope()` in `scene_forward_lights_inc.glsl`), not from screen
  derivatives, so it is correct at cascade edges and in non-uniform control flow, and costs a few multiplications per
  pixel. A receiver that the light sees edge-on (more than about 85 degrees) is clamped, so the plane never runs away.
  Both the blocker search and the filter of the soft (angular size > 0) path use it.
- `ImplementationData.volumetric_fog_pad` became `shadow_flags` (bit 0: this setting).

Measured with `tests/shadow_detail` (software Vulkan, sun 12 degrees above the horizon, a lit ground and a slab tilted 20
degrees toward the sun with nothing above them, so every shadow on them is false; "noise" is the relative luminance
noise of the lit surface, 0.013 / 0.003 is the clean floor of the ground / slab):

| Depth bias | Normal bias | Off: ground / slab | On: ground / slab |
|---|---|---|---|
| 0.005 | 1.0 | 0.045 / 0.049 | **0.013 / 0.003** |
| 0.02 | 0.5 | 0.051 / 0.041 | **0.013 / 0.003** |
| 0.05 | 0.0 | 0.048 / 0.009 | **0.013 / 0.003** |
| 0.1 | 0.5 | 0.013 / 0.003 | 0.013 / 0.003 |
| 0.1 (default) | 2.0 (default) | 0.013 / 0.003 | 0.013 / 0.003 |

With the setting on, a depth bias of 0.02 and a normal bias of 0.5 are as clean as the old default (0.1 / 2.0). The soft
path (sun angular distance 0.5 degrees) at 0.02 / 0.5: ground noise 0.034 off, 0.013 on; slab 0.016 off, 0.005 on.

The gap between a thin wall and its shadow (1 m wall, camera 60 m away, default biases): 5.7 cm off, 2.8 cm on; with a
tuned depth bias of 0.005 to 0.02 it is about 1 cm. At 4 m the gap is below what the measurement can show (1.7 cm).
Contact shadows on top of that bring the 60 m case from 1.4 cm to 0.7 cm.

Not changed: the default biases (existing projects keep their look). The setting does not make a bias of 0 safe: the
normal can be wrong at a mesh's silhouette and the first texel of a cascade edge still needs a little.

Limits: omni and spot lights are not covered (the dual-paraboloid map and the perspective spot projection need their own
slope term); Mobile and Compatibility are not covered.

Test: `godot --path tests/shadow_detail --rendering-method forward_plus -- --plane=1 --bias=0.02 --nbias=0.5 [--angle=0.5] [--dist=60] [--contact=1] [--out=/tmp/x]`,
line `SHADOW_DETAIL ... acne= slope_acne= gap_cm=`; `--out` writes four pictures (ground, slab, side, top).

## Step B: contact shadows per quality level

The engine's screen-space contact shadows (`rendering/lights_and_shadows/contact_shadow/enabled`, sun only, Forward+) force the
depth pre-pass and add a compute pass, so a weak GPU should not pay for them even when a project asks. New:
`RenderingServer.contact_shadows_set_allowed(bool)`, a global switch like the sun's shadow distance cap. `RenderQuality`
sets it: Low and Medium forbid contact shadows, High and Ultra allow them, a project on Custom keeps them as its setting says.
The project setting stays the project's wish; the level decides whether it may run. Whether a new project starts with the
setting on is decided with the photo preset, not here.

Checked with `tests/shadow_detail --level=N --contact=1` against `--contact=0` (pictures differ in pixels where contact shadows
ran): Low 0 pixels, Medium 0, High 63 897 (of 4 pictures), Custom 53 951. GPU time of the pass is on the PC list.

## Interface to ray-traced shadows

The shadow of a light in Forward+ is one factor, `shadow`, made from: the shadow-map term (cascade filter, with step A), the
contact term (step B), and the far term (SDF far shadows). Hybrid ray tracing (stage 4 of `RAYTRACING.md`) should replace
only the shadow-map term for lights that ask for it and leave the factor's other users alone:

- The ray-traced term replaces the shadow-map term and the contact term of that light (a ray is exact, contact shadows
  would only add noise); the far term is not needed either while the ray reaches far enough.
- For such a light the shadow pass is not drawn at all (the cull step already knows per light whether the rasterizer is
  asked: `Light3D.shadow_renderers`). That is where hybrid ray tracing pays back its cost.
- Cached cascades (step C) key on "this light's rasterizer pass is active", so they need no knowledge of rays.

## PC check list (RTX 5090 and AMD iGPU only)

1. `tests/shadow_detail` with `--plane=0` and `--plane=1` at `--bias=0.02 --nbias=0.5` and `--dist=4|25|60`: same numbers as
   above (noise 0.013 / 0.003 with the setting on, more with it off), pictures `--out=...` look the same except the acne.
2. Frame time of a sun scene (Sponza-like, 4 cascades, soft shadows quality High) with the setting off and on: expected
   below 0.1 ms; report both GPUs.
3. Frame time of the same scene with `contact_shadow/enabled` off and on at level High (depth pre-pass forced on or already on): the cost
   of step B per GPU, and whether Medium should allow them on the AMD iGPU.
4. A scene with a sloped roof and foliage, setting on: no new flicker at cascade seams, no dark bands on curved meshes at
   the terminator (the clamp is the thing to look at).
