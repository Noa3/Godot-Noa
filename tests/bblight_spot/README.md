# Spot light bounce with BBLight RT probes

Project for `claude/bblight-rt-lights`: a spot light (energy 8, range 14, at (2, 4, 3)) in a 12 x 12 m room with a red left wall, black background, no sky,
ambient off, default SDFGI cascades (four). `main.gd` prints `SPOT668 left_wall_mean`, the mean linear colour of the red wall, which only gets bounce light.

Run it with `rendering/global_illumination/bblight/rt_probes` 0 and 2 in `project.godot` (the project has 2) and compare:

| cone / tilt | SDF rays | RT before the fix | RT after (cloud, lavapipe) |
|---|---|---|---|
| 60 / 0 | 0.330 | 0.0133 | 0.305 |
| 30 / 30 | 0.121 | 0.0000 | 0.091 |
| 60 / 60 | 0.198 | 0.0032 | 0.216 |
| 89 / 0 | 0.509 | 0.262 | 0.514 |

Cause: the light list for the RT probe rays was the one of the outermost cascade. Lights only go into the list of a cascade up to their maximum SDFGI cascade (default 2),
so with four cascades the last list holds directional lights only. `--casc=3` makes the old code work. Found by the PC test (Build 62), reproduced in the cloud with this project.
