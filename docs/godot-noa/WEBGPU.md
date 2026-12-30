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
  `render_forward_mobile.cpp`, `mesh_storage.cpp` resolved. **The WebGPU versions of `engine.js` hunks and the whole
  of `preloader.js` were taken, which drops two GodotN web features for now:** the gzip-compressed download loader
  ("Compress Download") and the loading bar stage hooks (`setDownloadsDoneFunc`). They need to be ported on top of the
  new preloader before this goes anywhere near master.
- `godot_js_os_first_frame()` is only called in the non-WebGPU main loop path.
- GodotN's ray tracing interface (scratch offsets, `command_update_blas`) is stubbed in the WebGPU driver (errors out;
  ray tracing stays Vulkan only).
- `mesh_storage.cpp`: range-for over a `Vector` replaced by an index loop (4.9-dev `Vector` is copy-on-write).

## Known limits

See `drivers/webgpu/README.md` section 10. Notably MSAA is always 4x, no wireframe, no recovery from device loss,
Forward+ needs 48 sampled textures per stage (otherwise Mobile is used).
