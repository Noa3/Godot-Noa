# Frame Debugger

Shows what the renderer does in **one** frame: all render passes, compute passes and draw calls, and for each draw call the reason why it could not be merged with the one before.

The debugger tab has a second page, **Culling**: it shows why objects were not drawn (distance, frustum, too small, occluded, room), draws the boxes of hidden objects in colour, freezes the culling camera and shows the occlusion buffer. See [CULLING_VIEW.md](CULLING_VIEW.md). It works with every renderer; the draw call page below needs Forward+ or Mobile.

## Usage

1. Start the game from the editor (Forward+ or Mobile).
2. In the debugger, open the **Frame Debugger** tab and press **Capture Frame**. By default the game is paused for this so the image stays the same (**Resume Game** continues it).
3. On the left are the passes, below them their draw calls (passes with more than 24 entries are collapsed). Columns: shader, vertices, indices, instances, primitives, reason. On the right a text explains the selected entry.
4. Clicking a pass shows at the top right the **image of the render target directly after this pass**; clicking a draw call shows the image **directly after this draw call** (the draw calls of the pass that follow are left out for this). This shows which draw call draws what. Depth targets (depth pre-pass, shadows) appear as greyscale.

The reasons, checked in this order:

| Reason | Meaning |
|---|---|
| First draw call of the pass | Start of a pass |
| Different shader / different render state | Blending, depth test or culling differ |
| Different uniform set 0 to 3 | Scene, pass, transforms, material (in the 3D scene passes of Forward+ and Mobile) |
| Different mesh / different index buffer | two different meshes |
| Different per-draw values | only push constants (for example instance number) differ |
| Scissor / viewport | a different rectangle |
| Indirect draw | the count comes from the GPU |

The list shows where draw calls can be saved: many entries with "Different uniform set 3" mean many different materials, many with "Different mesh" mean many different meshes.

The images are made by the game re-rendering the next frame, leaving out the later draw calls and reading the render target back at the end of the pass. That is why the game is paused while capturing. Float and 10-bit targets are clamped as linear colours and converted to sRGB (no tonemapping). In debug and editor builds, colour and depth targets also get the flag "copyable" for this (costs nothing measurable; release templates are not affected).

## From a script

Only in the editor and debug builds (the class does not exist in release templates; check `OS.is_debug_build()` first):

```gdscript
FrameDebugger.frame_captured.connect(func(frame: Dictionary): print(frame["steps"].size(), " passes"))
FrameDebugger.request_capture()
```

`FrameDebugger.request_step_image(step, draw_limit)` delivers the image after a step through `step_image_ready`.

The layout of the dictionary is in the class reference (`FrameDebugger`). Handy for tests, for example "never more than 500 draw calls in this scene".

## How it works

- `RenderingDevice` gets an **observer** (`servers/rendering/rendering_device_observer.h`). All calls are inside `#ifdef DEBUG_ENABLED` and check only a pointer on every draw call. In release templates everything is gone.
- The module `frame_debugger` hooks in there, records on request the next fully built frame (labels, render target, draw calls) and sends it packed to the editor. It is built only for the editor and debug templates, not for release.
- Reasons arise from comparing the bindings (pipeline, uniform sets, vertex/index array, push constants, scissor, viewport) between two draw calls in the same pass.
- The editor part is an `EditorDebuggerPlugin` with its own tab.

## Limits

- Only Forward+ and Mobile (everything that runs through `RenderingDevice`). The Compatibility renderer says so in the tab. Counting the GL calls there would be the next step.
- The shader column shows the name of the engine shader (for example `SceneForwardClusteredShaderRD`), not the material or node behind it. Mapping to node and material is a later step.
- There is no image for passes that draw directly into the window, and for targets with MSAA (they cannot be read back; turn MSAA off). In the Mobile renderer several sub-steps (subpasses) belong to one pass; each gets its own image.
- The next frame that is rendered is captured. If the game keeps running, it can differ from the image you currently see. That is why it is paused while capturing.

## Removing the module

`modules/frame_debugger`. With `module_frame_debugger_enabled=no` it is not in the build; `RenderingDevice` stays usable unchanged.

## Test

`tests/frame_debugger` (not headless, Forward+ or Mobile):

```bash
godot --path tests/frame_debugger --rendering-method forward_plus   # and: mobile
# Output: RESULT: PASS (exit code 0) or RESULT: FAIL <reason> (exit code 1); --dump lists everything
```

The scene has five boxes with the same mesh and material (Forward+ merges them into one draw call with 5 instances, Mobile has five draw calls that differ only in the per-draw values) and four spheres with a material each (uniform set 3 differs). Checked in the cloud with software Vulkan (lavapipe), Forward+ and Mobile.
