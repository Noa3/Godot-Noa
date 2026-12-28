# Streaming audio from disk

Long music, speech and ambience can be played straight from the file instead of
being kept decoded (or even compressed) in memory. This is an **option**: the import
setting defaults to *In Memory*, so existing projects behave exactly as before.

## Use

Select an `.mp3` or `.ogg` file, open the Import dock and set **Load Mode** to
**Streamed From Disk**, then **Reimport**. Nothing else changes in scenes or scripts:
`AudioStreamPlayer`, `AudioStreamPlayer2D/3D`, `seek()`, looping, loop offset and
several players on one stream all work as before.

Use it for tracks longer than a few seconds. Short effects should stay in memory
(they are played often and decode in a fraction of a millisecond).

| Setting | Default | Meaning |
|---|---|---|
| Import option `load_mode` | In Memory | `Streamed From Disk` keeps only a small table in the resource |
| `audio/streaming/buffer_ms` | 500 | Read-ahead per playing stream (50..5000 ms) |

`AudioServer.get_disk_stream_stats()` returns `streams`, `buffer_bytes`,
`blocks_decoded`, `underruns` and `threaded` for profiling.
`AudioStreamMP3.is_streamed()` / `AudioStreamOggVorbis.is_streamed()` tell whether a
stream uses the disk.

## How it works

* The importer copies the source file next to the imported resource
  (`.godot/imported/<name>.audiodata`) and stores a small `AudioStreamDiskFile`
  reference, so the file is a normal dependency of the resource.
  * MP3: a seek table (`stream_info`) is computed at import time, so seeking never scans the file.
  * Ogg: the byte range of every Ogg page is stored (`page_file_offsets`); the playback loads one page at a time.
* A playing stream is a thin consumer (`AudioStreamPlaybackDisk`). One high-priority
  worker thread owns the real decoder and fills a ring of 1024-frame PCM blocks ahead of
  the audio thread. The audio thread only copies finished blocks.
* Blocks end at loop boundaries and carry their position, so loops are gapless and
  `get_playback_position()` stays exact.
* `seek()` and `start()` on the main thread prime two blocks synchronously, so playback
  continues without a gap; from other threads they are asynchronous.
* **Underrun behaviour** (disk or CPU too slow): the audio thread plays silence and
  continues at the same position once data is ready; it is counted in `underruns`. It never waits.
* Threads that are not the mixer (main thread, waveform preview, movie writer,
  `AudioServer.mix_audio`-style calls) and builds without threads decode inline with
  the same decoder, so output is bit-identical to in-memory playback.
* Dropping a playback never waits; the worker frees its buffers and closes the file.

## Export

* `.audiodata` files are exported together with the resource (also in "all resources" mode).
* **Compress Files** excludes `*.audiodata` by default (already compressed audio gains
  nothing). If you remove the exclusion it still works: block mode keeps random access.
* Encrypted PCK: the encrypted file layer decrypts a whole file into memory for every open handle, so
  streaming would copy the track once per playing voice. A stream whose `.audiodata` is in an encrypted
  PCK therefore loads the file into memory once (shared by all voices) and plays from there, with one
  warning in the log. The sound is the same; there is just no memory saving. Measured: output identical
  to the streamed one, memory equal to the In Memory import.

## Measurements (cloud container, Linux, synthetic 20-minute tracks)

| | In memory | Streamed |
|---|---|---|
| MP3 resident size | 18,841 KiB | 335 KiB |
| Ogg resident size | 6,369 KiB | 223 KiB |
| MP3 load time | 37 ms | 1.0 ms |
| Ogg load time | 22.6 ms | 0.9 ms |

Plus about 176 KiB read-ahead per playing stream (500 ms). 12 simultaneous players
(several on one stream, repeated seeks), 6 s real time: 0 underruns. Output is
bit-identical to in-memory playback for the full 60 s test files, for seeks, start
offsets and loops, and also from an exported PCK (plain, and with Compress Files).
The synthetic tracks compress very small; real music saves more in the in-memory case.

## Limits

* Only MP3 and Ogg Vorbis. WAV is not streamed.
* A change of the `looping` flag takes effect after the already decoded blocks (about `buffer_ms`).
* With `audio/voices/virtual_loops`, a seek on a virtual voice that becomes audible causes a short silence while the buffer refills.
* Builds without threads (the Web export without threads): there is no worker, so the playback decodes
  inline from the file on the mixing thread, exactly like an In Memory MP3/Ogg decodes while it plays.
  Nothing falls silent: in a `threads=no` Linux editor the output is bit-identical to In Memory for the
  full 60 s test files (seeks, loops), the unit tests pass, and the memory numbers are the same as above.
  The file is read from the PCK, which on the Web already sits in memory, so no disk wait happens.
* Not tested: real audio hardware, slow HDD, Android, a real browser, Windows/macOS.

## Finding tracks that should be streamed

The Project Checker (`audio_long_in_memory`, info) lists MP3/Ogg files of about a minute or more that are
still imported In Memory. It changes nothing.

## Tests

```
scons ... tests=yes
bin/godot... --test --test-case="*AudioStreamDisk*"
python3 tools/godot-noa/tests/audio_streaming/run.py --editor <editor binary>
```

`run.py` needs `ffmpeg`; it builds a temporary project, imports in both modes and
compares output, seeks, loops, 12 live players and memory on 20-minute files.
