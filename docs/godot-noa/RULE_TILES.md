# Rule tiles

Godot's terrains pick a tile from "same terrain or not" on corners and sides. Unity's Rule Tile goes
further: each neighbour can also be "don't care", a rule can be tried rotated or mirrored, and its output
can be random. The module `rule_tiles` adds that, without changing the tile map: it only sets cells.

## Pieces

- `TileRule` (Resource): the 8 `neighbors` (top left, top, top right, left, right, bottom left, bottom,
  bottom right, y down) each `ANY`, `THIS` or `NOT_THIS`; a
  `rule_transform` (`FIXED`, `ROTATED`, `MIRROR_X`, `MIRROR_Y`, `MIRROR_XY`); an `output_mode`
  (`SINGLE`, `RANDOM`); and the `outputs`, tiles written as `Vector4i(source id, atlas x, atlas y,
  alternative tile)`.
- `TileRuleSet` (Resource): ordered `rules`, a `default_tile` and a `seed`. "This" means a neighbour cell that
  holds any tile the set uses (its outputs and its default tile, any flip). The first rule that matches
  wins, otherwise the default tile is used.
- `TileRuleResolver` (Node): a child of a `TileMapLayer` with `rule_sets`. When cells change it re-resolves
  them and their 8 neighbours, in the editor while painting and in the game. Paint with the default tile
  and edges, corners and variants appear by themselves. It costs nothing while nothing changes.
- `TileRuleSet.apply(layer, cells)` and `resolve(layer, coords)` do the same from code without a node.

## Rotated and mirrored rules

A rotated rule is also tried turned by 90, 180 and 270 degrees clockwise; the output tile is turned the
same way with the cell's transpose/flip flags (checked by the test: clockwise = transpose + flip H, 180 =
flip H + flip V, counter clockwise = transpose + flip V). Mirrored rules use flip H, flip V or both.
Because the result is a normal alternative-tile id with flags, collision, navigation and occluders of the
tile turn with it.

## Editor

Select a `TileRule` in the inspector: the 8 neighbours are shown as a 3 x 3 grid like in Unity's editor.
Click a square to cycle empty (don't care), check (this tile) and cross (not this tile); it is undoable.

## For the Unity import

A Unity Rule Tile maps to a `TileRuleSet`: each Unity neighbour has a position (x to the right, y up);
the neighbour at (dx, dy) becomes the `neighbors` entry of the offset (dx, -dy) because Godot's y points
down (index 0 top left, 1 top, 2 top right, 3 left, 4 right, 5 bottom left, 6 bottom, 7 bottom right).
`This` becomes `THIS`, `NotThis` `NOT_THIS`, `DontCare` `ANY`, Fixed/Rotated/MirrorX/MirrorY/MirrorXY to `rule_transform`, Single and
Random output to `output_mode`, the default sprite to `default_tile`. A Tilemap cell that holds the Rule
Tile becomes a cell with the default tile; the `TileRuleResolver` under the layer resolves it. Animated
output is a tile with animation frames in the atlas (set on the tile, not on the rule).

## What it does not cover yet

- Neighbours that are another specific tile or another rule set ("Rule Override Tile",
  custom neighbour types of derived Rule Tiles). Today "not this" is everything that is not in the set.
- Hexagonal and isometric neighbour layouts (the 8 square neighbours only).
- Random output is uniform, no weights.

## Check

`tools/godot-noa/tests/rule_tiles` (cloud: minimal build with the modules `tilemap` and `rule_tiles`):
block, hole, strip, random output and seed, saving and loading, and with a display the turning of tiles.
