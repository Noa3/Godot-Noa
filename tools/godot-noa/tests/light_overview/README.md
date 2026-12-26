# Light overview test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/light_overview` prints `RESULT: PASS`.
Builds a scene with 3D lights, a 2D light, a reflection probe and emissive materials, lists them with `LightOverview.collect`, changes several at once (set and multiply) and checks that one undo reverts all.
