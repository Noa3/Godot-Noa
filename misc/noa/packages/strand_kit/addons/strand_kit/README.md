# Strand Kit

Ropes, cables and cloth on the `StrandSolver` of the fork. Stretch and bending of a whole rope or yarn are solved at
once in every substep, so a heavy end does not stretch the rope and cloth stays at its size. Experimental (version 0.x).

Needs the `strand_solver` module (on by default in GodotN, `module_strand_solver_enabled=no` removes it). The method is
described in `docs/godot-noa/STRAND_SOLVER.md` of the fork. Speed figures there come from a 4-core cloud container and
still wait for a run on a real PC.

## Nodes

* `StrandRope3D`: a rope, cable or chain drawn as a tube. The start follows `start_node` (or the node itself), the end
  follows `end_node` or hangs free with `end_weight` (a weight in multiples of one segment, 100 is fine). `length`, `segments`, `radius`,
  `stiffness` (bending), `slack` (when `length` is 0 and both ends are attached), wind, ground, `reset(direction)`.
* `StrandCloth3D`: flags, curtains, banners. `size`, `resolution`, `pin` (top edge, top corners, left edge, none),
  `attach_node` to carry the cloth, wind, ground. The cloth hangs in the local XY plane.
* `StrandColliders`: collects `SphereShape3D` and `CapsuleShape3D` from the nodes of the group `strand_colliders`
  (a `CollisionShape3D`, or a body with such children). Both nodes use it; the group is configurable.

Both nodes give you `get_points()` (global positions) to draw the strand yourself, and `get_max_strain()`.

```gdscript
var rope := StrandRope3D.new()
rope.length = 3.0
rope.end_weight = 100.0       # a heavy end that does not stretch it
add_child(rope)
```

## Limits

* One-way coupling: the ends follow their nodes, the rope does not pull on a `RigidBody3D`.
* Fast swings of a heavy end need at least 4 substeps (the default), 8 for very long ropes.
* No twist, no rope against rope or cloth against cloth contact, no tearing. Colliders are spheres and capsules and a
  ground plane; other shapes are ignored with a warning.
* The mesh is rebuilt every physics tick in GDScript, which is fine for dozens of ropes and a few thousand cloth points.
  For many strands use the `StrandSolver` class directly.
* Positions are simulated in global space; with a floating origin move the nodes, not the world.

## Tests and demo

`godot --headless --fixed-fps 60 --path misc/noa/packages/strand_kit -s tests/run.gd` (after one `--import`) runs the
checks. `addons/strand_kit/demo/strand_demo.gd` builds a demo scene from code.
