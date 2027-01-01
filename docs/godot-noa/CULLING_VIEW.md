# Culling view: why was this object not drawn?

The **Culling** page of the Frame Debugger (debugger tab *Frame Debugger*, second page) answers one question: an object is not in the picture, which test threw it out? It counts the objects per reason, draws the bounding box of every hidden object in the colour of its reason, can freeze the camera that culling uses and draws the frozen view frustum, and shows the depth pyramid of the CPU occlusion culling as a picture.

The idea (colour the boxes by reason, freeze the culling camera, show the depth pyramid, count per reason) comes from a public article on GPU culling; the code is our own.

## Using it

1. Start the game from the editor (any renderer, also Compatibility).
2. Open *Frame Debugger > Culling* and tick **Show culling view**.
3. The table shows how many objects each reason removed in the last frame. The ticks choose whose boxes are drawn in the game (boxes are drawn over everything, with no depth test). **Outside the view** and **Layer mask** are off by default because they hide most of a scene all the time.
4. **Freeze culling camera** keeps culling (frustum, visibility ranges, small object culling, occlusion buffer) at the camera of that moment while the picture still follows the live camera. Fly away from the frozen camera: what disappears at the edge of the white frustum is what culling would hide. Objects that only the frozen camera sees may lack their shadows (the shadow maps are not frozen).
5. **Occlusion buffer** shows a mip of the depth pyramid that the CPU occlusion culling built (dark is near, white is far or nothing drawn there). Objects behind it are hidden.

The line *Occlusion culling: ...* shows the state of the load guard ([OCCLUSION_GUARD.md](OCCLUSION_GUARD.md)). If it says *off* or *paused*, "Occluded" stays at zero on purpose.

## The reasons

An object is counted once, for the first test that fails, in this order:

| Reason | Meaning | Where it comes from |
|---|---|---|
| Layer mask | The camera's cull mask does not contain the object's layer. | `Camera3D.cull_mask` |
| Room or hidden by script | Hidden by room culling or by `RenderingServer.instance_set_cull_hidden()`. | [ROOM_CULLING.md](ROOM_CULLING.md) |
| Outside the view | Outside the left, right, top, bottom or near plane. | frustum test |
| Too far (far plane) | Behind the far plane. The view tells this apart from "outside" by testing the far plane again for objects the frustum test rejected. | `Camera3D.far`, [CAMERA_RANGE.md](CAMERA_RANGE.md) |
| Visibility range | `visibility_range_begin/end` of the object or of its visibility parent. | `GeometryInstance3D` |
| Too small | Smaller than `rendering/limits/small_object_culling/min_pixels`. | [SMALL_OBJECT_CULLING.md](SMALL_OBJECT_CULLING.md) |
| Occluded | Completely behind an `OccluderInstance3D`. | [OCCLUSION_GUARD.md](OCCLUSION_GUARD.md) |

Only what is drawn as an object counts: meshes, multimeshes and particles. Lights, probes, decals and objects that only cast shadows do not. A multimesh is one object. The boxes and the frustum of the view itself are not counted.

Not covered yet: the GPU culling of BBMesh (per cluster), and per-light shadow culling. See "Adding reasons" below.

## From a script

Only in the editor and in debug builds (check `OS.is_debug_build()`):

```gdscript
CullingView.set_enabled(true)
CullingView.set_box_reasons((1 << CullingView.REASON_MAX) - 1)   # boxes for every reason
await get_tree().process_frame
await get_tree().process_frame
var stats = CullingView.get_stats()
print(stats["hidden"][CullingView.REASON_SMALL], " objects are too small")
```

Reference: the class `CullingView`. `CullingView.set_viewport()` watches another viewport than the main window.

## What it costs

- **Release templates (exported games):** nothing. The code is behind `#ifdef DEBUG_ENABLED`; the module is built only for the editor and debug templates (as before), and the new culling code compiles to exactly the old code. Checked: the release objects of `renderer_scene_cull`, `renderer_scene_occlusion_cull` and `renderer_culling_debug` contain no `CullingDebug` symbol.
- **Editor and debug builds, view off:** one well-predicted branch per instance that was not drawn (plus one store of the reason). Nothing is locked, copied or allocated.
- **View on:** a counter per instance, a box copy for the reasons with ticked boxes, and a few lock acquisitions per frame (per culling batch, never per object). Boxes are capped at 20 000 per frame; more are counted but not drawn (the page says so).

## How it works

- `servers/rendering/renderer_culling_debug.h` (`CullingDebug`, editor and debug builds only) collects what the renderer finds. `RendererSceneCull::_scene_cull` tests in the same order as before; in debug builds the tests are wrapped so the first failing one is remembered, and each culling batch merges its counts and boxes once at its end.
- Freezing replaces the camera used for culling in `render_camera` and `_render_scene` (frustum, light culler, visibility ranges, small object culling and the occlusion buffer update). Rendering, LOD selection and shadow cascades stay on the live camera.
- `modules/frame_debugger/culling_view.*` (`CullingView`) switches it on, draws the boxes as one `MultiMesh` of a wire cube with per-instance colours and the frozen frustum as a line mesh (both with culling and shadows off, and excluded from the counts), and sends stats and the occlusion picture to the editor four times a second.
- The editor page is in `modules/frame_debugger/editor/frame_debugger_panel.cpp`.

## Adding reasons (for example BBMesh clusters)

Other culling systems report what they hide, in their own units, with

```cpp
#ifdef DEBUG_ENABLED
if (CullingDebug *debug = CullingDebug::get_singleton(); debug && debug->is_enabled()) {
    debug->report_counter("BBMesh GPU", "Frustum", clusters_culled);
}
#endif
```

Counts are summed per frame of the watched viewport and show up under the table as `group / reason: count` (and in `get_stats()["external"]`). Read GPU counters back only while `is_enabled()` is true. Per-cluster boxes are not part of this.

## Limits

- The counts are from the CPU culling of the main window (or the viewport set with `set_viewport`). If several cameras render into it (camera stack), the last one wins.
- Reflection probes and shadow passes are not looked at.
- The picture of the GPU depth pyramid (`RendererRD::DepthPyramid`, used by BBMesh GPU occlusion) is not shown yet; only the CPU occlusion buffer is.
- With `--headless` there is no culling; the view says so.

## Test

`tests/culling_view` builds one object for every reason and checks the counts, the boxes, the frozen camera and the picture of the occlusion buffer:

```bash
godot --path tests/culling_view --rendering-method forward_plus   # also: mobile, gl_compatibility
# --out=<name> also saves <name>_boxes.png, <name>_frozen.png, <name>_depth.png
# Output: RESULT: PASS (exit code 0) or RESULT: FAIL <reason> (exit code 1)
```

Needs the `raycast` module (occlusion). Checked in the cloud with software Vulkan and GL in all three renderers.
