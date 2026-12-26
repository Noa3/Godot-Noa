# Apply keeps removed nodes

Headless check: `godot --headless --editor --path tools/godot-noa/tests/prefab_apply_keeps_removed` prints `RESULT: PASS`.
Removes a prefab node from an instance, changes a property, applies only that property through Overrides, and checks that the node stays removed after saving and loading. It rewrites prefab.tscn and main.tscn; restore them with git afterwards.
