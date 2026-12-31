# Compatibility: realtime reflection probes stayed black

## Finding

In the Compatibility renderer, a reflection probe with `UPDATE_ALWAYS` showed nothing (black) on a metal surface; with `UPDATE_ONCE` it worked. This was noticed because the floor in `tests/probe_roughness` stayed black in a PC run with Compatibility.

Measured with `tests/probe_realtime` (a closed room of unshaded walls, probe in the middle, rough metal sphere, camera in the room; the sphere centre reflects the wall behind the camera, first cyan, then red):

| Compatibility (software GL) | first frame (expected cyan) | after wall turns red (expected red) |
|---|---|---|
| before, `UPDATE_ALWAYS` | 0.00 / 0.00 / 0.00 FAIL | 0.00 / 0.00 / 0.00 FAIL |
| before, `UPDATE_ONCE` | 0.00 / 0.93 / 0.93 ok | 0.93 / 0.00 / 0.00 ok |
| after, `UPDATE_ALWAYS` | 0.00 / 0.93 / 0.93 ok | 0.93 / 0.00 / 0.00 ok |

Forward+ and Mobile (software Vulkan) passed the test before.

## Cause

With `UPDATE_ALWAYS`, `RendererSceneCull::render_probes` renders the six faces and filters the roughness levels in the same call. The scene renderer ends every render with `reset_gl_state()`, which leaves `GL_CULL_FACE` (back faces) enabled. `CubemapFilter::filter_radiance` draws a single triangle and sets no state itself, so right after the scene render it was culled and discarded: the radiance map stayed empty. With `UPDATE_ONCE` the filter steps run in later frames, after other drawing has changed the state (presumably the canvas, not checked individually); that is why it worked there. Evidence: if the filter step of `UPDATE_ALWAYS` is spread over several frames, it also comes out right.

## Fix

`filter_radiance` switches `GL_CULL_FACE` off for the filter pass and restores the previous state (`drivers/gles3/effects/cubemap_filter.cpp`). No setting is needed: before, `UPDATE_ALWAYS` showed nothing in Compatibility.

With the fix, `tests/probe_roughness` in Compatibility (software GL) measures a total error of 0.0814 (roughness 0.3 / 0.6 / 1.0: 0.066 / 0.102 / 0.076); before, the floor was black.

## Checking

```
godot --path tests/probe_realtime --rendering-method gl_compatibility
godot --path tests/probe_realtime --rendering-method gl_compatibility -- --once
godot --path tests/probe_realtime --rendering-method forward_plus
godot --path tests/probe_realtime --rendering-method mobile
```
Each prints `PROBEMODE done ok` (before, in Compatibility without `--once`: `FAIL`).
