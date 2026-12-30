# VFX blocks as nodes in the shader editor

The particle graph is the existing VisualShader in particle mode. The blocks are normal nodes and appear in the search window under **Particles → VFX Blocks → Initialize / Update**. Names and ports follow the blocks of Unity's VFX Graph (contexts Initialize and Update), so that people coming from Unity find them again. Background and gaps: `VFX_GRAPH_STUDIE.md`.

## The blocks

| Group | Node (class) | Outputs |
|---|---|---|
| Initialize | Set Position (Sphere), (Cone), (Box), (Circle) | `position`, `direction` |
| Initialize | Velocity from Direction & Speed (Spherical) | `velocity` |
| Update | Conform to Sphere | `velocity` |
| Update | Collision (Plane), Collision (Sphere) | `velocity`, `collided` |
| Update | Kill (Sphere), Kill (Box) | `alive` |
| Update | Gravity, Linear Drag | `velocity` |
| Update | Turbulence | `velocity` |
| Update | Update Age | `age` (0 to 1), `alive` |
| Update | Set Color / Size / Alpha over Life | `color`, `size`, `alpha` |

Classes are named `VisualShaderNodeVFX<Name>`, the base is `VisualShaderNodeVFXBlock`. The nodes are table-driven (one table with ports and GLSL text per block), so another block is about 20 lines.

## Differences from Unity's VFX Graph

- **A node delivers a value, it does not set an attribute.** Unity blocks write an attribute with composition (Set, Add, Multiply, Blend). Here you connect the output to the input of the particle output node (Start or Process) or compute beforehand with math nodes. Add and Multiply are therefore math nodes, not a switch on the block.
- **Unconnected ports with their own value.** For `position` and `velocity` of the Update blocks, the particle's own position and velocity apply as long as nothing is connected. The displayed default value (0) has no effect in that case.
- **Space.** The shader computes in world space as long as `local_coords` is off. Centre, plane and box of the Update blocks are then in world coordinates. The Initialize blocks deliver values relative to the emitter.
- **Collision changes only the velocity.** Godot's process output has no port for the position, so there is no position correction. The particle is reflected as soon as the next step would lead behind the surface. With a large time step the particle therefore bounces slightly early (distance up to velocity times step) but does not sink into the surface: measured with steps of 0.25 s the lowest point was −0.88 m instead of −1 m (`blocks_test`, case "0.25 s steps"). A particle that is created already behind the surface is let through to the front.
- **Kill = `alive` to the Active port.** `alive` is `false` while the particle lies inside the shape (or outside, if `inverted` is on). The Active port kills the particle in Godot.
- **Conform to Sphere is an approximation of its own.** Unity's manual does not state the formula; the parameters (radius, attraction and stick speed, stick distance) carry the same names.
- **Cone axis +Y, circle disc in the XZ plane.** The axes differ from the emission shapes of the process material (there −Z after the importer mirror), because the graph works in particle space.

## Forces and curves over lifetime

- **Gravity** adds `force` (default 0, −9.81, 0) times the time step to the velocity. **Linear Drag** brakes with `drag_coefficient` per second (without Unity's "Use Particle Size" option).
- **Turbulence** pushes with a noise field (value noise, 1 to 4 octaves; `intensity`, `drag`, `frequency`, `roughness`, `lacunarity`, `evolution_speed`). The formula is an approximation of its own. The helper functions come once per shader (`__vfx_turbulence`).
- **Update Age** counts the age in `CUSTOM.y` (0 to 1 over the lifetime) and outputs `alive` for the Active port (Age Particles and Reap Particles in Unity). The channel `CUSTOM.y` is thereby occupied. The Over Life blocks read it as long as `age` has nothing connected; it is better to connect the `age` output.
- **Set Color / Size / Alpha over Life** blend from a start to an end value, `curve_power` bends the blend. So instead of a curve or gradient resource there are two values and an exponent; if you need more, use the output of Update Age and the existing curve or gradient nodes.
- **Scale port in the process output:** Set Size over Life is attached to `Scale` of the process output. This port sets the particle's position to 0 unless the fix from PR 123 is in master (particles then appear at the world origin). The test skips this case without the fix and reports it.

## Test

`tests/vfx_blocks` builds five particle shaders from the nodes and measures the extent of the cloud in the image (Vulkan, lavapipe): sphere + spherical velocity, cone with upward velocity, impact on a plane at y = −1 (lowest point −1.02 m) and a kill box (cloud 2.1 m wide for a 2 m box). Run: `godot --path tests/vfx_blocks -- --out=/tmp/vfx_blocks.png`; at the end it prints `VFX BLOCKS TEST PASSED`.

`blocks2_test` (`--main-scene res://blocks2_test.tscn`) checks the further blocks: Gravity (cloud stays below 1 m), Linear Drag (stops at about 1.3 m instead of 7.5 m), Turbulence (spread in all directions), Size over Life with Update Age (area after half the time under 60 %, then nothing; measured with the fix from PR 123: 3625, 1135, 0 pixels) and Color/Alpha over Life (red falls from 0.98 to 0.60).

**Independent of window size and frame rate:** both tests draw into their own `SubViewport` of fixed size, the particles run with a fixed step (`fixed_fps` 60), and the limits are bounds that follow from the numbers of the case (speed times lifetime, size of the box), not values measured from one image. A cloud's extent is the union of all frames between 2.0 and 3.5 s. Checked in windows of 800x600 and 1024x768.

## Not built

- Spawn context (rate, burst, loops): comes through `ParticleSystem3D`, not a tab of its own in the shader editor.
- More blocks (force with fields, vector-field force, output contexts, orient): the same table, when needed.
- Strips: not rebuilt, see `VFX_GRAPH_STUDIE.md` (section Strips and import).
