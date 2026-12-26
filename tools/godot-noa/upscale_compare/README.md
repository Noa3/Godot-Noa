# Upscale comparison: plain filters against neural models

Question: does a neural model beat cheap filters when a texture is shipped at half size and upscaled 2x in the game?
This is a test tool, not part of the engine. Nothing in it is installed system-wide: everything goes into `./.upscale-test/`
(a Python venv with numpy and Pillow, the downloaded textures, the model runner and the results).

## Run (from the repository root, Linux)

```
python3 -m venv .upscale-test/venv
.upscale-test/venv/bin/pip install numpy pillow
.upscale-test/venv/bin/python tools/godot-noa/upscale_compare/compare.py fetch
# the model runner prints the Vulkan devices when it starts; --gpu is the index of the one to use
.upscale-test/venv/bin/python tools/godot-noa/upscale_compare/compare.py run --gpu 0   # e.g. RTX 5090
.upscale-test/venv/bin/python tools/godot-noa/upscale_compare/compare.py run --gpu 1   # e.g. RTX 3080
```

`run --no-models` runs only the plain filters. `run --local DIR` uses your own images instead of the download list.
To see the GPU indices: `.upscale-test/runner/realesrgan-ncnn-vulkan -i nothing.png -o x.png` lists them before it fails.

## What it does

For each texture: take the 1K colour map as the truth, shrink it to 512 (Lanczos), upscale back to 1024 with
bicubic, Lanczos, Lanczos + sharpen, Lanczos + sharpen + grain, and two Real-ESRGAN models (x4plus, 33 MB;
animevideov3-x2, 1.2 MB). The input is wrap-padded by 16 px first, so tiling textures stay seamless. It writes
`.upscale-test/results/results.md` (means), `results.json` (per texture), and one `<texture>.png` per texture
(zoomed crop with the most detail, all methods side by side). Time per method is wall time; for the models it
includes starting the runner and loading the model (the faster of two runs).

PSNR and SSIM reward blur, so look at the pictures too. "grain" is the fine detail of the result divided by that of
the truth (1.0 is right, lower is smoother).

## Textures (all CC0, colour maps only, 1K)

Poly Haven: brick_wall_001, bark_brown_02, beam_wall_01, aerial_rocks_02, coast_sand_05, denim_fabric, brown_leather.
ambientCG: Metal064, Concrete049. Page links are in `textures.json`; `fetch` also writes `SOURCES.md`.
Poly Haven files are checked against the md5 and size its API lists; the ambientCG zips against the size on their page.
Download size is about 25 MB. The Poly Haven API call and the ambientCG download have not been run by the author
(the build container blocks those hosts); the runner download and everything after it were tested with local images.

## The model runner and its licence

Real-ESRGAN-ncnn-vulkan v0.2.5.0 (Linux zip from the Real-ESRGAN releases, pinned by SHA-256 in `compare.py`).
Code: MIT (runner), BSD-3 (Real-ESRGAN, ncnn). The model weights come with no licence line of their own, only the
repository's BSD-3 licence, and they were trained on datasets with their own terms. So this is for measuring only:
the weights must not be shipped in a game until the licence question is settled.
