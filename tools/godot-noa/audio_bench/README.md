# Audio measurement

Linux, engine binary `GODOT`:

```
$GODOT --headless --audio-driver Dummy --path tools/godot-noa/audio_bench -- n=500 mode=near
```

`mode`: `near`, `far` (with `max=100`), `silent`. Prints one `RESULT ...` line with the CPU percentage per thread. See `docs/godot-noa/AUDIO_MESSUNG.md`.
