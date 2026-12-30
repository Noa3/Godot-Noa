# camera_stack

Checks `CameraStack` / `CameraOverlay` (module `camera_stack`) in 2D and 3D: overlay drawn on top of the base view, culling masks,
transparent overlay background, clear depth (overlay always on top), live add/remove, canvas layers handed to an overlay,
and that an empty or disabled stack leaves no nodes behind. It renders, so it needs a display and a GPU driver (software is fine):

```
xvfb-run -a godot --path tools/godot-noa/tests/camera_stack -- 2d 3d
```

Arguments choose the parts (`2d`, `3d`, both when none given). Add `--rendering-method mobile` or
`--rendering-driver opengl3 --rendering-method gl_compatibility` to try the other renderers. Prints `RESULT PASS` or `RESULT FAIL`.
