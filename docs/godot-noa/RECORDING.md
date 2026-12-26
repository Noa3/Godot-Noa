# Recording images, GIFs and videos

Godot-Noa records from a running game like Unity's Recorder. The engine part is the `recorder` module plus changes to the Movie Maker (`servers/movie_writer`); the user part is the optional package `recorder_kit` (`misc/noa/packages/recorder_kit`, see its README for usage).

## What exists in Godot

- **Movie Maker** (`--write-movie <file>`, editor film reel): offline recording of the main window. `--fixed-fps` forces the frame time, audio comes from the dummy audio driver in sync. Writers by extension: `.png` (numbered PNG + WAV), `.avi` (MJPEG), `.ogv` (Theora + Vorbis, editor only). `MovieWriter` can be subclassed from GDExtension, but not from script with audio (the audio block is a raw pointer).
- Viewport screenshots (`Viewport.get_texture().get_image()`), `SubViewport` of any size, `EditorInterface.get_editor_viewport_3d/2d`.
- Not there: choosing the source or the size independent of the window, start and stop from the game, motion blur or settle frames, GIF, APNG, animated WebP, H.264/AV1/VP9 files.

## What this stage adds

`MovieWriter` (core, small): the first captured frame decides the movie size (the writer is opened lazily), any viewport can be the source, recording can be paused and resumed (the game keeps running at the same frame time and the audio is drained), disk space is checked every 30 frames and recording stops cleanly below `editor/movie_writer/min_free_space_mb` (512), and two things that make frames better:

- **Samples per frame** (`editor/movie_writer/samples_per_frame`, `shutter`): the main loop runs N times the movie rate and N pictures are averaged (premultiplied by alpha, 8 bit sums in 32 bit). That is real motion blur and antialiasing, because game time and physics advance between the samples. The audio parts of the samples add up to exactly one frame of audio (also when the sample rate is not divisible).
- **Settle frames** (`settle_frames`): after the game advanced, it stands still (time scale 0, audio not mixed) for K iterations and the picture is taken at the last one. Path tracing, TAA, SDFGI and SSR converge on a still scene, with no ghost from the previous output frame once K is larger than the history length (TAA about 8, path tracing as many frames as you want samples). Costs K+1 iterations per sample.

`MovieCapture` (module `recorder`, singleton): script access, see `modules/recorder/doc_classes/MovieCapture.xml`. The module is left out of slim export templates unless the game uses the class (`can_disable_if_unused`) and with `module_recorder_enabled=no`.

## Writers (module `recorder`, `modules/webp`)

By file extension of `--write-movie`; the last registered writer for an extension wins. `MovieWriter` now takes up to 16 writers.

| Extension | Writer | Notes |
| --- | --- | --- |
| `.jpg` | `MovieWriterJPGSequence` | numbered JPG + WAV, quality from `editor/movie_writer/video_quality` |
| `.apng` | `MovieWriterAPNG` | re-chunks the engine's PNG encoder output (IDAT to fdAT), loops from `editor/movie_writer/animation_loops` |
| `.gif` | `MovieWriterGIF` | median cut per frame, Floyd-Steinberg (`gif/dither`), frame differencing with a transparent index (`gif/change_threshold`), LZW, above 50 fps only every n-th frame is stored (viewers treat delays below 2 centiseconds as 10) |
| `.webp` | `MovieWriterWebP` (in `modules/webp`) | libwebp `WebPAnimEncoder`; `webp/lossless`, `webp/effort`, quality from `video_quality` |
| `.mp4 .mkv .webm .mov` | `MovieWriterFFmpeg` | only if an ffmpeg is found (`ffmpeg/path` or PATH); raw RGB over stdin, `-vf crop to even size, BT.709 limited range`, WAV joined at the end; `ffmpeg/codec`, `ffmpeg/ten_bit`, `ffmpeg/extra_arguments` (a list), `ffmpeg/audio` |

`FileAccessUnixPipe::store_buffer` now writes the whole buffer (it used to give up after a partial write on its non-blocking pipe, which made it unusable for large buffers such as video frames); it waits up to 30 seconds for the reader.

## Live mode (`LiveRecorder`)

Real-time recording while the game or the editor runs normally. After each drawn frame that the movie needs (`frame_post_draw`), the viewport picture is read back (the only cost on the main thread) and queued to a worker thread that calls the same `MovieWriter` classes. The timeline is constant-frame-rate from the wall clock: slower game = last picture repeated, slower encoder = pictures skipped (`get_stats()` counts both; queue limit 8). Audio: an `AudioEffectCapture` on the Master bus is resampled (linear) to the rate of the writer and cut into one block per movie frame; surplus above half a second is dropped, missing audio is silence (`audio_underruns`). Source is any viewport RID, so the editor 3D and 2D views can be recorded. Not allowed together with the Movie Maker. For the best quality use the offline Movie Maker.

## Recorder window (package `recorder_kit`, `RecorderDock`)

An editor dock (it can float) with source (game view, a camera, one node on a transparent background, editor 3D view, editor 2D view), size (presets up to 8K or free), frame rate, format, start and length, samples per frame, shutter, settle frames, output folder and file name pattern (`{project}`, `{date}`, `{time}`, `{n}`). Settings are kept per project (editor project metadata).

- **Record the game** starts a second process of the editor binary with `--write-movie` and the `--record-*` options of `RecorderCLI`, so every frame is perfect and the editor stays usable. The arguments are a list (`OS.create_process`), no shell.
- **Record the editor view** uses `LiveRecorder` on the viewport of the editor 3D or 2D view.
- **Take a picture** saves PNG from the editor views at the chosen size; for the game it records one offline frame (so settle frames and samples apply).
- The default format is OGV (Theora), which plays almost everywhere and needs nothing installed. Formats that need ffmpeg are greyed out when none is found, with one sentence on what installing it adds and a link; nothing is downloaded.
- The estimate shows the expected size and the free space. PNG/JPG/AVI/APNG recordings above 200 MB, anything above 5 GiB and anything above half of the free space ask first. The engine itself stops cleanly when the disk is nearly full (`min_free_space_mb`).

Not yet: EXR (HDR) pictures and sequences; they need a capture before tonemapping.

## Codec and patent check (2026-12-26, not legal advice)

| Format | Status | In Godot-Noa |
| --- | --- | --- |
| PNG, JPG, EXR sequences, WAV | free | built in |
| APNG, animated WebP (libwebp, BSD + patent grant), GIF (LZW patent expired 2004) | free | built in (next stage) |
| Theora video + Vorbis audio in Ogg | BSD, royalty-free (Xiph) | built in (editor) |
| VP9 (libvpx, BSD + Google patent grant), AV1 (libaom, SVT-AV1, rav1e: BSD + AOMedia royalty-free licence), Opus | free under their licences, but Sisvel runs pools that claim VP9 and AV1 (about EUR 0.11 to 0.32 per consumer device, no software exemption stated; AOMedia disputes it) | not in the editor; optional downloadable encoder later; meanwhile through the developer's own ffmpeg |
| H.264/AVC | Via LA pool, fees for distributors (in 2026 the streaming fee schedule was raised), x264 is GPL | never bundled; only through the developer's ffmpeg (software encoder or GPU encoder NVENC/AMF/QSV) |
| H.265/HEVC, AAC | several pools (Access Advance, Via LA, Velos), x265 is GPL | never bundled; only through the developer's ffmpeg |
| ffmpeg | LGPL or GPL depending on its build | never bundled, never linked; run as an external process through a pipe (arguments as a list, no shell), the path the developer chose or what is on `PATH`. The developer is responsible for the codec license of what they output. No automatic download. |

Sources: Via LA AVC streaming fee change (Tom's Hardware, 2026-04-03), Sisvel AV1 programme page, AOMedia `PATENTS` files of libaom and SVT-AV1.

Defaults for beginners: without ffmpeg a file that plays everywhere they need is Theora/OGV or animated WebP; if ffmpeg is missing the dialog says in one sentence what installing it adds (MP4/MKV/WebM, AV1, H.264) with a link. Nothing is downloaded.

## Plan

1. Stage 1 (done): offline video and PNG sequence, sources, size, samples, settle frames, start/stop, CLI.
2. Writers (done): GIF (palette, dithering), APNG, animated WebP, JPG sequence, ffmpeg pipe (mp4, mkv, webm, mov).
3. Live mode (done): `LiveRecorder`, thread-encoded, audio from the Master bus.
4. Editor window (done): source, size, frame rate, range, output folder and naming, size estimate, pictures. EXR is still open.
