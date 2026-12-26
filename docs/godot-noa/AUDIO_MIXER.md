# Audio mixer: snapshots and named parameters

Godot has audio buses (the "Audio" panel, `AudioServer`). Godot-Noa adds the parts of a mixer that
were missing: snapshots with smooth blending, and names for values so scripts need no bus numbers.
Module `audio_mixer`, left out of a game that never names `AudioMixer` or `AudioMixerSnapshot`
(slim export), or with `module_audio_mixer_enabled=no`. Existing projects sound the same: nothing
happens until a script calls it.

## Targets

A target is a text that points at one value:

| Target | Value |
| --- | --- |
| `Music/volume_db` | volume in dB (fades) |
| `Music/mute`, `Music/bypass` | true / false |
| `Music/effect/0/enabled` | effect 0 on or off |
| `Music/effect/0/cutoff_hz` | any number setting of effect 0 (fades) |

## Snapshots

```gdscript
var underwater := AudioMixerSnapshot.new()
underwater.set_value("Music/volume_db", -12.0)
underwater.set_value("Music/effect/0/cutoff_hz", 900.0)   # low-pass on the Music bus
AudioMixer.transition_to_snapshot(underwater, 1.5)
```

`AudioMixerSnapshot.capture_all()` stores what the buses are now, so a snapshot can be built by
setting up the Audio panel and saving the resource (`.tres`). `transition_to_snapshots(snapshots, weights, time)`
mixes several, e.g. 70 % "calm" and 30 % "combat". Numbers fade; on/off values switch when the
transition is halfway. Transitions use real time (not `Engine.time_scale`, not stopped by pause).

## Parameters

Project setting `audio/mixer/exposed_parameters` (name to target) or `AudioMixer.expose_parameter()`:

```gdscript
AudioMixer.set_parameter("MusicVolume", -6.0)
AudioMixer.tween_parameter("MusicVolume", -18.0, 0.5)
AudioMixer.clear_parameter("MusicVolume")  # snapshots may control it again
```

A value set through a parameter is not changed by snapshots until `clear_parameter`.

## Ducking

`AudioEffectDuck` makes a bus quieter while another bus is loud (music under speech). Add it to the
bus that should get quieter (Audio panel > Add Effect > `AudioEffectDuck`), set `sidechain` to the loud bus
(for example `Voice`) and choose `duck_db` (how much), `threshold_db`, `attack_ms`, `hold_ms`, `release_ms`.
Order in the bus list: the effect reads the side chain bus while the mixer works through the buses from the right
to the left. A side chain bus to the **right** of (after) the bus with the effect is already finished, so the effect
hears everything on it: its effects, its volume and the buses that send to it. A side chain bus to the **left** also
works for sounds that play directly on it, in the same block, but the effect then hears them before the side chain
bus's own effects and volume, and without buses that send to it (a small difference in level). Put the side chain
bus to the right of the ducked bus when it has effects or children. All settings can be faded by snapshots and parameters, e.g.
`AudioMixer.expose_parameter("DuckAmount", "Music/effect/0/duck_db")`.

## Tests


`bin/godot.linuxbsd.editor.x86_64 --headless --test --test-case="*AudioMixer*,*AudioEffectDuck*"`

The duck tests render samples (constant music, side chain on and off) and compare the gain in dB with the
expected curve (attack, hold, release, knee).
