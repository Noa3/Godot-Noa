# Shared memory budget

One place that knows how much memory the parts of the engine hold by choice and can ask them to give some back.
Background and ranking: [MEMORY.md](MEMORY.md).

## Rules

- **No budget, no change.** While `godot_noa/memory/budget/vram_mb` and `ram_mb` are 0 (the default), nothing here does anything and the engine behaves exactly as before. Texture streaming keeps its own `rendering/textures/streaming/memory_budget_mb` with its old meaning.
- **A pool is over budget** when its consumers hold more than the budget. The registry then asks them, level by level, to give back what they can:
  1. `CACHE`: copies that can be rebuilt exactly (always allowed, the picture does not change).
  2. `IDLE`: resources that can be loaded again from their file and were not used for `idle_seconds` (only with `unload_idle`; reloading can cost a stall, so it is an option). No consumer uses this level yet.
  3. `QUALITY`: a visible loss, for example lower detail (only with `allow_quality_loss`). No consumer uses this level yet.
  Inside a level the consumer used longest ago goes first (the consumer reports its last use when asked; there is no call on every use). A consumer that does not know its last use is asked last.
- A consumer may **promise** bytes it will free soon (a loader thread). The registry counts them as given and does not ask that consumer again for two seconds.
- The registry looks at the pools at most every 250 ms, on the main thread, at the start of a frame.

## Settings (project settings, category `godot_noa/memory/budget`)

| Setting | Default | Meaning |
| --- | --- | --- |
| `vram_mb` | 0 | VRAM budget for texture streaming and the other VRAM consumers (0 = none). |
| `ram_mb` | 0 | RAM budget for the registered RAM consumers (0 = none). Only what is registered counts, not the whole process. |
| `unload_idle` | off | Allow level `IDLE`. |
| `idle_seconds` | 30 | How long a resource must be unused for `IDLE`. |
| `allow_quality_loss` | off | Allow level `QUALITY`. |
| `vram_from_driver` | off | While `vram_mb` is 0, take the VRAM budget from the graphics driver instead of a typed number (Vulkan only, see below). |

## Who takes part

- **Texture streaming** (VRAM). It is not a callback consumer, because its work happens on its own threads. It publishes the bytes it holds with an atomic and reads its share with an atomic: `max(vram budget - what the other consumers hold, vram budget / 2)`. An explicit `vram_mb` counts as consent for lower mips (that is what its budget fit does already); the idle decay of streaming (`inactivity_decay_rate_ms`) stays as it is. **An explicit `vram_mb` makes streaming lower mips, whatever `allow_quality_loss` says** (`allow_quality_loss` only gates asking the other consumers for visible quality). A script that sets `TextureStreaming.memory_budget_mb_override` wins over the shared budget. Streaming publishes what it holds and what it is shrinking to (it shrinks one mip per operation, so this takes seconds); the difference counts as promised, so the other consumers are not asked to give up anything for it. With `vram_mb = 0`, `memory_budget_enabled` and `memory_budget_mb` work as before.
- **BBMesh** (RAM). Level `CACHE`: the converted vertex data of a `BBMeshData` (`surface_cache`), which is only needed when an instance creates or recreates its GPU surface and is built again from `surface_arrays` then. A cache used during the last second is kept. The triangle budget of BBMesh is a time lever, not a memory lever, and is not counted here.
- **One budget system.** PR 274 (`TextureMemoryBudget`, external consumers such as the upscaler) is to be rebuilt on top of this registry: its consumers become `MemoryBudget::Consumer`s instead of a second budget.
- A new consumer implements `MemoryBudget::Consumer` (`servers/memory_budget.h`) and calls `register_consumer()`.

## Measured (cloud VM, lavapipe, Linux)

- BBMesh, 6 instances of one 160,000 triangle sphere: the cache held 2.27 MB; with `ram_mb = 1` it was dropped within 2.5 s (0 bytes) and built again when the instances recreated their surface. Screenshots before and after are byte-identical in Forward+ and Mobile (`tools/godot-noa/bench/memory/bbmesh_budget`).
- Unit tests `tests/servers/test_memory_budget.cpp`: order by last use, levels, cheaper level first, promises, no budget = no call, streaming share and floor.

## Not done yet

- Level `IDLE` and `QUALITY` consumers (an idle BBMesh instance freeing its GPU mesh, audio, idle textures beyond streaming's own decay). The registry and the settings are ready for them.
- Prefetch from camera movement (a consumer would publish what it is about to need).
- A measurement on a real GPU and on Noa's PC, and of the cost of rebuilding the BBMesh cache for very large meshes.

## VRAM budget from the driver (`vram_from_driver`)

Off by default. When it is on and `vram_mb` is 0 (an explicit `vram_mb` always wins), the Vulkan driver is created with the optional `VK_EXT_memory_budget` extension and the memory allocator reads, every update, how many bytes the operating system lets this process use of the largest device-local heap. 85 % of that number is the VRAM budget; the rest stays free for what is not tracked here (swapchain, render targets, driver internals). The number follows what other programs on the GPU use, so the budget shrinks when another game or a browser takes video memory and grows back afterwards. Streaming and the other consumers react through the same paths as with a typed `vram_mb`, so lower mips follow (see "Texture streaming" above).

- The driver number is what is currently available to this process, not the card's size. When other programs hold video memory (a browser, another game) a discrete card can report much less than its total, and the budget is 85 % of that smaller number. A game started next to other GPU programs therefore gets a smaller texture budget, and it grows back when they close. `RenderQuality.get_memory_budget()` returns the driver number, the 85 % share, the budget in force and the bytes in use, so a script can check them. `vram_used_bytes` counts only what the registered consumers hold (texture streaming, BBMesh): it is 0 while none is registered. `device_allocated_bytes` is everything the rendering device has allocated, the number to compare with the budget for the real headroom.
- Without the extension (older drivers, MoltenVK), on other APIs (D3D12, Metal, WebGPU, OpenGL) or without a rendering device, the driver reports nothing and no budget is set. Nothing breaks; it behaves as if the setting were off.
- On an integrated GPU the largest device-local heap is shared system memory, so the number includes what the CPU side uses: the budget is the OS's number for the whole process.
- With the setting off the extension is not enabled and the allocator is created exactly as before.
- Not measured on real hardware yet: the 85 % margin is a guess, and nobody has checked how fast the driver's number moves.
