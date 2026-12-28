# Unity physics import

`modules/unity_import/unity_physics_converter.{h,cpp}` converts the physics components of a Unity
GameObject. `UnitySceneConverter` calls it for every GameObject (one hook in `_add_components`).
The 2D half has no scene converter to call it yet: the 2D import (`unity_2d_converter`) calls
`convert_2d()` and attaches the result to its `Node2D` tree.

## 3D

| Unity | Godot |
|---|---|
| Rigidbody | `RigidBody3D`: mass, drag/angular drag (damp mode *Replace*, Unity's drag is not added to the project default), gravity, kinematic, `m_Constraints` to axis locks, collision detection to `continuous_cd`, interpolation to physics interpolation, custom centre of mass |
| Box/Sphere/Capsule/Mesh collider | `CollisionShape3D` with the same shape; `enabled` to `disabled`; centre/direction as before |
| `isTrigger` | decided **per collider**: trigger shapes go to an `Area3D` child, solid shapes stay on the body. An object with only triggers becomes an `Area3D` |
| PhysicMaterial | `PhysicsMaterial` (dynamic friction, bounciness). Colliders without a material get Unity's defaults (friction 0.6, bounce 0), not Godot's friction 1.0 |
| CharacterController | `CharacterBody3D` with a capsule; slope limit to `floor_max_angle`, step offset to `floor_snap_length` (and the meta `unity_step_offset`), skin width to `safe_margin` |
| HingeJoint | `HingeJoint3D` child of the body. Anchor, axis, limits, motor, enable collision. Spring and break force are reported as warnings |
| WheelCollider | `WheelCollider3D` of the optional **Vehicle Kit** package (`vehicle_kit`), a child node at the wheel's centre (see below) |
| Layer | `collision_layer = 1 << layer`, `collision_mask` = all layers (Unity's default matrix) |
| Collider on a child of a Rigidbody | Unity attaches it to the parent body. The shape is moved to that `RigidBody3D` (same world place), the child stays a plain `Node3D` |

Mirroring (Unity is left handed): positions use `(x, y, -z)`. A hinge turns around the joint node's
local Z axis, which is mirrored Unity's axis, so hinge angles and motor velocities change sign.

Not converted (reported in the warnings): FixedJoint, SpringJoint, CharacterJoint, ConfigurableJoint,
physics material combine modes (Jolt uses its own combine rule).

### WheelCollider

The wheel becomes a child node named `WheelCollider3D` at `m_Center` (Z mirrored), with the script
`res://addons/vehicle_kit/wheel_collider_3d.gd` and these values from the project data:
`radius`, `mass`, `wheel_damping_rate`, `suspension_distance`, `suspension_spring`, `suspension_damper`,
`suspension_target_position`, and one `WheelFrictionCurve` each for `forward_friction` and `sideways_friction`
(extremum and asymptote slip and value, stiffness). `collision_mask` is all layers, a disabled component
disables the node.

The same values are always stored in the node's meta `unity_wheel_collider` (a dictionary with the kit's
property names). If the Vehicle Kit is not installed, the node is a plain `Node3D` with only that meta, the
import report says so, and nothing is lost: install the package and import the scene again.

Not in the project data, so not converted: motor torque, brake torque and steering angle are set from
scripts at run time in Unity. Unity C# scripts are not converted, so the wheels do not drive until a script sets
`motor_torque`, `brake_torque` and `steer_angle` (Unity: `motorTorque`, `brakeTorque`, `steerAngle`;
`GetWorldPose` is `get_world_pose()`, `GetGroundHit` is `get_ground_hit()`). The visible wheel mesh is not
linked automatically: set `wheel_visual` to it. Also reported: *Force App Point Distance* (no counterpart), a
missing Rigidbody on the object or above it, and that the object's scale does not scale the wheel's radius and travel.

## 2D

| Unity | Godot |
|---|---|
| Rigidbody2D | `RigidBody2D` (dynamic/kinematic) or `StaticBody2D`: mass (auto mass from collider area x density), linear/angular drag (damp mode *Replace*), gravity scale, freeze rotation, continuous detection (`CCD_MODE_CAST_SHAPE`), sleeping mode, interpolation |
| Box/Circle/Capsule/Edge/Polygon collider | `CollisionShape2D` / `CollisionPolygon2D` |
| CompositeCollider2D | colliders marked "used by composite" are merged to polygons (outlines or solid polygons). Rectangles are merged first (rows, then columns), the rest with polygon clipping. `build_composite_2d()` is also meant for the tilemap importer (one rectangle per tile) |
| PhysicsMaterial2D | `PhysicsMaterial` (friction, bounciness); Unity defaults when empty (friction 0.4) |
| Units | `Space2D { pixels_per_unit = 100, flip_y = true }` |

`RigidBody2D` ignores the scale of its node (measured). For dynamic and kinematic bodies the object's
scale is therefore baked into the shapes and `Result2D::scale_baked` tells the caller to set the node
scale to 1. Static bodies and areas keep the scale on the node.

Freezing only one position axis has no counterpart in `RigidBody2D` and is reported.

## Tests

End to end (a prefab with a Rigidbody and two WheelColliders), `tools/godot-noa/tests/unity_wheel_import`:
copy the folder, import it, run `godot --headless --path <copy> -s check.gd -- nokit`; for the kit mode copy
`misc/noa/packages/vehicle_kit/addons/vehicle_kit` to `<copy>/addons/` first, import twice and run `-- kit`.
Both print `RESULT: PASS`.

`modules/unity_import/tests/test_unity_physics.h`:
`bin/godot... --headless --test --test-case="*UnityPhysics*"` (the test names carry `[SceneTree]`,
which is what makes the test runner create the physics servers).
