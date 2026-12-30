# WebGPU web export (trial port)

Status: **trial, not merged, opt-in build option** (`webgpu=yes`, off by default).

This branch carries the WebGPU rendering driver of
[komm64/godot-webgpu](https://github.com/komm64/godot-webgpu) (branch `4.8`, commit `f5cbdb0`, MIT) on
top of GodotN master. The driver (`drivers/webgpu/`) was written by komm64 (who credits David Walter and Shane
Gadsby for earlier drivers); it translates SPIR-V to WGSL with spirv-cross-wgsl (`thirdparty/spirv-cross-wgsl/`,
Apache-2.0 or MIT) and runs Forward+ and Mobile in browsers with WebGPU and JSPI. Compatibility (WebGL 2) stays
the default web renderer and is not changed by this branch.

Build (Emscripten 6.0.12 or later):

```
scons platform=web target=template_release webgpu=yes opengl3=no threads=no dlink_enabled=no
```

Set `rendering/renderer/rendering_method.web` to `mobile` or `forward_plus`, and add `"renderingDriver": "webgpu"`
to `GODOT_CONFIG` in the exported page.

## What was changed to fit GodotN

- Merge conflicts in `platform/web/js/engine/engine.js`, `preloader.js`, `web_main.cpp`, `export_plugin.cpp`,
  `render_forward_mobile.cpp`, `mesh_storage.cpp` resolved. The WebGPU loader (device request next to the engine
  download, JSPI `callMain`) was taken, and GodotN's gzip download loader ("Compress Download", PR 28) and the loading
  bar stage hooks (`onStage`, downloads-done notification, PR 446) were ported on top of it.
- `godot_js_os_first_frame()` is called after the first frame of the WebGPU loop too.
- GodotN's ray tracing interface (scratch offsets, `command_update_blas`) is stubbed in the WebGPU driver (errors out;
  ray tracing stays Vulkan only).
- `mesh_storage.cpp`: range-for over a `Vector` replaced by an index loop (4.9-dev `Vector` is copy-on-write).

## Frame trace and in-flight experiment (for the benchmark)

- `godot_js_webgpu_trace()` reports spans of the frame to the page: execute (command replay, upload, submit), submit,
  fence wait, pipeline wait, read-back wait, and for every submission the time until the browser reports the queue as done.
  The page enables it with `globalThis.godotWebGPUTrace = { frames: [], gpu: [] }` before the engine starts; without it
  every call returns at once. The benchmark page (`/mnt/project-files/webgpu/bench`) turns the rows into a fast/slow frame
  table and a GPU latency summary.
- `globalThis.godotWebGPUMaxInFlight = N` (default 0): `fence_wait()` does not suspend while at most N submissions are
  unfinished and no read-back is pending. Experiment, off by default; it exists to tell whether the 19 to 20 ms frames
  of the first PC run came from waiting for the browser's completion report.

## Known limits

See `drivers/webgpu/README.md` section 10. Notably MSAA is always 4x, no wireframe, no recovery from device loss,
Forward+ needs 48 sampled textures per stage (otherwise Mobile is used).
