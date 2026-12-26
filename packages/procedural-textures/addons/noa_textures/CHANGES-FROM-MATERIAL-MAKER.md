# Changes from Material Maker

Source: https://github.com/RodZill4/material-maker (MIT, master of 2026-12-24). Taken over: the
generator engine (`engine/`), the type helpers (`types/`), the GLSL parser (`parser/`), the node
library (`nodes/*.mmg`), `shader_functions.tres` and ten example graphs (`examples/*.ptex`).
Not taken: the Material Maker application (windows, panels, painter, 3D tools), the SDF builder,
the mesh map generator, the Godot import plugin, fonts, environments, documentation images.

What was changed so the engine works as a small package inside other projects:

- Removed generator types that need the application: SDF scenes, mesh maps, text, webcam, brush,
  debug, auto export, export (`gen_sdf`, `gen_meshmap`, `gen_text`, `gen_webcam`, `gen_brush`,
  `gen_debug`, `gen_autoexport`, `gen_export`). Graphs that use them do not load.
- Removed everything that talks to the application window or to the internet: edit dialogs,
  progress and overwrite dialogs, the `mm_globals` calls, the download of shared nodes from the
  Material Maker website, the list of user export targets.
- `loader.gd`: node descriptions are read from `nodes/<type>.mmg` when a graph first uses the
  type (the application read all 415 files at startup). Generator scripts are loaded when needed.
- `multi_renderer.gd`: the rendering thread and the local RenderingDevice start with the first
  request, not at startup. The thread is stopped when the node leaves the tree.
- `paths.gd`: only the package's own node folder.
- `.tres` and `.tscn` files: dropped the `uid` attributes, so the files do not depend on
  Material Maker's resource ids.
- Added: `runtime/` (TextureGraph, TextureGraphs queue, cache, result), `editor/` (export filter,
  inspector buttons), `plugin.gd`.

## Removed for licence reasons

The code of these nodes names a source without a licence, or with CC BY-SA / non-commercial terms,
so they are not shipped (nothing in the remaining graphs uses them):
`skewed_bricks` (CC BY-SA 3.0, share-alike) and `skewed_uneven_bricks` (includes its code), `shard_fbm` (shadertoy dlKyWw, no licence), `voronoi_triangle`
(shadertoy ss3fW4), `runes` (shadertoy MsXSRn), `scratches`, `scratches2` (shadertoy 4syXRD), `splines`
(shadertoy 4lcBWn), `sdf3d_fbm`, `sdf3d_fbm2` (article without licence), `hbao` (code from gists and a
repository without licence).

## Removed because they cannot work alone

`bricks_nontileable` (refers to a function that no longer exists in Material Maker's own library),
`mesh_3d` and `brush_triplanar` (need Material Maker's mesh painting pipeline, which is not part of this package).
`twist` and `sdf3d_bend` stay: they need a shape in front and a ray marcher behind them and are tested like that
(`tests/run_tests.gd`, `contexts`). `fast_blur_shader` stays because `fast_blur` uses it; it is a helper that only
works inside `fast_blur`.

## Examples

`rusted_metal` and `marble` were rebuilt (`tools/build_examples.py`); `tiles`, `wood` use less saturated colours;
`wooden_floor` is shifted so that no plank joint lies on the picture's border.

## Added by Godot-Noa: existing normal maps in, new things out

Original code (MIT, like the package), not taken from Material Maker:

- `Texture Input` (`engine/nodes/gen_project_texture.gd`, type `texture_input`): reads a picture of the
  project (colour/data, normal map OpenGL, normal map DirectX; two-channel normal maps get their blue
  channel rebuilt). Reads the source file, so the import compression (VRAM) does not touch it.
- `normal_strength`, `normal_rotate`, `normal_curvature` (curvature, edges, hollows), `normal_roughness`,
  `normal_to_ao` (`tools/build_normal_nodes.py` writes the node files).
- Example `normal_worn` (`examples/normal_worn.ptex`, input picture `examples/inputs/brick_normal.png`, made from
  the package's own brick graph): a normal map goes in, painted metal with worn edges and dirt in the hollows
  comes out.
- Existing nodes that fit and were checked by tests: `normal_blend2` (reoriented normal mapping), `normal2height`
  (normal map back to height), `normal_map` (height to normal map), `normal_map_convert` (OpenGL/DirectX).
- Export: the pictures read by Texture Input nodes are shipped as they are and counted in the size line.
  The export plugin now also adds the node files of graphs that carry their recipe inside the resource
  (these were missing before).
