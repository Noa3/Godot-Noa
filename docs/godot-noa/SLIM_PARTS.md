# Engine parts in the web template: what each one costs

Measured in the cloud with `build_slim_template.py --platform web` (emsdk 6.0.12, `optimize=size lto=none`, no threads,
build cache on), 2D platformer demo, slim profile as the base. One part off at a time. The size is the `.wasm` file.

| Part (module) | wasm saved | Share | gzip saved | Handled by the slim profile |
| --- | --- | --- | --- | --- |
| mbedtls (TLS, `Crypto`, certificates) | 478 KB | 2.3 % | 282 KB | **Yes** on web, when the project provably does not use it |
| jpg (JPEG decoder) | 384 KB | 1.8 % | 87 KB | **Yes** on web, when the project provably does not use it |
| webp (WebP decoder and encoder) | 239 KB | 1.1 % | 105 KB | No, manual choice (see below) |
| multiplayer (`SceneMultiplayer`, `@rpc`) | 98 KB | 0.5 % | 33 KB | No: under 1 % |
| enet | 75 KB | 0.4 % | 29 KB | No: under 1 % (and no UDP in a browser) |
| theora (`.ogv` video) | 57 KB | 0.3 % | 30 KB | No: under 1 % |
| webrtc | 57 KB | 0.3 % | 18 KB | No: under 1 % |
| websocket | 33 KB | 0.2 % | 11 KB | No: under 1 % |
| the five parts under 1 % together | 321 KB | 1.5 % | 119 KB | No |
| all eight together | 1.42 MB | 6.8 % | 0.60 MB | |

Base: wasm 21.05 MB (gzip 6.49 MB). The full web template with the same flags is 32.3 MB; the slim profile gives 21.0 MB
(-35 %) for a 2D game and 23.8 MB (-26 %) for the 3D `truck_town` demo. The fallback text server saves another 1.6 MB
(see `SLIM_EXPORT.md`).

## What the scan does by itself (web only)

`build_slim_template.py` runs `slim_parts_scan.py` and puts a part into the build profile only when all of these hold:
the scan is complete (no C# code), the project has no GDExtension, and the rules for that part hold. The build log says
which parts it left out and why; `--keep-all-parts` switches this off, `--keep-modules jpg,mbedtls` keeps single parts.
The text files of the project are read: scripts, scenes, resources, `project.godot`. Text that the game gets at run time
is not known.

- **JPEG decoder (jpg).** Imported pictures are stored as WebP, PNG or VRAM data, so the decoder is only for JPEG files
  that the game reads while it runs. It stays if the project has any `.jpg`/`.jpeg` file, or any script, scene or resource
  names `jpg`/`jpeg`, calls `Image.load`, `Image.load_from_file`, `load_jpg_from_buffer`, `save_jpg`, or loads from
  `user://`. It also stays if code loads extra packs at run time (`load_resource_pack`, content packs: their content is
  unknown) or models at run time (`GLTFDocument`, `FBXDocument`, `append_from_file`: their textures can be JPEG without
  the name appearing anywhere). If it is wrong: loading a JPEG at run time fails with an error and the picture is empty. A game that lets the
  player choose pictures from their device without naming `Image.load*` in its code cannot be recognised: use
  `--keep-modules jpg` then.
- **TLS and Crypto (mbedtls).** In the browser, https and wss are done by the browser, so only the classes `Crypto`,
  `CryptoKey`, `X509Certificate`, `TLSOptions`, `StreamPeerTLS`, `PacketPeerDTLS`, `DTLSServer` and `HMACContext` need the
  module, plus the fork's modules that call it from C++ (content packs, JWT, HTTP server, MCP). It stays if one of those
  names appears in the project, or if code loads extra packs at run time (their scripts are unknown). If it is wrong: creating a `Crypto` object returns nothing and the call that follows fails
  at run time. Not done for Android, Linux and Windows: there, https, wss and ENet need TLS, and nothing is tested.

- **glTF and FBX (module gltf, fbx).** Imported models are stored as scenes, so the modules are only for models that the
  game reads while it runs. They stay if any script, scene or resource names a class starting with `GLTF` or `FBX`, or
  calls `append_from_file`/`append_from_buffer`, or loads extra packs. If it is wrong: `GLTFDocument.new()` returns
  nothing. About 0.9 % of the wasm.
- **EXR decoder, Basis Universal and KTX (modules tinyexr, basis_universal, ktx).** Imported pictures are stored as VRAM data, WebP
  or PNG. The decoder stays if the project has a `.exr`, `.basis`, `.ktx` or `.ktx2` file, a texture imported with "Basis Universal"
  (`compress/mode=4` in a `.import` file), a script that names `exr`/`basis`/`ktx`, calls `Image.load`, `Image.load_from_file`
  or loads from `user://`, or loads extra packs. The Basis transcoder is built on the EXR module and the KTX loader on the transcoder, so the three go together.
  About 1.2 % of the wasm.
- **Advanced GUI classes (SCons option `disable_advanced_gui`).** Removes `Tree`, `TextEdit`, `CodeEdit`, `RichTextLabel`,
  `PopupMenu`, the dialogs, `OptionButton`, `MenuButton`, `SpinBox`, `ColorPicker`, `SplitContainer`,
  `SubViewportContainer`, the graph and foldable classes and `VirtualJoystick`. `LineEdit`, `ItemList`, `TabBar`,
  `TabContainer` and `Popup*` also keep it, because their context menus and pop-ups need it. It stays if any script,
  scene, theme or resource names one of these classes (a theme names them as `Tree/styles/...`), if the project has a
  binary `.scn`/`.res` file (not readable), if a script uses `ClassDB`, if extra packs are loaded, or if the project uses a
  fork module that builds such nodes in C++ (autowork, large_world, justamcp, ui_toolkit, content_packs). Label,
  Button, TextureRect, containers, progress bars, sliders and the other basic controls stay. If it is wrong:
  `RichTextLabel.new()` and scenes with such nodes fail to load with "class not found". About 5 % of the wasm.

`--keep-modules gltf,tinyexr,advanced_gui` keeps single parts.

## What stays a manual choice

- **WebP (1.1 %).** The default import of a picture ("Lossless") stores it as WebP. The module can only go if the project
  sets `rendering/textures/lossless_compression/force_png` and reimports, has no lossy-compressed picture (lossy is WebP),
  and no `.webp` file read at run time. The editor then writes PNG on its own when its own WebP module is off, but a
  template and an editor that disagree make textures fail to load, so this is left to the developer: build with
  `module_webp_enabled=no`, set force_png, reimport, and check every picture.
- **multiplayer, ENet, WebRTC, WebSocket, Theora (each under 1 %).** The scan could name them by their classes, but the
  gain is about 0.3 % each (1.5 % together) and a wrong guess breaks networking or video, so they are not touched.
  `@rpc` and `multiplayer` in scripts need `multiplayer`; ENet cannot work in a browser at all (no UDP).

## Code-only 3D demos on the web: what each step gives

Measured in the cloud (emsdk 6.0.12, `optimize=size`, no threads, slim profile, Compatibility renderer) on a code-only
3D demo (product shot: metal knot, glass sphere, shadows, glow, custom sky shader, no files). The `.wasm` size, then gzip
(level 9) and brotli (level 11) of that file. For comparison, a three.js demo is about 0.58 MB (0.14 gzip).

| Build | wasm | gzip | brotli |
| --- | --- | --- | --- |
| slim profile, no LTO (before) | 18.11 MB | 5.60 MB | 4.09 MB |
| thin LTO | 18.24 MB | 5.59 MB | 4.06 MB |
| **full LTO** (now the default of `build_slim_template.py` on web) | 17.23 MB | 5.37 MB | 3.92 MB |
| full LTO, then `wasm-opt -Oz` | 16.48 MB | 5.29 MB | 3.93 MB |
| full LTO, `deprecated=no` | 16.95 MB | 5.31 MB | 3.87 MB |
| full LTO, advanced GUI off | 16.37 MB | 5.11 MB | 3.75 MB |
| full LTO, 13 more modules off (see below) | 16.54 MB | 5.15 MB | 3.78 MB |
| **what `build_slim_template.py` now produces** (full LTO, parts left out, advanced GUI off) | 15.61 MB | 4.88 MB | 3.60 MB |
| the same plus `deprecated=no` and `wasm-opt` not used | 15.39 MB | 4.84 MB | 3.56 MB |

- Thin LTO gives nothing at `optimize=size`. Full LTO costs about 3 more minutes of build time (8 instead of 5 with a warm
  cache).
- `wasm-opt -Oz` after the linker makes the file smaller, but not what the player downloads: gzip -1.4 %, brotli +0.1 %.
  Not used.
- `deprecated=no` (-1.6 %) removes the old names of renamed methods. Scripts that still call them break, so it stays a
  manual choice (`build_slim_template.py ... deprecated=no`).
- The 13 modules were: dotcsv, dotini, dotenv, yaml, jwttool, unity_api, goap, interactive_music, tilemap, csg (all of the
  fork's modules that now opt in to being left out when unused) plus glTF/FBX, EXR and Basis Universal (rules above).
- Physics 2D/3D, navigation, XR, Vulkan, the RenderingDevice renderers and OpenXR are already off in every slim profile.

What the player notices (Chromium 1024x576, local server, wasm served raw, gzip or brotli; time from page load to the first
`_process` call; software GL, so the time to the first drawn frames is slower than on a real GPU):

| Connection | raw | gzip | brotli |
| --- | --- | --- | --- |
| local | 0.94 s | 0.77 s | 0.71 s |
| 50 Mbit/s, 20 ms | 3.6 s | 1.8 s | 1.5 s |
| 10 Mbit/s, 50 ms | 15.1 s | 5.4 s | 4.5 s |

The loader compiles the wasm while it downloads (`WebAssembly.instantiateStreaming`; the gzip loader of
`godot_noa/compress_download` keeps this), so after the last byte arrives it takes about 0.5 s until the game runs. What
the player waits for is the download, so a server that sends `Content-Encoding: br` (or gzip) is worth more than anything
above: about 3.4 times faster than raw at 10 Mbit/s.

### Largest parts of the wasm (link map, no LTO, code and data)

Per library, 19.8 MB attributed (full LTO takes about 10 % off the code, evenly):

| Part | MB | Share |
| --- | --- | --- |
| core (variant calls and operators 2.1, io 1.0, math, objects, strings, input) | 5.56 | 28 % |
| scene (resources and fonts 1.8, advanced GUI 1.4, main loop 0.8, 3D 0.2) | 4.67 | 24 % |
| servers (rendering server and shader language 2.3, text server interface 0.5, display, audio) | 2.88 | 15 % |
| text server advanced with HarfBuzz, ICU, FreeType, Graphite | 2.1 | 11 % |
| drivers (GLES3) | 1.06 | 5 % |
| GDScript (parser, analyzer, compiler, VM) | 0.90 | 4.5 % |
| the fork's small modules together (csv, ini, yaml, env, jwt, unity_api, goap, tilemap, ...) | 0.85 | 4.3 % |
| webp 0.23, svg 0.20, glTF 0.18, Basis 0.17, multiplayer 0.14, enet 0.10, webrtc 0.08, tinyexr 0.07, ... | 1.2 | 6 % |

Left over, by size: the fallback text server instead of the advanced one (-1.6 MB, needs a scan for right-to-left and
complex scripts, `--fallback-text-server`); the GDScript parser and analyzer (about 0.5 MB) could go once all scripts are
precompiled (`precompiled_scripts`; not measured, belongs to the script export work); the `svg` module (0.2 MB) cannot go as long as the default theme draws its icons
from SVG (any project with a Control); `webp` (0.23 MB) is the default texture format.
