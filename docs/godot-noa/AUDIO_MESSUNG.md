# Audio: measuring many sources

Setup: cloud container, 4 cores, build `target=editor optimize=speed`, `--headless --audio-driver Dummy`, `Engine.max_fps = 60`.
n players (`AudioStreamPlayer3D`, WAV mono 44.1 kHz, loop, default values) are started, 3 s pause, then 8 s of CPU time per thread from `/proc/self/task/*/stat`. Values are in percent of one core. Measuring script: `tools/godot-noa/audio_bench/`.

Baseline (before the optimisations):

| Sources | Case | Audio thread | Main thread | Sum |
|---|---|---|---|---|
| 0 | - | 0 | 0.6 | 0.6 |
| 100 | near | 6.9 | 1.5 | 8.4 |
| 100 | far (max_distance 100, sources 300 m away) | 2.6 | 1.1 | 3.7 |
| 100 | quiet (-80 dB) | 7.7 | 1.6 | 9.4 |
| 500 | near | 29.1 | 9.1 | 38.2 |
| 500 | far | 12.5 | 5.0 | 17.5 |
| 500 | quiet | 26.9 | 8.9 | 35.8 |
| 2000 | near | 61.7 | 75.0 | 136.7 |
| 2000 | far | 43.2 | 49.3 | 92.4 |
| 2000 | quiet | 58.4 | 76.7 | 135.1 |

Findings:

- A quiet source (-80 dB, zero volume on all channels) costs as much as a near one. The mixer decodes and mixes every running playback in every step, even at volume 0.
- A source beyond `max_distance` is still decoded; only the mixing part drops out (about 60 % of the cost remains).
- The main thread recomputes position, panning and area query for every source in every mix step (75 % of a core at 2000 sources).
- For every source and step the speaker matrix (`Spcap`) is rebuilt, with a memory allocation.

## After the changes

Same setup. Columns: audio thread / main thread, percent of one core.

| Sources | Case | before | after step 1 (always on) | with `audio/voices/virtual_loops` and `inaudible_threshold_db = -70` |
|---|---|---|---|---|
| 500 | near | 29.1 / 9.1 | 25.1 / 1.9 | 26.7 / 2.2 |
| 500 | far | 12.5 / 5.0 | 10.5 / 2.0 | 0 / 2.5 |
| 500 | quiet (-80 dB) | 26.9 / 8.9 | 27.1 / 2.1 | 1.3 / 3.0 |
| 2000 | near | 61.7 / 75.0 | 59.8 / 5.8 | 62.7 / 6.5 |
| 2000 | far | 43.2 / 49.3 | 39.5 / 6.0 | 1.0 / 7.6 |
| 2000 | quiet (-80 dB) | 58.4 / 76.7 | 59.5 / 5.1 | 3.6 / 7.0 |

What was done:

1. **Search in the playback list** (`AudioServer::_find_playback_list_node`) walked the whole list on every call. Now the playback remembers its entry. This made the main thread quadratically slow with many sources (2000 sources: 75 % down to 6 %). Same sound.
2. **Skip unchanged updates:** when the listener stands still, the player no longer sends anything to the audio server (every call allocates memory). Same sound.
3. **Skip silent levels** and mix constant levels without a ramp. Exactly the same sound (at level zero only the addition of zero is dropped; a NaN from the stream no longer poisons the bus).
4. **Speaker table (Spcap)** is built once instead of on every update.
5. **Virtual loops** (`audio/voices/virtual_loops`, default off): a loop at level zero is neither decoded nor mixed. When it comes back, it jumps to where it would be now (checked: the position after coming back equals that of a control source that was always audible). For WAV (PCM, forward), Ogg Vorbis and MP3. `audio/voices/inaudible_threshold_db` sets sources that are too quiet to exactly zero (default -120 dB, far below audible; around -70 dB large scenes save a lot).

What remains: many *near, audible* sources cost as before (decoding and mixing). For that there are priority and limits (maximum real voices, maximum voices per sound).

## Voice limit and priority

`audio/voices/max_real_voices` (all 2D/3D players) and `audio/voices/max_per_sound` (same stream, e.g. 8 identical footsteps), both default 0 = no limit. `AudioStreamPlayer2D/3D.priority` (0 = most important, default 128). Priority counts first, then loudness at the listener; a voice that is already real stays (bonus 1.4), so two equally loud voices do not swap every frame. Muted voices keep running quietly (loops are not even decoded with `virtual_loops`) and are back in time.

Test (cloud): 100 identical tones at 2 to 101 m distance, RMS of the recording: all 100 = 0.889; only the 8 nearest exist = 0.3661; all 100 with `max_per_sound=8` = 0.3661; the same, but the farthest source has priority 0 = 0.3249 (the farthest replaces the eighth).

## Headphone mode (`audio/general/3d_binaural_headphones`)

500 audible 3D sources, dummy driver: audio thread 26.4 % without, 37.8 % with headphone mode (one delay for both ears per voice and one low-pass each). Main thread unchanged (2.2 % / 2.3 %). With 2000 sources 55.9 % against 64.7 %.

## Silent sources and voice limit: defaults for new projects

Measurement on the author's PC (dummy driver, 2000 sources, main thread + audio thread in % of one core, before and after the change): audible 56.6 + 53.5 before, 3.1 + 53.4 after; out of range 44.7 + 33.4 before, 2.2 + 27.6 after; silent 52.1 + 54.0 before, 2.1 + 51.1 after. The main thread is solved; the audio thread is what remains because `audio/voices/virtual_loops` is off by default.

Cloud measurement with all settings (2000 sources, `bench.gd`), main thread + audio thread:

| Case | Settings | Result |
|---|---|---|
| silent (-80 dB) | default (off, -120 dB) | 6.4 + 59.2 |
| silent | `virtual_loops` on, threshold -120 | 6.1 + 60.2 (does not help: -80 dB is not zero) |
| silent | `virtual_loops` on, threshold -80 | 7.9 + 16.8 |
| silent | `virtual_loops` on, threshold -70 | 7.5 + 3.2 |
| out of range (100 m) | off / on with -70 | 6.1 + 38.7 / 6.5 + 1.0 |

So `virtual_loops` alone is not enough: sources that are only turned down (e.g. `volume_db = -80`) are not exactly zero and are skipped only with `inaudible_threshold_db` from -70. -70 dB is below the resolution of 16 bits and inaudible under any useful signal. For that reason **new projects** get both values from the project wizard (`audio/voices/virtual_loops = true`, `audio/voices/inaudible_threshold_db = -70`); existing projects keep their setting (off, -120); a template can override both.

Audible sources (2000 near sources, `virtual_loops` on, threshold -70), main thread + audio thread, by `audio/voices/max_real_voices`:

| Limit | Main thread | Audio thread |
|---|---|---|
| none | 5.5 % | 60.4 % |
| 256 | 8.7 % | 19.1 % |
| 128 | 11.2 % | 14.1 % |
| 64 | 10.7 % | 8.7 % |
| 32 | 10.9 % | 6.7 % |

The main thread rises somewhat with a limit (sorting the 2000 reports per frame). With 500 sources: 28.7 % without a limit, 4.4 % with 64.

**Recommendation:** desktop 128 (at 2000 sources 14 % of a core in the audio thread), phone 32 (7 % in the cloud; phone cores are slower, so 32 and check on the device). Plus `max_per_sound` 8 to 16 so that, for example, 50 identical footsteps do not occupy all voices. The limit stays off by default (0) because it is audible; the numbers are in the setting's description.
