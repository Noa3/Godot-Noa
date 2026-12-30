# EyeMaterial: lid shadow, corner tint, wet edge, cornea refraction

Addition to `EyeMaterial` (module `material_types`). Everything is off (strength 0, refraction index 1); existing materials look pixel-identical to before (compared with the old binary). Reason: in the old-man benchmark the eyeball looks flat, because nothing darkens the lid edge on it and the iris moves along too much when looking sideways.

## What it does

| Group | Parameter | Effect |
|---|---|---|
| `iris` | `cornea_refraction_index` (1.0 off, cornea about 1.336) | The view ray is refracted at the cornea by Snell's law; the iris shifts less at oblique views than with the simple parallax. |
| `eyelids` | `lid_shadow_strength`, `lid_upper_degrees`, `lid_lower_degrees`, `lid_softness_degrees`, `lid_light_affect` | Darkening of the eyeball towards the upper and (weaker) lower lid (through `AO` and `AO_LIGHT_AFFECT`, i.e. ambient and direct light). |
| `eyelids` | `corner_tint_amount`, `corner_tint` | The eye corners (azimuth above 30 degrees) are tinted, like the pink conjunctival tissue. |
| `eyelids` | `wet_edge` | At the lid edge the sclera's roughness drops to that of the cornea (tear film). |

The lids are described in the frame of the **head** in degrees of elevation from the eye centre. When the eyeball rotates, the shadow stays at the lid if `gaze_degrees` (yaw, pitch of the eye in the head) is set; a blink is an animated `lid_upper_degrees`. `eye_center` (eye centre in model space) and `eye_forward` (the eyeball's looking direction in model space, straight ahead) must fit the mesh; the default is origin and +Z. Yaw rotates around the vertical axis (positive towards +X of the eye system), pitch around the side axis (positive upwards).

## Test

`tests/eye_lids` (a sphere with `EyeMaterial`, sclera with no visible iris, brightness profile from bottom to top, once without and once with `lid_shadow_strength` 1; the number is the ratio = the lid shadow). Cloud (software graphics): Forward+, Mobile and Compatibility give the same values (Compat in the lower lid 0.416 instead of 0.425):

| Elevation (degrees) | -50 | -35 | -25 | -10 | 0 | 10 | 25 | 35 | 50 |
|---|---|---|---|---|---|---|---|---|---|
| Ratio | 0.425 | 0.464 | 0.503 | 1.000 | 1.000 | 1.000 | 0.896 | 0.181 | 0.165 |
| Eye 20 degrees up, `gaze_degrees` 20 | same as above | | | | | | | | |
| Eye 20 degrees up, `gaze_degrees` 0 | 0.372 | 0.464 | 0.476 | 0.489 | 0.666 | 1.000 | 1.000 | 1.000 | 0.296 |

Refraction (eye turned 40 degrees sideways): with index 1.336 the pupil is shifted about 1 pixel less than with 1.0 at `iris_depth` 0.06.

## Limits

No real shadow of the lid (the shadow comes from the elevation angle, not from the lid shape) and no refraction of the cornea as a bulge; the lid itself, the eye in the lid and its shape remain the content's business. The path tracer does not see these layers.
