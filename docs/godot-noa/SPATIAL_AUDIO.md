# Sound in space: sources along a line or in a volume

Module `spatial_audio`, nodes `AudioShapePlayer3D` and `AudioShapePlayer2D`.

## What it is for

A stream, a street, a coastline, rain or a forest are not points. With `AudioStreamPlayer3D` you would have to place hundreds of sources. `AudioShapePlayer3D` is **one** source with **one** voice: it always plays from the point of its shape that is nearest to the player, and moves along.

## Usage

1. Add an `AudioShapePlayer3D` node, set `stream` (as with the normal player).
2. Choose `source_shape`:
   - `Path`: let `path_node` point to a `Path3D` (the stream). The curve and the path's transform count.
   - `Box`, `Sphere`, `Capsule`: the volume is in the node itself (`size`, `radius`, `height`), adjustable with handles in the editor.
   - `Area`: let `area_node` point to an `Area3D` whose shapes count (uses the physics server).
3. All other properties (attenuation, `unit_size`, `max_distance`, bus, polyphony) apply as with the normal player and refer to the distance to the nearest point.

In 2D the same with `AudioShapePlayer2D` (`Path2D`, `Rect`, `Circle`, `Capsule`).

## How it sounds

- **The nearest point follows smoothly.** Distance and direction are smoothed relative to the player (`follow_smoothing`, default 0.1 s). Walking along a stream, you hear no delay. If the nearest point jumps (a bend, two arms of a path), the sound swings in a short arc around the player, without clicks and without getting loud.
- **Width.** Inside the volume the sound comes from everywhere (no panning). Close to a wide source likewise; with growing distance it becomes directional again. How wide the source appears is controlled by `spread_radius` (0 = automatic: the narrowest part of the volume, for paths 2 m).
- There is no Doppler and no emission angle here (no single place or single direction).
- If the shape is unusable (no path set), the node behaves like a normal player at the node's position.

## Technical

`AudioStreamPlayer3D` and `AudioStreamPlayer2D` have a small hook (`_get_emitter_for_listener`) that may supply, per listener, a position, a width and an extra volume/filtering. Without a subclass nothing changes in the sound of existing projects. The module can be disabled; an exported game without these nodes does not contain it.

The same hook is used by occlusion through walls (extra attenuation per source).

## Measurements

See `docs/godot-noa/AUDIO_MESSUNG.md` (baseline with 100, 500 and 2000 sources).

## Occlusion through walls (AudioOcclusion3D / AudioOcclusion2D)

A child node of an `AudioStreamPlayer3D` (also `AudioShapePlayer3D`) or `AudioStreamPlayer2D`. Per listener, rays are cast from the listener to the source through the physics world and the walls crossed are counted (after each hit the ray continues behind the wall, at most `max_walls`). Each wall makes the sound `volume_per_wall_db` quieter (in 3D also duller, `filter_per_wall_db`, through the player's attenuation filter). With `ray_count` > 1 more rays go beside the source, and the result is the mean, so a sound half behind a corner is only half occluded. The value is smoothed through `smoothing` (default 0.15 s), so there is no clicking.

- Without the node nothing changes. `enabled = false` costs nothing.
- Sources beyond `max_distance` cast no rays.
- The surface the source sits on does not count (`source_clearance`).
- Budget: `audio/occlusion/max_queries_per_frame` (default 64) for all nodes together. New sources go first; refreshing known values may use at most half. With more nodes than the budget allows, refreshing happens less often. The value in between stays, smoothed.
- Your own nodes for other effects (for example rooms) can inherit from `AudioSourceModifier3D/2D`.

Measured (dummy driver, sine plus 6 kHz, wall between listener and source, wall removed at 2 s and reinserted at 4 s):

| | Level (RMS) | High-frequency part |
|---|---|---|
| without wall | 0.1036 | 0.0609 |
| with wall | 0.0379 (-8.7 dB) | 0.0073 (-18 dB) |

The transition takes about 0.5 s without a jump. 2D: -6 dB per wall, equally smooth. 400 occluded sources: physics step 1.1 ms on average with budget 64, all values known after about 5 s.

## Speaker mode and headphones

**Selectable mode.** `audio/driver/speaker_mode` (default "Automatic") or at run time `AudioServer.set_speaker_mode_override(mode)`. The game then mixes for stereo, 3.1, 5.1 or 7.1 and converts the result to the device's channels (`servers/audio/audio_speaker_convert.*`): more channels than the device are mixed down (centre and rear channels with 0.707 to left and right; the subwoofer channel is dropped, because Godot's LFE gets every 3D sound in full), fewer channels play only through the front speakers. So a game can offer a speaker choice, and a developer without a 5.1 system hears how the mix sounds on two speakers. Without the setting nothing changes.

Measured (dummy driver, source rear left, RMS per output channel):

| Case | L | R | C | LFE | RL | RR |
|---|---|---|---|---|---|---|
| Device 5.1, automatic | 0.082 | 0.000 | 0.023 | 0.259 | 0.219 | 0.109 |
| Device stereo, game 5.1 | 0.253 | 0.094 | | | | |
| Device 5.1, game stereo | 0.219 | 0.139 | 0 | 0 | 0 | 0 |

(0.253 = 0.082 + 0.707 · 0.023 + 0.707 · 0.219, so the downmix is right.)

**Centre and LFE per source.** `AudioStreamPlayer3D.surround_center_level` and `surround_lfe_level` (0 to 1, default 1). Centre 0.5 halves the centre channel (0.158 to 0.079), LFE 0 turns the subwoofer off for this sound. For buses this comes with the mixer.

**Headphone mode.** `audio/general/3d_binaural_headphones` (off) or `AudioServer.set_binaural_headphones(true)`. With stereo output each 3D source gets time delay and attenuation between the ears: the far ear hears later (up to about 0.66 ms, Woodworth formula) and duller (low-pass down to about 1.8 kHz for sources at the side); sources from behind are slightly duller on both ears. Wide sources (`spread`) get less of it. Music, surface sounds, 2D sounds and buses stay untouched. This is the light variant without stored head models (no licence question); Steam Audio (HRTF) would be the more exact one behind the same setting.

Measured (sine 440 Hz + 6 kHz, source 3 m to the right): the left ear 30 samples (0.68 ms) later and the 6 kHz part -11 dB compared with the right. When a source circles the listener (2 m, 3 s per lap) the level curve is not rougher than without the mode (second difference 502 against 500, left). Cost: 500 simultaneously audible 3D voices 26.4 % → 37.8 % of one core in the audio thread (about +0.02 % per voice).

**Not done.** A widening for two speakers (crosstalk cancellation) is not included: it sounds good only on the centre axis, and a mid/side effect for buses already exists (`AudioEffectStereoEnhance`).

**Test.** `tools/godot-noa/speaker_test` (see the README there): plays each speaker with its own number of beeps and writes the name on screen, with a choice of mode and headphone mode.
