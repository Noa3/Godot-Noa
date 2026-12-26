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
| Layer | `collision_layer = 1 << layer`, `collision_mask` = all layers (Unity's default matrix) |
| Collider on a child of a Rigidbody | Unity attaches it to the parent body. The shape is moved to that `RigidBody3D` (same world place), the child stays a plain `Node3D` |

Mirroring (Unity is left handed): positions use `(x, y, -z)`. A hinge turns around the joint node's
local Z axis, which is mirrored Unity's axis, so hinge angles and motor velocities change sign.

Not converted (reported in the warnings): FixedJoint, SpringJoint, CharacterJoint, ConfigurableJoint,
WheelCollider, physics material combine modes (Jolt uses its own combine rule).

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

`modules/unity_import/tests/test_unity_physics.h`:
`bin/godot... --headless --test --test-case="*UnityPhysics*"` (the test names carry `[SceneTree]`,
which is what makes the test runner create the physics servers).
