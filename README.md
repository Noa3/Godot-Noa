<p align="center">
  <a href="https://github.com/Noa3/Godot-Noa">
    <img src="docs/godot-noa/images/readme/banner.png" width="100%" alt="GodotN: a Unity-style workflow on top of Godot 4.9">
  </a>
</p>

**GodotN** is a free 2D and 3D game engine and editor, built on [Godot](https://godotengine.org) 4.9 (unofficial fork).
It is made for **developers coming from Unity** and for anyone who wants a Godot with more built in: an editor with
Unity's panels and workflows, a Unity project importer, optional path tracing and real-time global illumination,
ready-made gameplay systems, and export tools that keep finished games small. Godot projects, GDScript and C# keep
working as before.

> **Status: early development.** No release or download yet, so for now you [build from source](#getting-godotn).
> Almost everything was built and checked on Linux with Vulkan; Windows builds have barely been run and there is no
> macOS build ([platform status](#platform-status)). Experimental parts are marked below.

<p align="center">
  <img src="docs/godot-noa/images/readme/editor-product-studio.jpg" width="100%" alt="The GodotN editor in its default Unity-style layout, showing a studio scene with a gold knot, a glass sphere and a red car-paint sphere">
  <br><sub>The editor in its default layout (Hierarchy, Scene view, Inspector, Project): a small studio scene built with Stage Kit. Screenshot of a build from current <code>master</code>.</sub>
</p>

<table>
  <tr>
    <td width="33%"><img src="docs/godot-noa/images/readme/stage-galaxy.jpg" alt="A spiral galaxy of 150,000 glowing points and 4,000 rocks"></td>
    <td width="33%"><img src="docs/godot-noa/images/readme/stage-product-shot.jpg" alt="Gold torus knot, glass sphere and red sphere on a dark studio floor"></td>
    <td width="33%"><img src="docs/godot-noa/images/readme/spline-kit-river.jpg" alt="A river between grassy hills, made with Spline Kit"></td>
  </tr>
  <tr>
    <td><sub>Galaxy: 150,000 points, 4,000 rocks and glow, from a 46-line GDScript (Stage Kit demo, Forward+).</sub></td>
    <td><sub>Product shot: gold, thick glass and car paint, from a 26-line GDScript (Stage Kit demo, Forward+).</sub></td>
    <td><sub>River bed and banks built along a curve (Spline Kit).</sub></td>
  </tr>
</table>

## What is different from Godot

The long, always up to date list is [DIFFERENCES_FROM_GODOT_4_8.md](docs/godot-noa/DIFFERENCES_FROM_GODOT_4_8.md).
It only lists what is in `master`, says what is untested, and gives numbers only with the conditions they were
measured under. This is the short version.

Tags used below: **default** is active without doing anything, **new projects** is on for projects created with
GodotN and off for existing ones, **option** is off until you switch it on, **module** does nothing until a scene
or script uses it, **package** is optional and installed on demand, **tool** is editor only.

### An editor that works like Unity's

The goal is the same elements and workflows, not a pixel copy: Hierarchy, Project and Console panels, components
in the Inspector, prefabs with variants and overrides, Unity's keyboard shortcuts and a Scene view toolbar.
The original Godot editor look and shortcuts stay selectable.

- **Look.** Dark grey with a gold accent. Two editor modes: a Unity-like one with flatter, square menus and the
  original Godot UI. The classic blue theme is still there as **Godot Blue**.
- **Project window** with one-column and two-column layouts, thumbnails, `t:` type and `l:` label filters.
- **Lighting window** with bake presets, a time estimate and a progressive preview while baking
  ([LIGHTING_WINDOW.md](docs/godot-noa/LIGHTING_WINDOW.md)).
- **Visual script view** (**tool**): open any `.gd` file as a graph; the file stays the only source
  ([VISUAL_SCRIPT.md](docs/godot-noa/VISUAL_SCRIPT.md)). **Shader graph editor** panels like Shader Graph's
  ([GRAPH_EDITOR.md](docs/godot-noa/GRAPH_EDITOR.md)).
- **UI Toolkit and UI Builder** (UXML and USS, **module**): a counterpart of Unity's UI Toolkit with an
  editor window ([UI_TOOLKIT.md](docs/godot-noa/UI_TOOLKIT.md)).
- **Debugging and profiling** (**tool**): Frame Debugger, Memory Profiler, Physics Debugger, a stall log and a
  Background Tasks window. Import and other slow work runs on worker threads so the editor stays usable.
- **Project Checker** (**tool**): looks through a project for things that cost size or speed, or are broken.
- **Recorder, IK posing, Timeline, virtual cameras** and more; the full list is linked above.

### Bring your Unity project

The importer converts scenes, prefabs, materials, physics, navigation, particle systems, lines and trails,
2D scenes, the uGUI and UI Toolkit menus, Unity C# scripts through a `UnityEngine`-style layer, and more. Only
publicly documented behaviour is used; there is no Unity code or asset in GodotN. It converts a **subset**, and
every import ends with a report that names what could not be converted and why. The importers do nothing in an
ordinary Godot project.
See [UNITY_GAPS.md](docs/godot-noa/UNITY_GAPS.md) and
[UNITY_FOREIGN_PROJECTS.md](docs/godot-noa/UNITY_FOREIGN_PROJECTS.md).

Existing Godot projects open as before: the file formats are unchanged, "Back Up Project First" is
pre-selected and "Check Compatibility" lists what this build does not know. A project opened with GodotN should
not be opened with Godot 4.8 again.

### Rendering

Nothing that changes how a picture looks is switched on for an existing project, so it renders the same after
switching to GodotN.

- **Quality levels** from Low to Ultra, also changeable at run time by script so players can choose
  ([GRAFIK.md](docs/godot-noa/GRAFIK.md)), and **downloadable project templates** with fitting settings
  (downloaded only when you pick one, so the editor stays small).
- **Ray tracing and path tracing** (**option**, **preview**). Based on [NVIDIA's path tracer](https://github.com/NVIDIA-RTX/godot)
  (MIT). Off by default and absent from the game when off. It needs Vulkan ray-tracing pipelines; the denoiser
  works on any such GPU. A game can let players switch between ray tracing and path tracing
  ([RAYTRACING.md](docs/godot-noa/RAYTRACING.md)).
- **BBLight** (**option**): real-time indirect light built on SDFGI, with probe visibility against light leaks
  and a time-budgeted quality ladder. **BBMesh** (**default**, switchable): cluster level of detail for big
  static meshes ([BBLIGHT.md](docs/godot-noa/BBLIGHT.md), [BBMESH.md](docs/godot-noa/BBMESH.md)).
- **Light baking** with presets and a denoiser package, **GTAO**, **automatic sun shadow cascades**
  (**new projects**), far shadows from the distance field, **FSR 3.1** upscaling, **dynamic resolution**,
  **small-object culling**, **rooms and portals**.
- **Sky and materials** (**module**): a physically based atmosphere sky with aerial perspective, surface layers
  (moss, dust, snow), a weather node (wet, snow), and cloth, iridescent, skin, strand hair and eye materials.
- **Post-processing volumes** and custom effects written as shaders, fog zones, light beams and smoke clouds.
- **Upscaler plug-in interface.** A DLSS package exists (NVIDIA only, experimental); FSR 4 and XeSS can be added the
  same way. No vendor code or binary is in this repository ([UPSCALER_PACKAGES.md](docs/godot-noa/UPSCALER_PACKAGES.md)).

### 2D

Sorting layers and `order_in_layer` like Unity, rule tiles, sprite sheets with 9-slice borders, normal and
specular maps in the Inspector, a pixel-perfect 2D camera with a camera brain, `Model2D` for 3D models among 2D
nodes, and **Puppeteer** (**package**): animated 2D figures with an open format, a studio window, and an optional
Live2D backend that only works with the SDK you supply ([PUPPETEER.md](docs/godot-noa/PUPPETEER.md)).

### Gameplay systems (all **module**, no cost until used)

- **Input** like Unity's Input Manager and Input System (action assets, players, rebinding).
- **Save games** with slots, safe writes, versions and a `PlayerPrefs` look-alike.
- **Netcode** (clock, interpolation, prediction, lag compensation, optional rollback) and **turn-based
  multiplayer** for card and board games with server-side rule checks and hidden information.
- **Large worlds** without jitter (`FloatingOrigin`, exact `WorldPosition`), and a build option for double precision.
- **Content Packs** (load parts of a game on demand, live updates; counterpart to Addressables), **dedicated
  server** runtime and export, **audio mixer** with snapshots, 3D audio along lines and areas with occlusion,
  audio streaming from disk, **navigation mover** nodes, **parallel** and **PackedMath** helpers for all cores,
  and `@native` to compile single pure functions to machine code at export.
- **Optional packages** installed from the package manager: Stage Kit, Wind, Spline, Decal, Cloth, Destruction,
  Soft Body, Physics, Vehicle, LOD, Zoom Detail, Thermal, Recorder, Test Framework, Git support, Aseprite and PSD
  importers ([packages](misc/noa/packages/README.md)).

### Export: ship only what you use

Everything here changes only the exported copy, never your project files.

- **Slim templates** that leave out engine parts the project does not use, with a **Build Size Inspector** that
  lists the biggest files in a build and why they are there. Example: a slim 2D template was 37.3 MB instead of
  56.1 MB (author's PC, Linux).
- **Strip unused scripts and files**, **lossless PCK compression**, **lower texture resolution**, precompiled
  scripts and an animated boot splash, all options.
- **Web export, also with C#** (Mono WebAssembly), **dedicated server export**, an optional Steam export profile.
- **Crash reports**: a local text report when the editor or a game crashes (Linux and Windows). Nothing is sent
  anywhere.
- **Build protection** (**option**): renaming, symbol stripping and an integrity check. It makes casual unpacking
  harder; it is not copy protection ([BUILD_PROTECTION.md](docs/godot-noa/BUILD_PROTECTION.md)).

### Made to be driven by tools and AI agents (if you want that)

An optional **MCP server** in the editor (`--enable-mcp`) lets an agent that *you* run look at the scene tree,
take screenshots and run checks, and `--still shot.png` renders one picture of a script-only project and exits
with an error code if anything went wrong ([AGENTS.md](docs/godot-noa/AGENTS.md)). The engine, the editor and
exported games contain no language model.

## Getting GodotN

### Build from source

GodotN builds like Godot. Install the [usual requirements](https://docs.godotengine.org/en/latest/engine_details/development/compiling/index.html)
for your platform (Python, SCons, a C++ compiler, and for the Vulkan features the Vulkan SDK headers), then, for
example on Linux:

```sh
git clone https://github.com/Noa3/Godot-Noa.git
cd Godot-Noa
scons platform=linuxbsd target=editor -j$(nproc)
./bin/godot.linuxbsd.editor.x86_64
```

- C# support: add `module_mono_enabled=yes`, build the glue with `--generate-mono-glue`, as in Godot's
  [C# build instructions](https://docs.godotengine.org/en/latest/engine_details/development/compiling/compiling_with_dotnet.html).
- Export templates: [EXPORT_TEMPLATES.md](docs/godot-noa/EXPORT_TEMPLATES.md) lists what builds per platform
  and how. [SLIM_EXPORT.md](docs/godot-noa/SLIM_EXPORT.md) describes the slim templates.
- The executable keeps Godot's `godot` file name, and the user data folder keeps its name too, so that tools and
  projects that depend on them keep working ([NAMING.md](docs/godot-noa/NAMING.md)).
- Release names will be `GodotN_<Godot version>-<counter>`, for example `GodotN_4.9-1`. None has been tagged yet.

### Platform status

| Platform | State |
|---|---|
| Linux x86_64 (Vulkan) | Main platform. Editor and templates are built and the test suite passes on a Linux PC with NVIDIA GPUs and in a software-Vulkan container. |
| Windows x86_64 | Editor and templates are built with MinGW (also with Direct3D 12). They have **barely been run**; most Windows-specific changes (for example the crash reports) are only compile-checked. |
| macOS, iOS | **No build.** The workflows exist but have never run. |
| Android, Web | Templates have been built and a web game runs in a browser; little testing beyond that. C# web export works. |
| ARM64 | Linux arm64 builds and ran in an emulator; Windows and Android arm64 only compile ([ARM.md](docs/godot-noa/ARM.md)). |
| Consoles | **No console port** and no console SDK code. Only a neutral layer a licensed developer can fill in ([CONSOLES.md](docs/godot-noa/CONSOLES.md)). |

Features that depend on the GPU (path tracing, BBLight, DLSS) were checked on NVIDIA hardware. Other GPUs are
untested.

## Staying close to Godot

GodotN is not a rewrite. Upstream's `master` is merged in regularly (never rebased), and the fork's own code lives
in new files and modules wherever possible to keep those merges small. Godot's own fixes keep arriving, and
fixes that were proposed to Godot but not merged have been ported with a note naming the original pull request.
Work by Godot's contributors is not claimed as ours; the difference list says which is which
([FORK.md](docs/godot-noa/FORK.md)).

## Documentation

- Godot's [official documentation](https://docs.godotengine.org) still describes most of what GodotN does, since
  the base is the same.
- GodotN's own pages are in [`docs/godot-noa/`](docs/godot-noa/), one per feature. Some are still German.
- [What is different from Godot 4.8](docs/godot-noa/DIFFERENCES_FROM_GODOT_4_8.md) and
  [Fork workflow](docs/godot-noa/FORK.md).

## Contributing and feedback

Pull requests are welcome. Please do not report GodotN problems to the Godot Engine project, since they cannot
support a fork. The GitHub issue tracker of this repository is not switched on yet; until it is, open a pull
request, or describe the problem in one. [CONTRIBUTING.md](CONTRIBUTING.md) is Godot's guide and still applies
to code style and pull requests.

## Support

GodotN is made by Noa. If you like it, you can support its development with a donation:
**[paypal.me/Noa3Donation](https://paypal.me/Noa3Donation)**. This donation goes to Noa for the work on this
fork. It does **not** go to the Godot Foundation or to the Godot Engine developers.

Godot Engine itself is developed by the Godot Foundation and its contributors. To support them, use
[Godot's own donation page](https://fund.godotengine.org). In the editor, the Donate button lets you choose
between the two.

## Licence and credits

- GodotN contains the Godot Engine, which is **MIT-licensed** and was started by Juan Linietsky and Ariel Manzur
  and is developed by the [Godot Foundation](https://godot.foundation/) and its
  [contributors](AUTHORS.md). All of upstream's licences and copyright notices are kept
  ([LICENSE.txt](LICENSE.txt), [COPYRIGHT.txt](COPYRIGHT.txt)). GodotN is **not endorsed by, or affiliated with,
  the Godot Foundation**, and "Godot" is their trademark; GodotN uses the name as the name of an unofficial fork.
- Material newly written for GodotN is under the additional terms in [LICENSE-NOA.md](LICENSE-NOA.md): you may
  use, copy and modify it, but it must not be used to train AI models. Making games with GodotN, with or without
  AI tools, is explicitly allowed and puts no obligation on your games. The terms are a **draft that has not been
  reviewed by a lawyer.** Because of that clause the new parts are source-available, not OSI "open source".
- Third-party code keeps its own licence: for example [Blazium](https://github.com/blazium-games/blazium) modules
  (MIT), the [NVIDIA RTX path tracer](https://github.com/NVIDIA-RTX/godot) (MIT), meshoptimizer (MIT), and
  [Material Maker](https://github.com/RodZill4/material-maker) graphs (MIT). The full list is in
  [COPYRIGHT.txt](COPYRIGHT.txt).
- The cat-head logo and the gold colours were drawn for GodotN. The outlined "Game engine" tagline comes from the
  Godot logo by Andrea Calabr&oacute; (CC BY 4.0). See [misc/logo/LICENSE.txt](misc/logo/LICENSE.txt).
