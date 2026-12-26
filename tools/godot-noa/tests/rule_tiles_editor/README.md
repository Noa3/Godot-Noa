# Rule tile inspector check

Opens a `TileRule` in the inspector of a real editor, finds the 3 x 3 neighbor grid and clicks three
squares (cycling any, this and not this), checking the `neighbors` array after each click. Saves a
screenshot to `/tmp/rule_tiles_inspector.png`, prints `RESULT PASS` or `RESULT FAIL` and quits.

```
godot --editor --path tools/godot-noa/tests/rule_tiles_editor
```

A minimal editor build needs the modules `tilemap` and `rule_tiles`.
