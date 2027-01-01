# Foto-Raum: one scene, three runs, one reference

A small comparison that shows whether the photo look ([PHOTO_LOOK.md](../../../docs/godot-noa/PHOTO_LOOK.md)) brings a new project closer to a path-traced reference, and what it costs.

The scene is described once in `scene.json` (meters, Godot axes). `blender_reference.py` builds it in Blender Cycles, `project/main.gd` builds it in GodotN. Both use the same camera, sun, sky colour, materials and textures. The Godot projects are written by `make_project.py`, which reads the new-project settings and the photo look environment **from the engine source**, so the comparison always tests what a new project really gets.

| Run | What it is |
|---|---|
| `default` | New-project settings as they were before the photo look (nothing of far shadows, BBLight, GTAO, SDFGI). |
| `preset` | All new-project settings, the photo look settings and its environment (SDFGI, GTAO, SSIL, SSR). The automatic level is on, so a weak GPU is given a lower level. |
| `pt` | The same, with the path tracer (needs a ray tracing GPU, Vulkan). |

Output: `report/report.md` (seven regions in stops against Cycles, whole-picture error, frame times) and `report/sheet.png` (reference, runs and difference pictures).

## Content and licenses

Only CC0 content: three Poly Haven textures (ash veneer, beige wall, cotton jersey), downloaded by `fetch_assets.py` into `<work folder>/assets` together with a `LICENSES.md` (author and source of each). The checksums the API reports are verified. Nothing is stored in the repository. All other objects are boxes and a sphere with flat colors. Normal maps are left out on purpose: Cycles has no triplanar tangent space, so both sides use albedo and roughness only.

Extra project settings for every run (to compare, for instance, 4 and 7 diffuse bounces in the `pt` run): `SETTINGS="rendering/pathtracing/max_diffuse_bounces=7" ./run_photo_room.sh ...`. The `pt` run takes samples and bounces from the photo look environment, like a new project; `--pt-samples=<n>` in `main.gd` overrides the samples.

## What the regions ask

| Region | Question |
|---|---|
| `sun_patch` | Do direct sun and its shadow have the same light units in both? (A failing value here means the units are wrong, not the features.) |
| `floor_shade` | Indirect light on the floor away from the sun: global illumination. |
| `wall_bounce` | Light and colour bounced onto the warm left wall. |
| `ceiling_bounce` | Light bounced from the sunlit floor onto the ceiling. |
| `cushion_contact` | Ambient occlusion and contact shadow beside the cushion. |
| `ball_reflection` | The ball reflects the green panel behind the camera, outside the picture: screen-space reflections cannot show it. |
| `far_shadow` | Tower shadows on the ground through the window, beyond the 40 m sun shadow distance. |

Not covered by a still picture: a moving object that casts shadow and bounces light, and flicker between frames. Both need a second test.

## Running it

On the PC (RTX 5090 and the AMD iGPU only; the RTX 3080 is excluded):

```
cd <repo>/tools/godot-noa/photo_room
# once: a Python with Blender's module for the Cycles reference
python3 -m venv ~/photo_room_venv && ~/photo_room_venv/bin/pip install bpy numpy pillow

# RTX 5090: the three runs (list the GPU numbers with: godot --verbose, look for "Vulkan" device lines)
GPU_INDEX=<index of the 5090> MODES="default preset pt" PYTHON_BPY=~/photo_room_venv/bin/python \
  ./run_photo_room.sh <path to the GodotN editor> ~/photo_room_5090

# AMD iGPU: what a weak device gets (automatic level = Low) and, forced, what the photo look costs there
GPU_INDEX=<index of the iGPU> MODES="default preset" REFERENCE=~/photo_room_5090/reference.png \
  ./run_photo_room.sh <path to the GodotN editor> ~/photo_room_igpu
GPU_INDEX=<index of the iGPU> MODES="default preset" FORCE_LEVEL=3 REFERENCE=~/photo_room_5090/reference.png \
  ./run_photo_room.sh <path to the GodotN editor> ~/photo_room_igpu_high
```

The runs need a window (on a box without a display use `xvfb-run -s "-screen 0 1280x720x24"`, with Mesa's software Vulkan only for a function check: its times and pictures are not comparable to a real GPU).

The Cycles reference needs about 2 minutes on 4 CPU cores with 256 samples (measured: 1 min 44 s). `REFERENCE=<png>` reuses one.

### Without Blender and without a download

A finished 256-sample reference and the textures (with their licenses) are kept outside the repository, in `/mnt/project-files/photo-room/` (`reference.png`, `assets/`). It is valid for the `scene.json` and `SUN_UNITS` of the same commit; render a new one after changing either. With these, only Python with numpy and Pillow is needed:

```
W=<work folder>; mkdir -p $W && cp -r /mnt/project-files/photo-room/assets $W/assets
REFERENCE=/mnt/project-files/photo-room/reference.png MODES="default preset pt" GPU_INDEX=<n> \
  ./run_photo_room.sh <path to the GodotN editor> $W
```

## Reading the result

`ok` is within half a stop of Cycles, `near` within one stop. A run is only better than another where both its regions and the picture show it. The numbers are for the linear tonemapper; a picture with AgX and glow for the eye comes from `LOOK=1 ./run_photo_room.sh ...` (reference and runs get the suffix `_look`).

## Colors

`scene.json` holds linear colors. Blender uses them as they are; Godot reads a `Color` property as sRGB and converts it to linear itself (sky, albedo, light color), so `main.gd` converts them the other way first. Textures are sRGB in both engines. Without this the Godot sky and every flat color came out darker than in Cycles (a first version had this error: its indirect light was 1.3 stops low in every run).

## Light units

Blender's sun strength is an irradiance: a white plane facing a sun of strength 1 gives 1/pi (measured with `blender_reference.py --calibrate`). Godot's light energy 1 gives 0.9645 (`main.gd --calibrate` saves that white plane as a picture; its center pixel, converted from sRGB to linear, is the value); the factor between them is `SUN_UNITS` in `blender_reference.py`. The calibration is repeated whenever the lighting model changes.
