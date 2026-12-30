# Compatibility: shadow-casting lights too bright

## Finding

In the Compatibility renderer a surface under a light with shadows is brighter than in Forward+ and Mobile (example: grey plane, one sun with shadows: green channel 0.79 instead of 0.68).

## Cause (confirmed in the code)

Compatibility renders directly into an sRGB-encoded 8-bit buffer. The fragment shader (`drivers/gles3/shaders/scene.glsl`) computes the base light (ambient, lights without shadows) in linear space, applies exposure and tonemapper and **encodes it to sRGB**. Light with shadows (every sun with shadows, omni and spot with shadows) is computed as an "additive pass", **encoded to sRGB separately** and added to the already encoded value (`frag_color.rgb += additive_light_color`). The sum of two sRGB values is larger than the sRGB value of the sum, so it is too bright. The error grows with the share of the shadow light, and fog makes it worse (the fog share is blended separately).

The first additive pass runs in the same shader call as the base light (pass 0); further shadow lights are separate draw calls with blend-add onto the already encoded buffer.

## Measured (software OpenGL and software Vulkan, grey plane, centre pixel, green channel)

| Case | Forward+ | Compat off | Compat on (new) |
|---|---|---|---|
| 1 sun without shadow | 0.675 | 0.675 | 0.675 |
| 1 sun with shadow | 0.675 | 0.792 | **0.675** |
| 1 omni with shadow | 0.424 | 0.529 | **0.424** |
| sun with shadow + second sun without | 0.792 | 1.000 | **0.792** |
| 2 suns with shadow | 0.792 | 1.000 | 1.000 |
| 3 omni with shadow | 0.702 | 1.000 | 1.000 |

With tonemapper ACES/Filmic, fog and transparency, "on" matches the same scene without shadows exactly (reference: 0.831 / 0.961 / fog 0.655-0.682-0.710 / 0.443; "off" is at 0.898 / 1.000 / 0.918-0.973-1.000 / 0.514).

## Solution as a partial fix (setting `rendering/gl_compatibility/linear_shadowed_light_sum`, default off)

In the first pass the shadow light is added to the base light while both are still linear, followed by one exposure, tonemapper and sRGB encoding (new specialisation `ADDITIVE_LINEAR_SUM` in `scene.glsl`, set in `rasterizer_scene_gles3.cpp` for pass 0). Cost per pixel: no extra instructions (one encoding fewer), no extra draw calls, no extra memory. This fixes the common case: **one** sun with shadows, or, without a sun with shadows, one shadow omni or spot.

Not fixed: a second and further shadow lights on the same object (separate passes, see the table).

## What a complete solution would cost

A correct sum across several passes needs a linear buffer with more than 8 bits (RGBA16F or R11G11B10F, in WebGL 2 and on phones only with the extension `EXT_color_buffer_float` or `EXT_color_buffer_half_float`) and a resolve pass over the whole image that applies exposure, tonemapper and sRGB. Every place that writes sRGB-encoded today would have to write linear (sky, fog, transparency, glow, 2D background). That is large (several files and all post-processing), costs memory and bandwidth (twice as wide, one extra full-screen pass) and hits exactly the weak hardware Compatibility exists for. An alternative without a buffer: move more shadow lights into the first pass. That works for suns (one shadow atlas), not for omni (a cube texture per light), and needs more texture slots and a larger shader variant.

Recommendation: enable the partial fix (default to on later, once confirmed on a PC); the complete solution only if several shadow lights become important in Compatibility games.

## Checking

Test project `tests/compat_light_sum` (plane plus lights, read the centre pixel). Run with `--sun=1|0|none --sun2=… --omni=N --omni_shadow=1 --tonemap=N --fog=1 --transparent=1` in Compat and Forward+ and compare the `PIXEL` line.

With `rendering/gl_compatibility/hdr_look` on, the first shadowed light is summed linearly as well, even when this setting is off (see `COMPAT_HDR_LOOK.md`).
