# Depth pyramid of the previous frame

`RendererRD::DepthPyramid` builds a mip chain of the opaque depth buffer after the opaque pass of the
Forward+ renderer. It is meant for occlusion culling (BBMesh on the GPU, many shadowed lights, foliage)
and for any other effect that needs a conservative depth hierarchy. Nothing is built unless some system
asks for it, so it costs nothing when unused.

## Using it

```cpp
// Every frame, from the system that wants the pyramid (keeps it alive for 2 more frames):
RendererRD::DepthPyramid::request(RendererRD::DepthPyramid::KIND_FARTHEST);

// Later, in a compute pass (the pyramid is owned by the renderer):
if (pyramid->is_valid(rb, KIND_FARTHEST)) {
    RID texture = pyramid->get_texture(rb, KIND_FARTHEST); // R32F, array layers = views, full mip chain
    Projection previous_vp = pyramid->get_view_projection(rb, KIND_FARTHEST, view);
}
```

- `KIND_FARTHEST` keeps the farthest depth per texel (min in reverse-Z). Use it for occlusion culling.
- `KIND_NEAREST` keeps the nearest depth (max in reverse-Z). Use it for screen space ray tracing.
- Mip 0 is half the depth buffer size. Two textures per kind are used alternately.
- `get_view_projection()` returns the world to clip matrix the pyramid was built with. Culling with an
  older pyramid must project with that matrix, not the current one.
- After `build()` ran in the current frame, `get_texture()` returns the current frame's pyramid, which is
  what a second culling pass (objects that became visible) needs.
- `is_valid()` is false when nothing was built yet, the data is older than 2 frames, or
  `DepthPyramid::invalidate_all()` was called since (camera cuts, `FloatingOrigin` shifts). Callers
  must then draw everything instead of culling.

## Shader include

`shaders/effects/depth_pyramid_occlusion_inc.glsl` provides `depth_pyramid_is_aabb_occluded()` and
`depth_pyramid_is_sphere_occluded()`. They are conservative: an object counts as visible when a corner
is behind the camera, outside the view, or when in doubt.

## Test

Run on software Vulkan (lavapipe, 1152x648 scene with one box 5 m in front of the camera): the
farthest chain has 0 (sky) at the top mip and in mip 0, the nearest chain has the box depth
`near / distance` at all mips, the size is 576x324 with 10 mips.
