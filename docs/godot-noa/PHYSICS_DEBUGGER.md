# Physics debugger

`PhysicsDebugger` (module `physics_debugger`) shows what the physics worlds are doing while a game runs. It is built into the editor and into debug templates only. Release export templates do not contain it, so it costs a shipped game nothing.

![The debug view](images/physics_debugger.png)

## What it shows

- Every collision shape in the 3D and the 2D world, colored by the state of its body:

  | Color | Meaning |
  | --- | --- |
  | blue | static body |
  | cyan | kinematic: `AnimatableBody`, or a rigid body that is frozen |
  | green | awake rigid body |
  | grey | sleeping rigid body |
  | magenta | character body |
  | yellow | trigger (`Area3D` / `Area2D`) |

  A body that falls asleep turns grey, a body that wakes up turns green, so it is easy to see why a stack of crates does or does not settle.
- A line for the velocity of every awake rigid body (how far it travels in `velocity_scale` seconds).
- Counts of the physics objects per kind for both worlds, the active objects, collision pairs and islands of each server, and the time of the physics step.
- Warnings:
  - **Fast bodies without continuous collision detection.** A body that moves more than half of its thinnest shape per physics step can pass through thin walls. The warning names the bodies and their speed.
  - **Jolt body limit.** More bodies than `physics/jolt_physics_3d/limits/max_bodies` allows are not simulated; the warning appears at 90 % of the limit.
  - **Far from the origin.** Bodies more than 8192 m from the origin lose precision in single precision builds.

## How to turn it on

- Project settings: `debug/physics/debugger/enabled` shows it from the first frame. `debug/physics/debugger/toggle_key` is a key code (for example `4194335` for F4; F5 to F8 are used by the editor to run and stop the game, and F9 is often taken by other debug tools) that shows and hides it while the game runs. If neither is set, the debugger is not created and the scene tree is untouched.
- From a script, or in a scene: add a `PhysicsDebugger` node. Check `ClassDB.class_exists("PhysicsDebugger")` first if the same project is exported with release templates.

The node has `enabled`, `show_overlay`, `show_shapes`, `show_velocities` and `velocity_scale`. `get_statistics_3d()`, `get_statistics_2d()` and `get_warnings()` return the numbers and warnings as data, for tests or your own overlay.

## What it does not do

- It does not change the simulation. It only reads the state.
- It does not draw contact points; the engine's `Debug > Visible Collision Shapes` does that and can be combined with this view.
- Concave (triangle mesh) and height map shapes are drawn like any other shape, which can be slow for very large meshes. Use `show_shapes = false` in such scenes and keep the counts and warnings.

## Test

`tools/godot-noa/tests/physics_debugger/check.gd` starts the debugger from the project settings, builds a scene with one body of every kind in 3D and 2D, and checks the counts, that bodies added or removed later are noticed, the fast-body warning, and switching off and on again (19 checks):

```
godot --headless --fixed-fps 60 --path tools/godot-noa/tests/physics_debugger -s check.gd
godot --headless --fixed-fps 60 --physics-engine GodotPhysics3D --path tools/godot-noa/tests/physics_debugger -s check.gd
```

Both print `RESULT: PASS`. With `-- shot` and a window it also saves the picture above to `/tmp/physics_debugger.png`.
