# Measuring texture reload speed

Shows where the texture streaming reload thread spends its time: reading the file, copying into an `Image`, handing
the image to the RenderingServer. Needs a build with the `texture_streaming` module (Forward+ or Mobile, Vulkan).

```
python3 make_project.py /tmp/tsb
godot --headless --path /tmp/tsb --import
godot --path /tmp/tsb --rendering-driver vulkan -s bench.gd
```

Output: `stats: { reloads, bytes_read, read_usec, image_usec, submit_usec, throttle_usec }` (see
`TextureStreaming.get_load_stats()`). Run it three times; the first run reads a cold disk cache.
`sync; echo 3 > /proc/sys/vm/drop_caches` (root) gives a cold run on demand.

`submit_usec` is the time the reload thread spends in `texture_2d_create` and `texture_replace_compatible`. With
threaded rendering the upload itself runs on the render thread, so on a real GPU also watch the frame times.

## Start small: time to first frame and time until sharp

```
python3 make_project.py /tmp/tsb          # 24 textures of 2048x2048
godot --headless --path /tmp/tsb --import
cd /tmp/tsb && ./run_start.sh <godot> --rendering-driver vulkan
```

`run_start.sh` runs `bench_start.gd` three times each with streaming off, streaming on and start small, and prints
`START mode=... load_ms first_frame_ms sharp_ms streamed_mb stats`. `sharp_ms` is the time from the end of loading until
`TextureStreaming.visible_sharp`. The first run of each mode reads a cold disk cache; take the best of the others.
