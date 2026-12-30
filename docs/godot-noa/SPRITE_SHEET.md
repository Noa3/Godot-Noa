# Module `sprite_sheet`: sprite data on the texture

A texture can carry named slices with a **pivot**, a **9-slice border** and an **outline**. Godot has only parts of this (auto-slice in the SpriteFrames editor, outline conversion in the Sprite2D menu), but nothing that hangs on the texture. This module closes the gap with two resources. Can be disabled with `module_sprite_sheet_enabled=no`.

## Classes
- **`SpriteSlice`**: `slice_name`, `rect` (pixels), `pivot` (fraction from the top left, `(0.5, 0.5)` = centre, `(0.5, 1)` = bottom centre), `border` (left, top, right, bottom in pixels), `outline` (pixels, relative to the slice's top-left corner).
- **`SpriteSheet`**: `texture` and `slices`. Can be saved as `.tres`, editable in the inspector.

## Functions
- `slice_grid(cell_size, offset, padding, skip_empty, prefix, replace)`: grid; empty cells are left out.
- `slice_automatic(alpha_threshold, min_size, merge_distance, prefix, replace)`: one slice per connected area of visible pixels; too-small specks are ignored, nearby parts (e.g. an arm next to a body) can be merged; order as when reading (rows from the top, left to right).
- `generate_outline(index, alpha_threshold, epsilon)`: outline of the opaque pixels (for collision or light occluders).
- `get_slice_texture(name)`: the slice's `AtlasTexture` (with `filter_clip`).
- `create_sprite(name)`: a `Sprite2D` whose node origin is the pivot.
- `create_nine_patch(name)`: a `NinePatchRect` with margins from `border`, pivot at the origin.

## Tested
Cloud, software Vulkan, `tools/godot-noa/tests/sprite_sheet` (`RESULT PASS`): grid with and without empty cells, auto-slice with a speck and merging, reading order, pivot offset, nine-patch margins, outline in slice coordinates, saving and reloading.

## Sprite Editor (window)

Right-click an image in the FileSystem dock, then **Sprite Editor...**. The window works on a copy; only **Apply** writes the file `<image>.sheet.tres` next to the image (a `SpriteSheet` resource); **Cancel** discards everything.

- **Slices** mode: dragging on empty area cuts a new slice, a slice can be moved, resized with the eight handles, and deleted with **Del**.
- **Pivot & Borders** mode: drag the red pivot and the green 9-slice lines. The pivot snaps to corners, edges and centre.
- **Slice by Grid...** and **Slice Automatically...** call `slice_grid` and `slice_automatic`. **Generate Outline** draws the outline (purple).
- On the right are name, position, size, pivot (presets or numbers), borders and outline settings for the selected slice.
- **Add Sprite to Scene** adds the slice as a `Sprite2D` (origin = pivot) under the selected node or the scene root, undoable. With the tick "With collision from outline" a `StaticBody2D` with a `CollisionPolygon2D` from the outline is created.
- The mouse wheel zooms, the middle or right mouse button pans, **Fit** fits the view.
- The window has **Undo** and **Redo** (buttons at the top, Ctrl+Z and Ctrl+Shift+Z in the image).

Checked in the cloud: `tools/godot-noa/tests/sprite_editor` (opens the window in the real editor and operates it).
