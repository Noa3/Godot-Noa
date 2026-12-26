# Using more CPU cores in the editor

Rule: first measure (see STALL_LOG.md), then split the work. Import results must stay the same, so work is only split where each piece touches only its own data.

## Done
| Where | What | Result (cloud, 4 cores) |
| --- | --- | --- |
| Scene import (glTF, FBX, ...) | Per mesh work (lightmap UV unwrap, LODs, shadow mesh, index optimisation) runs on the worker pool. Settings and the post import plugins still run on the main thread, in the same order as before. Used with 2 or more meshes and when `editor/import/use_multiple_threads` is on. | 16 meshes with 4k triangles and lightmap UVs: 44 s down to 24 s. Same mesh data, same lightmap cache, same file size. |
| Scene import, several scenes | glTF/GLB scenes import in worker threads, several at once. Only for files without a post-import script, when every post-import plugin allows it (`can_run_in_thread()`, the built-in skeleton plugins do) and no glTF extension written in a script is registered. Texture extraction (`update_file`, `reimport_append`) and scene thumbnails are done by the main thread while it waits. | 12 GLB files of 20k triangles (8 with embedded textures): 11.0 s down to 4.3 s. Mesh and texture data identical. |

How to repeat the measurement: `python3 gen_mesh_import_test.py 16 4` (project files: benchmarks/mesh-import/, also `hash_meshes.gd` to compare mesh data of two imports) writes `scene.gltf`; put it in an empty project, set `meshes/light_baking=2` in its `.import`, run `godot --headless --path <project> --import` with `[editor] import/use_multiple_threads=true` and `=false` in `project.godot`.

## Candidates (not measured yet)
Texture compression of many files at once is already threaded by the importer. Still open: thumbnails for scenes and meshes, script checks, export (PCK writing, per file conversion), baking.

## Memory limit for scenes imported at once
Importing a scene needs about 20 times its file size in memory. Importers report an estimate (`get_import_memory_estimate`, scenes: file size x 30) and the workers of an import group wait until the files running stay inside a budget: half of the available memory, or the editor setting `filesystem/import/memory_budget_mb` (0 = automatic). A file always runs when nothing else runs, even if it alone is above the budget. Cloud measurement with 12 GLB files of 1.8 MB: budget 1 MB (one at a time) 8.6 s, 150 MB (two at a time) 4.9 s, automatic 3.9 s; the imported data is identical.
