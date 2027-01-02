# Automatic lightmap probe placement

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 5.

## The problem

`LightmapGI.generate_probes_subdiv` (4 / 8 / 16 / 32) puts light probes on the corner points of every grid cell that a triangle touches, all at the same spacing. That has three weaknesses:

* A corner point of a cell that touches a wall is on the wall or a little in front or behind it, so a good part of the probes sit **inside solid geometry** or exactly on a surface. A probe inside a wall sees the back of the wall in all directions and bakes a dark, wrong colour, which moving objects then blend into their light.
* A flat floor gets as many probes as a doorway, where the light changes within a metre.
* Probes that a level designer placed by hand have no say: a generated probe can sit right next to them.

## What it does

Project setting `rendering/lightmapping/lightmap_gi/adaptive_probe_placement` (off for existing projects, so they bake the same probes as before; on for new projects only if the test below passes on the target machine). It only changes how the probes of the next bake are chosen; the bake, the probe format and the runtime are the same. Further settings, all under `rendering/lightmapping/lightmap_gi/`:

| Setting | Default | Meaning |
|---|---|---|
| `adaptive_probe_plain_spacing` | 2 | Spacing in open space and along plain surfaces, in cells of the node's subdivision (1 = classic spacing, 2 = twice as far apart) |
| `adaptive_probe_levels` | 2 | How many times a cell is halved below the plain size (0 to 3) |
| `adaptive_probe_max_count` | 10000 | Most probes created; when more are found, the finest are left out first and a warning names the setting |

* **Coarse where it is plain.** The space the bake covers is divided into cells of `plain_spacing` times the subdivision cell. Every cell that a triangle touches gets its eight corners as probe candidates. Cells in open space get a coarse lattice (at most 20,000 points), so rooms without geometry in a cell are still covered.
* **Fine where it is tight.** A cell is split into its 8 children (down to `levels` halvings) if it is tight at one of nine sample points (its centre and the eight octant centres; a sample inside a solid is skipped): 26 rays are cast from the sample and the front faces they hit are compared. Two faces that look at each other (normals nearly opposite) and are closer than the cell size make a **narrow** place (doorway, corridor, gap next to a door post): it is split to the finest size. Two faces at a right angle, both within half a cell of the sample, make a **corner**: it is split only down to one subdivision cell, not finer.
* **A probe in front of every surface.** Six rays from the centre of every plain-sized cell find the surfaces that cut through it; a probe is put at 0.15 cell in front of the hit, on the side the surface faces (one per spot). Without these the only probes near a wall or floor are the lattice corners, which are rarely close to it, and the light right at the surface is then blended from far-away probes. A surface probe is skipped where a kept probe is closer than 0.2 cell on the same side.
* **Every candidate is checked** against the triangles of the bake: 26 rays (rotated a little so they do not run along edges). If 30 % of them or more hit a **back face** first, the probe is inside a solid or behind a one-sided wall and is dropped (the limit is low because boxes that touch or overlap show the front face of the other box in some directions). If the nearest front face is closer than a tenth of the cell size, the probe is pushed out along that face's normal and looked at again (dropped if it is still too close after the push).
* A generated probe closer than half a cell to a probe that the level designer placed is skipped. The eight corners of the bounds are always kept.
* **Limit.** If more than `adaptive_probe_max_count` probes result, the coarsest ones are kept (they cover the level), the finest are left out, and `LightmapGI: adaptive probe placement reached the limit of N probes (project setting ...)` is printed as a warning. The eight bounds corners do not count.
* The order is fixed, so two bakes of the same scene give the same probes. The octree is limited to 128 cells per axis; a level count that would exceed this is lowered until it fits. `godot --verbose` prints a line with the candidates, cells split, probes dropped, pushed and kept.

## Test

`tests/probe_place` (run in the editor, it bakes several times: `godot --editor --path tests/probe_place -- [--subdiv=16] [--cols=2] [--rows=1] [--texel=4]`; a bigger level is `--subdiv=16 --cols=4 --rows=3 --texel=0.5 --sstep=3 --refstep=1.6`). It builds a grid of rooms (12 x 4 x 8 m, 0.4 m walls, 1 m doors, one lamp per room) and bakes: a warm-up (the first bake in a process is slower), the classic placement, the adaptive one, and a **reference**: `LightmapProbe` nodes on a regular grid over all open space (0.8 m, or `--refstep`), automatic probes off. It reads the ambient light (SH band 0, through the tetrahedra like the runtime) at points in the open space, at least 0.3 m from surfaces, and reports the error of classic and adaptive against the reference, as a fraction of the mean ambient light. Two classic bakes give the same result, so there is no noise. It passes when the adaptive placement has no probe inside a solid, none on a surface, more probes at the doors than the classic one, no more than about 1.5 times (limit 1.55) the classic count, and a mean and 95th percentile error that is not worse than the classic one.

Cloud (software Vulkan, bake quality 0, subdivision 16; file = the `.lmbake`, "probe phase" = the time of the placement itself):

| Scene | Placement | Probes | Inside a wall | On a surface | At the door | File | Probe phase | Whole bake | Error mean / p95 |
|---|---|---|---|---|---|---|---|---|---|
| 2 x 1 rooms | classic | 595 | 84 | 0 | 2 | 187 KB | 28 ms | 50.9 s | 0.137 / 0.450 |
| 2 x 1 rooms | adaptive | 472 (0.79x) | **0** | 0 | 13 | 187 KB | 122 ms | 49.1 s | 0.070 / 0.221 |
| 4 x 3 rooms, 57 boxes | classic | 510 | 7 | 29 | 0 | 157 KB | 17 ms | 8.6 to 9.7 s | 0.257 / 0.658 |
| 4 x 3 rooms, 57 boxes | adaptive | 769 (1.51x) | **0** | 0 | 38 | 389 KB | 495 ms | 12.4 to 13.5 s | 0.147 / 0.546 |

What to take from it: the placement has no probes inside or on surfaces, many more at doors, and the ambient light in open space is closer to the dense reference in both scenes (error roughly halved in the small scene, 43 % lower in the large one). The number of probes is 0.8x to 1.5x the classic count. The price is time and size in the larger scene: the placement itself takes about half a second instead of 17 ms (it casts rays on the CPU), the whole bake is about 3 to 4 seconds longer, and the file is 2.5 times bigger (the surface probes; 232 KB more). With the default limit of 10,000 probes this stays bounded.

PC check (RTX 5090 machine, a larger level of 5 x 3 rooms with furniture; "figure error" is the error of a lit figure against a reference, with the per pixel light off):

| Subdivision | Placement | Probes | Bake | File | Figure error |
|---|---|---|---|---|---|
| 8 | classic | 108 | 1.6 s | 42 KB | 0.041 |
| 8 | adaptive | 451 | 1.9 s | 179 KB | 0.030 |
| 16 | classic | 510 | 1.9 s | 164 KB | 0.034 |
| 16 | adaptive | 1671 | 4.5 s | 797 KB | 0.039 |
| 32 | classic | 2931 | 3.3 s | 992 KB | 0.031 |
| 32 | adaptive | 3533 | 8.9 s | 1503 KB | 0.043 |

With the per pixel light on, subdivision 16 and 32 are equal within noise. **Advice: with adaptive placement a subdivision of 8 is usually enough.** The gain is at the low subdivision (no probe in a wall, more at doors and corners); 16 and 32 cost more bake time and file size in such a level without a measured gain. The counts differ from the cloud table because the PC level is a different scene (furniture, 5 x 3 rooms), so compare within one scene only.

Trade-off found while tuning: with the surface probes left out, the small scene was worse than the classic placement (error 0.176 against 0.139, because no probe lay near the floor), and with all of them kept the big level had 1.69 times the probes. Skipping surface probes that a kept probe already covers within 0.2 cell fixes both; at 0.25 cell the small scene got worse again (0.140, one spot of 108 %), so 0.2 is a tuned value, not a safe plateau: check the result on your own level (bake with the setting on and off and look at a moving object near walls). The quality is measured as ambient light against a reference bake, not as a rendered picture of a moving sphere.

With `--max_probes=40` on the small scene (subdivision 8, 119 candidates) the bake keeps 40 placed probes plus the 8 corners, prints the warning, and does not crash.

## Limits

* Only the triangles that are part of the bake count as geometry. Objects that are not baked (dynamic objects, GI mode disabled) do not drop or push probes.
* The inside test needs faces with a consistent winding. A mesh with flipped faces looks "inside out" to it; use a mesh that renders correctly with back-face culling.
* A doorway is recognised as two faces that look at each other closely, not as an opening: `Portal3D` / `Room3D` openings are not read here. A thin feature that fits between the nine sample points of a cell may be missed; raise the subdivision if a detail needs more probes.
* Where the placement cannot improve a scene it costs time: the size grows with the surface probes.
* The placement does about 26 rays per candidate and 9 x 26 rays per cell that is looked at, on the CPU with a BVH. The large test level (57 boxes) takes 0.5 s; a level with millions of triangles and subdivision 32 has not been timed. The bake reports "Placing probes" as a step.
