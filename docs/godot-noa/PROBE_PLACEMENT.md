# Automatic lightmap probe placement

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 5.

## The problem

`LightmapGI.generate_probes_subdiv` (4 / 8 / 16 / 32) puts light probes on the corner points of every grid cell that a triangle touches, all at the same spacing. That has three weaknesses:

* A corner point of a cell that touches a wall is on the wall or a little in front or behind it, so a good part of the probes sit **inside solid geometry** or exactly on a surface. A probe inside a wall sees the back of the wall in all directions and bakes a dark, wrong colour, which moving objects then blend into their light.
* A flat floor gets as many probes as a doorway, where the light changes within a metre.
* Probes that a level designer placed by hand have no say: a generated probe can sit right next to them.

## What it does

Project setting `rendering/lightmapping/lightmap_gi/adaptive_probe_placement` (off for existing projects, so they bake the same probes as before; on for new projects). It only changes how the probes of the next bake are chosen; the bake, the probe format and the runtime are the same. `rendering/lightmapping/lightmap_gi/adaptive_probe_levels` (default 2, 0 to 3) sets how many times a cell may be halved.

* The subdivision of the node still sets the spacing along plain walls, floors and ceilings (as before). A cell that touches geometry and is **tight** is split into its 8 children, up to `levels` times: two of the six axis directions from the cell centre hit a surface within half a cell width. That is the case in room corners, at door posts and in narrow corridors, and not on an open floor. With subdivision 8 and 2 levels a room corner is sampled like subdivision 32, a flat wall like subdivision 8.
* Every candidate is then checked against the triangles of the bake. 26 rays are cast from it. If 30 % of them or more hit a **back face** first (8 of 26), the probe is inside a solid or behind a one-sided wall and is dropped; the limit is low because boxes that touch or overlap show the front face of the other box in some directions, while the outside of a closed mesh shows no back face at all and the inside shows them in all directions. If the nearest front face is closer than a tenth of the cell size, the probe is pushed out along that face's normal (and looked at again; it is dropped if it is still too close after the push, which happens between two surfaces that nearly touch). A probe behind a one-sided plane (which shows its back to about a third of the directions) is dropped as well; that is a probe in the void behind a wall.
* A generated probe closer than half a cell to a probe that the level designer placed is skipped (as before). The eight corners of the bounds are always kept, so the probe volume still covers the whole scene.
* The order is fixed, so two bakes of the same scene give the same probes.
* The octree that finds the touched cells is limited to 128 cells per axis (`subdivision << levels`); a level that would exceed this is lowered until it fits.
* `godot --verbose` prints what happened: `LightmapGI: adaptive probes: N candidates (M cells split further), D inside geometry dropped, P pushed off surfaces, U near user probes skipped, K kept.`

## Test

`tests/probe_place` (run in the editor, it bakes twice: `godot --editor --path tests/probe_place`): two rooms of 12 x 4 x 8 m side by side, 0.4 m thick walls, floor and ceiling, and a 1 m wide door in the wall between them. Counts the probes in the baked data.

Cloud (software Vulkan, bake quality 0; counts of the probes in the baked data, the eight corner probes of the bounds are left out of "inside" and "on"):

| Subdivision | Placement | Probes | Inside a wall, floor or ceiling | Within 5 cm of a surface | Within 1.5 m of the door | On the plain floor of the far room (2 x 2 m) |
|---|---|---|---|---|---|---|
| 8 | classic | 108 | 2 | 0 | 0 | 0 |
| 8 | adaptive, 2 levels | 1309 | **0** (654 candidates dropped, 285 pushed out) | 0 | **19** | 0 |
| 16 | classic | 595 | **84** (14 %) | 0 | 2 | 0 |
| 16 | adaptive, 2 levels | 2463 | **0** (2304 dropped, 761 pushed out) | 0 | **47** | 0 |

`PROBEPLACE done ok` in both runs. So the classic placement puts one probe in seven inside solid geometry at subdivision 16, and none where the light changes at the door; the adaptive one has none inside, many at the door and nothing extra on a plain floor. **It makes more probes**: the same subdivision gives about 12 times (subdivision 8) or 4 times (subdivision 16) as many, because every corner and doorway is sampled at a quarter of the cell size. Use a lower subdivision (or `adaptive_probe_levels` 1) to keep the count where it was. The probes are small (9 SH colours each), so the extra probes do not matter for file size; they do matter for the tetrahedra the runtime has to search, which is why a lower subdivision is the answer when the count is too high.

## Limits

* Only the triangles that are part of the bake count as geometry. Objects that are not baked (dynamic objects, GI mode disabled) do not drop or push probes.
* The inside test needs faces with a consistent winding. A mesh with flipped faces looks "inside out" to it; use a mesh that renders correctly with back-face culling.
* "Tight" looks only along the six axes from the cell centre: a door that is diagonal to the grid is found as well, but a thin feature that fits between the axes of the centre may be missed. Raise the subdivision if a detail needs more probes.
* The probes are still on a grid of the fine cell size; a doorway is not specially recognised as an opening, only as a place with surfaces close by. `Portal3D` / `Room3D` openings are not read here.
* The placement does about 26 rays per candidate and 9 x 26 rays per cell that is looked at, on the CPU with a BVH. In the cloud test scene (a few dozen boxes) this is not noticeable next to the bake; a level with millions of triangles and subdivision 32 has not been timed. The bake reports "Placing probes" as a step.
