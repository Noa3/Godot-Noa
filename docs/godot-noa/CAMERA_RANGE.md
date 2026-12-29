# Camera range: near, far and depth precision

Short answer: `Camera3D.far` is a culling distance. It does not make the picture sharper or blurrier, and it costs nothing when
nothing lies beyond it. What decides how well far surfaces are separated (no flicker, "Z-fighting") is the **depth buffer** and,
on some renderers, `near`.

Measured in the cloud with `tests/camera_far` and `tools/godot-noa/camera_far_bench.sh` (release template, software Vulkan and GL,
64x64 viewport). Run them yourself with `camera_far_bench.sh <binary> zfight|cost|scene|farlayer|farshift`.

## What `far` really does

| Renderer | Depth buffer | Does precision depend on `near`/`far`? |
|---|---|---|
| Forward+ | 32 bit float, reversed Z | No. Same result for near 0.05 to 5 and far 200 m to 100 km. |
| Mobile | 24 bit integer | Yes, mostly on `near` (precision grows with `near`); `far` hardly matters. |
| Compatibility | 24 bit integer | Same as Mobile (noisier on some drivers). |

`far` only decides which objects are culled before drawing (and the default end of the fog and shadow range when those are left on
automatic). Objects beyond `far` are never sent to the GPU, so a *short* `far` saves time **only if the scene has content beyond it**.

20 000 boxes spread over +-10 km, near 0.1 (objects drawn / frame time Forward+ / Mobile / Compatibility, CPU-bound test):

| far | objects drawn | Forward+ | Mobile | Compatibility |
|---|---|---|---|---|
| 200 m | 3 | 1.3 ms | 1.2 ms | 1.0 ms |
| 4 km | 562 | 2.4 ms | 9.4 ms | 3.3 ms |
| 20 km | 3851 | 11.3 ms | 32.6 ms | 17.6 ms |
| 100 km | 3851 | 10.5 ms | 32.4 ms | 16.0 ms |

2000 boxes within +-100 m, far 200 m / 4 km / 100 km: identical (400 drawn), frame times within noise.

So deriving `far` automatically from the scene bounds would change **nothing** for a small level (there is nothing beyond the
bounds to cull) and does not improve depth precision. We did not build it. For a big world a hand-set `far` plus visibility ranges
or LOD is the right tool; the table shows what it saves.

## What `near` does

Smallest gap in metres between two surfaces that is still drawn in the right order (smaller is better):

| Distance | Renderer | near 0.05 | near 0.1 | near 0.2 | near 0.5 | near 1 | near 5 |
|---|---|---|---|---|---|---|---|
| 200 m | Forward+ | 0.0002 | 0.0002 | 0.0002 | 0.0002 | 0.0002 | 0.0002 |
| 200 m | Mobile | 0.020 | 0.005 | 0.002 | 0.002 | 0.001 | 0.0002 |
| 2 km | Mobile | 2.0 | 1.0 | 0.5 | 0.2 | 0.1 | 0.02 |
| 10 km | Mobile | none | none | none | 5 | 2 | 0.2 |

(Forward+ resolves 0.2 mm or better at 20 m to 10 km in every row; Compatibility behaves like Mobile.)

Advice:

- **Forward+:** leave `near`/`far` alone.
- **Mobile and Compatibility:** use `near` 0.1 to 0.2 instead of 0.05 (4 to 10 times finer at distance). Go higher only if nothing
  needs to be that close.
- A larger `near` clips things that are closer than `near`: first person hands, weapons held up to a wall, a camera pressed against
  a face. Check those before raising it. Fix: draw the hands with their own camera (a `SubViewport` with `near` 0.01 on a separate
  visibility layer), or keep `near` at 0.05 and live with the distance flicker, or use the float depth buffer below.
- Existing projects keep their values. The `Camera3D` default stays 0.05, because defaults are not saved in scenes and changing it
  would change every old project. New value only where we ship it: the `3d_light` template (Mobile) now sets `near = 0.1`.

## Float depth buffer for Mobile (optional, off by default)

Project setting `rendering/forward_mobile/float_depth_buffer` (restart needed) makes the Mobile renderer use the same 32 bit float
depth buffer as Forward+. Smallest resolvable gap with it on (Mobile, any near from 0.05 to 5, far 4 km and 100 km):
**0 to 0.2 mm at 20 m, 200 m, 2 km and 10 km**, against 20 mm / 2 m / unresolved without it (near 0.05). Pictures with sun shadows, sky,
fog, glow, a transparent object and MSAA 0/2x/4x are pixel-identical on and off.
Not measured: cost on a real phone GPU (more depth bandwidth). Compatibility cannot do this (OpenGL ES 3 has no reversed Z).

## Views beyond 4 km

- **One camera, far 20 to 100 km, with `FloatingOrigin`:** works. Boxes at 3, 10, 30 and 60 km, `FloatingOrigin` shifted by one cell
  between two frames: 0 pixels differ in Forward+, Mobile and Compatibility. On Forward+ the depth gap at 5 to 50 km is 1 to 5 mm.
  On Mobile and Compatibility one camera over a huge range breaks down: gap 5 m at 5 km, 20 m at 10 km, unresolved beyond (near 0.1).
- **Fix for Mobile/Compatibility:** split the range. The main camera draws the near part (near 0.1, far 4 km); a
  `WorldSpaceLayer3D` draws the far part with its own camera (`near_distance` 3500, `far_distance` 100 000). Same test: gap 1 mm at
  5 to 10 km, 5 mm at 20 km, 20 mm at 50 km on Mobile and Compatibility (Forward+: 1 to 5 mm). Near objects always cover the layer;
  the far part is image only (no physics, no shared fog/light with the near view). See `LARGE_WORLDS.md`.
- **What is missing for huge open worlds** (not built, needs a decision): a cheap far layer, that is terrain or settlement
  *impostors* instead of full geometry beyond 4 km (the far layer would show them), plus a `far` that follows the player's actual
  view (for example the hilltop case). `WorldSpaceLayer3D` already gives the second depth range; the impostors are the
  BBMesh/terrain side.

## Not built

- Automatic `far` from scene bounds: no gain (see above).
- Automatic `near` from the nearest visible object (fast attack, slow release): would help Mobile and Compatibility only,
  protects first person hands, but needs the last frame's cull results inside `RendererSceneCull`; invasive. Worth building only if
  Mobile/Compatibility Z-fighting shows up in a real game after trying `near` 0.1 and the float depth buffer.
