# Web export: loading bar pages

Godot-Noa adds ready-made HTML pages to the Web export that show how far the start-up is, similar to the
WebGL templates of Unity (Default, Minimal, custom templates in the project). Everything is optional.

## Choosing a page

Export preset (Web) > `Html > Template`:

| Template | What the player sees |
| --- | --- |
| Classic | The page Godot has always exported (boot splash and a plain `<progress>` element). Web presets saved before this option existed keep it. |
| Loading Bar (default for new presets) | The boot splash with a bar, the stage in words ("Downloading", "Compiling the engine", "Starting the game"), percent and megabytes while downloading, and three steps (Download, Prepare, Start). English and German texts, chosen by the browser language. |
| Thin Loading Bar | Only a thin bar at the bottom edge, no text (the text stays for screen readers). |

`Html > Loading Bar Color` sets the bar color (default gold). The splash image and background color are the
project's own boot splash settings (`application/boot_splash/*`), as with the Classic page.

A custom page (`Html > Custom Html Shell`) always wins over the template, and keeps working as before: the
engine file is backward compatible, and the new stage callback (below) is optional. The pages are part of
the editor, not of the export template, so they also work with slim and custom templates. An engine file
from before this change shows the download percentage and then simply "Setting up" until the game runs.

## What can report a real percentage

Honest list. The bar's width is real only for the download.

| Stage | Percentage? | Notes |
| --- | --- | --- |
| Download | Yes, bytes | Engine (`.wasm`) and game (`.pck`) together, from the exact file sizes the export writes into the page. With "Compress Download" (gzip) the compressed sizes are used, because those are the bytes that travel. Counted in the browser, so it is also right when a server compresses on the fly. If a size is unknown, the bar shows a moving highlight instead of a wrong percent. |
| Compile | No | The browser compiles the WebAssembly while it downloads (streaming), so most of it overlaps the download. What is left after the last byte is short. The stage name only shows if it is still running when the download ends. |
| Prepare | No | File system setup. Short. |
| Start | No | The engine boots, loads the project and draws the first frame. |

The bar takes 80 % of its width for the download. The other stages move it to marks (84, 90, 96 and 100 %)
and show a moving highlight while they run. These marks are steps, not measured progress.

**Why there is no percentage for the start:** the engine boots in the page's main thread (in the default
build), so the browser cannot repaint the page while it runs. A moving highlight that only uses CSS
`transform` keeps moving, because the browser runs it outside the main thread (tested in Chromium: 75
frames during a 1.5 s blocked start). Before the start the engine waits one frame, so the text "Starting the
game" is on screen first. This wait only happens when the page asks for stages.

Builds made with `proxy_to_pthread=yes` run the engine in a worker. There the page stays responsive, but
`callMain` returns long before the first frame, so the page used to hide too early (an empty canvas for
a moment, measured: 0.2 to 0.5 s). The engine now reports the first frame itself (`godot_js_os_first_frame`,
called after the first main loop iteration), and the "ready" stage comes from that, in every build. In such
a build `JavaScriptBridge.eval` runs in the worker, which has no `window`, so `GodotNoaLoading` cannot be
called from the game there.

## Feeding the bar from the game (for example shader warm-up)

The page has a small API, `GodotNoaLoading`. Call it before the first frame (for example in the main
scene's `_ready()`), and the page stays up until the game says it is done. The bar then shows the game's own
progress from 0 to 100 %:

    JavaScriptBridge.eval("GodotNoaLoading.set(0.3, 'Compiling shaders')")
    ...
    JavaScriptBridge.eval("GodotNoaLoading.done()")

`GodotNoaLoading.hold()` keeps the page without setting a value. `JavaScriptBridge.eval` needs the template to
be built with `javascript_eval=yes` (the default). The game's loading time (for example a shader warm-up wait)
can use this, but nothing calls it automatically.

## For custom pages: `onStage`

`Engine` has a new optional config callback next to `onProgress`:

    engine.startGame({
        'onProgress': (current, total) => { ... },
        'onStage': (stage) => { ... }, // 'download', 'compile', 'prepare', 'start', 'ready'
    });

Each stage is reported once, in this order, and a passed stage is skipped. See `EngineConfig.onStage` in
`platform/web/js/engine/config.js`.

## Tests

Done in the cloud (Chromium, headless, no GPU):

- Loader and page with stand-in files: download with and without gzip, a server that compresses on the fly,
  unknown file size, all stages, a blocked start, game-driven progress, an engine file from before the
  stages existed.
- A real Web template (Emscripten 6.0.12, single-threaded, 3D off) and a Linux editor built from this branch,
  a small 2D project (34 MB with filler data) exported from the editor with `Template > Loading Bar`: the
  bar shows 47 % / 16.1 of 34.0 MB while downloading and "Starting the game" while the engine boots, then the
  game runs. Also with `Compress Download` (wasm 16.8 MiB to 4.9 MiB, the bar counts the compressed 21.5 MiB),
  with `Classic` (page unchanged, game runs), and with the game holding the bar (`GodotNoaLoading.set`).

Not tested: other browsers than Chromium, threaded builds, `proxy_to_pthread`, a phone, PWA mode with the
new page, a real slow network (a throttled local server was used).
