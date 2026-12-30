# camera_env_canvas

A transparent viewport shows a 3D camera whose own `Environment` uses the canvas as background (`BG_CANVAS`), with no canvas items.
The target is dirtied with an opaque canvas item first; after that item is gone, the viewport must be cleared before the scene
renderer copies it as the background, so the picture is transparent. Before the fix the old picture stayed (Forward+, Compatibility).

    godot --path tools/godot-noa/tests/camera_env_canvas --rendering-method forward_plus --rendering-driver vulkan

Expected last line: `RESULT PASS`.
