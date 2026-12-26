# Fluid Kit

Liquids that flow, splash, fill containers and push things around, in **3D and 2D**, simulated on the graphics card.
An optional package of Godot-Noa: nothing is installed into a project until you pick it in the package manager.

- `FluidVolume3D` / `FluidVolume2D`: a box (rectangle) of space with a liquid in it.
- `FluidSettings`: how a liquid behaves and looks. Presets: **water, oil, blood, slime, lava**.
- `FluidEmitter3D` / `FluidEmitter2D`: a tap (jet) or a block that fills a shape.
- `FluidDrain3D` / `FluidDrain2D`: a place where the liquid disappears.
- `FluidCollider3D` / `FluidCollider2D`: glass, floor, balls, boats. With a `RigidBody` set as `body` the body
  floats, is pushed by waves and sinks when it is heavy.

Smoke and fire are not part of this (see the volumetric light and smoke nodes of the engine); lakes, rivers and seas
are cheaper and better as `BBWater`. This package is for liquid you pour, splash and fill with.

## Quick start (3D)

1. Enable the plugin in *Project Settings > Plugins* (it only registers the package).
2. Add a `FluidVolume3D` (its box is where the liquid lives), pick a preset in `settings`.
3. Add a `FluidEmitter3D` below it (a jet along its -Z axis) or a box emitter that fills a shape once.
4. Add `FluidCollider3D` nodes for what the liquid must not enter: a floor (`PLANE`), a glass (`BOX` with role
   `CONTAINER` keeps the liquid *inside*), or `CollisionShape3D` children (boxes, spheres, capsules, cylinders, planes).
5. Run. For a floating object put the `FluidCollider3D` below the `RigidBody3D` and set `body`.

2D works the same with the `...2D` nodes; sizes are pixels, the liquid is drawn as one smooth shape.

Demos: `res://addons/fluid_kit/demo/fluid_demo.tscn` (glass, dam break, slime, lava, blood, floating box, quality levels)
and `fluid_demo_2d.tscn` (a small puzzle: fill the tank to the line).

## How it works

Position based fluids (Macklin and Müller, 2013), written new for this package: every step the particles move with
gravity, are pushed apart where the liquid is compressed (a density constraint, solved a few times per step) and are
pushed out of colliders; the new velocity is the distance they really moved. Then neighboring particles share their
velocity (viscosity) and pull on each other (cohesion). Two and three dimensions use the same code.

- Neighbors are found with a grid (cell = kernel radius, 32 slots per cell, no sorting), all on the GPU in compute
  shaders (`shaders/*.glsl`). Nothing but the force on the colliders is read back.
- The 3D surface: the particles are summed into a smooth density field (3D texture); the drawing shader marches a ray
  through it, so lights, reflections and the sky are the engine's own. Refraction and colour use the thickness.
- The 2D surface: every particle adds a soft blob into a picture, a second pass cuts it at a threshold and lights the
  edge (metaballs).
- Buoyancy comes out of the simulation: the collider is pushed out of the liquid's way and the impulse of every push
  is summed per collider (integers, atomic) and handed to the `RigidBody` as force and torque. It arrives one or two
  frames late; no impulse is lost.

## Limits

- Needs compute shaders: **Forward+ or Mobile renderer** (Vulkan, Direct3D 12, Metal). With the Compatibility renderer
  and without a window the nodes fall back to the **CPU solver** in script: a few hundred particles (1200 in 3D, 1500
  in 2D at most), shown as spheres (3D) or blobs (2D). It is meant for small effects and puzzles. In an exported game
  on Linux or Windows (with native functions on, `gdscript/native_functions`) the CPU solver runs as native code, about
  12 times faster (3072 particles: 670 ms to 55 ms per frame in a test); in the editor it runs as script.
- The box does not rotate or scale. Move it with its position.
- Colliders are simple shapes (box, sphere, capsule, cylinder, plane). Other `CollisionShape` types count as their
  bounding box. Triangle meshes and terrain are not colliders yet; put boxes or a plane there.
- At most 64 collider shapes per volume. Colliders further away than the box are left out.
- Particles: the budget is `max_particles` per volume; when it is full the oldest are replaced. A cubic meter of water
  needs (1 / spacing)³ particles: 125 000 at 2 cm. Smaller particles are much more expensive (cost ∝ 1 / spacing³).
- Floating accuracy: a box floats within about 30 % of the right depth at 2 cm particles (it sits a little deep); finer
  particles come closer.
- The liquid does not mix (one `FluidSettings` per volume), does not freeze or evaporate, and 2D liquids ignore 2D lights.
- No surface waves for big water: use `BBWater` for lakes and seas.

## Quality levels (`quality` of the volume)

| level | steps per frame × solver iterations | surface voxel | ray steps |
| --- | --- | --- | --- |
| low | 1 × 2 | 1.25 particles | 48 |
| medium | 2 × 3 | 1.0 | 72 |
| high | 2 × 4 | 0.8 | 110 |
| ultra | 3 × 5 | 0.6 | 160 |

Quality can be switched at runtime (`volume.quality = ...; volume.rebuild()`), for example from the game's graphics menu.
The particle count (`max_particles`) and `particle_spacing` of the settings are the main speed controls.

## Settings

`FluidSettings` has: `density` (kg/m³, decides floating), `particle_spacing`, `viscosity` (0 thin, 1 honey), `cohesion`
(stickiness, surface tension), `wall_friction`, `damping`, `gravity_scale`, the look (`color`, `deep_color`, `absorption`,
`refraction`, `roughness`, `foam`, `opacity`, `glow_color`/`glow_energy` for lava) and `max_speed`. The 2D values have
their own numbers (`density_2d`, `particle_spacing_2d`) because a 2D world is measured in pixels.

## Tests

```
godot --headless --path misc/noa/packages/fluid_kit -s tests/run.gd                                        # CPU solver
godot --path misc/noa/packages/fluid_kit --rendering-method forward_plus -s tests/run.gd                   # and GPU solver
godot --headless --path misc/noa/packages/fluid_kit -s tests/solver_reference.gd -- time                  # speed of the CPU solver
```

Checks: the floor carries exactly the weight of the water, the volume is kept, the water comes to rest, slime spreads
less than water, drains and emitters work, a light box floats and a heavy one sinks.

## Sources and license

Method: M. Macklin and M. Müller, *Position Based Fluids*, ACM Transactions on Graphics 32(4), 2013, and the kernel
functions of Müller et al. (2003); both are published methods, the code here is written new and contains nothing from
other implementations. See `LICENSE.md`.
