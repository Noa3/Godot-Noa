# Sprite Editor check

Opens the Sprite Editor window in a real editor and drives it: automatic slicing through its dialog,
cutting, resizing and moving a slice with the mouse, pivot preset, outline, "Add Sprite to Scene"
with collision, Undo/Redo, and Apply (writes `sheet.sheet.tres`).

```
python3 make_sheet.py
godot --editor --path tools/godot-noa/tests/sprite_editor
```

The editor closes by itself and prints `RESULT PASS` or `RESULT FAIL`. It writes screenshots of the
window to `/tmp/se_1_empty.png` and `/tmp/se_2_detail.png`. Delete `sheet.sheet.tres` before a rerun.
