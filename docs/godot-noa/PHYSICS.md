# Physics review and improvements

Measuring tool: `tools/godot-noa/bench/physics` (GDScript, no window, no GPU).

    python3 tools/godot-noa/bench/physics/run.py <godot-editor-build> [--dims 3d,2d] [--engines "Jolt Physics,GodotPhysics3D"] [--scenarios stack,pile] [--setting physics/2d/solver/solver_iterations=32]

Every run is its own process with `--headless --fixed-fps 60` (the simulation does not wait for the clock). All scenes are in `bench3d.gd` and `bench2d.gd`; the output is lines `RESULT <name> <values>`. An optimised editor build (`optimize=speed`) is required, otherwise you measure the interpreter.

## Measured values (4 cores, cloud, 60 ticks per second)

All times in milliseconds per physics tick (from `physics_frame` to `physics_frame`).

| Scene | Jolt (3D) | Godot Physics 3D | Godot Physics 2D |
|---|---|---|---|
| Tower of 10 boxes, 10 s: sideways offset / sinking | 5.3 cm / 1.2 cm | 7.6 cm / 9.3 cm | 1.6 px / 2.8 px (100 px = 1 m) |
| Pyramid of 78 boxes, top (target 11.50) | 11.494 | 11.394 | 1147.05 (target 1150) |
| 1000 boxes and spheres in a container | 3.5 ms, 0 lost | 8.0 ms, 11 lost | 10.3 ms, 16 lost |
| 6000 boxes in the container | 42 ms | 180 ms | not measured |
| Chain of 30 links (pin joint), largest gap | 17 cm (link 50 cm) | 154 cm | 57 px (link 50 px) |
| Weight 10:1 on light boxes / 100:1 | holds / falls over | holds / falls over | holds / falls over |
| Ball rolls over 100 boxes laid side by side, highest hop | 1.3 cm | 6.9 cm | 3.0 px |
| Character over boxes laid side by side | no snag | no snag | no snag |
| 20 000 rays against 2000 boxes | 1.3 µs | 3.4 µs | 8.5 µs |
| 5000 sphere motion tests (`cast_motion`) | 8 µs | 14 µs | 126 µs |
| 5000 overlap tests (`intersect_shape`) | 10 µs | 7 µs | 39 µs |
| Same run twice (checksum of the end positions) | equal | equal | equal |

Without CCD, small fast bodies tunnel through thin walls in all engines (sphere 0.1 m, from 30 m/s). With CCD every engine held; in 2D only after the fix below.

## Findings

1. **2D: `continuous_cd = Cast Shape` let fast bodies through thin walls** (6 of 10 balls at 1500 px/s, 8 of 10 at 6000 px/s). The mode produced contacts at the end of the motion that were missed or pointed the wrong way. Fixed: dynamic bodies sweep the whole shape along the motion, find the first touch point and shorten the velocity as in ray mode. Test: `tools/godot-noa/tests/physics_2d_ccd`.
2. **Jolt: at most 10 240 bodies.** From the 10 241st body there is only an error message and the body is not simulated (it stands still in the air). More headroom costs hardly anything: 65 536 bodies, 262 144 pairs and 102 400 contacts need 4 MB more memory.
3. **2D joints are soft and unstable with heavy ends:** the swinging chain stretches to more than twice its length. With 32 instead of 16 solver iterations it is 7.8 px, with 64 only 4.8 px, but the cost rises for all bodies (1000-body pile 10 ms, 13 ms, 18 ms). Scene `hang` (chain hangs vertically, end 20 times heavier): even with the defaults the chain folds up or flings the end 6000 px away (mean gap 15 px instead of 0). Tried and dropped: extra iterations for joints only (0 to 32), different correction strength (0.05 to 0.4): the result jumps chaotically between stable and exploding, and even uniform chains did not improve. The cause is presumably that the joint solver feeds position correction in as real velocity (energy). The remedy needs two things at once, both now an option (PR 479, `physics/2d/solver/stable_joints`, default off): position correction through pseudo-velocities (split impulse) and at least two substeps per physics step, which run only while an active body has a joint. Neither helps alone: only substeps rescue the swinging chain (57 px to 4 px) but not the heavy end (chaotic even at 480 Hz); only split impulse rescues the heavy end but lets the swinging chain explode. Together: swinging chain 0.96 px, hanging chain with heavy end 0.04 px gap and end at 1475.9 of 1475 px. Cost: 1000-body pile 7.1 ms without and 19.5 ms with two substeps, unchanged without joints in the scene (same checksum). Test: `tools/godot-noa/tests/physics_2d_joints`. So no second 2D engine is needed for joints.
4. **Speed:** Jolt is 2 to 5 times faster than Godot Physics 3D. Godot Physics 2D needs 10 ms for 1000 bodies and is thus the slowest of the three. Breakdown of one step in the 1000-body pile (cloud, µs): forces plus broadphase 1100 to 1700, islands 400 to 500, preparing contacts 800 to 1000, solver 2000 to 3000 (a pile is one island, so one thread), velocities and sleep 300. In each step 900 to 1550 pairs appear and disappear out of about 5450 pairs; this does not change if the BVH pair expansion is set to 2, 5 or 10 px. A gain without changed results is not visible without a profiler with symbols (`perf record` on a PC); small changes in `solve` bring, by estimate, under 10 %.
5. **Stability:** Jolt keeps towers and pyramids calm, falls asleep and is reproducible. A heavy body (100:1) on light ones topples the tower in all engines.
6. Joints: Jolt supports fewer settings than Godot Physics (for example softness, damping and bounce on pin, hinge, slider, 6DOF); Godot prints warnings for it.

## Gaps (checked in the code)

- **2D joints:** Godot has only pin (with limits and motor), groove and damped spring. Unity additionally has distance, fixed, friction, relative, slider, target and wheel.
- **2D effectors:** area, buoyancy, platform, point and surface effectors do not exist.
- **Query helpers:** `Physics.RaycastAll`, `SphereCast`, `OverlapSphere`/`OverlapBox`, `CheckSphere`, `ClosestPoint` and `ComputePenetration` exist only as `intersect_ray` in a loop or as query objects.
- **Unity import:** the importer takes over from Rigidbody only mass, damping, gravity and kinematic; constraints, interpolation, collision mode, physic materials, per-collider triggers, joints, CharacterController, WheelCollider and all of 2D physics are missing.
- **Vehicles:** `VehicleBody3D` has a simple tyre model (no friction curves like a wheel collider).
- **Debug:** no window that shows contacts, sleep state and body bounds.

## Not here

- Precision normal or double (`precision=double`): see `LARGE_WORLDS.md`.
- Interpolation between physics and rendering and separate threads: see `PHYSICS_RENDER_THREADS.md`.
- Many cores for physics: see `MULTICORE.md` (worker pool, Jolt queueing).
- Cloth, soft bodies, liquids, destruction: separate packages.
