# Smaller Android and Web exports

Rule: measure first, then optimize. Everything here is optional and switchable per export preset, and
never changes the project files (only the exported output).

## 1. Measure

    python3 tools/godot-noa/measure_export_size.py MyGame.apk
    python3 tools/godot-noa/measure_export_size.py build/web/index.html

Android packages are split into native libraries (per architecture), code, Android resources, assets (the
game's `.pck`) and signature. Web exports list every file plain, gzip and, where available, brotli.

Typical picture (official templates, from Godot's own release notes, not yet measured on Godot-Noa):

- Android: the engine's native library is by far the biggest part that is not game data, per architecture.
  Fewer architectures and a slim template (see `SLIM_EXPORT.md`) help most. Scripts are a tiny part.
- Web: the `.wasm` is the engine and is far larger than all HTML/JS together; it compresses to roughly a
  quarter. The `.pck` is your game and mostly contains already compressed textures and audio.

## 2. Web: compressed download (this change)

Export preset (Web) > `Godot Noa > Compress Download` (default on for new presets; presets saved before it was on by default keep their value).

The editor stores `<name>.wasm` and `<name>.pck` gzip-compressed (level 9) under their normal names, and the
page's loader unpacks them while downloading with the browser's `DecompressionStream`. Why this way:

- Works on any static host, with no server settings (no `Content-Encoding` rules, no `.gz`/`.br` file
  mapping). The Godot "Run in Browser" server and a plain `python -m http.server` work too.
- The loader recognizes compressed files by their gzip magic bytes (`1f 8b`; a wasm module or pck never
  starts with them). Plain files, files a server already decompressed, and files compressed a second time
  by a server all load correctly (tested in Chromium).
- The download progress bar counts the bytes that really travel over the network (the export writes the
  compressed sizes into the page's `fileSizes`).
- Needs `DecompressionStream`: Chrome/Edge 80, Firefox 113, Safari 16.4 (2023 and newer). An older browser
  shows a clear error instead of a broken start.
- A server that compresses with brotli on the fly can still be smaller than gzip level 9. In that case keep
  the option off.

Not done: brotli at export time. Godot only contains the brotli decoder, not the encoder.
