# Removed prefab nodes test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/prefab_removed_nodes` prints `RESULT: PASS`.
It removes a prefab child from an instance with editable children (Shift+Delete), checks Undo/Redo, saves, and verifies the node stays gone after loading the scene again. The test saves main.tscn; restore it with git afterwards.
