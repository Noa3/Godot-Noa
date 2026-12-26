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
