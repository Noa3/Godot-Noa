# Meadow Kit

A whole stylised meadow from code. One node, no textures, no imported assets.

```gdscript
var meadow := Meadow.new()
add_child(meadow)            # builds itself; the camera of the viewport is followed
meadow.walker = $Player      # grass parts around it (optional)
```

Open `addons/meadow_kit/demo/meadow_demo.tscn` to walk along the path.

## What is in it

| Part | How |
|---|---|
| Ground | ring mesh that follows the camera, shaped by `Meadow.height_at(x, z)` in the vertex shader, grass/moss/dirt path, painted light |
| Grass | `GrassNear` and `GrassFar`: a fixed set of tufts that wraps around the camera (the patch slides, the tufts stay at fixed world spots). Wind with travelling gusts, parting around `walker`, fades at the edge |
| Flowers | wrapped like the grass, in clumps, not on the path |
| Trees | trunk and limbs as tubes, crowns as clusters of camera-facing leaf cards lit by their crown mass (the crown shades like a ball), 2 to 4 variants instanced |
| Rocks | noise-pushed icospheres, flat shaded, moss on top faces |
| Hills | rings of silhouette in the haze, nothing to load |
| Sky | painted gradient, sun glow, noise clouds; the horizon colour equals the haze colour |
| Veil (post pass) | HIGH and MEDIUM in Forward+ and Mobile, needs the `post_process` module: sun shafts past the crowns (from the sky mask towards the sun), warm glow towards the sun that grows with distance, richer colour in the darker parts. Compatibility has no post processing: there the materials add the warm part of the shafts themselves (`meadow_grade()` in `meadow_common.gdshaderinc`: warm light, strongest near the sun on the screen, scaled by how sunlit the surface is), at no extra pass; the richer colour is left out. Not in LOW |
| Light shafts | soft beams through the crowns (alpha blended quads along the sun direction, MEDIUM and HIGH) |
| Light and shadow | painted sun/shade ramp, a baked shadow mask for trees and rocks, moving cloud shadows |
| Petals and seeds | drift in a box around the camera, motion computed from time in the shader |
| Haze | distance haze with height falloff and warm glow towards the sun, in every shader (no fog volume needed) |

## Settings (on the node)

`quality` (AUTO, LOW, MEDIUM, HIGH), `mood` (DAY, GOLDEN_HOUR), `seed_value`, `extent` (metres), `wind_strength`,
`wind_direction`, `sun_elevation`, `sun_azimuth`, switches for `grass`, `flowers`, `trees`, `rocks`, `hills`, `petals`,
`veil`, `add_light_and_environment` (WorldEnvironment with the sky, tone mapping, glow, and a DirectionalLight3D for your own
objects), `walker`. After changing a setting call `meadow.rebuild()`.

AUTO picks LOW on phones, MEDIUM in Compatibility and Mobile, HIGH in Forward+ (`Meadow.quality_for_this_device()`).

| | tufts near / far | blades | flowers | trees (cards per crown mass) | petals | MSAA, glow, shadows |
|---|---|---|---|---|---|---|
| LOW | 2,600 + 900 close / 0 | 4 | 0 | 6 (34) | 0 | off |
| MEDIUM | 6,500 + 2,600 close / 2,800 | 5 | 700 | 14 (70) | 120 | 2x, on |
| HIGH | 11,000 + 5,200 close / 9,000 | 7 | 2,400 | 26 (120) | 320 | 4x, on |

## Renderers

All Meadow shaders are `unshaded`: they compute the painted light themselves in linear colour and write the result
once through `meadow_out()`, which encodes for Compatibility (see `docs/godot-noa/SHADERS_ALL_RENDERERS.md`). Measured
mean picture colour of the five test views in Forward+, Mobile and Compatibility differs by at most 3 of 255.
Without the warm veil the Compatibility crowns were 24 % darker than Forward+ at the same level. Version 1.0.1 fixed that with a full-screen pass that reads the depth texture, which cost about 5 ms per frame on an integrated GPU at 1440p; 1.0.2 does it inside the materials instead (no extra pass). `test_meadow_kit.sh` compares the crown foliage of Compatibility and Forward+ at MEDIUM and HIGH (limit 6 % in luma, 8 % per channel).
Still short of the original: its shafts are raymarched through the crown masses and its veil uses cloud shadows and a scene-wide luminance curve; ours are simpler beams and a screen-space sky mask.

## Checking

`tools/godot-noa/test_meadow_kit.sh <godot binary>` looks at the meadow from five places in every renderer and quality step with
the play test of the `test_framework` package, fails on any engine error or a black picture and writes a contact sheet.

Notice: see `LICENSE.md` (technique credit and MIT notice for anime-meadow).
