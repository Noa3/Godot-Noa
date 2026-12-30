# Module `sprite_atlas`: automatic atlas at export

Many different small textures drawn in a mixed order cost one draw call per switch. Measured (software Vulkan, 600 sprites, 24 textures, Mobile and Forward+ the same): **573 draw calls** individually, **24** when sorted by texture, **1** with an atlas. Godot's batching merges only directly consecutive identical textures. Measurement project: `tools/godot-noa/tests/atlas_drawcalls`.

## When it pays off

Measured on a PC (CPU time per frame, individual textures against atlas, mixed draw order):

| Case | Forward+ | Mobile | Compatibility |
|---|---|---|---|
| 600 sprites, 24 textures | 0.152 → 0.089 ms | 0.148 → 0.088 ms | 0.776 → 0.100 ms |
| 3000 sprites, 64 textures | 0.862 → 0.543 ms | 0.714 → 0.317 ms | 3.731 → 0.340 ms |

Draw calls fall to 1 in each case (573 and 2953 before). The biggest gain is with **Compatibility** (up to about 11 times less CPU time) and **Mobile**, because each draw call is more expensive there. **Recommendation: turn it on for Compatibility and Mobile.** With Forward+ the gain is small; in the 3000 case GPU time even rose slightly (0.099 → 0.308 ms, possibly measurement noise), so measure there first. Raw data and call: `tools/godot-noa/tests/atlas_drawcalls/README.md`.

## Switches

All in the project settings under `rendering/2d/sprite_atlas/`. The default is **off**, so existing projects do not change.

| Setting | Default | Meaning |
|---|---|---|
| `enabled` | off | Atlas at export |
| `max_texture_size` | 512 | Larger textures stay individual (an atlas brings nothing there) |
| `max_atlas_size` | 2048 | Size of one atlas page |
| `exclude` | empty | Exceptions: a file (`res://a/b.png`), a folder (`res://ui/`, with `/` at the end) or a pattern (`res://**/*_n.png`) |

The module is pure editor code (`module_sprite_atlas_enabled=no` removes it). There is nothing of it in the game, except that an atlas is a normal texture.

## What happens

Only the **exported copy** changes, never the project files. At export:

1. All scenes and resources of the project are read (without running them) and it is recorded where each texture is used.
2. A texture is packed only if **every** place that uses it works with an atlas slice: `Sprite2D.texture`, `AnimatedSprite2D` (through SpriteFrames) and `TextureRect.texture`.
3. Textures drawn in the same scene go into the same atlas where possible. Scenes with only one packable texture share a common atlas.
4. Each atlas is a lossless `.ctex` under `res://.godot/exported/sprite_atlas/`, and each packed texture becomes an `AtlasTexture` (with `filter_clip`) on its slice in the game. `load("res://x.png")` therefore still returns a texture that looks the same in sprites and buttons.
5. Each texture gets a 2 px border from its outermost pixels so filtering never shows the neighbour. Pixel art stays sharp (no mipmaps, no scaling of the pixels).

## What stays out (and is listed in the report)

- Material/shader on the node, `use_parent_material`, `texture_repeat`, tiled TextureRect, the project's default repeat.
- Anything inside a TileSet, Theme, Material, a CanvasTexture (normal/specular map), AtlasTexture, animation, a 3D material or on another node type.
- Textures whose path appears in a script, shader or in `project.godot` (e.g. `load("res://…")`). Paths a script assembles from parts at run time cannot be seen beforehand. Hence: **textures that appear in no scene are never touched.**
- Textures not imported losslessly (VRAM, lossy, Basis), textures with mipmaps, unusual pixel formats.
- Textures above `max_texture_size`, those on the `exclude` list, and textures that would be alone on an atlas page.

## Report

After every export there is a line in the output `[Sprite Atlas] Packed N textures into M atlas pages, left out K` and, next to the export file, a text file `<name>.sprite-atlas-report.txt`: first each atlas page with its textures, then all left-out textures with the reason.

## Order of the export steps

The module is a normal `EditorExportPlugin` and touches only files it packed as a texture itself: for these it replaces the exported file with `add_file(..., remap)` and skips the original. Scripts, scenes and other files are left to other export plugins (script stripping, slim export, web gzip). Whether PCK compression comes before or after does not matter, because an atlas is a perfectly normal file there.

## Measured

Test project `tools/godot-noa/tests/sprite_atlas_export` (48 sprites with 12 textures mixed, 4 animation frames, 3 UI icons and six deliberately unsuitable textures), Mobile renderer with software Vulkan: **53 draw calls without, 8 with an atlas**; the image is identical pixel for pixel (0 differing pixels). The report listed 18 packed textures on 2 pages and, for the 6 unsuitable ones, the reason (shader, repeat, script, CanvasTexture, too large).

## Limits

- The export reads the imported textures. A fresh import (`.godot/imported` missing) must have run beforehand, which the editor export ensures anyway.
- Textures that scripts assemble from parts are not packed because they are invisible (see above). If you want them packed, put them in a scene.
- An atlas saves draw calls when textures are drawn **mixed**. If they are already sorted by texture, the gain stays small, and an atlas can need slightly more graphics memory than individual textures (border and empty areas).
