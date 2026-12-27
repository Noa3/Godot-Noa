# Zoom Detail Kit: endless zoom into a material

Optional package (`misc/noa/packages/zoom_detail`, id `zoom_detail`). A cloth swatch and a skin patch that stay detailed from 1 m of view width down to a single fibre or a cell plate, without a switch between textures. GDScript and shaders only, no engine change. Nothing changes in a project that does not use it.

It is a **material** question, not a mesh question. The geometry stays what it is; the shader adds detail in bands, chosen by how big a pixel is on the surface.

## Design

**Bands by pixel footprint.** Each band has a cell size `T`. With `f` the size of a pixel on the surface (meters, the screen pixel size divided by the cosine to the normal), a band is faded in by `1 - smoothstep(0.08 T, 0.4 T, f)` and out again when its cells are more than a few screens large (`zoom_near_weight`). Only bands with a weight above 0.002 are evaluated, so one or two hashed bands run per pixel; cheap smooth bands always run. Fading is continuous in `f`, so there is no popping while zooming.

| Band | Fabric | Skin |
| --- | --- | --- |
| 0 | twill 2/2 (or plain) weave, 1 mm yarn pitch: round-backed yarns that dive under the next one, gaps between neighbors | soft, irregular tone (two octaves of gradient noise), 30 mm |
| 1 | two-ply twist of the yarn on top, 0.25 mm | irregular polygonal skin fields (jittered cellular pattern, warped, slightly stretched), about 1 mm, a connected network of wide, soft furrows between slightly domed fields (about 0.47 mm; about a third of the borders are deep and wide, the rest are fine lines that run from furrow to furrow, chosen by a hash of the pair of cells on either side) (a paraboloid around each field's point, continuous over the borders), round shallow pores at the corners where three fields meet, a faint oily sheen (`oily_sheen`) and light that scatters through the furrow edges |
| 1.5 | fibre bundles (8 per ply ridge, 20 to 40 µm), from about 15 µm per pixel: streaks along the ridge in the normal, roughness, tint and sheen, so the direction of the fibres shows before single fibres do; the twist and the yarn outline wander irregularly (smooth noise, no regular wave) | 0.3 mm precursor: from about 0.3 mm per pixel the pores show as dark dots and the surface gets rougher, before any furrow is drawn |
| 2 | single fibres (two crossing families), about 8 µm: each fibre has its own width and height, about one in ten lies on top of its neighbors; the edges of the top yarn wander and fray into short stretches of loose fibres | no pattern of its own any more (separate lines did not connect to the furrows); only its weight feeds the roughness |
| 3 | fibre surface (scales, striations), about 2.6 µm | cell plates (corneocytes), about 24 µm, fading in from about 5 µm per pixel: they overlap like flat scales, one plate of each pair lies over its neighbor with a slightly raised, ragged edge, the one beneath is a little darker, about one in twenty stands off the surface |
| 4 | | micro relief, 3 µm (three octaves of gradient noise on offset lattices) |

Fields carry thin parallel lines of their own direction (skin markings), the first plates show up in patches and weakly (they are weighted by a patch noise while they are still small), and the micro relief is kept to about a third so that the plate edges lead at 300 nm and below. In the fabric every noise lattice along a yarn needs a whole-number frequency per cell: a fractional one (2.7, 1.3) jumped at the cell border and cut the streaks across the middle of a yarn. Furrows fade out within a tenth of a field around the corners (the distance to the nearest border has a point there, which showed as a star). The furrows use the exact distance to the nearest cell border (second pass over the neighbors), not `d2 - d1`, which has a seam at every corner. Fields and plates are warped by a noise a little, so their borders are not straight. Where a band's feature is thinner than 3 pixels it is faded out; the feature size, not the cell size, sets the fade (a furrow is a tenth of a field wide).

**No shimmer.** What a pixel can no longer resolve is not thrown away: the variance of the faded-out normal detail is folded into roughness (`zoom_fold_roughness`), so the specular lobe widens instead of sparkling. Albedo differences between yarns or blotches fade the same way. Screen-space subsurface scattering is faded out as pixels get small, because Godot's blur smears micro detail (it produced a 32 px plaid pattern at 1 µm pixels).

**Precision.** 32-bit UV or position cannot address a 3 µm cell on a 30 cm patch, let alone a 30 km one. Coordinates are therefore a **cell index plus a local position** in band 0, and finer bands are exact integer subdivisions (`zoom_refine`). Cell indices wrap at 2^19 (`ZOOM_WRAP`); the hash reduces every index the same way, so the pattern repeats and neighbours stay consistent. On top of that `ZoomSurface` finds the focus point under the screen centre in 64-bit (GDScript scalars are doubles, a custom Möller–Trumbore replaces `TriangleMesh.intersect_ray`, which rejects triangles below a few millimeters) and sends the shader the focus point relative to the camera. The shader adds only the small offset of each pixel ray (exact tangent plane intersection where it agrees with the mesh depth). The mode is `auto`: naive UV coordinates while pixels are larger than 50 nm, anchored below. Below 1 µm per pixel the shader always takes the tangent plane of the focus for the depth: the mesh's own 32-bit rounding noise would otherwise tear the pattern along triangle edges. A noise on a coarser lattice must be built from an integer cell index (`floor(c / 4)` and `(c mod 4 + l) / 4`), never from `c * 0.25`: the fractional cell index silently jumped at every cell border and showed as straight seams.

**Camera.** The camera stays at the origin and the surface moves to it (`ZoomSurface.frame_focus`). `ZoomSurface.plan_zoom` dollies to 5 cm, then narrows the field of view. This avoids float32 positions, depth precision and the near plane: the frustum code errors at a near plane of about 5e-8 m, and near >= 5e-7 m worked. A dolly to 1 µm with near = 0.5 d rendered like the telephoto in the tests.

## Measurements

All measured in the cloud container with the standard Godot 4.8 binary and lavapipe (a CPU Vulkan driver), 640x360. **Costs are CPU time**, so only the differences between bands mean something; the numbers on a real GPU have to be taken on the PC (see "Testing on a PC").

**Precision** (`tests/precision.gd`, RMS pixel difference 0-255 against the anchored picture, skin, pixel sizes 1e-5 to 3e-9 m):

| Surface size | naive | anchored |
| --- | --- | --- |
| 0.3 m patch | 0.4-1.2 | reference |
| 300 m | 7.5 at 10 µm pixels, 22-43 below | clean |
| 30 km | garbage | clean at 100 nm pixels |

A camera 10 km or 1000 km from the origin gives the same pattern (5-10 px lateral shift from the quantised object origin).

**Fidelity against a 3x supersampled reference** (`tests/fidelity.gd`, RMS 0-255; "fade" is the default, "no fade" evaluates every band at full strength, "flat" has no zoom detail at all):

| Pixel size | fabric fade / no fade / flat | skin fade / no fade / flat |
| --- | --- | --- |
| 1 mm | 0.7 / 11.8 / 1.1 | 2.0 / 8.5 / 2.8 |
| 100 µm | 3.2 / 13.1 / 9.2 | 6.5 / 14.1 / 8.5 |
| 10 µm | 0.6 / 13.3 / 10.5 | 0.9 / 11.9 / 12.5 |
| 3 µm | 7.3 / 11.6 / 10.0 | 3.7 / 10.4 / 13.0 |
| 1 µm | 7.9 / 6.3 / 12.2 | 4.1 / 5.7 / 13.2 |

Shimmer for a quarter-pixel camera move: 0.5-4 with fade, 12-20 without (fabric 8 at 1 µm, skin 6). At 1 µm the faded picture is a bit softer than the reference (7.9 against 6.3 for fabric): detail starts to fade before it is fully resolved, on purpose, so that nothing shimmers. "Flat" is the plain material: it has no shimmer, but it is also wrong by 10 or more below 100 µm because the detail is missing.

**Cost per band** (`tests/cost.gd`, median ms per frame on lavapipe, extra over the base material with lighting): about +1 to +6 ms per visible skin band (the two cellular bands cost most: +4 to +6 ms for the skin lines, +2 to +4 ms for the furrows and plates), 0 to +1.7 ms for every fabric band. With nothing visible (1 mm pixels) the full shader costs the same as the base material. Together the skin shader adds about 7 to 12 ms on this CPU renderer between 100 µm and 100 nm; a GPU has to give its own numbers.

**Cost on the PC (RTX 5090, 1080p, `b07cfb4912`).** Fabric +0.1 ms over a standard material, skin +0.7 to 0.8 ms at the finest steps (bands 1 and 3 about 0.2 ms each). Round 4 cut work that was not needed: gradient noise without sine and cosine (one hash per corner), bands below a weight of 0.01 are skipped (was 0.002), the pore and dot precursor stops once band 1 is fully there, the patch noise of the plates only runs while they fade in. The target is +0.3 ms for the skin; the new numbers come from the PC (`tests/cost.gd --kind=skin`, and `--strands` for the strand geometry on fabric).

**What the skin costs before any band (round 5).** On the 5090 at 1080p the skin was +0.6 to 0.7 ms over a standard material from 1e-4 to 1e-7, of which the bands were only 0.2 to 0.4; the zoom shader with no band at all (`zoom_amount` 0) already cost 0.6 to 0.7 against 0.3 for the standard material. `tests/cost.gd --kind=skin --variants` cuts statements out of the shader text and shows where it goes: the screen-space subsurface scattering (any write to `SSS_STRENGTH` makes the renderer run its blur pass over the whole screen, whatever the value) is by far the largest part, then the backlight and the clearcoat. That is the normal price of skin in this engine (the SkinMaterial pays it too), not something the bands add. `ZoomSurface.screen_space_scattering` (default on) turns it off for the skin: the shader is then compiled with `ZOOM_NO_SSS`, which leaves out the `SSS_STRENGTH` statements, so the blur pass is skipped; the backlight at the furrow edges stays. Off is the cheap mode for weaker GPUs; the look is a little drier.

**Yarn ends.** Where a yarn dives under the next one it also narrows (to 0.62 of its width) and its crown drops to a third, so its end is oval, not a cut; the contact shadow is wider and darker. Strand fibres are not placed right at a crossing (where the top yarn is less than 0.1 mm above the other one).

**Yarn ends and far field.** Where a yarn dives under the next one its crown is lower and the two yarns blend over a wider height range, with a contact shadow, so the ends are rounded and dark instead of cut. When the weave is no longer resolved (about 1 m view width) its effect stays in the material: roughness up by 0.2 and a stronger, whiter sheen, so the cloth does not look like plastic. The second family of crossing fibres bends and ends after part of the yarn width; strands are shorter (40 to 210 µm), curl more towards the free end and taper to a point.

**Continuity check.** Single stills hide jumps, so the zoom is also judged as a strip: 13 frames, 12 steps per decade, from 10 µm to 1 µm per pixel (`tests/shots.gd --f=1e-5,8.25e-6,...,1e-6`). In the first version the fabric went from smooth screws at 3 µm to single fibres at 1.5 µm and the skin plates appeared within two steps; the fibre-bundle band and the wider fade of the plates close those gaps. Strips: `/mnt/project-files/zoom-detail/strip_*_10_to_1um.png`.

## Limits

- **Silhouettes need geometry.** The shader changes shading, not the outline. Single threads, hairs and the fibre fuzz at the edge of the cloth only exist if there is geometry. A hair leaving a pore is the main example in the idea this trial started from; it is not in this package.
- **BBMesh is the wrong tool for that.** It is a cluster LOD for static triangle meshes and needs a built mesh. Strands are procedural and many. What fits is generated strand geometry near the focus, which is `ZoomStrands` (below).
- **Strand geometry (fabric).** `ZoomStrands` is a child of a fabric `ZoomSurface` and **off by default** (`enabled`). It builds a MultiMesh of tapered tubes (5 sides, 7 segments, 70 triangles each) along the edges of the top yarns, within a radius of the focus (0.8 screen widths, at most `max_radius_m`), only while the pixel size is below `max_pixel_size` (6 µm, full at 2.4 µm; the radius never goes below half a pixel). **Budget:** at most `max_strands` (default 1500) fibres, the nearest to the focus win. Placement is a function of the position only (a GDScript copy of `zoom_hash`, the same fray noise as the shader's edge fray), so moving the focus never changes a fibre, the window is rebuilt only when the focus has moved a fifth of its radius, and `tests/run.gd` checks that two windows agree in their overlap. A window of 2.9 mm radius gives about 700 fibres and plans in about 50 ms on the cloud CPU (once per rebuild, not per frame). Not done: skin hairs (the same node with another planner), shadows (strands do not cast any), fibres under the yarn or between the layers.
- **Engine float limits.** The shader pattern is exact, the mesh is not: vertices are 32-bit, so vertex noise is about 6e-8 times the distance from the camera. For geometry far from the origin, use `large_world` FloatingOrigin or a `precision=double` build. The near plane must stay above about 5e-7 m.
- **Perspective cameras only** for anchored mode; an orthographic camera falls back to naive coordinates.
- **Where the zoom ends.** Fabric ends at 1 µm per pixel (an 800 µm view of single fibres, `ZoomSurface.MIN_PIXEL_SIZE`), skin at 100 nm per pixel (an 80 µm view of cell plates and their relief). Below that the shader keeps working and the coordinates stay exact, but no new structure appears: the fibres and plates only get bigger and the fabric shows its hash cells. The demo stops there. Nothing is shown that is not convincing.
- **What the stills show.** Fabric at 10 µm to 1 mm per pixel reads as plied yarns in a twill, at 3 µm as one yarn with its twist, at 1 µm as fibres crossing. The cloth is a stylised red twill, not a photograph of a fabric. Skin looks like dry skin under a macro lens: polygonal fields with furrows, plates with micro relief; hairs are missing (geometry) and the pores are only shallow dents. Known flaws in the last stills: at about 3 µm per pixel a few arcs and wedge-shaped flat patches are left in the skin where two cellular layers disagree, and the dark furrows at 1 µm and below are still thinner than real skin lines; at 3 µm the fabric shows a straight seam where the yarn on top changes.
- The fabric and skin parameters are guesses by eye. Nothing was measured on real cloth or skin.

## Testing on a PC

**Zoom video.** `tests/video.gd` renders an even zoom (constant speed on a log scale, slight ease in and out) from a view 1 m wide to 1 µm per pixel, with `ZoomStrands` on and a scale bar with the current width. It steps frame by frame, so it is not real time: a frame is saved only after the surface has its new focus, the strands are built for it and two more frames were drawn, after a warm-up that compiles the shaders. Then it runs ffmpeg if there is one.

```
godot --path misc/noa/packages/zoom_detail --resolution 1920x1080 -s tests/video.gd -- --out=/tmp/zoom_video --seconds=14 --fps=60
```

Options: `--kind=fabric|skin`, `--width-start`, `--pixel-end`, `--tilt`, `--u`/`--v`, `--no-strands`, `--no-encode`, `--start-frame`/`--end-frame` (part of the frames), `--ease`.

```
godot --headless --path misc/noa/packages/zoom_detail --import
godot --headless --path misc/noa/packages/zoom_detail -s tests/run.gd                 # CPU checks, RESULT: PASS
godot --path misc/noa/packages/zoom_detail --resolution 1280x720 -s tests/shots.gd -- --kind=skin --f=1e-3,1e-4,1e-5,1e-6,1e-7,1e-8 --out=/tmp/zoom_skin
godot --path misc/noa/packages/zoom_detail --resolution 1280x720 -s tests/shots.gd -- --kind=fabric --f=1e-3,1e-4,1e-5,1e-6,1e-7,1e-8 --out=/tmp/zoom_fabric
godot --path misc/noa/packages/zoom_detail --resolution 1280x720 -s tests/precision.gd -- --scales=1,1000,100000
godot --path misc/noa/packages/zoom_detail --resolution 1920x1080 -s tests/cost.gd -- --kind=skin
godot --path misc/noa/packages/zoom_detail --resolution 1280x720 -s tests/fidelity.gd -- --kind=skin
godot --path misc/noa/packages/zoom_detail res://addons/zoom_detail/demo/zoom_demo.tscn    # wheel, Tab, drag
```

Test options are described at the top of each script. Run them without `--headless` and, on a machine without a display, under `xvfb-run`.
