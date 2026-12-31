class_name StrandColliders
extends RefCounted
## Collects spheres and capsules for the StrandSolver from the collision shapes of a node group.
##
## Put the nodes that ropes and cloth should collide with into a group (default "strand_colliders"). A node in the group
## can be a CollisionShape3D itself or the parent of CollisionShape3D children (a body, an Area3D). SphereShape3D and
## CapsuleShape3D are used exactly (capsule axis = local Y); other shapes are ignored with one warning each.

const DEFAULT_GROUP := &"strand_colliders"

static var _warned := {}


## Returns {sphere_centers, sphere_radii, capsule_a, capsule_b, capsule_radii} in global space.
static func collect(tree: SceneTree, group: StringName = DEFAULT_GROUP) -> Dictionary:
	var sphere_centers := PackedVector3Array()
	var sphere_radii := PackedFloat32Array()
	var capsule_a := PackedVector3Array()
	var capsule_b := PackedVector3Array()
	var capsule_radii := PackedFloat32Array()
	if tree != null:
		for node in tree.get_nodes_in_group(group):
			var shapes: Array[CollisionShape3D] = []
			if node is CollisionShape3D:
				shapes.append(node)
			else:
				for child in node.get_children():
					if child is CollisionShape3D:
						shapes.append(child)
			for cs in shapes:
				if cs.disabled or cs.shape == null or not cs.is_inside_tree():
					continue
				var xf := cs.global_transform
				var scale := maxf(xf.basis.get_scale().x, maxf(xf.basis.get_scale().y, xf.basis.get_scale().z))
				if cs.shape is SphereShape3D:
					sphere_centers.append(xf.origin)
					sphere_radii.append(cs.shape.radius * scale)
				elif cs.shape is CapsuleShape3D:
					var r: float = cs.shape.radius
					var half := maxf(cs.shape.height * 0.5 - r, 0.0)
					var axis := xf.basis.y.normalized() * half * scale
					capsule_a.append(xf.origin + axis)
					capsule_b.append(xf.origin - axis)
					capsule_radii.append(r * scale)
				else:
					var key: String = cs.shape.get_class()
					if not _warned.has(key):
						_warned[key] = true
						push_warning("StrandColliders: %s is not supported (use SphereShape3D or CapsuleShape3D)." % key)
	return {
		"sphere_centers": sphere_centers,
		"sphere_radii": sphere_radii,
		"capsule_a": capsule_a,
		"capsule_b": capsule_b,
		"capsule_radii": capsule_radii,
	}


## Hands the result of collect() to a StrandSolver.
static func apply(solver: Object, colliders: Dictionary, has_ground: bool, ground_height: float) -> void:
	solver.set_obstacles(has_ground, ground_height, colliders["sphere_centers"], colliders["sphere_radii"])
	solver.set_capsules(colliders["capsule_a"], colliders["capsule_b"], colliders["capsule_radii"])
