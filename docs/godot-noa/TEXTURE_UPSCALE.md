# Texture upscaling (module `texture_upscale`)

`TextureUpscaler` is a node that enlarges textures while a game loads, so that a game can ship smaller textures.
It is off unless a scene contains the node; a project that never uses it gets it left out of slim export templates.

## What it does

```gdscript
var up = TextureUpscaler.new()
add_child(up)
up.progress_changed.connect(func(p, status): $ProgressBar.value = p * 100.0)
up.start(["res://textures/wall.png", "res://textures/floor.png"])
await up.finished
$Wall.material_override.albedo_texture = up.get_result("res://textures/wall.png")
```

Put it next to `ShaderWarmupScreen` in the loading screen: both report progress and both can be awaited.

- **Method:** the built-in method is a filter: Lanczos, an optional unsharp mask and optional fine grain whose size
  follows the texture's own finest detail. It needs no extra file and no model.
  - **CPU** (always there, the fallback): worker threads, 1024 x 1024 result in about 0.1 s (filter) to 0.35 s (with
    sharpening and grain) per thread.
  - **Graphics card** (`use_gpu`, default on, colour images with 3 or 4 channels): the same filter as compute shaders
    (`upscale_gpu.glsl`) on a rendering device of its own, created and used by one thread of its own, so the game's
    rendering is not touched and the CPU is free. Needs a rendering device (Vulkan, Metal, D3D12); with the
    Compatibility renderer it still works where the driver can create one, and falls back to the CPU otherwise.
    The result is read back, so the cache, mipmaps and compression work as for the CPU.
    GPU and CPU results differ by 0.1 to 0.2 levels on average and 2 levels at most (rounding), tested on a software
    Vulkan device. Speed on a real card is not measured yet.
- **Seamless:** with `tileable` (default) the edges wrap around, so a tiling texture stays seamless.
- **Exported smaller:** a texture that was exported at a lower resolution (export option "Lower Texture Resolution",
  `docs/godot-noa/TEXTURE_SCALE.md`) still reports its original size. With `restore_original_size` (default) the node
  uses the whole-number factor (2 to 8) that brings it back to that size instead of `scale`.
- **Kinds:** `KIND_COLOR` gets sharpening and grain. `KIND_DATA` (roughness, metallic, masks) and `KIND_NORMAL` get the plain
  filter; normals are made unit length again.
- **Memory:** the result has mipmaps and is compressed for the card's format when this build has a compressor (`cvtt` for
  desktop formats, `etcpak`, `astcenc`). Without one the texture is stored uncompressed, which needs 4 times the memory of
  the original (`get_note(path)` says so). Standard export
  templates have no BC compressor: build them with `cvtt_export_templates=yes` if you want compressed results on desktop.
- **Cache:** `user://texture_upscale_cache/`, key = SHA-256 of the pixels and all settings. The folder is cut below
  `cache_limit_mb` (default 512) after each run by deleting the oldest files.
- **Left alone, with a message through `texture_failed`:** pixel art and colour images with 256 colours or fewer, HDR images,
  results larger than `max_size` (default 4096).

## Not in this stage

- A neural model. `tools/godot-noa/upscale_compare/` compared the filter with two Real-ESRGAN models on 9 CC0 photo
  textures (512 to 1024, Noa's PC, results in the project files under `upscaling/foto-test/`). Means PSNR / SSIM:
  Lanczos 31.04 / 0.809, Lanczos + sharpen 30.68 / 0.824, x4plus 27.65 / 0.704, animevideov3-x2 29.65 / 0.767. The big
  model invents structure (denim turned into a building front), so no model is shipped. The interface stays open for one.
- The editor tool, and upscaling in the background by camera distance.
- Compression on the GPU (Betsy). Exported games only get compressed results if the templates are built with
  `cvtt_export_templates=yes` or `betsy_export_templates=yes`; plan video memory for uncompressed results otherwise.

## Tests

`modules/texture_upscale/tests/project`. Run `godot --headless --path modules/texture_upscale/tests/project` for the 34
CPU checks, and with a display and `--rendering-driver vulkan` for 16 more that compare the graphics card with the CPU
(50 in all). They cover the filter, seamless wrap, normal maps, alpha and greyscale, pixel-art refusal, the awaitable run,
cache hit and miss, `max_size`, cancel, an empty list, pruning, freeing a running node and textures exported smaller.
Run on a software Vulkan device (lavapipe) and the dummy display driver; not run on a real graphics card or in an
exported game.
