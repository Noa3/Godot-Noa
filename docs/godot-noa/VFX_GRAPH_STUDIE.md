# VFX Graph: what fits the graph editor?

A study, no code. Goal: take over as much of Unity's VFX Graph (particle effects as a graph, on the GPU) as fits our graph editor (`VisualShader` with the particle functions, graph handling from PR 198/212).

**Sources and limits.** The Unity manual pages on the contexts, Set Position (Cone), Velocity from Direction & Speed (Spherical), Conform to Sphere, Collision Shape and Kill Shape have been read (read access through web search). **Not** all pages were read: the table below is otherwise put together from the structure, and only Spawn, Initialize, Update and the named blocks are checked against the manual. The spawn context there has Loop Duration, Loop Count, Delay Before Loop and Delay After Loop; blocks write attributes with a composition mode (Set, Add, Multiply, Blend). For Conform to Sphere the manual gives no formula. No Unity code, no decompilation.

**Built since the study:** step 2 as ten nodes (`VFX_GRAPH_BLOECKE.md`); step 1 as an extension of `ParticleSystem3D` (loop count, pauses, rate curve, see `UNITY_PARTICLES.md`, section Spawn) instead of its own tab in the shader editor.

## Structure of the VFX Graph and what Godot has

| VFX Graph | GodotN today | Fits? |
| --- | --- | --- |
| **System** of contexts Spawn → Initialize → Update → Output | `GPUParticles3D` with particle shader: functions Start (Initialize), Process (Update), Collide, plus the draw pass (Output); timeline in `ParticleSystem3D` | yes, as a structure |
| **Spawn**: Constant Rate, Periodic Burst, Single Burst, Variable Rate, delay | `ParticleSystem3D`: `rate_over_time`, `bursts`, `start_delay`, `duration`, `emit()` | yes for the fixed kinds; "Variable Rate" only through the rate curve; no spawn graph |
| Spawn events from outside (`SendEvent`, Start/Stop) | `play()`, `stop()`, `emit(n)` | yes |
| **Initialize**: Capacity, Bounds, Set Position (shape), Set Velocity, Set Lifetime, Set Color/Size/Angle | `amount`, `visibility_aabb`, start function of the particle shader, emission shapes, material values | yes; the blocks themselves (e.g. "Set Position Shape: Cone") exist as nodes only in part |
| **Update**: Gravity, Drag (Linear Drag), Turbulence, Force, Conform to Sphere/Signed Distance Field, Age/Kill | process function; force nodes (Turbulence, Drag, Vortex, Attract, Age); material: gravity, damping, turbulence, force curve | mostly; "Conform to SDF" missing |
| Collision (Plane, Sphere, Box, Depth Buffer, SDF) | particle colliders (box, sphere, SDF, heightfield) on `GPUParticles3D`; collision function in the shader | shapes yes, **depth buffer** missing |
| **Output**: Quad, Mesh, Point, Strip, Decal, Distortion, lit variants | draw pass with quad or mesh, billboard and stretch modes, lighting through the standard material; distortion through a post-process shader | quad/mesh/lit yes; **strip** and decal output missing, point only as a small quad |
| **Attributes** (position, velocity, age, lifetime, color, size, angle, alive, seed, particleId, custom) | shader inputs `TRANSFORM`, `VELOCITY`, `COLOR`, `CUSTOM` (4 values), `USERDATA1–6` (4 values each), `ACTIVE`, `NUMBER`, `INDEX` | yes; custom attributes go up to about 28 numbers, Unity has no fixed limit |
| **Operators** (maths, noise, sample curve/gradient, random, textures, transforms) | `VisualShader` nodes: maths, noise, curve/gradient texture, random (`ParticleRandomness`), textures | yes, in essence |
| **Point Cache**, position from mesh/skinned mesh/texture | `emission_point_texture`, `ParticleMeshEmitter`; skinned mesh missing | mesh/texture yes, skinned no |
| **GPU Event** (particle creates particles: on death, collision, rate) | sub-emitter on `GPUParticles3D` (at end, collision, start, rate) | yes |
| **Exposed Properties** (blackboard) | shader parameters (`uniform`), settable on the material; graph blackboard | yes |
| **Subgraphs** and block subgraphs | groups/notes in the graph editor; real sub-diagrams as nodes only through `VisualShaderNodeCustom`/expression | partly |
| **Several systems in one effect**, systems exchange data | several nodes in the tree; **no** reading of other particle buffers | grouping yes, data exchange no |
| Sorting, culling, bounds modes, fixed time step, prewarm, simulation space | `sort` options of the draw pass, engine culling, `visibility_aabb`, `fixed_fps`, `prewarm`, `local_coords` | yes |
| Shader graph as output material | `VisualShader` as material | yes |
| Visual Effect Asset (`.vfx`) and component | `.tscn` with `GPUParticles3D`/`ParticleSystem3D`; import see below | format would have to be read anew |

## Assessment

By our estimate (not measured, only inferred from the structure), the larger part of the usual effects (fire, smoke, sparks, magic aura, rain, dust, explosions) needs only Spawn, Initialize, Update and a quad or mesh output. That is covered by `VisualShader` (Start/Process), `ParticleSystem3D` and the new shapes and modules; the graph editor exists. What does **not** fit or has yet to be built:

1. **Strips** (ribbons drawn between particles, e.g. lightning, tails, magic trails). Godot has only per-particle trail meshes (`RibbonTrailMesh`, `TubeTrailMesh`), no free strips. See below.
2. **Particles reading other systems**, and systems as input for each other. Godot encapsulates every buffer.
3. **Signed distance fields** as a force ("Conform to SDF") and a tool to compute them (SDF baker).
4. **Depth-buffer collision** (particles bounce off what the camera sees).
5. **Spawn as a graph** (variable rate, nested timelines): today only fixed kinds.
6. **Block library**: the many ready-made blocks ("Set Position: Cone", "Orient: Face Camera", "Kill Sphere" …) exist as single nodes only in part.
7. **Sub-diagrams** as their own node.
8. More than about 28 custom attributes, and skinned-mesh positions.

## Proposal (small steps, each usable on its own)

No second, separate editor: the graph editor with the contexts Start/Process/Collide gets the VFX vocabulary on top.

1. **Spawn tab** in the particle graph that shows and writes the fields of `ParticleSystem3D` (rate, bursts, delay, duration) as blocks. Small.
2. **Block library** as nodes for Start and Process (position shapes, "Set Velocity from Direction", conform, orient, kill volume, turbulence and others), findable by Unity's names in the search popup. Medium effort, biggest benefit.
3. **Context view**: Start/Process/Output as stacked boxes like in the VFX Graph instead of tabs. Pure interface, later.
4. **Sub-diagrams** as nodes (also for block groups).
5. **Import `.vfx`** (Unity text file, like `.asset`): only simple graphs (spawn, initialize, update, quad/mesh output, usual operators), the rest in the report. Only after step 2, and verifiable only on a real file.
6. **Strips** as a project of their own (new draw type in the renderer), only if needed.

SDF force, depth-buffer collision and data exchange between systems: do not plan until a project needs them.

## Strips and `.vfx` import

**Strips: already covered, build nothing new.** Godot has two things that together replace Unity's strips and Trail Renderer:

- *Particle trails* in `GPUParticles3D` (`trail_enabled`, `trail_lifetime`, draw pass `RibbonTrailMesh` or `TubeTrailMesh`): every particle pulls a ribbon behind it. This corresponds to the VFX Graph output "Particle Strip" and the Particle System's Trails module. It works with `ParticleSystem3D` (which inherits from `GPUParticles3D`) and with the blocks; the trail follows the motion that the blocks produce.
- `Trail3D` (upstream, `scene/3d/trail_3d.h`): a trail behind a moving node, with width curve, colour gradient, length or lifetime. This corresponds to the Trail Renderer.

What remains are differences, not gaps in the renderer: a strip in Unity has attributes per strip (`stripIndex`, `particleIndexInStrip`) and its own spawn rules per strip, which do not exist here. In Godot the trail mesh replaces the particle mesh (Unity usually draws the particle as well). The Trails module of the Unity particle import is covered in `UNITY_PARTICLES_IMPORT.md`.

**Importing `.vfx`: not realistic at the moment.** The file is text generated by Unity with many nested objects (contexts, blocks, operators, slots). To our knowledge this structure is not documented and changes with the version of the VFX Graph package. Without decompilation and without the package code (licence), it could only be derived from real example files, and we have none. Unity's graph also has operators, curves, gradients, sub-diagrams and events that partly do not fit our nodes at all. This assessment is **not checked against a file**. A sensible start would be a small effect of your own exported from Unity (only spawn, initialize, update, quad output); then we can say whether an import is worth it for that subset. Until then, the way is to rebuild the effect in GodotN with the blocks.
