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

## One memory budget for streaming and other texture users

`rendering/textures/streaming/memory_budget_mb` (with `memory_budget_enabled`) is the one number a developer sets.
Other parts that keep textures in memory by choice, for example neural texture upscaling, report their bytes to
`TextureMemoryBudget` (`servers/rendering/texture_memory_budget.h`, always in the build, so a consumer works with or
without the `texture_streaming` module):

| Call | Meaning |
| --- | --- |
| `set_external_bytes(consumer, bytes)` | The total this consumer holds now (0 removes it). Any thread. |
| `get_external_room_bytes()` | How much more it may take. `UINT64_MAX` when there is no budget (then the consumer keeps to its own number). |
| `get_external_excess_bytes()` | How much it has to give back. 0 when all is fine. |

From script: `TextureStreaming.set_external_memory_bytes(&"name", bytes)`, `get_external_memory_room_bytes()`.

Who gives way when memory is short: **streaming first**, because it drops a mip level by itself and without a visible
break. It fits its textures into `max(budget - external, budget / 2)`. Each side keeps at least half of the budget;
above its half a consumer only gets what streaming does not use, and has to hand back `get_external_excess_bytes()`
when the total is over the budget. `TextureStreaming.get_memory_budget_bytes_used()` counts both.

There is a budget only while texture streaming is on and `memory_budget_enabled` is set. Without it a consumer uses
its own limit.
