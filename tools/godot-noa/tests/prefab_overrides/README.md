# Prefab overrides test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/prefab_overrides` prints `RESULT: PASS`.
It opens main.tscn, adds a node, deletes a prefab node, changes a property on a prefab instance, then reverts and applies entries through the Overrides dialog (Project > Tools > Prefab: Overrides...). Note: Apply rewrites prefab.tscn; restore it with git afterwards.
