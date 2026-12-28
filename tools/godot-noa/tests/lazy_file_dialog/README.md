# Lazy editor file dialog test

`xvfb-run godot --editor --single-window --path tools/godot-noa/tests/lazy_file_dialog` (needs a display, any renderer; lavapipe works) prints `RESULT: PASS`.

An `EditorFileDialog` builds its widgets but keeps them out of the scene tree until it is shown (the editor creates dozens of them at start). The test checks that the widgets are out of the tree before, in the tree after showing, and that the shown dialog looks the same as a plain `FileDialog` with the same settings (pixel difference of the dialog area, written to `e.png` and `f.png`, git-ignored).
