# Boot splash: one picture instead of "loading, splash, loading"

Godot shows its boot splash as one still picture and then loads the autoloads and the main scene on the main thread. For the player the window looks frozen. In Godot-Noa the splash can stay up, keep moving and show real progress while the game loads behind it. Everything is an option and everything is off by default: a project that sets nothing looks exactly as before.

## Settings (`application/boot_splash/*`)

| Setting | Default | Meaning |
| --- | --- | --- |
| `image` | empty | PNG **or SVG**. An SVG is rasterised at the real window size, so it is sharp at every resolution and on every display. |
| `animation` | None | None, Fade In, Pulse, Reveal (soft wipe left to right), Shimmer (a band of light crosses the logo). |
| `progress_bar` | off | A thin bar under the logo that shows the real progress of loading and then moves smoothly to the end. |
| `progress_bar_color` | white, 90 % | Colour of the bar. |
| `fade_out_time` | 0 ms | Fade to `bg_color` when the game is ready. 0 cuts straight to the game. Adds its time to the start, so keep it short. |
| `custom_animation_script` | empty | Your own animation: a script that extends `RefCounted` with `func _get_frame(elapsed: float, progress: float) -> Image`. The image is shown with `stretch_mode`. Return `null` to show the logo. |
| `minimum_display_time` | 0 | Unchanged. |

Any of `animation`, `progress_bar`, `fade_out_time` or `custom_animation_script` switches the **live splash** on. Nothing else changes in a project.

## What the live splash does

1. **First picture.** `Main::setup_boot_logo()` draws it as before: no scene tree, no script, no big shader set. With an animation it is the animation's first state (Fade In and Reveal start with the empty background, Pulse and Shimmer start with the finished logo), so nothing jumps when it starts to move. An SVG is rasterised right there (a few milliseconds for a logo, measured below); there is no second window or second picture.
2. **Loading behind it.** `Main::start()` hands the autoloads and the main scene to `ResourceLoader::load_threaded_request()` (sub-threads on), so the scene and everything it references load on the worker threads (more cores than before), and the main thread only redraws the splash and polls. The bar shows the loader's real progress (90 % of the bar); instantiating the scenes and their `_ready()` is the rest.
3. **Frames.** Frames are composed on the CPU into one small RGBA8 image (only the area the logo and the bar cover), uploaded and shown 1:1. That is the same call the still picture uses, so it works on every renderer and driver (Vulkan, D3D12, Metal, OpenGL) without a new shader. At most one frame every 14 ms.
4. **End.** After the main scene is added to the tree `BootSplash::finish()` runs: optional fade-out, then all memory of the splash is released. The first game frame replaces it.

### What still blocks

The splash can only move while the main thread is free. Not free: instantiating scenes, scripts' `_init()`/`_ready()` (including autoloads), the first frame's shader compilation. The splash stands still for that part (the last frame stays on screen, nothing flickers). Everything that is a *resource load* (textures, meshes, scenes, scripts, audio) runs on the worker threads. The practical advice for developers: put heavy work into resource loading, not into `_ready()`.

`--verbose` prints one line at the end: how many frames were shown, the first picture's time, the longest time the splash could not be updated and when the background loading was done.

## Hook for other systems

`main/boot_splash.h`: `BootSplash::set_progress(float)` sets the bar from outside (the shader warm-up can report its progress this way; a negative value goes back to the loader's own progress) and `BootSplash::pump()` redraws the splash (cheap, rate limited). Both do nothing unless the live splash is on.

## SVG details

* Size: the root element's `width`/`height` (or `viewBox`) is the logo's own size; it is scaled by the stretch mode exactly like a PNG and rasterised at that final size. With `stretch_mode = Disabled` it is drawn at its own size (scale 1).
* Window resize: the SVG is rasterised again for the new size (live splash only).
* Slim exports: an export template built without the SVG module cannot rasterise. The exporter therefore stores a baked PNG of the SVG (`res://.godot/boot_splash_baked.png`, longest side 1280 px) and the splash uses it when the SVG module is missing. The module is not forced into the build.
* The `.svg` file itself is a forced export file like the PNG was.

## Editor and project manager

The editor and the project manager show the gold cat head with a light shimmer. They are built on the main thread, so there is no background loading; instead `BootSplash::pump()` is called at 11 places while `EditorNode` and 6 while `ProjectManager` are built, so the shimmer moves between the steps. Cost: a frame is a few milliseconds and at most one is drawn per 14 ms. `--no-splash-animation` turns this off (the splash is the still picture again).

## Platforms

* **Desktop (Windows, Linux, macOS):** everything above. Windows and macOS also process window events while waiting, so the window does not show "not responding". On Linux event processing before the main loop is left out on purpose (not safe on Wayland).
* **Android:** from Android 12 the system shows its own launch screen (icon on a colour) before the engine starts; our splash comes after it. For one piece: set the preset's `splash_screen/background_color` to `application/boot_splash/bg_color` and use the same logo as the launch icon; the launch icon may be an animated vector (an XML file in `splash_screen/icon`). Use Pulse or Shimmer (they start with the finished logo, like the system screen), not Fade In or Reveal. The live splash itself works the same as on desktop.
* **iOS:** the launch screen is a static storyboard image (the exporter writes the splash image into it and takes the scale mode from `stretch_mode`); iOS cannot animate it. Use Pulse or Shimmer for the same reason. Event processing before the main loop is not done there (as before).
* **Web:** no boot splash is drawn in the browser (as in Godot). The loading page of the web export (Loading Bar template, `html/template`) is the part the player sees; it uses the same `bg_color`. `BootSplash` is not compiled in the Web build (no threads in the single-threaded build to load on). Feeding real progress from the game into that page is `GodotNoaLoading.set()` (see WEB_LOADING_BAR.md).

## Not done (yet)

* A fade-out *across* the first game frame (a true cross-fade): it needs the game frame to exist while the splash is still drawn. The fade goes splash to `bg_color`; if `bg_color` equals the game's clear colour it looks seamless.
* "Draw-in" as strokes being drawn: the Reveal preset is a soft wipe, not path drawing. Path drawing would need the SVG's path data.
* Text on the splash (status line): no font exists that early.

## Test project

`tools/godot-noa/tests/boot_splash/` (run `python3 make_fixtures.py` first): the main scene references 24 `.slow` files whose loader takes 250 ms each (stand-in for big textures). Open it with different `application/boot_splash/*` values, `--verbose` and `BOOT_SPLASH_QUIT_AFTER_MSEC=1500`.
