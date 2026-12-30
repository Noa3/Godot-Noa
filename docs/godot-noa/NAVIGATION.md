# Navigation and pathfinding

Goal: characters can walk to a target without a script scaffold. This file lists what Godot offers, what GodotN adds, and how Unity navigation components map when importing a Unity project. The Unity side is based on Unity's public manual on *AI Navigation* (concepts and behaviour, no Unity code, no assets), not on a comparison with a running Unity; please check when in doubt.

## Overview

| Concept | Godot / GodotN | Status |
|---|---|---|
| Navigation mesh from level geometry (bake button, collect geometry, agent type) | `NavigationRegion3D` + `NavigationMesh`, bake button in the editor bar, source geometry from children/group/root, mesh or collider | available |
| Agent that walks to a target | `NavigationAgent3D` only returns path and avoidance and **moves nothing**; every game needs a script | main gap, **now `NavigationMover3D`** |
| Speed, angular speed, acceleration, stopping distance, auto braking | to be written in the script yourself | with `NavigationMover3D` |
| Remaining distance, is stopped, reset path, warp | in the script yourself | with `NavigationMover3D` |
| Obstacle avoidance (radius, height, priority) | `NavigationAgent3D` (RVO, layer/mask, priority) | available |
| Area mask and area costs | Navigation layers on region and agent, `enter_cost`/`travel_cost` per region | now areas with costs (`NavigationAreas`, `NavigationSurface3D.area`) and costs per agent |
| Obstacle with carving | `NavigationObstacle3D` (avoidance at run time; cutting out only when baking) | now `NavigationSurface3D.rebake_on_obstacle_change` (rebake the whole mesh, in a thread) |
| Off-mesh link | `NavigationLink3D` | available |
| Modifier (override area, children) | no per-object equivalent | missing |
| Agent types (several sizes, own meshes) | one map and region per size by script | now `NavigationAgentTypes` + `NavigationSurface3D` |
| Navigation window with visualisation | Debug menu "Visible Navigation" | available |

## NavigationMover3D

A `NavigationAgent3D` that moves its parent node itself. Attach it as a child of a `CharacterBody3D` (or any `Node3D`), call `set_destination(position)`, done. The name is deliberately its own; in the help and in the search it is also found under "NavMesh Agent".

- `CharacterBody3D`: movement with `move_and_slide()`, gravity from the project settings, stays on the ground.
- other `Node3D`: moved directly along the path, including the path's height.
- `RigidBody3D`: not moved (warning); read `get_current_velocity()` and apply it yourself.
- If no target is active, the node does not touch its parent. Your own movement code can keep running.
- Everything from `NavigationAgent3D` stays: avoidance, layers, signals (`navigation_finished`, `target_reached`). `target_desired_distance` is replaced by `stopping_distance` (minimum 0.05 m so that arriving works reliably).

`NavigationMover2D` is the 2D counterpart (`NavigationAgent2D`, parent: `CharacterBody2D` or any `Node2D`, units in pixels). Rotating is off by default there; when on, the +X axis points in the walking direction (the sprite faces right). `speed` also sets the avoidance limit (`max_speed`), which is therefore missing in the inspector.

Both classes belong to the module `navigation_mover` and drop out of games that do not use them (`can_disable_if_unused`). Disable at build time: `module_navigation_mover_enabled=no`.

## Agent types (3D)

Named agent types (radius, height, step height, slope), one navigation mesh each:

- Project settings `navigation/agent_types/type_1` to `type_8` (`name`, `radius`, `height`, `max_climb`, `max_slope`). The first slot ships "Humanoid" (0.5 m, 2 m, 0.75 m, 45°); slots without a name do not count.
- `NavigationSurface3D` (inherits `NavigationRegion3D`, bake button as usual) has `agent_type`. Setting it writes the size into its `NavigationMesh` (one mesh resource per type!) and puts the region on the navigation map of that type.
- `NavigationMover3D` also has `agent_type` and searches its path on the map of its type.
- Without a type nothing changes: region and agent stay on the default map. Existing projects run as before.
- The maps per type and world are created on first use and freed at exit.
- Not included: a navigation window of its own in the editor (the types are in the project settings), and 2D.

## Areas with costs (3D)

- An area is a navigation layer number 1 to 32. The name is the layer name from the project settings (`layer_names/3d_navigation/layer_N`), the costs are in `navigation/areas/layer_N/cost` (default 1.0).
- `NavigationSurface3D.area` puts the region on exactly this layer and gives it these costs. `0` leaves the region's layer and costs unchanged.
- `NavigationMover3D.set_area_cost(area, cost)` overrides the costs for this agent only, `reset_area_cost` takes it back. This needs a small engine change: `NavigationPathQueryParameters3D` and `NavigationAgent3D` have `set_layer_travel_cost(layer, cost)`; for regions on that layer the search uses the agent's costs instead of the region costs (the lowest matching layer wins; travel costs only, not enter costs). The change touches four upstream files (path search, query parameters, agent, docs) and can cause merge work at Godot updates.
- An area applies to an agent only if it is in its `navigation_layers`. The `NavigationMover3D` runs on all layers by default; normal `NavigationAgent3D` keep layer 1.
- Blocking works as before through the mask: take the area out of the `navigation_layers`.

## Carving at run time (3D)

`NavigationSurface3D.rebake_on_obstacle_change`: rebakes the mesh (in a thread, at most every `rebake_delay` seconds) as soon as a `NavigationObstacle3D` with `affect_navigation_mesh` moves, changes shape, or enters or leaves the scene. This is honestly a recomputation of the **whole** mesh, not a tile-by-tile update: good for small and medium levels and for obstacles that change rarely (doors, crates), bad for many constantly moving ones. The obstacles must lie in the region's parse area (default: children of the surface), and the mesh should be baked from collision shapes or script geometry, because parsing visible meshes at run time is slow. `request_rebake()` triggers a bake by hand.

## Mapping a Unity component to a Godot node (for the project import)

Unity class IDs: NavMeshAgent 195, NavMeshObstacle 208, OffMeshLink 191. The field names are from memory of the serialised fields (`m_…`) and are **not verified against a real project**.

| Unity | GodotN | Note |
|---|---|---|
| NavMeshAgent (195) | `NavigationMover3D` under the object, in 2D scenes `NavigationMover2D` | Units: Unity metres, 2D in pixels, conversion by the game's pixels per unit |
| `m_Speed` | `speed` | |
| `m_AngularSpeed` | `angular_speed` | both in degrees per second |
| `m_Acceleration` | `acceleration` | |
| `m_StoppingDistance` | `stopping_distance` | |
| `m_AutoBraking` | `auto_braking` | |
| `m_Radius`, `m_Height` | `radius`, `height` | |
| `m_AvoidancePriority` (0 = most important, 50 default) | `avoidance_priority` (higher = more important) | `1 - value / 99` |
| `m_ObstacleAvoidanceType` 0 | `avoidance_enabled = false` | otherwise `true` |
| `m_WalkableMask` | `navigation_layers` | Area index → layer bit; costs per area in `navigation/areas/layer_N/cost` |
| `m_AgentTypeID` | `agent_type` (name from the project settings) | Create Unity types as entries in `navigation/agent_types` |
| `m_BaseOffset` | `path_height_offset` | check the sign |
| NavMeshObstacle (208) | `NavigationObstacle3D` | radius or size; "Carve" → `affect_navigation_mesh` and `carve_navigation_mesh`, plus `rebake_on_obstacle_change` on the surface |
| OffMeshLink (191) | `NavigationLink3D` | start/end, `bidirectional` |
| NavMeshSurface (package script) | `NavigationSurface3D` | **baked data is not taken over**, rebake in the editor |
| NavMeshLink, NavMeshModifier (scripts) | `NavigationLink3D` / no equivalent | |

## What this means for existing Unity projects

- The **components** (agent, obstacle, link) and their settings come along; the characters walk again after the import as soon as a target is set.
- **C# scripts are not translated by the import**, but they do not have to be rewritten in GDScript: the fork's .NET build runs C#, and the classes of this module are available there like all engine classes (Godot's C# API uses PascalCase, so `SetDestination(target)` on a `NavigationMover3D`). A Unity script thus stays in C#; only its engine calls (`agent.SetDestination(...)`, `transform`, `Input`, ...) must be adapted to Godot types. In GDScript it is one line: `$NavigationMover3D.set_destination(target)`. Unchecked: whether bindings for classes from modules are already generated in the fork build (Godot's glue generator normally does this itself); please look at this in the first C# test on a PC.
- The **baked NavMesh** (NavMeshData) is not read. The region is rebaked from the imported geometry.
- Package components (surface, modifier, link) are scripts of the AI Navigation package. The import recognises them only by script name, as long as the package's script GUIDs are not confirmed from a real project.
