# Web export: browsers, phones and error messages

What was checked, what the web page tells the player when something is missing, and what is still untested.

## What was tested (2026-12-30, cloud, template built from `master` 4f2f50399)

Template: `scons platform=web target=template_release threads=no optimize=size lto=none` (Emscripten 6.0.12), exported with the
Linux editor of the same commit (Loading Bar page, "Compress Download" on and off). Compatibility renderer.

| Browser | Result |
| --- | --- |
| Chromium (Playwright, SwiftShader) | Test scene, the Stage Kit product shot and island demos, thread-less and threaded export run. |
| Firefox 162 (conda-forge build, Xvfb, Mesa llvmpipe) | Same scenes run, frames and picture the same as WebKit. The thread export runs when the server sends COOP/COEP. |
| WebKitGTK (Ubuntu 24.04, the engine behind Epiphany, **not** Safari itself) | The thread-less export runs. The threaded export reported no `SharedArrayBuffer` even with the isolation headers (the WebKitGTK build, not confirmed for Safari). |
| Chromium with a phone profile (Pixel 7: touch, mobile user agent) and a WebGL shim | Runs with `MAX_TEXTURE_SIZE` 4096, no S3TC/BPTC, no `EXT_color_buffer_float`, no `KHR_parallel_shader_compile`, no `EXT_texture_filter_anisotropic`, no renderer info. The engine falls back (float to half float, decompressing textures). |

Not tested: a real phone, real Safari (macOS or iOS), a real GPU in Firefox (only llvmpipe), audio output (only that the page
starts), gamepads, the virtual keyboard, the PWA service worker, WebGPU. The phone profile is an emulation: it changes what
the page can see, not the memory, speed or GPU of a phone.

I found no Firefox-only failure in the template. If a game fails in Firefox on a real machine, open the browser console
(F12) and look at the first red line; the messages below name the cause for the common cases.

## What the page says now

| Situation | Message |
| --- | --- |
| No WebAssembly, no WebGL 2, no `fetch` | Listed as missing, with a hint to check hardware acceleration and drivers. (Before this change: WebGL 2 and `fetch` were listed, WebAssembly was not.) |
| The browser cannot compile the engine file (too old, or a broken copy) | "This browser cannot run the game code (WebAssembly)", plus which of SIMD, exception handling and bulk memory it lacks. Before this change the page stayed on the progress bar for ever, because the start-up promise never settled. |
| Out of memory while starting, or a damaged or cut-off engine file | Firefox reports a truncated `.wasm` as "out of memory" too, so the message names both causes ("not enough memory, or the game file is damaged or incomplete"). When fewer bytes arrived than the export recorded, it says so instead: "The game file was not downloaded completely (2.9 MB of 3.3 MB)". Checked in Firefox 162 with a truncated file (both texts). |
| The engine crashes later (a WebAssembly trap such as `unreachable`, or an abort) | A box at the bottom of the page: "The game stopped unexpectedly" (or "ran out of memory"), reload hint. Before: a frozen canvas. |
| WebGL context lost (tab in the background, GPU memory) | A box with a "Reload the page" button. Before: `alert()`, which embedded pages (itch.io, iframes without `allow-modals`) silently drop. |
| Thread export on a server without HTTPS or COOP/COEP | The three missing features plus one line saying to turn "Thread Support" off if the server cannot send the headers. |

A page can replace the default box with its own handler: `EngineConfig.onAbort(message)`.

## Choosing a template for many devices

- Keep **Thread Support off** (the default). It runs on any static host. The thread variant needs HTTPS and two response
  headers, and Safari/WebKit builds differ.
- The Compatibility renderer is what the web uses (WebGL 2). Forward+ and Mobile do not exist on the web.
- Export both texture options (`Vram Texture Compression > For Desktop` and `For Mobile`) if phones matter, and turn on
  `Rendering > Textures > VRAM Compression > Import ETC2 ASTC`. With desktop formats only, a phone decompresses the textures
  on the CPU at load (it runs, but needs more memory and time). Measured here only that the fallback works, not its cost.
- The default template is about 35 MB of WebAssembly (11 MB zip). On a phone that is a long download and a lot of memory to
  compile; a slim template ([EXPORT_SIZE.md](EXPORT_SIZE.md)) and "Compress Download" help.

## Build and test recipe (cloud)

- Template and editor builds must not run at the same time in one checkout: both write `modules/register_module_types.gen.cpp`.
  After switching, delete the `*.web.template_release*` objects of the target that was built in between.
- Firefox: `micromamba create -p ff -c conda-forge firefox geckodriver` (conda.anaconda.org is reachable, the Mozilla and
  Playwright download hosts are not). Run it under `xvfb-run` with `LIBGL_ALWAYS_SOFTWARE=1` (headless Firefox has no WebGL 2
  here), Selenium with `geckodriver`.
- WebKit: `apt install webkit2gtk-driver xvfb`, start `WebKitWebDriver --port=4455` and use Selenium `Remote` with
  `browserName=MiniBrowser` and `webkitgtk:browserOptions`.
- A test page can collect `console.*` into `window.__logs` to read the engine output through WebDriver.
