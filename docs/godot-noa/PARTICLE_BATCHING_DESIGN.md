# Design: merging many small particle systems into one dispatch (decided: not built)

Status: **not built, by decision (2026-12-29).** The design stays as a record. The PC numbers (see the section "Result" at the end and `PARTICLE_UPDATE_COST.md`) do not show a gain that pays for about 1,200 to 2,500 lines of risky renderer code, and the project owner followed the recommendation not to build it.

## Problem

Every `GPUParticles3D` owns a particle buffer, a frame-parameter buffer, an instance buffer, two compute lists per step (process, copy) and one draw call. For 400 systems with 32 particles each the engine records about 800 compute lists, 400 draws and 400 small uploads per frame, and the GPU runs about 800 dispatches of 32 threads. Measured in the cloud: 2.3 ms of CPU per frame in `update_particles()` (after the cheap fix in #853) against 0.02 ms for one system with the same 12,800 particles. The GPU cost of tiny dispatches is not measurable without a real GPU.

## Which systems may join a batch

A batch is the set of systems that have the same process material (so the same compiled process shader and uniforms), the same `userdata` count and the same particle mode. A system stays out, on the old path, if any of these is true:

- trails (`trail_enabled`), a sub-emitter, or it is the target of one,
- it uses collision or attractors this frame (`collider_count`/`attractor_count` above 0), or the process shader uses collision,
- `emit_particle()` or `restart()` requests are pending in this frame (they go through the emission buffer),
- the draw order is view depth or lifetime (the sort buffers are per system),
- 2D particles, or the Compatibility renderer (no compute).

These cover the small effects the point is about (sparks, puffs, hits) and nothing that needs special handling.

## Resources

- **One particle slab per batch:** `particle_buffer` becomes a big buffer, each system owns a range `[base, base + amount)`. The same for the **instance buffer** that the copy pass fills and the draw reads. A system keeps its RID and gets an offset instead (`buffer_get_data` already takes an offset and a size, so the AABB read-back keeps working).
- **Frame-parameter array:** one `FrameParams` per system in one storage buffer, uploaded as a prefix like in #853.
- **System table:** one row per system: `base`, `amount`, `lifetime`, flags (`clear`, `fractional_delta`), `world_shift`. One upload per batch per frame instead of one per system.
- Slots are padded to a multiple of 64 threads, so one workgroup belongs to exactly one system. A small `workgroup -> system` table replaces a binary search in the shader. The padding wastes at most 63 slots per system; for tiny systems (32 particles) that is the same as the current dispatch, which already rounds up to 64.
- A free list per slab; a system that grows or a full slab causes a rebuild (copy the live ranges with `buffer_copy`). Slabs are sized by powers of two.

## Shaders

- `particles.glsl` gets a `BATCHED` variant (second pipeline per process material, compiled the first time a batch is needed). The differences are small: `particle` is `workgroup_base[wg] + local`, `params.*` comes from the system row, `FRAME` is `frame_params.data[system]`, `PARTICLE` is `particles.data[base + index]`. The generated `#CODE` of the process material is untouched, so every process material works as it does now.
- `particles_copy.glsl` gets the same variant for the fill-instances mode.
- A system that needs more than one step in a frame (fixed fps lower than the frame rate, catch-up after a hitch) joins the next round; a batch is dispatched once per round. In the common case it is one round.

## Draw

- Each system keeps its own draw call and its own culling (so a far or hidden system costs nothing, as today). The draw gets a first-instance offset (`draw_list_draw` needs a `first_instance` argument; all three drivers already have it in `command_render_draw_indexed`). The vertex shader reads `gl_InstanceIndex`, which includes the first instance in Vulkan GLSL, so the scene shaders do not change.
- Merging the draw calls themselves (one draw for many systems) is not part of this; it would give up per-system culling and needs per-instance transforms.

## What it saves

- CPU: from about 5.8 us per system to the draw call plus one table row, so about 1 us. For 400 systems about 2 ms per frame.
- GPU: about 800 tiny dispatches become 2 per batch and round.
- Picture: identical. The test is a fixed seed render with the batch on and off, pixel by pixel.

## Cost and risk

About 1,200 lines: RD buffer slabs and offsets in `particles_storage.cpp`, two shader variants, `first_instance` in `RenderingDevice::draw_list_draw` and the draw sites of Forward+ and Mobile, tests. Risks: every place that touches `particle_buffer` or the instance buffer must add the offset (AABB read-back, `emit`, motion-vector offsets, ray tracing instance source), and slab growth under many systems appearing and disappearing in one frame (explosion pools). It is estimated at several days with the cloud tests alone and needs a PC run for the GPU side.

## Decision rule

Build it if the PC shows CPU **or** GPU time of 400 small systems minus one system with the same particles above about 0.5 ms (runs 1 and 2 in the PC list, on the RTX 5090 and on the AMD iGPU). Otherwise report the numbers and let Noa decide.

## Result

The decision rule was applied with the numbers of the PC (bench `--case=many --systems=400 --amount=32` against `--systems=1 --amount=12800`, same particles):

- **RTX 5090:** frame 1.75 ms against 0.23 ms, GPU 0.105 ms against 0.051 ms, CPU in "Update GPUParticles" 0.59 ms. The compute part of a merge would remove only that CPU time (about 0.4 ms realistic). The other 1.1 ms of the difference is renderer cost per instance (culling, render lists, 400 draws), which a merge of the compute work does not touch. Only a merged draw would, and that needs about 2,500 lines and changes how the particles sort against other transparent objects, how the bounding boxes, layers and visibility work per effect, and the local-space transforms.
- **AMD iGPU:** GPU time 1.14 ms for 400 x 32 against 1.59 ms for 1 x 12,800, so on the GPU the many small systems are not slower at all.

So the gain is below the rule's 0.5 ms on the GPU and only about 0.4 ms of CPU. What helps instead, and is built:

- Only the used part of the frame parameters is uploaded (#853), so a small system is cheaper on the CPU.
- A system with many slots draws only its living slots (`PARTICLE_LIVING_ONLY.md`), skips dead slots in the simulation, and far systems can be thinned out with a global limit (`PARTICLE_BUDGET.md`).
- For many identical short effects, the `ParticlePool` of the `particle_system` module (#308) shares one `GPUParticles3D` per effect type and emits with `emit_particle()`, which cut the renderer CPU time from 3.25 to 0.51 ms per frame in its test (6 effects per frame). This is the recommended way for explosion and hit effect pools.

Reopen this if a real game shows hundreds of simultaneous, visible, small systems of the same material as its bottleneck on a GPU where the per-system draw cost, not the particles, dominates.
