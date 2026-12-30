# Triplanar normal maps

Part of the review of materials, shadows and reflections (ranking: `MATERIAL_CHECKS.md`, item 4).

Project setting `rendering/textures/triplanar/whiteout_normal_blend`. Default **off**, in new projects **on**. Acts on `StandardMaterial3D`/`ORMMaterial3D` with `uv1_triplanar` and a normal map, not on custom shaders.

## Finding

For triplanar, `BaseMaterial3D` sets a tangent frame per vertex in the vertex shader that matches the **dominant axis** of the normal. In the fragment shader the three projections of the normal map are then averaged **in the tangent space of that one frame** (`triplanar_texture(texture_normal, ...)`). This is correct only for the dominant projection. The other two projections lie in the wrong frame, and where neighbouring vertices have different dominant axes the frame is interpolated across the triangle and changes blockwise. Blocks and edges are visible on spheres, slopes, terrain and CSG.

## Fix

With the setting on, the three projections are blended with the whiteout method (Ben Golus, "Normal Mapping for a Triplanar Shader"): each projection is tilted with the surface normal, rotated back into world or object space and averaged by the triplanar weights. The result goes to the renderer as a normal map in a frame built in the fragment shader from the normal, so the result does not depend on the frame. Cost: a few dozen arithmetic instructions per pixel, only for triplanar materials with a normal map.

## Measurement

- **Calculation** (Python, 200 000 points on a sphere, bump height as a function, true normal from the gradient of the height): mean angular error 7.9° before against 1.8° with whiteout (95 % of the points: 19.8° against 4.2°). Also near the axes: 4.6° against 1.5°.
- **Image** (`tests/triplanar_normal`, software Vulkan): a sphere with a bump normal map against a reference that computes the same bumps directly from height. Mean deviation (brightness 0 to 1) from the reference:

| Blend sharpness | before | new |
|---|---|---|
| 0.5 (default) | 0.079 | 0.030 |
| 1.0 | 0.078 | 0.043 |
| 20 | 0.062 | 0.054 |

  A flat surface (one projection only) is at 0.019; that is the measurement limit set by the 8-bit texture.
- Run the test: `godot --path tests/triplanar_normal --rendering-method forward_plus -- [--sharp=0.5] [--zoom] [--world] [--flat] [--out=image.png]`, line `TRIPLANAR ...`. Switch the setting in its `project.godot`.

## Still open

Materials with the detail layer enabled (`detail_enabled`) and bent normal maps continue to use the old path, because the detail normal map is combined in the mesh's tangent frame.
