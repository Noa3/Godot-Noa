# camera_2d

Checks `VirtualCamera2D` and `CameraBrain2D` (module `virtual_camera`): follow, dead zone, damping, look-ahead,
confine, blending (position linear, zoom on a log scale), cut, shake, and the combination with
`PixelPerfectCamera2D`. Prints `RESULT PASS` or `RESULT FAIL` and quits.

```
godot --headless --fixed-fps 60 --path tools/godot-noa/tests/camera_2d
```

`--fixed-fps 60` makes every frame 1/60 s so the timing checks (damping, look-ahead, blend) are exact.
How it feels (damping, blend curves, shake) can only be judged on a real screen.
