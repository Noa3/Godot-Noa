# WebGPU web export (trial port)

Status: **experimental, optional** (decided by Noa 2026-12-30): a separate web template, never the default. The build option `webgpu=yes` is off by default; WebGL (Compatibility) stays the default web renderer.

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

## Export switch

The switch is the existing project setting `rendering/renderer/rendering_method.web`:

| Setting | Export |
|---|---|
| `gl_compatibility` (default) | WebGL 2, templates `web_*_release.zip` as before |
| `mobile` or `forward_plus` | WebGPU, templates `web_webgpu_*_release.zip` (`web_dotnet_webgpu_*` for C# projects) |

The export plugin picks the template from the setting and writes `"renderingDriver": "webgpu"` into the page's
`GODOT_CONFIG`. The export dialog shows a notice that players need a browser with WebGPU. A game exported with
Compatibility does not contain any WebGPU code: it uses the unchanged WebGL template. Only the single-threaded variants
are built (`web_webgpu_nothreads_debug.zip` and `web_webgpu_nothreads_release.zip`); the Export Template Manager lists them as
"Web WebGPU Single-Threaded".

Building the template (the file name `godot.web.template_release.wasm32.nothreads.zip` is the same as for WebGL, so
rename it when installing):

```
scons platform=web target=template_release webgpu=yes opengl3=no threads=no dlink_enabled=no optimize=size lto=none
cp bin/godot.web.template_release.wasm32.nothreads.zip <templates>/web_webgpu_nothreads_release.zip
```

C# projects work with the WebGPU template too (checked 2026-12-30 in headless Chromium with a software GPU: C# script,
signal, LINQ, timer, 3D mesh with the Mobile renderer through WebGPU). Build it like the C# web template in
`CSHARP_WEB.md`, with `webgpu=yes opengl3=no` added, and install it as `web_dotnet_webgpu_nothreads_release.zip`.
Sizes of that test (3D, minimal modules): template wasm 30.6 MB raw, 10.1 MB gzip, 8.3 MB brotli.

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
