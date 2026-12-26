# Unity audio mixer import

A Unity `.mixer` file is imported as an `AudioBusLayout` (the `Unity Audio Mixer` importer, module `unity_import`).

| Unity | Godot |
| --- | --- |
| Group | Bus. A child group sends to its parent (the Master group becomes `Master`). |
| Group volume, mute, solo, bypass | The same switches of the bus. The values of the snapshot Unity starts with are used. |
| Lowpass / Highpass (Simple) | `AudioEffectLowPassFilter` / `AudioEffectHighPassFilter`, cutoff kept. |
| Compressor | `AudioEffectCompressor` (threshold, attack, release, make-up gain). |
| Pitch Shifter, Distortion | `AudioEffectPitchShift`, `AudioEffectDistortion`. |
| Echo, SFX Reverb | `AudioEffectDelay`, `AudioEffectReverb` with approximate settings (reported as a warning). |
| Duck Volume + the Send that feeds it | `AudioEffectDuck` (module `audio_mixer`) on the ducked bus with `sidechain` set to the bus of the Send. Approximate, reported as a warning. |
| Snapshots | One `AudioMixerSnapshot` file per snapshot next to the mixer (`Name_Snapshot.tres`), when the `audio_mixer` module is in the build. |
| Exposed parameters | Kept in the layout's meta `exposed_parameters` (name to mixer target). Copy them into project setting `audio/mixer/exposed_parameters`. A value that changes its unit (a duck ratio) is not exposed. |
| AudioSource output group | The `bus` of the imported player. |

Not converted, and listed in the import warnings: Send/Receive routing beyond the parent group, ParamEQ, Chorus,
Flange, Normalize and effects from other packages. Group pitch is not part of Godot's buses.

The reader follows the public layout of Unity's text serialization; the test mixer is written by hand. Check a real
mixer of your project after the first import (warnings appear in the output).
