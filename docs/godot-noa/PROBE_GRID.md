# Per pixel light of moving objects

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 4.

## The problem

A `LightmapGI` bakes light probes (`LightmapProbe` nodes and the automatic ones) so that moving objects can be lit with baked light. Godot reads the probes **once per object**, at the centre of its bounds, and lights the whole object with that one value (9 SH numbers). A character is lit correctly, but a long wall, a vehicle or a big prop gets the same light on both ends, even when one end is in the sun and the other in the shade, and the light of a moving object jumps a little each time the centre crosses a probe cell. Unity's Adaptive Probe Volumes read the probes per pixel.

## What it does

Project setting `rendering/lightmapping/lightmap_gi/per_pixel_probes` (off for existing projects, on for new ones). Forward+ only (Mobile and Compatibility keep one value per object).

* The probes of a `LightmapGI` are resampled **once** on a regular 3D grid over the bounds of the lightmap. Each cell holds the interpolated SH light at its centre (the same tetrahedron interpolation the per-object path uses). Cells outside of the probes take the value of the nearest cells inside, so the edge of the probe volume does not fade to black.
* In the shader, a dynamic object (`GeometryInstance3D.gi_mode` = dynamic) that is inside the grid reads the grid **per pixel** at the world position of the pixel, with the hardware trilinear filter, and evaluates the SH with the normal of the pixel (the same function the per-object path uses). Near the border of the grid (one cell wide) the light fades back to the per-object value, so an object that leaves the volume does not jump.
* Objects that are not dynamic, objects outside of the grid and scenes without probes are not changed.
* The grid is a 3D texture (RGBA16F, seven slabs of the grid on top of each other, 56 bytes per cell). Its cell size is `rendering/lightmapping/lightmap_gi/probe_grid_cell_size` (default 1 m); it is made coarser when it would need more than 262,144 cells (14.7 MB). It is built the first time a lightmap with probes is among the nearest ones, on the CPU (a 64,000 cell grid cost about 20 ms in the cloud test), and rebuilt when the probe data changes.
* The shader looks at the grids of the nearest 4 `LightmapGI` nodes that have probes (the nearest ones first). An object uses the first grid it is inside of.
* Cost: a dynamic object pays 7 texture reads per pixel instead of reading one uniform; everything else pays nothing (one test of a flag that is off). Measured on the PC with one object that fills about 90 % of the view at 1440p: RTX 5090 +0.017 ms, AMD iGPU +1.7 ms; no cost without dynamic objects.
* **Graphics level Low switches it off** (`RenderQuality`, at runtime): the setting is set to false while the level is Low and given back at a higher level or at Custom. The iGPU cost above is the reason.

## Test

`tests/probe_grid`: a 10 m long dynamic box with no light at all except the probes of a lightmap made by hand (one tetrahedron, red on the left, blue on the right). Cloud (software Vulkan, linear values of the box front):

| Setting | Left end | Right end | Centre |
|---|---|---|---|
| off (one value per object) | (0.223, 0, 0.223) | (0.223, 0, 0.223) | (0.223, 0, 0.223) |
| on (per pixel) | (0.337, 0, 0.100) | (0.100, 0, 0.337) | (0.216, 0, 0.220) |
| off again | (0.223, 0, 0.223) | (0.223, 0, 0.223) | (0.223, 0, 0.223) |

With the graphics level set to Low (after the "on" phase) the box has one value again at both ends (0.220, 0.220; the small difference to 0.223 is the level's 67 % scaling) and the project setting reads false; at Custom the per pixel values are back (0.337 / 0.100) and the setting reads true.

The exact interpolation of the probes gives (0.336, 0, 0.0997) at the left end, (0.0997, 0, 0.336) at the right end and (0.218, 0, 0.218) at the centre, so the grid is within 0.003 at the ends and the centre is 0.002 off, which is the grid cell. Mobile and Compatibility give one value per object (0.220 and 0.223) in all phases, as before.

## Limits

* Forward+ only. The grid ignores walls between a cell and the probes around it (as the per-object path does): a thin wall that splits the lighting can show a gradient through it at the scale of a cell. Denser probes and smaller cells help; the automatic probe placement that follows (item 5) is for that.
* One value per pixel means the light of a big object can show the cell size (1 m default) if the probes are sparse; the filter is trilinear, so it stays smooth.
* Only the 4 nearest lightmaps with probes have a grid at a time.
* Sharing the SH with objects that blend between two lightmaps: inside a grid the grid wins; the blend of two overlapping lightmaps applies only outside of the grids.
