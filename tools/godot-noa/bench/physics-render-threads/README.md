# Physics/render thread benchmark

Runs one scene (300 rigid bodies in 3D and 2D, a mover in the physics frame, space queries, `ProjectileTracer3D`, `NetInterpolator`) in 7 configurations and with Godot Physics and Jolt:

`base`, `interp` (physics interpolation), `phys3d_thread`, `phys2d_thread`, `phys_threads`, `render_thread` (`rendering/driver/threads/thread_model=2`), `all`.

```
python3 run.py --godot <editor or template binary> --seconds 10 --repeat 3            # real GPU
python3 run.py --godot <binary> --xvfb --seconds 5 --bodies 120                        # no GPU: Xvfb + lavapipe, only for stability
```

A template binary needs the project's `.pck`, so use an editor binary here. Output: one line per run (fps, frame time average/p99/max, physics ms, smoothness of the mover, space queries) and a `Checks` block that fails when a configuration prints ERROR/WARNING lines or a space query fails. `cv3d` is the variation of the mover's step per rendered frame (lower is smoother); `frozen3d` is the part of frames in which it did not move at all (with physics interpolation it should be near 0 when fps is above the tick rate).

See `docs/godot-noa/PHYSICS_RENDER_THREADS.md`.

Throttling: a window that is hidden or covered can be throttled by the compositor, so fps jumps between thousands and a few dozen. The benchmark compares drawn frames with processed frames (`drawn_ratio`), repeats a run that was not drawn every frame (`--retry-throttled`, default 2) and leaves such runs out of the median table. It also asks for an always-on-top window. Keep the window uncovered while it runs. `--headless` runs without window and renderer, so nothing can throttle it: use it for the physics and thread numbers (`base`, `phys3d_thread`, `phys2d_thread`, `phys_threads`; read the `physics` column, because the frame rate is capped by the headless main loop; `render_thread` and the smoothness values mean nothing there).
