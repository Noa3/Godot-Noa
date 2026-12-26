# Prefab variant overrides test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/variant_overrides` prints `RESULT: PASS`.
Opens a prefab variant (an inherited scene), checks that the Overrides dialog lists its overrides against the base (changed properties, an added node), reverts one, applies one to the base and checks the base file. Copies base.tscn.orig / variant.tscn.orig to base.tscn / variant.tscn at the start (git-ignored).
