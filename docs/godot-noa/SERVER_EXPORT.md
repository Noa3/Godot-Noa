# Server export: small and without graphics

A game that players host themselves needs no images, no sound and no window. There are two levers: less **content** in the package (`.pck`) and a **program** (the export template) without renderer, windowing system and sound drivers. Neither ever changes the project files.

## Content (export mode "Export as dedicated server")

In this mode Godot replaces textures, materials and meshes with placeholders (`PlaceholderTexture2D` and so on, with the size or outline of the original). GodotN adds:

- **Sounds** (WAV, Ogg, MP3, QOA) are replaced by a short silent clip of the same length, so code that waits for `get_length()` keeps running. **Fonts** (`FontFile`) become empty.
- **Data that scripts read:** scripts (`.gd`, `.cs`) are searched before export. If a script reads images as data (`get_image()`, `Image.load...`) and names the file with a path (`"res://heightmap.png"`), that file is kept. The same goes for meshes that a script turns into data (`create_trimesh_shape()`, `create_convex_shape()`, `surface_get_arrays()`, `MeshDataTool` ...). Without a path in the script (the texture comes from a scene or an exported variable) the export cannot find the file: you get a **warning** naming the script, and you set the file to "Keep" by hand in the export dialog (a whole folder works too).
- **Navigation:** if a script bakes a navigation mesh from meshes at run time (`parse_source_geometry_data`, `bake_navigation_mesh`), there is also a warning, because placeholder meshes have no triangles. Navigation data baked in the editor stays.
- **Report** after the export (output and the file `<export name>.server-report.txt`): what was replaced (count and size before), what was kept and why, warnings. The sizes in the report are those of the originals; a placeholder costs a few hundred bytes to a few KB.

Always kept: collision shapes, navigation data, animations, scenes, scripts.

Server mode changes nothing about normal exports: without the mode none of this happens.

## Program (slim server template)

With "Godot Noa > Slim Template" in the export preset (see `SLIM_EXPORT.md`) the editor builds a template from only what the project needs. If the preset is a dedicated-server preset, these also go: windowing system (X11, Wayland), graphics interfaces (Vulkan, D3D12, Metal, OpenGL), both renderers, ray tracing, sound drivers (ALSA, PulseAudio), AccessKit and SDL. The `server_runtime` module stays in even if no script names it. By hand:

    python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
        --project /path/to/game --platform linuxbsd --server

The template runs without a window only; an export with the feature `dedicated_server` starts without graphics and sound anyway (`--headless` is not needed). Such a program still starts on a server without graphics libraries (no X11, no Vulkan).

## Example files

For a dedicated server export, the export writes these next to the program (option "Godot Noa > Server Example Files", on): `server.cfg` (settings for `ServerRuntime`), `start-server.sh` (Windows: `start-server.bat`), and a systemd file `<name>.service`. Existing files are never overwritten. There are no server uploads and no accounts; the files are templates to adapt (user, paths, port). The systemd file passes on `SIGTERM` so the game can save before it exits (see `SERVER_RUNTIME.md`). A container image (Dockerfile, compose file, optional build) is its own option, see `SERVER_DOCKER.md`.

## Measuring

Measured values are below under "Measured". To check them yourself: `tests/server_export/run_test.sh <editor> [<normal template> <server template>]` exports a sample game (textures, sound, mesh, collision shape, ray cast, navigation) normally and as a server and checks size, report and identical results. With both templates the game runs on both and compares physics, ray cast, navigation, height map, mesh size and sound length.

## Measured

Sample game `tests/server_export` (three 1024² textures, 5 s of sound, a sphere mesh with 300×150 segments, a trimesh collision shape, navigation, a RigidBody, a ray cast), Linux, cloud VM with 4 cores:

| | normal export | server export |
| --- | --- | --- |
| Package (`.pck`) | 12.9 MB | 3.3 MB (3.26 MB of it the collision shape, which stays) |
| Program (template) | 55.2 MB | 38.3 MB |
| Memory in operation (peak) | 111.8 MB | 76.7 MB |
| Start to end of the 2 s simulation | 2.28 s | 2.35 s |

Results in the game, measured on both: height map (read by the script), mesh size, sound length (5.0 s), navigation path (2 points, same target), final height of the falling RigidBody (0.163) and ray-cast hit are **the same**. Read the program sizes honestly: both templates are built without X11, Wayland and Vulkan/OpenGL (the cloud VM has no development files for them); the 17 MB come from leaving out unused classes and modules (2D physics, 2D navigation, XR, renderer code and more). Against a standard template with a windowing system and graphics interfaces the saving is larger; that was not measured here. Start time also depends on the content; here it is the same.

Two errors that hit slim templates without `RenderingDevice` showed up during the build and are fixed: `modules/post_process` did not compile, and `servers/rendering/renderer_viewport.cpp` called `RenderingDevice` unguarded (link error). The server template must also keep the placeholder classes (`PlaceholderMaterial` and others) that only the export creates; the project search does not see them.

## Limits

- The search for data access reads source text only. Accesses that build a path from parts, or that go through several scripts, are not found (then use the warning or "Keep").
- A scene that has only a visible mesh and builds a collision shape from it at start (`MeshInstance3D.create_trimesh_collision()`) is not found if the call is in a script that does not name the mesh with a path: warning.
- Windows, macOS and Android are not measured. The server template for other platforms is made the same way but was built for Linux only.

## Server only: the `server_only` folder

Everything in a folder named `server_only` (anywhere under `res://`, several are fine) is in the server export only. A normal export for players leaves out the folder with its contents; images, scripts and scenes in it do not get into the player package (smaller, and nobody finds server logic there). The dedicated server export contains it.

If other code refers to the folder, that breaks at run time for the player. So the export checks beforehand (player exports only) and reports every finding as an **error** in the export message list:

- a script, scene, resource or shader outside the folder names a path into the folder (`res://game/server_only/...`),
- a script outside uses a `class_name` from a script in the folder,
- `project.godot` refers into it (for example an autoload).

Server code that wants to load server-only parts checks `OS.has_feature("dedicated_server")` and then uses the path from a script inside the folder. Paths assembled at run time are not detected. Project files are never changed; the folder stays in the project.
