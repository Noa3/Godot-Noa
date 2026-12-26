# Tile map scale check

Noa's Unity projects use many tile maps: 791 `Tilemap` components, 75 of them with a
`CompositeCollider2D`. This page records what Godot's `TileMapLayer` does at that size, measured in the
cloud with `tools/godot-noa/tests/tilemap_scale` (template build, `--headless --fixed-fps 60`, one CPU
core of a shared machine, so read the numbers as an order of magnitude, not as PC timings).

| Setup | Solid cells | Fill by script | Enter tree + first update | Edit 2000 cells | Frame with 50 bodies | Memory |
|---|---|---|---|---|---|---|
| 1 layer 200 x 200 | 20 k | 12 ms | 46 ms | 22 ms | 0.01 ms | 11 MiB |
| 1 layer 500 x 500 | 116 k | 76 ms | 283 ms | 57 ms | 0.15 ms | 57 MiB |
| 1 layer 1000 x 1000 | 445 k | 515 ms | 1.6 s | 148 ms | | 211 MiB |
| 100 layers 100 x 100 | 447 k | 569 ms | 1.9 s | 18 ms | 0.16 ms | 216 MiB |
| 791 layers 50 x 50 | 1.4 M | 1.3 s | 6.0 s | 11 ms | 0.10 ms | 666 MiB |

Loading a saved 500 x 500 layer takes about as long as building it (0.3 to 0.5 s). Tile collision costs
about 100 ms and 15 MiB per 100 k solid cells at start-up; the cost per frame is not affected.

## What it says

- Editing, saving, loading and the per-frame cost of tile maps hold up at the size of Noa's projects.
  One layer with 100 k tiles is ready in about a third of a second.
- Start-up cost and memory grow linearly with the solid cells and are dominated by one collision shape
  per tile: a 500 x 500 layer has 115 k shapes, while merging neighbouring tiles needs about 1.9 k
  rectangles (62 times fewer). For 791 layers the numbers are 1.4 M shapes against 16.6 k rectangles.
- That is the job of Unity's `CompositeCollider2D`. Godot's `physics_quadrant_size` only groups tiles
  into bodies, it never merges their shapes. Besides memory, merged outlines also avoid the "ghost
  collisions" where a character catches on the seams between neighbouring tiles.
- Error spam is expensive: a minimal build without a navigation server logged one error per update and
  made the first update seven times slower. Real projects are not affected, but it is the reason the
  test turns `navigation_enabled` off.

## Gaps for Unity projects

1. **Merged tile collision** (Unity `CompositeCollider2D` on a Tilemap). Not in Godot. A merge option per
   `TileMapLayer` that turns the tile polygons of a physics quadrant into outline shapes would cut shapes
   by one to two orders of magnitude and remove ghost collisions inside a quadrant.
2. **Rule tiles.** Godot terrains match neighbours "same terrain or not". Unity rule tiles also have "any"
   per neighbour, mirrored and rotated rules, random output and animated output. Terrains cover the common
   autotile case; the rest needs a rule-tile resource before the Unity import can map them 1:1.
