# Zoom Detail Kit: endless zoom into a material

Optional package (`misc/noa/packages/zoom_detail`, id `zoom_detail`). A cloth swatch and a skin patch that stay detailed from 1 m of view width down to a single fibre or a cell plate, without a switch between textures. GDScript and shaders only, no engine change. Nothing changes in a project that does not use it.

It is a **material** question, not a mesh question. The geometry stays what it is; the shader adds detail in bands, chosen by how big a pixel is on the surface.

## Design

**Bands by pixel footprint.** Each band has a cell size `T`. With `f` the size of a pixel on the surface (meters, the screen pixel size divided by the cosine to the normal), a band is faded in by `1 - smoothstep(0.08 T, 0.4 T, f)` and out again when its cells are more than a few screens large (`zoom_near_weight`). Only bands with a weight above 0.002 are evaluated, so one or two hashed bands run per pixel; cheap smooth bands always run. Fading is continuous in `f`, so there is no popping while zooming.

| Band | Fabric (T) | Skin (T) |
| --- | --- | --- |
| 0 | weave, 2 mm (over/under crimp) | creases, 30 mm |
| 1 | ply twist, 0.5 mm | fine line network, 1.5 mm |
| 2 | fibres (two crossing families), about 8 µm | pores with hair-root core, 0.3 mm |
| 3 | fibre surface (scales, striations), about 2.6 µm | cell plates (Voronoi), 30 µm |
| 4 | | micro relief, 3 µm |

**No shimmer.** What a pixel can no longer resolve is not thrown away: the variance of the faded-out normal detail is folded into roughness (`zoom_fold_roughness`), so the specular lobe widens instead of sparkling. Albedo differences between yarns or blotches fade the same way. Screen-space subsurface scattering is faded out as pixels get small, because Godot's blur smears micro detail (it produced a 32 px plaid pattern at 1 µm pixels).

**Precision.** 32-bit UV or position cannot address a 3 µm cell on a 30 cm patch, let alone a 30 km one. Coordinates are therefore a **cell index plus a local position** in band 0, and finer bands are exact integer subdivisions (`zoom_refine`). Cell indices wrap at 2^19 (`ZOOM_WRAP`); the hash reduces every index the same way, so the pattern repeats and neighbours stay consistent. On top of that `ZoomSurface` finds the focus point under the screen centre in 64-bit (GDScript scalars are doubles, a custom Möller–Trumbore replaces `TriangleMesh.intersect_ray`, which rejects triangles below a few millimeters) and sends the shader the focus point relative to the camera. The shader adds only the small offset of each pixel ray (exact tangent plane intersection where it agrees with the mesh depth). The mode is `auto`: naive UV coordinates while pixels are larger than 50 nm, anchored below.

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

**Fidelity against a 3x supersampled reference** (`tests/fidelity.gd`, RMS, "fade" is the default, "no fade" evaluates every band at full strength, "flat" has no zoom detail at all):

| Pixel size | fabric fade / no fade / flat | skin fade / no fade / flat |
| --- | --- | --- |
| 1 mm | 4.0 / 12.3 / 4.9 | 2.1 / 15.3 / 3.4 |
| 100 µm | 4.3 / 12.1 / 12.9 | 8.5 / 22.8 / 14.4 |
| 10 µm | 0.7 / 12.5 / 14.4 | 8.2 / 15.4 / 25.6 |
| 1 µm | not measured | 6.9 / 3.5 / 28.6 |

(Fabric rows are 1e-3, 1e-4, 1e-5; skin rows 1e-3, 1e-4, 1e-5, 1e-6.) Shimmer for a quarter-pixel camera move: 1-5 with fade, 15-19 (fabric) and 5-30 (skin) without. At 1 µm and below, resolved detail moves with the camera, which also counts in this number, and the faded picture is slightly softer than the reference (that is the 6.9 against 3.5).

**Cost per band** (`tests/cost.gd`, median ms per frame, extra over the base material with lighting):

- Skin: pores +2.5 to +3.9 ms where visible, plates and micro relief +1 to +4 ms, creases and line network 0 to +1.7 ms. With nothing visible (1 mm pixels) the full shader costs the same as the base material.
- Fabric: every band 0 to +1.6 ms.

## Limits

- **Silhouettes need geometry.** The shader changes shading, not the outline. Single threads, hairs and the fibre fuzz at the edge of the cloth only exist if there is geometry. A hair leaving a pore is the main example in the idea this trial started from; it is not in this package.
- **BBMesh is the wrong tool for that.** It is a cluster LOD for static triangle meshes and needs a built mesh. Strands are procedural and many. The suitable approach is generated strand geometry near the camera: a MultiMesh of tapered tubes or ribbons within a radius of the focus point, spawned only when `f` is small, placed by the same hash as the pores (a GDScript copy of `zoom_hash`), culled when the camera leaves. This is a follow-up, not part of 1.0.
- **Engine float limits.** The shader pattern is exact, the mesh is not: vertices are 32-bit, so vertex noise is about 6e-8 times the distance from the camera. For geometry far from the origin, use `large_world` FloatingOrigin or a `precision=double` build. The near plane must stay above about 5e-7 m.
- **Perspective cameras only** for anchored mode; an orthographic camera falls back to naive coordinates.
- **Known artefacts in the stills.** At pixel sizes of 100 nm and below the skin shows a few straight seams where the plane intersection and the mesh depth disagree, and the fabric below 10 µm looks stylised (smooth facets of one fibre family). This is a trial; the look of the deepest levels is not tuned. The 3 nm step is a zoom into one cell plate and is intentionally almost smooth.
- The fabric and skin parameters are guesses by eye. Nothing was measured on real cloth or skin.

## Testing on a PC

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
