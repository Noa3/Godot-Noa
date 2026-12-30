# camera_background

Checks `Camera2D.background_mode` / `Camera3D.background_mode` (Inherit, Sky, Color, Keep) with a colour that carries alpha:
what a camera shows where it sees nothing, in 2D and 3D, on an opaque and on a transparent viewport. It renders, so it needs
a display and a GPU driver (software is fine):

```
xvfb-run -a godot --path tools/godot-noa/tests/camera_background -- 2d 3d
```

Add `--rendering-method mobile` or `--rendering-driver opengl3 --rendering-method gl_compatibility` for the other renderers.
Add `save=<dir>` to also write one PNG per scene (transparent parts over a checkerboard). Prints `RESULT PASS` or `RESULT FAIL`. A `SCRIPT ERROR` in the output also means failure, even when `RESULT PASS` is printed.
