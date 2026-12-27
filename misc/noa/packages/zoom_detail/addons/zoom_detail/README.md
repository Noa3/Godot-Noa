# Zoom Detail Kit

Endless zoom into a material without a switch between textures: a cloth swatch from 1 m down to one fibre, a skin patch down to pores and cell plates. Optional, GDScript and shaders only, no engine change. Demo: `demo/zoom_demo.tscn` (mouse wheel zooms, Tab switches fabric and skin).

## Use

```gdscript
var surface := ZoomSurface.new()
surface.kind = ZoomSurface.Kind.SKIN           # or FABRIC
surface.mesh = ZoomDemoMeshes.skin()           # any mesh with UV and tangents
surface.uv_scale_m = 0.3                       # surface meters per UV unit
add_child(surface)
```

`ZoomSurface` finds the point under the middle of the screen each frame (64-bit) and hands it to the shader. With `auto_update = false` call `update_from_camera(camera)` yourself. To move the camera in, keep it near the origin and use `ZoomSurface.plan_zoom(pixel_size_m, viewport_height_px)`, which returns a distance and a field of view: the camera dollies in to 5 cm, then the lens narrows. `frame_focus(camera, u, v, distance)` places the surface so that the UV point sits in front of the camera.

The shaders can also be used alone (`shaders/zoom_fabric.gdshader`, `shaders/zoom_skin.gdshader`); without `ZoomSurface` they run in naive mode (UV based), which is exact down to about 10 µm pixels on a 30 cm patch.

## How it works

- Every band has a cell size and a fade by the **pixel footprint** on the surface. A band is evaluated only while its weight is above zero, so about one or two bands run per pixel.
- Detail that is smaller than a pixel is not drawn but folded into **roughness**, so the picture does not shimmer at a distance.
- Coordinates are a **cell index plus a local position**; finer bands are exact integer subdivisions. The CPU anchor keeps this exact below 10 nm.
- Screen-space subsurface scattering is faded out when pixels get small, because it smears micro detail.

## Limits

- **Where it ends.** `ZoomSurface.MIN_PIXEL_SIZE` says how far each kind is convincing: fabric 1 µm per pixel (single fibres), skin 100 nm per pixel (cell plates). Further in, the shader still works but shows no new structure. The demo stops there.
- The silhouette is the mesh. Single threads, hairs and the fibre fuzz at the edge need real geometry. BBMesh (a cluster LOD for static triangle meshes) is not the tool for that; generated strands are. For fabric, add a `ZoomStrands` node as a child of the `ZoomSurface` and set `enabled` (off by default; `max_strands` is the budget, `density` and `length_scale` shape the fibres). It builds loose fibres along the yarn edges around the focus point only, and only below `max_pixel_size` (6 µm per pixel). Skin hairs are not done yet.
- Engine limits: the camera near plane must stay above about 5e-7 m (use the telephoto path of `plan_zoom`), and mesh vertices are 32-bit (noise of about 6e-8 times the distance from the camera). For geometry far from the origin use the large_world FloatingOrigin or a double-precision build.
- Anchored mode needs a perspective camera.
- Skin cost: most of the skin's base price is the renderer's screen-space subsurface scattering, not the bands. `ZoomSurface.screen_space_scattering = false` skips that pass (cheaper, a little drier).

See `docs/godot-noa/ZOOM_DETAIL.md` for the measurements.
