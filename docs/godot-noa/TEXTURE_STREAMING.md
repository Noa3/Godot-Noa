# Texture streaming per platform

Texture streaming (module `texture_streaming`, from Godot upstream) loads only the mip levels the camera needs,
inside a memory budget, and starts every texture at a low level. It works with Forward+ and Mobile, not with the
Compatibility renderer (so not in the Web export). It only touches textures imported with the importer
**Texture2D Streamed** (Import dock > Import As). 2D textures, UI and fonts stay as they are.

## One switch per export preset

Export preset > Options > `Godot Noa` > `Texture Streaming`:

| Option | What it does |
| --- | --- |
| `Mode` | `Use Project Settings` (default, nothing changes), `On` or `Off` for this export only. |
| `Memory Budget` | MB of VRAM for streamed textures. 0 keeps the project setting. Any other value also switches the budget on. |
| `Lowest Quality Mip` | The mip level textures may sink to (project setting `max_lod`). -1 keeps the project setting. |

The choices go into the exported `project.binary` only; `project.godot` is not touched. A feature override in the
project (for example `rendering/textures/streaming/enabled.android`) would win over the plain setting at run time,
so the export replaces the overrides that apply to this export as well. The same thing also works by hand with
Project Settings > `Override For...` > `android` / `ios` / `macos` ...; the export options are the place to see it
per platform at one glance.

Typical: Android and iOS `On` with a budget of 512 to 1024 MB, desktop `Off` or `On` with a larger budget.

## What happens to the data

A streamed texture file (`.stex`) holds all mips, each at a known offset. A mip step reads the chain from the
wanted level down, builds an `Image`, creates a new texture and swaps it in (`texture_replace_compatible`).
One step per reload, one reload thread, at most `max_ops_per_second` (200) steps per second.

## Measuring the loading path

`TextureStreaming.get_load_stats()` / `reset_load_stats()` sum up per reload: bytes read, time reading the file,
time copying into an `Image`, time handing the image to the RenderingServer, and time slept because of
`max_ops_per_second`. The bench project is in `tools/godot-noa/bench/texture_streaming/`.

First numbers (Cloud container, lavapipe = CPU "GPU", virtual disk; 12 textures of 2048x2048 BC1 from mip 3 to 0,
32 MiB): reading 6 ms (cold cache 22 ms), image 0.02 ms, hand-over to the RenderingServer 42 ms. On a CPU renderer
the last number is not an upload speed; the real numbers come from a PC with a GPU and an NVMe SSD.

## DirectStorage and similar (assessment, nothing built yet)

What the sources say:

- **DirectStorage** (Windows, Direct3D 12 only): works on Windows 10 and 11, Windows 11 has the better storage
  stack. NuGet package `Microsoft.Direct3D.DirectStorage` 1.3.0, MIT licence for the SDK repository, DLLs are
  shipped next to the game. GPU decompression (GDeflate) is a D3D12 feature. No Vulkan, no other OS. Read at least
  32 KiB per request, keep the queue full. ([Microsoft DirectX blog](https://devblogs.microsoft.com/directx/directstorage-1-3-is-now-available),
  [GitHub](https://github.com/microsoft/DirectStorage))
- **Vulkan**: `VK_EXT_memory_decompression` (successor of `VK_NV_memory_decompression`) decompresses GDeflate on the
  GPU. NVIDIA ships it (RTX IO); other vendors are not confirmed. ([Vulkan docs](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_memory_decompression.html))
- **Apple**: Metal 3 has `MTLIOCommandQueue` (asynchronous file to texture/buffer, priorities, compressed handles).
  ([Apple docs](https://developer.apple.com/documentation/metal/resource-loading))
- **Linux**: `io_uring` (many reads in flight, no extra threads) where the kernel allows it. **Android**: Google
  limits `io_uring` for apps, so parallel `pread` is the safe route there. ([Phoronix](https://www.phoronix.com/news/Google-Restricting-IO_uring))

What the first measurement says: reading the file is not where the time goes at these sizes. A faster reader only
helps when the disk is the limit (cold cache, many small reads at queue depth 1) or when the upload path stops
waiting. So the order is: measure on a PC with a real GPU and NVMe first, then build the step with the biggest share
(for example reading several mips in parallel with a priority queue, or uploading only the new mip instead of the
whole chain), then a platform backend behind one interface, with the normal file read as fallback everywhere.

## Start with small mips

What happens today with streaming on: a `.stex` file is read from the level `max_lod` (default 3, one eighth of the
size) down to 1 pixel, so a scene load reads about 2 % of the file data and does not wait for sharper levels. The
shader feedback (a GPU read-back, a few frames late) then asks for sharper levels, one level per step, at most
`max_ops_per_second` (200) steps per second, in the order the textures happen to be listed. Textures that were never seen
by the camera also go up to `max_lod` first, whatever their size.

The option **start small** (off by default) changes that:

| Setting | Meaning |
| --- | --- |
| `rendering/textures/streaming/start_small/enabled` | Off = as above. On = textures load at the first level whose longer side is at most `max_size`. |
| `.../start_small/max_size` (128) | Pixels. A 4096 texture starts at 128, a 100 texture stays as it is. |
| `.../start_small/max_mb_per_second` (0 = no limit) | Limits the data read and uploaded per second, so a crowd of sharp levels does not stall the frame that uploads them. |

- Also by script, for the next loads: `TextureStreaming.start_small = true`, `TextureStreaming.start_small_max_size = 256`
  (for example set before a scene is loaded; textures that are already loaded keep their level until streaming moves them).
- While it is on, a texture never sinks below its small level (the fixed `max_lod` does not apply), and an unseen texture
  stays small instead of going up to `max_lod`.
- Sharper levels are queued by importance: the textures that cover most of the screen first (lowest wanted level), then
  the biggest jump in quality. Going sharper reads the level once, not level by level.
- **Per texture "load fully at once":** import it as Texture2D Streamed with both `streaming/min_lod_override` and
  `streaming/max_lod_override` set to `0` (Import dock). A per-texture limit always wins over start small. Use it for
  the player character, text atlases and so on.
- **Knowing when the picture is sharp:** `TextureStreaming.get_sharpness()` (0 to 1, the share of the textures seen in
  the last second that have reached the level they should have) and the signal `visible_sharp`. A game can keep its
  loading screen until `get_sharpness() == 1.0`. The wanted level already respects the shared memory budget.
- 2D textures, UI and fonts are not streamed and not touched.

Measured in the Cloud (lavapipe, no GPU, virtual disk; 24 textures of 2048x2048 BC1 at about 250 px on screen,
`tools/godot-noa/bench/texture_streaming/run_start.sh`, best of three, page cache warm):

| Mode | Load | First frame | Until sharp | Memory at first frame |
| --- | --- | --- | --- | --- |
| Streaming off | 71 ms | 75 ms | 0 | 67 MB |
| Streaming on (max_lod 3) | 13 ms | 18 ms | 675 ms | 1.0 MB |
| Start small (128 px) | 12 ms | 16 ms | 650 ms | 0.26 MB |

Reading the numbers honestly: nearly all of the gain in first-frame time comes from streaming itself (75 to 16 to 18 ms). Start
small adds an upper limit on the first level for large textures, the importance order and the one-step jump; with 2K
textures at level 3 against level 4 the difference in time is small, it grows with 4K and 8K textures and with the
number of textures. "Until sharp" is bound by what the reload thread hands to the renderer (about 14 ms per texture on a
CPU "GPU") and by the 200 steps per second, not by reading. Whether this holds on a real GPU and NVMe needs the PC run.

### What Compatibility and Web would need (assessment, nothing built)

- Streaming decides from a GPU feedback buffer written by the material shaders (storage buffers). OpenGL ES 3 /
  WebGL 2 have no storage buffers, so the Compatibility renderer and Web cannot give that feedback.
- Start small itself only needs the file format, the first level and `texture_replace`, which the GL storage has, so
  "load small first, then sharpen" is possible without feedback. What is missing is the decision which texture to
  sharpen: a CPU estimate from the camera distance and the size of the mesh instances that use the material (what
  Unity's own mipmap streaming does), with the same importance order.
- Web: the `.pck` is downloaded completely before the game starts, so streaming cannot shorten the download, only the
  upload and the memory (the browser limits memory to 2 to 4 GB). The reload thread needs threads; without cross-origin
  isolation the work would have to run in small slices on the main thread.
- Steps: (1) a CPU importance estimate, (2) a main-thread slice loader for single-threaded Web, (3) the same
  `get_sharpness()` for both. Roughly the size of this change again; worth it if Web or phones with Compatibility are
  an important target.

## Converting an existing project (Project > Tools > Convert 3D Textures to Streamed...)

Streaming only works on textures imported as "Texture2D Streamed". Doing that by hand for hundreds of textures is
not realistic, so the editor can do it for the 3D textures of a project and take it back.

The dialog scans the project (on a background task, the editor stays usable), lists every texture of the plain
texture importer and says for each one whether it can be converted or **why it is kept**:

| Kept because | Rule |
| --- | --- |
| Smaller than the minimum | The longer side is below `rendering/textures/streaming/auto_import/min_size` (512). |
| Excluded | The path matches `rendering/textures/streaming/auto_import/exclude` (default `res://addons/*`). |
| Not a 3D texture yet | Not VRAM compressed (lossless, lossy, uncompressed, Basis) or without mipmaps. Godot itself switches a texture to VRAM compressed with mipmaps the first time it is drawn in 3D, so such a texture is a 2D one or one not seen in 3D yet. |
| Unsupported option | The streamed importer cannot do what the import settings ask for: mipmap limit, alpha test coverage, channel remap, premultiplied alpha, normal map Y inversion, HDR options, size limit, export lower resolution, high quality mode. |
| Alpha border | "Fix Alpha Border" is on and the picture has transparency (the streamed importer has no such step; the edges would change). |
| Used outside 3D materials | A text scene or resource uses it in a 2D node, UI, atlas, theme, canvas shader, ... Streaming asks for sharper levels through 3D material shaders, so such a texture could stay blurry. |
| Used by a script | Its path appears in a script. Not decided, but you can tick it by hand. |
| No 3D use found | No `StandardMaterial3D`, `ORMMaterial3D`, spatial shader material or 3D node uses it in a text scene or resource. Binary scenes (`.scn`, `.res`, glTF) are not read. You can tick it by hand. |

What "Convert Selected" does, in this order:

1. The original text of every `.import` file goes into `res://.noa/texture_streaming_backup.cfg`, written as a temporary
   file and renamed, so it is either complete or not there.
2. One `.import` file after the other is replaced the same way (importer `streamed_texture_2d`, the options that map over
   are carried over, the UID stays, so references keep working).
3. The editor's file system scan notices the changed `.import` files and reimports them with the normal background
   import (progress in the window and the background task list). Source images are never touched.

A stop at any point leaves only valid `.import` files, some converted and some not. The backup lists exactly which.
Converting again skips the converted ones and finishes the rest. **Revert All Converted** writes the stored bytes back
(the `.import` files are identical to the originals), removes the backup and lets the editor reimport. If a converted
texture's options were changed afterwards in the Import dock, the revert says how many and restores the original anyway.

### Doing it when the project opens (`rendering/textures/streaming/auto_import/mode`)

| Mode | What happens |
| --- | --- |
| Off (default) | Nothing. Existing projects are never scanned or changed on their own. |
| Suggest | Once per editor session, after the project is imported, a background task counts the textures that qualify and shows a message with the count and where the command is. |
| Convert | The same scan, then the textures that qualify are converted (backup first, as above). A message says how many; the command can revert them. |

Textures you reverted by hand are written to `res://.noa/texture_streaming_skip.cfg` and the two modes leave them
alone; converting one by hand removes it from that list. Converting when a texture is first drawn in 3D (Godot's own
"detect 3D" step) is not part of this yet.

Notes: the streamed texture loads in full when texture streaming is off (the default), so converting changes nothing
visible until `rendering/textures/streaming/enabled` is on. The old `.ctex` files stay in `.godot/imported` until the
project cache is cleared. Project Checker hints and converting on first 3D use come later as separate steps. Checked
with an editor reimport and a rendered frame (Vulkan and OpenGL, software "GPU"): the picture is pixel-identical before
the conversion, after it and after the revert.
