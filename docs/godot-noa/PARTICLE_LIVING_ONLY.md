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

## Dead slots in the simulation

The process shader used to touch every slot, also the dead ones: it added the world shift to the position, cleared the started flag and stored the flags again, so each dead slot cost a read and partial writes of a 112 byte record. On the AMD iGPU of the PC that is most of the cost (about 24 ns per slot at 100,000 slots, against 0.07 ns per slot on the RTX 5090).

The shader now answers "does this slot restart in this step?" first, from the frame parameters and the slot index alone (`slot_restarts()`, the same arithmetic as before, moved up). A slot that is dead (none of the active, started and trailed flags set), does not restart, and has nothing else asked of it (no clear, no world shift, no sub-emitter or trail pass) returns before it reads or writes anything. The code it skips would only have stored the values the slot already holds, so the state, the random sequence and the emission are exactly the same. `tools/godot-noa/bench/particles/sim_skip_check.py <before> <after>` compares fixed-seed pictures of two builds: 0 pixels differ in the dead, thinned (`amount_ratio` 0.3) and far cases.

Slots that restart (a slot restarts once per lifetime) and living slots still run the full shader, because their code is the user's.

With `--gpu-profile`, systems of 16,384 slots or more get their own lines ("simulate", "pack living slots" or "copy to instances") so the cost of one big system can be split. A timestamp names the section that follows it, so the "simulate" line is the simulate pass and the next line the pack or copy pass; "Update GPUParticles" is what is left around them.

The count pass also leaves the living bits of every workgroup in the block buffer, so the fill pass does not read the flags of all slots a second time (4 bytes out of a 112 byte record, which costs a whole cache line each on a GPU with little memory bandwidth). PC numbers of the iGPU (AMD, 1,000,000 slots, 7 % alive, `--case=dead`, `--offscreen`, `--gpu-profile`; the machine was under heavy foreign load, so compare only numbers of the same series):

| Build | frame | simulate | pack living slots | transparent pass |
| --- | --- | --- | --- | --- |
| living-only off | 10.8 ms | not comparable (see below) | not comparable | about 4.7 ms |
| living-only on, flags read from the records | 7.6 ms | 1.8 ms | 4.3 ms | about 1.3 ms |
| living-only on, dense flags array | 6.9 ms | 0.9 ms | 1.8 ms | about 1.4 ms |

Read the frame time and the lines of the "on" rows. The timestamp lines of the "off" mode are overstated: the simulate pass is the same code in both modes, yet it showed 5.1 ms instead of 1.8 ms, and the lines added up to more than the frame. A section is the time between two timestamps, so any wait of the GPU inside it is counted too. The frame time says living-only is worth about 3 ms of 10.8 ms here. Earlier figures of this document (simulate 9.6 ms, copy 9.6 ms, pack 3.4 ms) came from that same mode and from labels that were one section late, and should not be used.

## Dense slot flags

Both the early-out above and the count pass of the living-only draw only need to know whether a slot is alive, but they read that bit out of the 112 byte record of the slot, which costs a cache line per slot. Each system now keeps a second buffer with one 32-bit word per slot, a copy of the flags word (4 bytes per slot, 3.5 % more particle memory). The process shader stores the final flags word of a slot back to it on every path that can change the flags: the normal end of the shader, the two early returns of the trail pass, and the clear. The early-out and `compact_gather` in `particles_copy.glsl` read the dense copy, so sixteen slots share a cache line. The buffer is created and freed together with the particle buffer and starts all dead.

`sim_skip_check.py` now also renders trail, restart (restart, emitting off and on) and clear (restart, change of the amount, which re-creates the buffers) scenes of `tests/particles_bench` (`--case=flags`) for two builds: 0 pixels differ against the build without the dense array. The sub-emitter scene is not pixel-deterministic (the slot order depends on atomic operations), so the script prints the difference between two runs of one build next to the difference between the builds. The same cloud run: 16, 18 and 19 pixels at frame 60, 56, 49 and 47 at frame 120.

About `rendering/particles/draw_living_only/min_amount`: on an RTX 5090 with 200 systems of 2,000 slots, all alive, the default of 4096 gave 0.51 to 0.66 ms per frame and 1024 gave 0.93 to 2.21 ms, so a lower value can cost more with many small systems whose particles are all alive. The default stays at 4096.

## What is not done

- No compaction for the view-depth and lifetime orders, billboard alignments and trails: they need other index arrangements.
- The simulation still visits every slot. A dead slot now costs one read of its dense flags word (4 bytes) and the restart arithmetic. Dispatching only the living range is not possible in general: which slots live depends on the phase and the randomness.
- Small systems and systems with motion vectors still write a degenerate instance record for every dead slot in the copy pass.
