# Audio-Messung

Linux, Engine-Binary `GODOT`:

```
$GODOT --headless --audio-driver Dummy --path tools/godot-noa/audio_bench -- n=500 mode=near
```

`mode`: `near`, `far` (mit `max=100`), `silent`. Gibt eine Zeile `RESULT ...` mit CPU-Prozent je Thread aus. Siehe `docs/godot-noa/AUDIO_MESSUNG.md`.
