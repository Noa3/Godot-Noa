# Unity-style physics queries

The `unity_api` module has two static classes, `PhysicsQueries` (3D) and `PhysicsQueries2D`, with the names, arguments and defaults of Unity's `Physics` and `Physics2D` classes. A converted Unity script can call them almost one to one, and people who know Unity find what they expect. They are thin wrappers over `PhysicsDirectSpaceState3D` and `PhysicsDirectSpaceState2D`, so they work with Jolt and with both Godot physics engines.

```gdscript
func _physics_process(_delta):
    var hit := PhysicsQueries.raycast(self, global_position, -global_basis.z, 50.0)
    if hit:
        print(hit.collider, " ", hit.distance, " ", hit.position)

    for h in PhysicsQueries.raycast_all(self, global_position, Vector3.DOWN):
        print(h.collider.name, h.distance)

    var enemies := PhysicsQueries.overlap_sphere(self, global_position, 5.0, 1 << 8)
```

## Mapping

| Unity | Godot-Noa (3D) | Godot-Noa (2D) |
| --- | --- | --- |
| `Physics.Raycast` | `PhysicsQueries.raycast` | `PhysicsQueries2D.raycast` |
| `Physics.RaycastAll` | `raycast_all` | `raycast_all` |
| `Physics.Linecast` | `linecast` | `linecast` |
| `Physics.SphereCast(All)` / `Physics2D.CircleCast(All)` | `sphere_cast`, `sphere_cast_all` | `circle_cast`, `circle_cast_all` |
| `Physics.BoxCast(All)` | `box_cast`, `box_cast_all` | `box_cast`, `box_cast_all` |
| `Physics.CapsuleCast(All)` | `capsule_cast`, `capsule_cast_all` | not provided |
| `Physics.OverlapSphere` / `Physics2D.OverlapCircle` | `overlap_sphere` | `overlap_circle` |
| `Physics.OverlapBox` / `Physics2D.OverlapBox` | `overlap_box` | `overlap_box` |
| `Physics.OverlapCapsule` | `overlap_capsule` | not provided |
| `Physics2D.OverlapPoint`, `OverlapArea` | n/a | `overlap_point`, `overlap_area` |
| `Physics.CheckSphere/Box/Capsule` | `check_sphere`, `check_box`, `check_capsule` | n/a |
| `Physics.ClosestPoint` | `closest_point(point, collider)` | not provided |

The first argument of every query is any node that is inside the scene tree. Its world is searched. This is the one visible difference to Unity, which has only one world.

## What is the same as in Unity

- Layer masks are plain bit masks and layer N is bit N. The Unity importer writes `collision_layer = 1 << layer`, so the masks of imported scripts keep their meaning. The default mask of casts and checks leaves out layer 2 ("Ignore Raycast"), like `Physics.DefaultRaycastLayers`. `PhysicsQueries.ALL_LAYERS` matches everything.
- Directions do not have to be normalized. The default distance is infinite.
- A ray that starts inside a collider does not hit it, and mesh back faces are skipped. A shape cast ignores colliders that already overlap the shape at the start.
- Triggers (`Area3D` / `Area2D`, which is what the importer makes of Unity trigger colliders) are hit by default. `include_triggers = false` skips them, like `QueryTriggerInteraction.Ignore`.
- The `*_all` casts return their hits sorted by distance. Overlaps return each collision object once.

## What is different

- A hit is a dictionary, not a struct. Keys: `collider`, `collider_id`, `rid`, `shape`, `position`, `normal`, `distance`, plus `face_index` (3D rays) and `fraction` (2D). An empty dictionary means no hit, so `if hit:` works.
- A hit stands for a collision object, not for a single shape. If several shapes of one body lie on the ray, only the nearest is reported.
- `distance` of a shape cast is how far the shape center moved, and `position` is the contact point.
- Queries see the physics state of the last physics step. An object that was created this frame can be found from the next physics frame on. This is how Godot's physics servers work. Call the queries from `_physics_process`, not while the physics server steps.
- At most 1024 hits or colliders per call (`MAX_RESULTS`).
- 2D angles are in degrees and use the rotation direction of Godot's 2D transforms; 2D sizes are full sizes, like in Unity.
- `Physics.ComputePenetration` is not provided: neither physics server can test two shapes without putting them into a space and stepping it. `closest_point` is also 3D only because the 2D servers have no equivalent.

## Test

`tools/godot-noa/tests/physics_queries/check.gd` builds small scenes and checks 61 results in 3D and 2D:

```
godot --headless --fixed-fps 60 --path tools/godot-noa/tests/physics_queries -s check.gd
godot --headless --fixed-fps 60 --physics-engine GodotPhysics3D --path tools/godot-noa/tests/physics_queries -s check.gd
```

Both print `RESULT: PASS`.
