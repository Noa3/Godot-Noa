# Building particles visually

Goal: fire, smoke, sparks and magic can be built in the visual shader editor, without writing GLSL and without script.

## What Godot already does (checked against the code, 4.9-dev)

- **Particle shaders in the VisualShader editor** (`shader_type particles`): functions Start, Process, Collide, plus "Custom" variants. Nodes: box, ring, sphere and mesh emitters, cone velocity, acceleration (linear, radial, tangential), random, rotate around axis, emit (sub-emitter), output with position, colour, velocity, custom data, transform.
- **Outside the graph**, `ParticleProcessMaterial` already offers turbulence, attractors, collision, sub-emitters, trails and curves. These are checkboxes, not building blocks, and cannot be mixed or extended.
- **World nodes**: `GPUParticlesAttractor*` and `GPUParticlesCollision*` (box, sphere, SDF, height field); collision and attractor force are readable in the particle shader as `COLLIDED`, `COLLISION_NORMAL`, `ATTRACTOR_FORCE`.
- **Rendering**: one mesh per particle with a normal spatial shader (`INSTANCE_CUSTOM`), including billboards and trails.

## What was missing

| Gap | Effect |
|---|---|
| No noise or turbulence node (only random) | Smoke, flames and magic look rigid; users must wire texture noise awkwardly |
| No force building blocks (friction, vortex, point attraction, wind) | Every force has to be built from math nodes |
| No "over lifetime" building blocks | Colour, size and opacity over age work only through a hand-built `CUSTOM` setup |
| No particle preview in the shader editor ("Preview is not available") | You build blind and switch between windows |
| No templates (fire, smoke, sparks, dust, magic) | The start is a blank page |
| No bundled effect asset (particle shader, rendering, exposed parameters) | One effect consists of 3 to 4 resources |
| No spawn context (rate, burst, period) in the graph | Spawn lives in node properties |

## What exists now

- **Force nodes** in the Process graph (menu "Particles/Forces"): `ParticleTurbulence`, `ParticleDrag`, `ParticleVortex`, `ParticleAttractPoint`. Each outputs a force vector that is multiplied by delta and added to the velocity. `ParticleAge` gives the age 0 to 1 and "alive" for the Active port, resets on restart and uses `CUSTOM.y`. `ParticleOverLife` gives colour, opacity and size over age. They run in the existing particle shader, with no new shader system.
- **Preview in the shader editor:** the preview window on the right plays a particle shader live (a small particle system with a soft round sprite, colour from `COLOR`) and restarts as soon as the shader changes. This also applies to the preview of a `ShaderMaterial` with a particle shader in the inspector.
- **Effect assets**, in the module `particle_effects` (can be disabled: `module_particle_effects_enabled=no`):
  - `ParticleEffectEmitter` (resource): one emitter with process material (particle shader), mesh, amount, lifetime, burst, position.
  - `ParticleEffect` (resource): several emitters as one asset. In the inspector, "Load Template" loads fire, smoke, sparks or campfire (flames + smoke + sparks) as a starting point; the same through `ParticleEffect.create_from_template()`.
  - `ParticleEffect3D` (node): plays an asset (one `GPUParticles3D` per emitter as internal children, also in the editor), `play()`, `stop()`, `restart()`, signal `finished`. The shader parameters appear in the inspector under "Parameters" and can be set with `set_parameter("speed", 2.0)`. Each node gets its own copy of the material when set, so shared assets do not affect each other.
  - The templates are VisualShader graphs (emitter, cone velocity, random, age, turbulence, drag, force, `ParticleOverLife`) and can be opened in the shader editor. Common parameters: `speed`, `turbulence`, `force`, `start_color`, `end_color`, `opacity`. The textures (flame, smoke puff, spark) are generated in code; no files are included.
  - Without the `visual_shader` module there are no templates (the asset and the node still work).
- The billboard material of the templates needs "Billboard Keep Scale", otherwise it ignores the size from the shader.
- Tested with software Vulkan only: the graph compiles, turbulence bends the stream, particles end and restart. Not tested on a real GPU, and not in the Compatibility renderer.

Not built: collision against the depth buffer as a building block, ribbon trails, GPU events.

## Limits

- Particle shaders run on Forward+, Mobile and Compatibility (GLES3). The new nodes are pure shader math and apply to all three.
- The number of particles and the cost stay the game's responsibility; the templates are deliberately economical.
