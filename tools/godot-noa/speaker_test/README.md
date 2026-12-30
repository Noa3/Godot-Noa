# Speaker test

A small project for listening to the speakers of a setup (stereo, 3.1, 5.1, 7.1) and to headphone mode.

```
$GODOT --path tools/godot-noa/speaker_test
```

- "Each speaker in turn" plays every speaker of the chosen setup with its own number of beeps (front left 1, centre 2, front right 3, side right 4, rear right 5, rear left 6, side left 7) and writes the name on the screen.
- "The game mixes for" sets the speaker mode (`AudioServer.set_speaker_mode_override`). With stereo output, 5.1 lets you hear the downmix to two speakers; with 5.1 output and "Stereo", only the front speakers play.
- "Headphone mode" turns on the delay and attenuation differences between the ears (stereo only).
- The sounds come from 3D sources in the direction of the speaker; a little also comes from the neighbours (this is how spatialisation works), and the subwoofer receives every 3D sound in Godot.
