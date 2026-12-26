class_name SplineGround
extends RefCounted
## Finds the ground under a point, so that roads, fences and posts can lie on uneven terrain.
## Used by [SplineMesh3D] and [SplineScatter3D].
##
## Three ways to find the ground:
## [br]- [constant Mode.RAYCAST]: a physics ray from above. Works with every terrain that has a collider (a mesh with a
##   trimesh shape, a HeightMapShape3D, a StaticBody3D floor ...).
## [br]- [constant Mode.METHOD]: asks a node with [code]get_height_at(world_position: Vector3) -> float[/code]. BBTerrain has
##   it, and so has any script node you write. No collider needed, so it works in the editor and for far away terrain.
## [br]- [constant Mode.NONE]: no ground, the curve's own height is used.

enum Mode {
	NONE,
	RAYCAST,
	METHOD,
}

var mode := Mode.NONE
var mask := 1
var node: Node
var space: PhysicsDirectSpaceState3D
## The ray starts this far above the asked point and ends this far below it.
var ray_up := 60.0
var ray_down := 300.0
var _hits := 0
var _misses := 0


## [param context] is any node in the tree (it gives access to the physics world).
static func make(context: Node3D, ground_mode: int, ground_mask: int, ground_node: Node) -> SplineGround:
	var g := SplineGround.new()
	g.mode = ground_mode
	g.mask = ground_mask
	g.node = ground_node
	if ground_mode == Mode.RAYCAST and context != null and context.is_inside_tree():
		g.space = context.get_world_3d().direct_space_state
	if ground_mode == Mode.METHOD and (ground_node == null or not ground_node.has_method("get_height_at")):
		g.mode = Mode.NONE
	if ground_mode == Mode.RAYCAST and g.space == null:
		g.mode = Mode.NONE
	return g


func is_active() -> bool:
	return mode != Mode.NONE


## Height of the ground at the world position's x and z. NAN when there is none.
func height_at(world: Vector3) -> float:
	match mode:
		Mode.RAYCAST:
			var query := PhysicsRayQueryParameters3D.create(Vector3(world.x, world.y + ray_up, world.z), Vector3(world.x, world.y - ray_down, world.z), mask)
			var hit := space.intersect_ray(query)
			if hit.is_empty():
				_misses += 1
				return NAN
			_hits += 1
			return hit["position"].y
		Mode.METHOD:
			var h: float = node.call("get_height_at", world)
			return h
	return NAN


## The ground's normal at the position (up when unknown). Raycast only; for METHOD it is taken from nearby heights.
func normal_at(world: Vector3) -> Vector3:
	match mode:
		Mode.RAYCAST:
			var query := PhysicsRayQueryParameters3D.create(Vector3(world.x, world.y + ray_up, world.z), Vector3(world.x, world.y - ray_down, world.z), mask)
			var hit := space.intersect_ray(query)
			if not hit.is_empty():
				return hit["normal"]
		Mode.METHOD:
			var d := 0.5
			var hx0 := height_at(world - Vector3(d, 0, 0))
			var hx1 := height_at(world + Vector3(d, 0, 0))
			var hz0 := height_at(world - Vector3(0, 0, d))
			var hz1 := height_at(world + Vector3(0, 0, d))
			if not (is_nan(hx0) or is_nan(hx1) or is_nan(hz0) or is_nan(hz1)):
				return Vector3(hx0 - hx1, 2.0 * d, hz0 - hz1).normalized()
	return Vector3.UP


## How many asks found ground and how many did not (for a warning in the editor).
func get_hit_count() -> int:
	return _hits


func get_miss_count() -> int:
	return _misses
