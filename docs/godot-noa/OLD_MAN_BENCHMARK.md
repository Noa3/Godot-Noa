# Old-man benchmark

One invented old man, built only from CC0 data and our own scripts, used as the shared benchmark for the engine
techniques of the fork (skin subsurface scattering, eyes, hair, area lights, path tracing, denoising, exposure, upscaling).
Everything that is generated lives outside the repo; the repo has the scripts, the Godot project and this page.

## Asset licences (every source)

| Part | Source | Licence | Used how |
|---|---|---|---|
| Base mesh `hm08`, morph targets (macro "old male", face parts, 34 expression units), vertex lists | MakeHuman community, repository `makehumancommunity/mpfb2`, folder `src/mpfb/data` | CC0 1.0 (`LICENSE.ASSETS.md` in that repo; the base mesh was explicitly released as CC0 in September 2020) | Data only, read by `mh_data.py` (our own 60-line loader for the plain-text files) |
| MPFB2 and MakeHuman program code | same repositories | GPLv3 / AGPL | Not used, not copied |
| Blender 5.3 (`bpy` wheel from PyPI) | Blender Foundation | GPL tool | Used as a tool only (subdivision, glTF export, Cycles reference renders). Its output is ours. |
| Skin textures, wrinkles, pores, eye textures, teeth, tongue, hair ribbons, animation | written for this benchmark | same licence as the repo | `texgen.py`, `eyetex.py`, `hair.py`, `build_character.py`, `project/` |
| Optional HDRIs | Poly Haven | CC0 | Not required (the three lightings use area lights). If added, note name and hash here. |

Not used: scans, photographs, MetaHuman, Daz, Texturing.xyz, anything CC-BY or GPL, any real person. The man is invented: the
morph target weights in `face_recipe.py` were chosen by hand to make an aged, asymmetric face; no photo was a reference.

The MakeHuman data was read at the commit that was current on 2026-12-26 (`git -C mpfb2 rev-parse HEAD` is printed by `build_all.sh`).

## Pipeline

```
build_head_base.py   CC0 targets -> head + neck, UV repack            -> head_base.npz
build_character.py   Blender: subdivide (level 2), 34 shape keys, eyes, teeth, tongue, mouth, hair ribbons, glTF -> old_man.glb
eyetex.py            iris with arcus senilis, sclera                  -> tex/eye_*.png
texgen.py            wrinkles, colour, roughness, AO, pore tile       -> tex/skin_*.png
project/             Godot project: materials, three lightings, face rig, 15 s sequence
```

`tools/godot-noa/old_man/build_all.sh <mpfb2 checkout> <out dir> [size]` runs all four. The skin maps are built at real scale
(`texgen.py` measures millimetres per texel and prints it): wrinkles as heights in millimetres turned into a tangent normal
map using the texel size, pores and micro relief as a separate tileable normal map (8 mm per tile, 1024 px), regional
strength by a mask (nose and cheeks most, lips and scalp least).

## Running

```
godot --path tools/godot-noa/old_man/project --rendering-method forward_plus -- \
    --assets=<out dir> --light=studio|window|lamp|portrait --mode=raster|pt --view=front|three|eyes|macro|portrait \
    --t=<seconds in the sequence> --out=still.png --size=1920x1080 [--settle=N --exposure=F --spp=N --bounces=N]
```

`--out` renders `--settle` frames, saves the viewport, prints `OLDMAN FRAMETIME gpu_ms=... cpu_ms=...` and quits.
Materials default to `StandardMaterial3D` everywhere (`--skin=noa --eye=noa` use the fork's SkinMaterial and EyeMaterial).

Video (offline, needs the recorder package, PR 481): copy `addons/recorder_kit` into the project, enable the plugin and run

```
godot --path <project> --write-movie out/old_man.png --fixed-fps 60 -- --assets=<out dir> --light=studio --mode=pt \
    --record-source=camera:MainCamera --record-size=1920x1080 --record-duration=15 --record-samples=4 \
    --record-shutter=0.5 --record-settle=16 --record-quit
```

## Sequence (15 s)

0 to 3 s he listens with a slightly furrowed brow and his eyes to the left of the camera; 3 to 4.6 s he hears something
(inner brows up, lips part, a breath); 4.6 s his gaze snaps to the camera as he recognises someone (brows up, eyes
widen, small head recoil); 6 to 9 s the smile grows, left side a little earlier than right (corner puller, cheek raise,
Duchenne squint); then a hold with small variations and a warm closed-mouth smile at the end. Blinks follow a fixed
seeded pattern (one double blink), saccades are small and jump three times a second, breathing moves the head 1 mm
at 0.24 Hz.


## Portrait direction (craggy, white beard, low-key side light)

On Noa's request (mood reference only; the man stays invented) the character has deeper wrinkles, natural weathered skin colour, a full grey-white beard, tousled white hair and a dramatic low-key light: `--light=portrait --view=portrait`. Skin maps are 5120 px (0.217 mm/texel). Cycles reference: `reference/cycles_portrait_v2.png` (assets_v4: clumped beard, orange-peel skin relief).
