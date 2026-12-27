# Compress Lossless Textures (export option)

Export preset option `godot_noa/vram_compress` (off by default, also off for existing projects). Stacked on
"Convert Grey Textures" (`GREY_TEXTURES.md`), which handles the exact cases first.

Textures that the project imported as **lossless** (RGB8/RGBA8 with mipmaps, i.e. 3D textures, and HDR skies stored as
RGBE9995) are stored **VRAM compressed** in the exported copy: BC7 for colour/normal/data, BC6H for HDR. The graphics
memory drops to a quarter (BC7) and nothing has to be decoded while loading. Project files and import settings are
never touched, the editor still shows the original.

This is **not exact**, so every texture is compressed, decompressed and measured against the original before it is
used. If the error is above the limit of its kind, the texture stays lossless.

## Limits (per way the texture is used)

The limit is on the value that 99 % of the pixels stay below (a few bad pixels do not decide, a patch of them does).

| Kind | Used as | Error measure | Option (default) |
| --- | --- | --- | --- |
| Colour | `albedo_texture`, `emission_texture`, `detail_albedo` | CIE L\*a\*b\* distance (dE76) | `godot_noa/vram_compress_colour_limit` (8.0) |
| Normal | `normal_texture` or imported as normal map | angle in degrees, normal rebuilt from red/green like the shader does | `..._normal_limit` (8.0) |
| Data | roughness, metallic, ao, height, ... slots | largest channel difference, levels of 255 | `..._data_limit` (4) |
| HDR | any (sky, probe) | relative error in stops (floor 1/64) | `..._hdr_limit` (0.25) |

A colour texture needs a perceptual measure and a normal map needs an angle, so one number (PSNR) is not used.

## What is not touched

* Textures whose use is not known (not in a StandardMaterial3D/ORMMaterial3D slot of a text resource, used by a node,
  named in a script, inside an imported model, a ShaderMaterial): the right error measure is unknown. They are
  measured and listed as kept with that reason.
* 2D textures (no mipmaps), already VRAM compressed textures, one or two channel textures.
* Sizes that are not a multiple of 4 pixels: the compressors would stretch the picture to the next multiple of 4.
* Platforms without BC7/BC6H (mobile: ETC2/ASTC are not supported yet). The report says so.
* Anything in the exclude list `godot_noa/vram_compress_exclude` (wildcards and folders).

## Report

One export message: converted textures (graphics memory and file size before/after, the error and its limit), and
**"Kept lossless"**: every texture that was held back, grouped by reason (error above the limit, how the project reads it
is not known, size not a multiple of 4), with the graphics memory that could be saved and the measured error. So a
developer can see what a looser limit or a change in the project would gain.

## Known differences and costs

* `Texture2D.get_image()` returns a decompressed image; reading pixels is lossy.
* The file may get **bigger**: BC7 is 1 byte per pixel, while smooth or mask-like textures are smaller as lossless WebP
  (the report shows both). PCK compression (`compress_files`) afterwards helps BC7 a little. Greys that materials read
  as data are better served by the exact one channel conversion, which runs first.
* Compressing takes time at every export (nothing is cached yet); the editor build used for the measurements was
  `optimize=none`, 1.5 to 8 s per megapixel.

## Measured

material_testers (Godot demo projects), BC7 against the lossless textures, dE76 / degrees / levels, 99th percentile:
rock_albedo 2.8, sand_albedo 6.3, texture_bricks 5.3, texture_bricks_normal 7.7 degrees, wool_normal 8.5 degrees,
sand_normal 9.1 degrees, sand_metal 5 levels, wool_albedo 11 (kept lossless with the default limits). 7 textures are
converted with the default limits there: graphics memory 28.7 -> 7.2 MiB, file size 8.9 -> 7.2 MiB. The same
13 material screenshots (Forward+, lavapipe) differ from the lossless ones by PSNR 57 to 85 dB (largest single pixel
difference 33 of 255, in the rock material). Skies were not measured on a full size picture here (BC6H in the debug
build is too slow); the test uses a small sky (error 0.02 stops against a limit of 0.25), and an earlier measurement
on a crop gave 53 dB. Test: `tools/godot-noa/test_vram_compress.py`.
