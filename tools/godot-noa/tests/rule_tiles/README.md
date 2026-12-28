# Rule tile check

Builds a tile set and a `TileRuleSet` in code (center with 3 random variants, inner and outer
corners and edges that are rotated, end caps that are mirrored, a default tile) and checks what
`TileRuleResolver` puts where: a painted block, a hole, a strip, random output and its seed,
saving and loading, and, with a display, that the flip/transpose flags turn a tile clockwise.

```
godot --path tools/godot-noa/tests/rule_tiles
```

Prints `RESULT PASS` or `RESULT FAIL` and quits. A minimal build needs the modules `tilemap` and
`rule_tiles`. Run it headless to skip the rendering part.
