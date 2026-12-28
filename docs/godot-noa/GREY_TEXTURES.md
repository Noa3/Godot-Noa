# Convert Grey Textures (export option)

Export preset option `godot_noa/convert_grey_textures` (off by default, also off for existing projects).

A lossless texture whose colour channels are always equal (an ambient occlusion, roughness or depth map that was saved
as RGB, typically a grey JPG) is stored as a one channel texture (`L8`, or `LA8` if it has a varying alpha) in the
exported copy. The graphics card has no 3 byte format, so such a texture takes 4 bytes per pixel there; as `L8` it
takes 1. Project files and import settings are never touched, the editor still shows the original.

## Exact, not approximate

* Every mip level is decoded and checked: red = green = blue for every pixel, alpha 255 everywhere (otherwise `LA8`).
* The converted picture is converted back and compared byte by byte with the original; one different byte keeps the
  texture as it was. (`Image::convert` to `L8` is the Rec. 709 luminance with weights that sum to exactly 65536, so a
  grey pixel maps to itself.)
* WebP and PNG stored textures keep their data: the texture loader converts every level to the format in the header,
  so only the header changes and the file size stays the same. Raw (uncompressed) textures are rewritten and get 3
  or 4 times smaller.

## Why only some textures are converted

One channel formats have no sRGB view in the RenderingDevice (D3D12 has no 8 bit sRGB format at all). A grey texture
that a material reads as a colour (`albedo_texture`, `emission_texture`, `detail_albedo`) would be decoded from sRGB
as RGB8 but not as L8, so it would look different. A texture is therefore converted only if the project provably reads
it as linear data:

* it is assigned to one of the linear slots `roughness_texture`, `metallic_texture`, `ao_texture`,
  `heightmap_texture`, `rim_texture`, `clearcoat_texture`, `anisotropy_flowmap`, `subsurf_scatter_texture`,
  `refraction_texture`, `detail_mask` of a StandardMaterial3D / ORMMaterial3D in a text resource (`.tres`, `.tscn`,
  `.material`), and
* nothing else refers to it: no colour slot, no node property, no binary resource or imported scene (`.scn`, `.res`,
  `.glb` ...), no mention in a script, shader, setting or other text file (full path, file name, or a string that ends
  with its folder, like `"res://textures/" + name`).

ShaderMaterials, packed ORM textures, normal maps and textures inside imported 3D models are left alone.

## Known differences

* `Texture2D.get_image()` returns an `L8` (or `LA8`) image instead of `RGB8`/`RGBA8`. Exclude such files with the list
  `godot_noa/convert_grey_textures_exclude` (wildcards and folders, like the texture scale option).
* The file size does not shrink for WebP/PNG textures; the saving is graphics memory (and the time to upload it).

## Report

The export log shows one message: the number of converted textures, graphics memory and file size before/after, one
line per texture (biggest saving first: size, graphics memory, file size, error 0), and why textures were left as
they were.

## Measured

material_testers (Godot demo projects, 36 textures): 6 textures converted, graphics memory 29.6 -> 7.4 MiB, file size
unchanged. Screenshots of all 13 materials are byte-identical with and without the option in Forward+ and Mobile
(lavapipe); see the pull request for Compatibility. The test is `tools/godot-noa/test_grey_textures.py`.
