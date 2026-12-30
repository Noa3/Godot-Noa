# Recorder Kit

Record images, image sequences and videos from a running game, like Unity's Recorder. Part of the optional packages of Godot-Noa. Design, formats and the codec licence check: `docs/godot-noa/RECORDING.md`.

**Offline recording.** Every frame is rendered completely, however long it takes, and the game advances by exactly one frame time between frames, so the result is perfect even for scenes the computer cannot run in real time. Audio is recorded in sync. It uses the Movie Maker of the engine (the `recorder` module and `MovieCapture`).

**Recorder window.** Enable the plugin and open the **Recorder** dock: pick the source (game, camera, one node on a transparent background, editor 3D or 2D view), size up to 8K, frame rate, format and length, and press **Record the game** (offline, every frame perfect), **Record the editor view** (live) or **Take a picture**. The default format is OGV, which plays almost everywhere. Formats that need ffmpeg are greyed out until it is installed (https://ffmpeg.org/download.html); nothing is downloaded for you. Large recordings show an estimate and ask first.

## Quick start

Turn on Movie Maker mode in the editor (the film reel in the top right), set **Project Settings > Editor > Movie Writer > Movie File** (for example `res://recording/shot.png`) and run the game. The file extension chooses the writer:

| Extension | Result |
| --- | --- |
| `.png` | numbered PNG files and a WAV file next to them, lossless (turn it into a video with any encoder) |
| `.jpg` | numbered JPG files and a WAV file, small previews |
| `.avi` | MJPEG video with audio |
| `.ogv` | Theora video and Vorbis audio, plays in Godot and most players (the one-click video without ffmpeg) |
| `.gif` | animated GIF: own palette for every frame, dithering, only changed areas stored, at most 50 frames per second, no audio |
| `.apng` | animated PNG: lossless, with alpha, plays in browsers, no audio |
| `.webp` | animated WebP: small, with alpha, lossy or lossless, plays in browsers, no audio |
| `.mp4` `.mkv` `.webm` `.mov` | video with audio through the ffmpeg you installed (see below) |

**ffmpeg.** Godot-Noa never ships or downloads ffmpeg. If an `ffmpeg` is on your `PATH` (or set in Project Settings > Editor > Movie Writer > Ffmpeg > Path) the four video extensions work: `.webm` uses VP9, `.mkv` AV1 (VP9 if there is no AV1 encoder), `.mp4` and `.mov` H.264, all with Opus or AAC audio; the codec setting overrides that (AV1, VP9, H.264, H.265, ProRes), hardware encoders (NVENC, AMF, QSV, VideoToolbox) are used when the software encoder is missing. H.264, H.265 and AAC are covered by patent pools, so the licence for those outputs is yours; the open choices are VP9 and AV1. Installing ffmpeg adds MP4/MKV/WebM files with audio and the modern codecs: https://ffmpeg.org/download.html. It is started as a separate program with its arguments as a list (no shell). Frames go to it as raw video, the sound is joined at the end; both temporary files are removed.

The recording starts with the first frame. To change what is recorded, enable the plugin (it adds the autoload `RecorderCLI`) and pass arguments after `--`, or use an `OfflineRecorder` node:

```gdscript
var rec := OfflineRecorder.new()
rec.settings = RecorderSettings.new()
rec.settings.source = RecorderSettings.Source.CAMERA
rec.settings.camera_path = ^"Player/Camera3D"
rec.settings.size = Vector2i(3840, 2160)   # any size, independent of the window
rec.settings.start_time = 2.0
rec.settings.duration = 15.0
rec.settings.samples_per_frame = 8         # motion blur and antialiasing
rec.settings.shutter = 0.5                 # 180 degree shutter
rec.settings.settle_frames = 16            # path tracing and TAA converge before each picture
add_child(rec)
```

## Command line

```
godot --path <project> --write-movie out/shot.png --fixed-fps 60 -- \
    --record-source=camera:Player/Camera3D --record-size=3840x2160 \
    --record-start=2 --record-duration=15 --record-samples=8 --record-shutter=0.5 --record-settle=16 --record-quit
```

| Argument | Meaning |
| --- | --- |
| `--record-source=game` / `camera:<path>` / `node:<path>` | the game view, a chosen camera, or one node on a transparent background (everything else hidden, the lights and shadows stay) |
| `--record-size=WxH` | movie size; any size up to what the graphics card supports (8K works), independent of the window |
| `--record-start=S`, `--record-start-animation=<AnimationPlayer>` | start at game time S, or when the animation starts |
| `--record-duration=S`, `--record-stop-animation` | stop after S seconds, or when the animation player finishes |
| `--record-samples=N`, `--record-shutter=F` | N pictures per frame are averaged; F is the open part of the frame time |
| `--record-settle=K` | the game stands still for K frames before each picture is taken (path tracing, TAA, GI converge) |
| `--record-msaa=0..3` | antialiasing of the capture viewport |
| `--record-quit` | quit when done |

`--fixed-fps` is the frame rate of the movie. The project settings under **Editor > Movie Writer** also work without this package: `output_width`, `output_height`, `samples_per_frame`, `shutter`, `settle_frames`, `start_paused`, `min_free_space_mb`.

## Notes

- With `samples_per_frame` N the game runs N times the movie rate, so `--quit-after` counts those steps.
- Settle frames stop game time (time scale 0) and the audio for those frames, so nothing moves between the converging frames.
- The `game` source with a size uses a window of that size when the system allows it (UI scales with it); `camera` and `node` render the 3D and 2D world, not UI in CanvasLayers.
- Recording stops cleanly when the disk has less than `min_free_space_mb` (512 by default) left; the file written so far stays complete.
- Needs a graphics card or driver (Vulkan, D3D12, Metal, OpenGL). `--headless` renders nothing.
