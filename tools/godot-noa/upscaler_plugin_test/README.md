# Upscaler plugin test project

A mock `UpscalerPlugin` written in GDScript. It does no upscaling (the output stays empty); it checks that the engine
side works: registration, availability, context creation and destruction, per-frame `_evaluate` calls with the native
handles, the render size hook, and the fallback to FSR 2 when the plugin goes away.

Run it with a Forward+ build (a debug template or the editor binary):

```
godot --path tools/godot-noa/upscaler_plugin_test --rendering-driver vulkan
```

Expected output (the window closes itself after about 50 frames):

* `MOCK _initialize [...] api=vulkan dev=<your GPU>` then `register -> 0 ... available=["mock"]`
* `MOCK _create_context { "render_size": (...), "target_size": (...) ... }` and `MOCK _evaluate ...` lines. In `_evaluate`
  every texture has non-zero `image` and `view`, `layout=5` for the inputs and `layout=1` for `output`, and `command_buffer` is non-zero.
* `--- switching to FSR2` is followed by `MOCK _destroy_context`, `--- back to plugin` by a new `_create_context`.
* After `--- unregister mock` a warning says no upscaler package is installed and FSR 2 is used.
* No `ERROR:` lines other than the ones about the missing global script cache and the 2D/3D physics servers.

Environment variables for the failure paths: `MOCK_MODE=init_false` (plugin says it cannot run: it is not offered),
`MOCK_MODE=create_zero` (context creation fails: the unscaled frame is shown), `MOCK_SCALE=0.51` (the plugin rounds
the render size up to even numbers and the engine prints that it uses 328x184).
