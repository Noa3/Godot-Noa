# Drawing only the living particles

A GPU particle system has a fixed number of slots (`amount`). Before this change every slot was drawn, also the dead ones, which were written as degenerate instances (scale 0, position -INF). On the PC (RTX 5090, one system with 1,000,000 slots of which 7 % live) the dead slots cost 0.76 ms of GPU time against 1.01 ms when all slots live, nearly all of it in the transparent pass. Dead slots also made the distance reduction (`rendering/particles/distance_reduction`) save nothing: a thinned particle is a dead slot.

## What it does

Large systems pack their living slots before the draw, in slot order, and draw with an indirect command whose instance count the GPU writes. Three small compute passes replace the one copy pass:

1. `MODE_COMPACT_COUNT` counts the living slots of every workgroup of 64.
2. `MODE_COMPACT_SCAN` runs one workgroup that turns the counts into start offsets and writes the total into the indirect draw command of every surface of the draw mesh.
3. `MODE_FILL_INSTANCES` with `COMPACT` writes each living slot to `start offset of its workgroup + living slots before it in the workgroup`.

The order of the living slots is the slot order, as before, so blending gives the same picture. `tools/godot-noa/bench/particles/living_only_check.py` renders a fixed-seed frame with and without and compares every pixel: 0 of 518,400 differ (Forward+ and Mobile, system emitting for 0.5 s of a 2 s lifetime, also with all slots alive, also with TAA on).

Shadow, depth and main passes all use the same draw, so they all see the packed instances.

## When it is used

All of these must hold, otherwise the plain draw of all slots is kept:

- `rendering/particles/draw_living_only/enabled` is on (default), changeable at runtime with `RenderingServer.particles_set_draw_living_only()`.
- The system has at least `rendering/particles/draw_living_only/min_amount` slots (default 4096). Below that the three passes cost more than the dead slots.
- 3D, draw order index, no trails, one draw pass, and a mesh without LODs and without a separate shadow mesh (the indirect command has one index count per surface).
- No motion vectors are needed (TAA, FSR, DLSS, XeSS and compositor effects that ask for them): they compare a slot with the same slot of the last frame, which packing would break.
- The transform alignment is not a billboard mode, which is computed per view in a separate pass.
- Ray tracing and path tracing are off. The path tracer reads every slot, so a system it has seen keeps the plain draw.
- The device supports point size (no emulation).

Switching between the two draws while the game runs is safe: the pass that fills the instance buffer and the flag that picks the draw are decided together in `ParticlesStorage::update_particles()`, before anything is drawn.

## Cost

Three small passes and two buffers per eligible system (one `uint` per 64 slots, and 20 bytes per surface). In the cloud (software GPU, so only the ratio means anything) a system with all 50,000 slots alive is 1 % slower, and 1,000,000 slots with 7 % alive go from 15.8 to 11.8 ms per frame. The scan is one workgroup of 64 threads that walks the block counts, which is about 15,600 counts for a million slots; if the PC shows it, a two level scan is the next step.

## What is not done

- No compaction for the view-depth and lifetime orders, billboard alignments and trails: they need other index arrangements.
- No saving in the process pass: dead slots are still simulated, because that is where they restart. The saving is in the vertex work, the draw and the blend of the instances.
