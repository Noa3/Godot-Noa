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

## What stays a manual choice

- **WebP (1.1 %).** The default import of a picture ("Lossless") stores it as WebP. The module can only go if the project
  sets `rendering/textures/lossless_compression/force_png` and reimports, has no lossy-compressed picture (lossy is WebP),
  and no `.webp` file read at run time. The editor then writes PNG on its own when its own WebP module is off, but a
  template and an editor that disagree make textures fail to load, so this is left to the developer: build with
  `module_webp_enabled=no`, set force_png, reimport, and check every picture.
- **multiplayer, ENet, WebRTC, WebSocket, Theora (each under 1 %).** The scan could name them by their classes, but the
  gain is about 0.3 % each (1.5 % together) and a wrong guess breaks networking or video, so they are not touched.
  `@rpc` and `multiplayer` in scripts need `multiplayer`; ENet cannot work in a browser at all (no UDP).
