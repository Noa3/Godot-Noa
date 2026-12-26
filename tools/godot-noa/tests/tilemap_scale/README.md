# Tile map scale check

Builds large `TileMapLayer` setups from code and prints one `RESULT` line with times in milliseconds:
filling cells, entering the tree and the first update (rendering and physics quadrants), editing 2000
cells, the cost of a frame with 50 rigid bodies on the tiles, saving and loading the layer as a scene,
and how many rectangles the solid tiles need when merged (cut at quadrant borders, and over the whole layer).

Arguments after `--`: `layers side quadrant merge bodies collision`
(defaults `1 500 16 0 50 1`). Run it from a template or editor with `--headless --fixed-fps 60`, for
example:

```
godot --headless --fixed-fps 60 --path tools/godot-noa/tests/tilemap_scale -- 100 100 16 1 50 1
```

In zsh the arguments after `--` must be separate words. A minimal build needs the modules `tilemap`
and `godot_physics_2d` (plus gdscript and text server). Results and what they mean:
`docs/godot-noa/TILEMAP_SCALE.md`.
