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
