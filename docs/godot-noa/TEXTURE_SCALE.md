# Lower Texture Resolution (export option)

Textures are often the biggest part of a game. This export option stores the textures of one export preset with
fewer pixels, for example half the width and height on Android, so the download and the memory use shrink. The
default is **Original**, which changes nothing.

**Only the exported copy changes.** The project's picture files, their `.import` files and the imported data in
`.godot/imported` are not touched. Every export preset has its own setting, so Android can use Half while the PC
export keeps Original.

## Options (export preset, group "Godot Noa")

| Option | Default | Meaning |
|---|---|---|
| `godot_noa/texture_scale` | Original | Original, Half, Quarter, Eighth, or Maximum Size. Half is half the width and height, so about a quarter of the pixels. |
| `godot_noa/texture_max_size` | 1024 | For Maximum Size: the longest side after the change (rounded down to a power of two step, 2048 → 1024, 3000 → 750). |
| `godot_noa/texture_min_size` | 256 | A texture is never made smaller than this (longest side). Smaller textures stay. |
| `godot_noa/texture_scale_scope` | Textures With Mipmaps (3D) | Which textures. "All Textures" also takes 2D textures (see below). |
| `godot_noa/texture_scale_exclude` | empty | Textures to keep, comma or line separated: `res://ui/*`, `*_icon.png`, `res://characters/`. |
| `godot_noa/texture_scale_cache` | on | Keeps results that needed decoding in the editor cache (`godot_noa_texture_scale`, 2 GiB limit). |

Per texture, in the Import dock: **Export › Lower Resolution** (`export/lower_resolution`): Follow Export Preset (default),
Keep Original, Half, Quarter, Eighth. Keep Original wins over everything; Half/Quarter/Eighth apply to every export of the
project and ignore the exclude list, the scope and the minimum size. The option is only read by the exporter; the importer
does not use it.

After the export a short report appears in the export log: how many textures got smaller, size before and after, the five
biggest savings, and how many were left as they were and why, with their size. When textures without mipmaps (2D, skies, backgrounds) take 1 MiB or more and the scope is "3D only", the report points that out, because big sky pictures are not covered by that scope.

## How it works

A `.ctex` file (the imported texture) stores two sizes: the **original size** in its header, which the texture reports
(`Texture2D.get_size()`) and which sprites, UI, tile sets and nine-patches use for drawing, and the pixels that are
actually stored. Normally both are the same (they differ when `process/size_limit` is used). This option only changes
the stored pixels. The header keeps the original size, so a sprite is drawn exactly as big as before, just from fewer
pixels. 3D uses UV coordinates and does not care about the pixel count.

* With mipmaps (the 3D case), the smaller levels are already in the file. The biggest levels are cut out, nothing is
  decoded or compressed again, so VRAM compressed textures (BC, ETC2, ASTC), lossless and lossy textures lose no extra
  quality, and normal maps keep the unit length that was computed when the mipmaps were made. This is fast.
* Without mipmaps (2D, scope "All Textures"), the picture is decoded, resized (Lanczos; normal maps through the
  mipmap code, which renormalises) and stored the same way as before (lossless PNG/WebP, lossy WebP with the import
  quality, or an uncompressed format). VRAM compressed textures without mipmaps and Basis Universal textures are left alone.
  Results are cached.
* SVG textures, cube maps, texture arrays, 3D textures and streamed textures (`.stex`) are left alone.

## What to know

* Scripts that read pixels (`Texture2D.get_image()`, collision bitmaps, height maps, data textures) get the smaller picture
  while `get_size()` still returns the original size. Use Keep Original for such textures. The default scope (only
  textures with mipmaps) avoids most of them.
* 2D textures drawn at the same size look softer. Tile sets with a linear filter and tiles that touch can show seams more
  easily. If the project's default texture filter is Nearest (pixel art), textures without mipmaps are left alone in
  "All Textures" scope unless the import settings say otherwise.
* Fonts are not textures of this kind and are never changed.
* The size mark for other tools: the original size is the width and height in the `.ctex` header (bytes 8 to 15, two
  32-bit numbers). A texture whose stored pixels (bytes 40 to 43, two 16-bit numbers) are smaller than that was made
  smaller by an export or by `process/size_limit`. A tool that scales textures up again while loading can use the original
  size as the target.

## Test

```
python3 tools/godot-noa/test_texture_scale.py --editor bin/godot.linuxbsd.editor.x86_64
```

Exports `tools/godot-noa/tests/texture_scale_project` headless with the option off, Half, Quarter and Maximum Size,
checks the reported and stored sizes, the exceptions, that normal maps stay unit length, that the cache gives identical
packs and that the project files are not changed.
