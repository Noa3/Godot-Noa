# Tile map scale check

Noa's Unity projects use many tile maps: 791 `Tilemap` components, 75 of them with a
`CompositeCollider2D`. This page records what Godot's `TileMapLayer` does at that size, measured in the
cloud with `tools/godot-noa/tests/tilemap_scale` (template build, `--headless --fixed-fps 60`, one CPU
core of a shared machine, so read the numbers as an order of magnitude, not as PC timings).

| Setup | Solid tiles | Fill by script | Enter tree + first update | Edit 2000 cells | Frame with 50 bodies | Memory |
|---|---|---|---|---|---|---|
| 1 layer 200 x 200 | 20 k | 12 ms | 46 ms | 22 ms | 0.01 ms | 11 MiB |
| 1 layer 500 x 500 | 116 k | 76 ms | 283 ms | 57 ms | 0.15 ms | 57 MiB |
| 1 layer 1000 x 1000 | 445 k | 515 ms | 1.6 s | 148 ms | | 211 MiB |
| 100 layers 100 x 100 | 447 k | 569 ms | 1.9 s | 18 ms | 0.16 ms | 216 MiB |
| 791 layers 50 x 50 | 1.4 M | 1.3 s | 6.0 s | 11 ms | 0.10 ms | 666 MiB |

Loading a saved 500 x 500 layer takes about as long as building it (0.3 to 0.5 s). Tile collision costs
about 100 ms and 15 MiB per 100 k solid cells at start-up; the cost per frame is not affected.

## How Godot's tile collision is built

`TileMapLayer` already merges collision: the tiles of a physics quadrant (`physics_quadrant_size`,
default 16 x 16 tiles) become one static body, their polygons are merged with
`Geometry2D::merge_many_polygons` and cut into convex shapes (only one-way tiles are kept apart per
row). So it is **not** one shape per tile. The test counts a greedy rectangle cover of the solid tiles,
once cut at the quadrant borders (about what Godot ends up with) and once over the whole layer (what
a Unity composite collider would get):

| Layer (116 k solid tiles at 500 x 500) | Rectangles |
|---|---|
| One shape per tile (for comparison) | 115 513 |
| Merged inside quadrants of 16 (Godot default) | 2 992 |
| Merged inside quadrants of 64 | 2 278 |
| Merged over the whole layer | 1 861 |

The same picture for 791 layers of 50 x 50 (1.4 M tiles): 24.4 k with quadrants of 16 against 16.6 k
merged over the layer. Larger quadrants cost more per edit (2000 edited cells took 302 ms at quadrant 64
against 85 ms at 16 in this run), and the merge itself is what makes tile collision cost about 100 ms per
100 k tiles at start-up.

## What it says

- Editing, saving, loading and the per-frame cost of tile maps hold up at the size of Noa's projects.
  One layer with 100 k tiles is ready in about a third of a second.
- Godot's collision merge is already close to a full merge: a whole-layer merge would save only about a
  third of the shapes (1.6 times fewer at the default quadrant size). It would not change start-up time
  or memory noticeably, so there is no case for a big new collision system.
- What is left compared to Unity's `CompositeCollider2D` is that floors and walls are cut at every
  quadrant border (every 16 tiles), which is where a character can catch ("ghost collisions"), and
  there is no **outline mode** (Unity's Outlines geometry: hollow edge shapes instead of solid
  polygons). For the Unity import, a Tilemap with a `CompositeCollider2D` should simply become a
  `TileMapLayer` with collision; a larger `physics_quadrant_size` (32 or 64) reduces the seams.
- Error spam is expensive: a minimal build without a navigation server logged one error per update and
  made the first update seven times slower. Real projects are not affected, but it is the reason the
  test turns `navigation_enabled` off.

## Gaps for Unity projects

1. **Rule tiles.** Godot terrains match neighbours "same terrain or not". Unity rule tiles also have "any"
   per neighbour, mirrored and rotated rules, random output and animated output. Terrains cover the common
   autotile case; the rest needs a rule-tile resource before the Unity import can map them 1:1.
2. **Seams at quadrant borders** (small): an option that merges across quadrant borders, or an outline
   mode, would remove them. Only worth building if the PC test of real levels shows catching.
