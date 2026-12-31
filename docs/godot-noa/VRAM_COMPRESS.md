# Compress Lossless Textures (export option)

Export preset option `godot_noa/vram_compress` (off by default, also off for existing projects). Stacked on
"Convert Grey Textures" (`GREY_TEXTURES.md`), which handles the exact cases first.

Textures that the project imported as **lossless** (RGB8/RGBA8 with mipmaps, i.e. 3D textures, and HDR skies stored as
RGBE9995) are stored **VRAM compressed** in the exported copy: BC7 for colour/normal/data and BC6H for HDR on desktop, ASTC 4x4
or ETC2/EAC on phones (see below). The graphics
memory drops to a quarter (BC7) and nothing has to be decoded while loading. Project files and import settings are
never touched, the editor still shows the original.

This is **not exact**, so every texture is compressed, decompressed and measured against the original before it is
used. If the error is above the limit of its kind, the texture stays lossless.

## Formats per platform

* Desktop (the preset has the `s3tc`/`bptc` features): BC7, BC6H for HDR.
* Phones (Android, iOS, web without BC): **ASTC 4x4** (default, 1 byte per pixel, error close to BC7) or **ETC2/EAC**
  (RGB 0.5 byte per pixel, normal maps RG11 1 byte per pixel, clearly more error on colour), set with
  `godot_noa/vram_compress_mobile_format`. An Android preset always has both features, so the option decides. A device
  that lacks the chosen format decompresses it when loading (the engine does that for every unsupported format), which
  costs back the memory but not the picture.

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
* HDR textures on phones: BC6H only exists on desktop, and ASTC HDR is not on every phone. They stay as they are.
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

## Measured on phones' formats

material_testers textures (aligned sizes only), 99th percentile of the error against lossless, and the size of the
mipmapped texture as a share of the lossless file in the pack:

| Texture | ETC2 | ASTC 4x4 | ASTC 8x8 |
| --- | --- | --- | --- |
| rock_albedo (colour) | dE 5.3, 42 % | dE 2.7, 84 % | dE 4.9, 21 % |
| sand_albedo (colour) | dE 10.9, 36 % | dE 4.3, 71 % | dE 21.6, 18 % |
| texture_bricks (colour) | dE 9.9, 33 % | dE 5.2, 65 % | dE 8.9, 16 % |
| texture_bricks_normal | 5.3 deg, 54 % | 8.3 deg, 54 % | 18.8 deg, 14 % |
| sand_normal | 5.1 deg, 45 % | 7.9 deg, 45 % | 26.6 deg, 11 % |
| texture_bricks_metal (data) | 7 levels, 108 % | 1 level, 216 % | 3 levels, 54 % |

So ASTC 4x4 meets the default limits for colour, ETC2 does not for most photos; ETC2 is better for normal maps; 8x8
is too lossy for the default limits and is not offered. Data maps get bigger than their lossless WebP in every
format (grey ones are better served by the exact one channel conversion first). On the whole material_testers
export for Android (ASTC 4x4, without the grey conversion) 14 textures went from 69.7 to 17.4 MiB of graphics memory
and from 18.0 to 17.4 MiB of file size; with the grey conversion on and ETC2, 5 textures went from 26.4 to 5.9 MiB
(file 11.9 to 5.9 MiB). The export takes a few seconds for these textures (ETC2/ASTC are fast; BC7 is the slow one),
so no cache was added.

## Measured on desktop

material_testers (Godot demo projects), BC7 against the lossless textures, dE76 / degrees / levels, 99th percentile:
rock_albedo 2.8, sand_albedo 6.3, texture_bricks 5.3, texture_bricks_normal 7.7 degrees, wool_normal 8.5 degrees,
sand_normal 9.1 degrees, sand_metal 5 levels, wool_albedo 11 (kept lossless with the default limits). 7 textures are
converted with the default limits there: graphics memory 28.7 -> 7.2 MiB, file size 8.9 -> 7.2 MiB. The same
13 material screenshots (Forward+, lavapipe) differ from the lossless ones by PSNR 57 to 85 dB (largest single pixel
difference 33 of 255, in the rock material). Skies were not measured on a full size picture here (BC6H in the debug
build is too slow); the test uses a small sky (error 0.02 stops against a limit of 0.25), and an earlier measurement
on a crop gave 53 dB. Test: `tools/godot-noa/test_vram_compress.py`.
