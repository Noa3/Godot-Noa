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
- **Memory:** the result has mipmaps and is compressed, so it needs a quarter (BC1) to a half (BC3, BC5) of what an
  uncompressed texture needs. How, in this order:
  - **On the graphics card, as the last compute step** (`compress`, desktop cards that read S3TC/BC): the shader
    `compress_gpu.glsl` builds the mipmaps and packs every level into BC1 (opaque colour and data, `FORMAT_DXT1`),
    BC3 (images with transparency, `FORMAT_DXT5`) or BC5 (normal maps, `FORMAT_RGTC_RG`). It is part of the module, so
    it works in exported games with the standard templates and needs neither `cvtt` nor Betsy. It is a fast encoder
    (principal colour axis per 4 x 4 block, nearest of 4 or 8 palette values), as good as the engine's own CPU encoder
    on the test texture (37.3 dB against 35.0 dB PSNR on lavapipe; not compared on photographs yet).
  - **On the CPU**, for phones and other cards: `Image.compress` with whatever this build has (`cvtt`, `etcpak` for
    ETC2, `astcenc` for ASTC). Betsy ships no ETC2 or ASTC shader, so these two stay on the CPU. Without a compressor
    the texture is stored uncompressed, which needs 4 times the memory of the original (`get_note(path)` says so).
  `get_result_bytes(path)` returns the memory a finished texture takes, for a budget.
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
- Compression on the GPU for ETC2 and ASTC (phones). Only the three desktop formats are encoded on the card; on a
  phone the CPU compressors of the build are used, and exported games without one keep the result uncompressed.

## Tests

`modules/texture_upscale/tests/project`. Run `godot --headless --path modules/texture_upscale/tests/project` for the 34
CPU checks, and with a display and `--rendering-driver vulkan` for 26 more that compare the graphics card with the CPU
and check the compressed results (BC1/BC3/BC5 format, mip count and data size, PSNR against the CPU encoder, alpha)
(60 in all). They cover the filter, seamless wrap, normal maps, alpha and greyscale, pixel-art refusal, the awaitable run,
cache hit and miss, `max_size`, cancel, an empty list, pruning, freeing a running node and textures exported smaller.
Run on a software Vulkan device (lavapipe) and the dummy display driver; not run on a real graphics card or in an
exported game.
