# Particle systems and Unity particle effects

Goal: effects from Unity projects look right in GodotN, new effects are just as easy to build, and everything runs as fast as possible. We do not build a second particle system. Unity's built-in system (Shuriken, "Particle System") is mapped onto `GPUParticles3D` and `ParticleProcessMaterial`. What Godot cannot do goes into the particle material or into a small node. The material generates its shader only from what is switched on, so unused parts cost nothing. The VFX Graph (GPU, Unity 6) is a separate step (see `VFX_GRAPH_STUDIE.md`).

Sources: the Unity manual (module documentation) and our own measurements. No Unity code, nothing from Unity binaries.

## Conversion (applies to import and to building by hand)

- **Z axis:** Unity is left-handed, Godot right-handed. The import mirrors Z. The axis along which Unity's shapes (cone, edge, rectangle ...) radiate is `+Z`; in Godot that is local **`-Z`** (the "look direction", as on `Camera3D`). Unity's default rotation `(-90, 0, 0)` ("up") is therefore taken over without a special case.
- **Gravity:** `Gravity Modifier × Physics.gravity` becomes `gravity = Vector3(0, -9.81 × Modifier, 0)` (world direction, not local).
- **Simulation space:** `Local` is `local_coords = true`, `World` is `false`. `Custom` does not exist (the import report says so).
- **Units:** angles in degrees, as in Godot. Unity's `Start Size` is the edge length of the quad: the quad in `draw_pass_1` must be 1 × 1 for the size to match.

## Module table

Column "State": **yes** = same result, **close** = similar (differences in the last column), **missing** = does not exist.

| Unity module / value | GodotN | State | Note |
|---|---|---|---|
| Main: Duration, Looping, Start Delay | `ParticleSystem3D`: `duration`, `looping`, `start_delay` | yes | |
| Main: Prewarm | `ParticleSystem3D.prewarm` | close | only when the engine emits by itself (no bursts) |
| Main: Start Lifetime (constant) | `lifetime` | yes | |
| Main: Start Lifetime (two constants) | `lifetime_randomness` | yes | |
| Main: Start Lifetime (curves) | - | close | mean value; the import reports it |
| Main: Start Speed (constant / two constants) | `initial_velocity_min/max` | yes | |
| Main: Start Size (also 3D) | `scale_min/max`, `use_scale_3d` | yes | |
| Main: Start Rotation (also 3D) | `angle_min/max`, `use_rotation_3d` | yes | |
| Main: Start Color (constant, two colours, gradient) | `color`, `color_initial_ramp` | yes | |
| Main: Gravity Modifier | `gravity` | yes | |
| Main: Simulation Space Local / World | `local_coords` | yes | |
| Main: Simulation Space Custom | - | missing | rare |
| Main: Simulation Speed | `speed_scale` | yes | |
| Main: Max Particles | `ParticleSystem3D.max_particles` | yes | reserves only what is needed |
| Main: Play On Awake, Stop Action | `ParticleSystem3D.play_on_awake`, signal `finished`; `Play/Stop/Pause/Clear/Emit` | close | Stop Action (Destroy/Disable) missing: react to `finished` |
| Main: Culling Mode | `visibility_aabb`; the engine pauses invisible systems by itself | close | "catch-up" (Unity's "Pause and Catch-up") missing |
| Emission: Rate over Time | `ParticleSystem3D.rate_over_time` | close | fixed rate; a curve over the duration is missing (see spawn section) |
| Emission: Bursts (time, count, cycles, interval, probability) | `ParticleSystem3D.bursts` (`ParticleBurst`) | yes | |
| Emission: Rate over Distance | `ParticleSystem3D.rate_over_distance` | close | bundled per frame, not spread along the path |
| Shape: Sphere | `EMISSION_SHAPE_SPHERE` + `particle_flag_direction_from_shape` | yes | direction from the shape |
| Shape: Hemisphere | `EMISSION_SHAPE_HEMISPHERE` | yes | |
| Shape: Cone (Base / Volume, Angle, Radius, Length, Arc, Thickness) | `EMISSION_SHAPE_CONE` | yes | length 0 = Base |
| Shape: Box, Rectangle | `EMISSION_SHAPE_BOX`, `EMISSION_SHAPE_RECTANGLE` | yes | box volume only |
| Shape: Circle (Radius, Arc, Thickness) | `EMISSION_SHAPE_CIRCLE` | yes | arc mode "Random" only |
| Shape: Edge | `EMISSION_SHAPE_EDGE` | yes | direction `-Z` (Unity's direction is not explicitly documented in the manual) |
| Shape: Donut | - | missing | rare |
| Shape: Mesh, MeshRenderer, SkinnedMeshRenderer, Sprite | `EMISSION_SHAPE_POINTS` / `DIRECTED_POINTS` | close | the import bakes points from the mesh |
| Shape: Randomize Direction, Spherize Direction, Randomize Position | `emission_randomize_direction`, `emission_spherize_direction`, `emission_randomize_position` | yes | |
| Velocity over Lifetime: Linear (X, Y, Z, Local / World) | `directional_velocity_curve` | yes | |
| Velocity over Lifetime: Orbital, Radial | `orbit_velocity`, `radial_velocity` | close | |
| Velocity over Lifetime: Speed Modifier | `speed_modifier_curve` | yes | |
| Limit Velocity over Lifetime | `velocity_limit_curve` (upper bound of the speed), `damping` | close | Unity's "Dampen" and per-axis limits are missing |
| Inherit Velocity | `inherit_velocity_ratio` | close | constant only |
| Lifetime by Emitter Speed | - | missing | rare |
| Force over Lifetime (X/Y/Z, Local/World) | `force_curve`, `force_scale`, `particle_flag_force_local_space` | yes | "Randomize" missing |
| Color over Lifetime | `color_ramp` | yes | |
| Color by Speed | `color_by_speed_ramp`, `color_by_speed_range` | yes | |
| Size over Lifetime | `scale_curve` (also XYZ) | yes | |
| Size by Speed | `scale_over_velocity` | close | |
| Rotation over Lifetime | `angular_velocity` + curve | yes | |
| Rotation by Speed | `rotation_by_speed_curve`, `rotation_by_speed_range` | yes | |
| External Forces (Wind Zones) | - | missing | check the wind kit package |
| Noise (Strength, Frequency, Scroll, Damping, Octaves) | `noise_*` (and the older `turbulence_*`) | close | our own calculation (value noise); Unity's exact formula is not documented. Remap, Quality, strength curve, rotation/size amount missing |
| Collision: Planes / World | `GPUParticlesCollision3D` (SDF, heightfield, box, sphere) | close | no physics bodies; bounce and dampen: yes |
| Collision: Lifetime Loss, Kill | `collision_mode` (hide on contact) | close | |
| Triggers | - | missing | |
| Sub Emitters (Birth, Collision, Death) | `sub_emitter_*` | close | Manual and "Inherit" missing |
| Texture Sheet Animation: Grid, Whole Sheet | `anim_speed`, `anim_offset`, `particles_anim_h_frames` in the material | close | the import converts cycles |
| Texture Sheet Animation: Single Row, Random Row | `anim_row_mode`, `anim_rows`, `anim_row` | yes | |
| Lights | - | missing | rare and expensive |
| Trails (Ratio, Lifetime, Width, Color) | `trail_enabled`, `trail_lifetime`, ribbon/tube mesh | close | |
| Custom Data | - | missing | `userdata` |
| Renderer: Billboard, Mesh | `draw_pass_1`, `BILLBOARD_PARTICLES` | yes | |
| Renderer: Stretched Billboard (Length Scale, Speed Scale) | `particle_flag_stretch_to_velocity`, `stretch_length_scale`, `stretch_speed_scale` + `transform_align = Z_BILLBOARD_Y_TO_VELOCITY` | yes | material without billboard mode |
| Renderer: Horizontal / Vertical Billboard | `QuadMesh.orientation = FACE_Y` / `BILLBOARD_FIXED_Y` | yes | |
| Renderer: Sort Mode, Min/Max Size, Pivot, Flip | `draw_order` | close | the rest is missing |
| Renderer: Material, Cast/Receive Shadows | material, `GeometryInstance3D` | yes | |

## Emission shapes

The particle material has five extra shapes (cone, hemisphere, circle, edge, rectangle) and the switch `particle_flag_direction_from_shape`. In Unity the shape determines the start direction (sphere: outward, cone: within the opening angle, box: straight ahead). Godot's `direction` and `spread` then no longer apply; the start speed (`initial_velocity_min/max`) stays. In addition there are `emission_randomize_direction`, `emission_spherize_direction` and `emission_randomize_position`, as in Unity's Shape module.

Existing projects do not change: all new values are off, the old shapes are calculated differently only when the switch is on, and the random order of the old shapes stays the same (old save games with a fixed seed look the same). The shader contains the new code only when a new shape or the switch is chosen.

Test: `tests/unity_particles/shapes_test.gd` renders every new shape from the side (the command is in the file header) and saves an image.

## Modules in the material

In `ParticleProcessMaterial`, group "Unity Modules": Force over Lifetime, Speed Modifier, Color by Speed, Rotation by Speed, Noise, texture sheet rows and stretched billboard. All are off until something is set; the shader contains their code only when they are used (one bit each in the shader key; the structure stays under 64 bits).

Important for building by hand and for the import:
- **Curves need the right value range.** `Curve` clamps to `min_value`/`max_value` (default 0 to 1). A force of 4 m/s² or 720 degrees/s needs `max_value = 4` or `720`, otherwise it is cut off at 1. The import sets the range from the Unity curves.
- **Stretched billboard** needs `GPUParticles3D.transform_align = Z_BILLBOARD_Y_TO_VELOCITY` and a material without billboard mode (the engine turns the quad toward the camera and along the velocity; the particle material provides the length).
- **Texture sheet rows:** `anim_rows` must equal the material's `particles_anim_v_frames`.

Test: `tests/unity_particles/modules_test.gd` (twelve cells, each with one module and its counterpart without).

## `ParticleSystem3D`

A node in the module `particle_system` (`module_particle_system_enabled=no` turns it off): a `GPUParticles3D` that drives the timeline of the Unity system. The look still comes from the particle material; the node decides **when** to emit.

- **Two paths:** without bursts and without `rate_over_distance` the engine emits by itself (evenly, `rate_over_time` per second, the cheapest path). With bursts, `rate_over_distance` or after `emit()`, the node emits every particle itself with `emit_particle()`. The engine's own emission is then off: Godot switches it off at the first `emit_particle()` anyway and clears all particles; both at once is not possible.
- **Space:** `amount` is estimated from rate, bursts and `lifetime` (at most `max_particles`). `lifetime` must be the longest lifetime; shorter ones come from `lifetime_randomness` on the material.
- **Compatibility renderer (OpenGL):** cannot emit particles by hand. There the node runs bursts through the engine emission: a single, non-looping burst becomes `one_shot` + `explosiveness 1` (time = `start_delay` + burst time); all other bursts are spread evenly over the loop as an extra rate (right amount, not the right moment). `rate_over_distance` and `emit()` do nothing there; the node warns in the editor and once at runtime.
- **Hidden from `GPUParticles3D`:** `emitting`, `amount`, `amount_ratio`, `one_shot`, `explosiveness`, `preprocess` (they belong to the timeline).
- **API like Unity:** `play()`, `stop(behavior)`, `pause()`, `clear()`, `emit(count)`, `is_playing()`, `is_paused()`, `is_stopped()`; signal `finished` when, after the end of a non-looping system, all particles are gone. `pause()` sets `speed_scale` to 0 until `play()` continues.
- **Editor preview:** `edit_preview` runs the system in the editor and restarts it on every change. The playback buttons of the `GPUParticles3D` toolbar do not act on this node's timeline (there is no toolbar of its own yet).

Test: `tests/unity_particles/timeline_test.gd` (rate, single burst, three bursts with cycles, rate over distance, start delay, `emit()`).

### Spawn (loop, delays, variable rate)

`ParticleSystem3D` uses the terms of the spawn context of Unity's VFX Graph (loop duration, loop count, delay before/after loop, variable spawn rate):

| Property | Effect |
|---|---|
| `loop_count` | Number of loops, then the system stops (`finished` comes after the last lifetime). 0 = endless. |
| `delay_before_loop`, `delay_after_loop` | Pause before and after each loop in which nothing is emitted. `start_delay` stays the one-off wait after `play()`. |
| `rate_curve` | Factor on `rate_over_time` over the time of the loop (x 0 to 1). Variable spawn rate. |

The engine emission is switched off during the pauses and on again afterwards, so pauses and loop count need no manual mode. Only the curve does (the engine cannot change the rate). Compatibility renderer: the curve is replaced by its mean (warning in the inspector). Test: `tests/unity_particles/spawn_test.gd` counts particle pixels (pause without particles, later rate over 3 times the early one, loop count 2 ends after about 1.8 s). There is no spawn tab in the shader editor: the fields are in the inspector of `ParticleSystem3D`, where the timeline lives.

## Performance

Measured first, then built. The cloud has only a software GPU (lavapipe): absolute frame times there say nothing about a real graphics card; ratios, draw calls and the renderer's CPU time are reliable. Tools: `tests/unity_particles/bench_many.gd` (many systems) and `bench_spawn.gd` (spawn effects often).

| Measurement | Result |
|---|---|
| 300 systems (20 particles each) in view | 300 draw calls |
| the same 300 systems out of view | 0 draw calls, frame time as without systems |
| 1000 `ParticleSystem3D` (timeline, bursts) out of view | not measurably more than without (frame time 7 vs 8 ms) |
| 300 systems visible, bursts emitted by hand vs engine emission | about 30 % more frame time (software GPU, indicative only) |
| 6 effects per frame (3 systems each) created and freed after 1.2 s | renderer CPU time 3.25 ms per frame |
| the same load through `ParticlePool` | 0.51 ms per frame (about 6 times less) |

**What the engine already does:** systems out of view and finished systems are not computed (the renderer requests computation only for visible instances and skips inactive ones). This is Unity's "Culling Mode"; it does not need to be rebuilt. "GPU where possible" also applies: `ParticleSystem3D` and the import create `GPUParticles3D`; CPU particles remain for scripts that read particles.

**`ParticlePool`** (module `particle_system`): keeps instances of an effect scene ready, `spawn(transform)` starts one, finished effects return by themselves, `release()` and `auto_release_time` for endless effects; when the pool is full, the oldest instance is reused. Test: `tests/unity_particles/pool_test.gd` (no window).

**Deliberately not built:**
- *Merging draw calls:* every system has its own buffers and its own compute step; merging would mean rebuilding the particle part of the renderer. Not measurable without a real graphics card, so measure on a PC first (`bench_many.gd`, `--count=1000`), then decide.
- *Distance levels (fewer particles far away):* cannot be shown without a GPU measurement.
- *Discarding hand-emitted particles out of view:* tried (visibility notifier on the node), no visible difference in the test, dropped.

## Import

The import reads `.unity`/`.prefab` files (`ParticleSystem`, `ParticleSystemRenderer`), bakes curves and gradients into textures and lists the rest in the import report. It builds on `modules/unity_import`; see `UNITY_PARTICLES_IMPORT.md`.
