/**************************************************************************/
/*  physics_queries.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "physics_queries.h"

#ifndef PHYSICS_3D_DISABLED
#include "core/object/class_db.h"
#include "scene/3d/physics/collision_object_3d.h"
#include "scene/main/node.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/box_shape_3d.h"
#include "scene/resources/3d/capsule_shape_3d.h"
#include "scene/resources/3d/sphere_shape_3d.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/physics_3d/physics_server_3d.h"

namespace {

// Distance used for an unlimited ray. Large, but small enough to keep float precision usable.
constexpr real_t UNLIMITED_DISTANCE = 1.0e7;
// Margin used to find the contact of a sweep that just touches a shape.
constexpr real_t CONTACT_MARGIN = 0.02;
// Upper limit of casts used to refine the distance of a sweep hit.
constexpr int MAX_REFINEMENTS = 12;

PhysicsDirectSpaceState3D *_get_space(const Node *p_context) {
	ERR_FAIL_NULL_V_MSG(p_context, nullptr, "The context node of a physics query must not be null.");
	Viewport *viewport = p_context->get_viewport();
	ERR_FAIL_NULL_V_MSG(viewport, nullptr, "The context node of a physics query has to be inside the scene tree.");
	Ref<World3D> world = viewport->find_world_3d();
	ERR_FAIL_COND_V(world.is_null(), nullptr);
	return world->get_direct_space_state();
}

real_t _clamp_distance(real_t p_distance) {
	if (Math::is_nan(p_distance)) {
		return 0;
	}
	return MIN(MAX(p_distance, (real_t)0), UNLIMITED_DISTANCE);
}

Dictionary _make_hit(const Vector3 &p_position, const Vector3 &p_normal, real_t p_distance, RID p_rid, ObjectID p_collider_id, int p_shape, int p_face_index = -1) {
	Dictionary hit;
	hit["collider"] = p_collider_id.is_valid() ? Variant(ObjectDB::get_instance(p_collider_id)) : Variant();
	hit["collider_id"] = p_collider_id;
	hit["rid"] = p_rid;
	hit["shape"] = p_shape;
	hit["position"] = p_position;
	hit["normal"] = p_normal;
	hit["distance"] = p_distance;
	if (p_face_index >= 0) {
		hit["face_index"] = p_face_index;
	}
	return hit;
}

bool _ray(PhysicsDirectSpaceState3D *p_space, const Vector3 &p_from, const Vector3 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers, const HashSet<RID> &p_exclude, Dictionary &r_hit) {
	PhysicsServer3DTypes::RayParameters params;
	params.from = p_from;
	params.to = p_from + p_direction * p_distance;
	params.exclude = p_exclude;
	params.collision_mask = p_mask;
	params.collide_with_bodies = true;
	params.collide_with_areas = p_triggers;
	params.hit_from_inside = false;
	params.hit_back_faces = false; // The default of Unity's queriesHitBackfaces.

	PhysicsServer3DTypes::RayResult result;
	if (!p_space->intersect_ray(params, result)) {
		return false;
	}
	r_hit = _make_hit(result.position, result.normal, p_from.distance_to(result.position), result.rid, result.collider_id, result.shape, result.face_index);
	return true;
}

Dictionary _ray_first(const Node *p_context, const Vector3 &p_from, const Vector3 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers) {
	PhysicsDirectSpaceState3D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, Dictionary());
	const Vector3 dir = p_direction.normalized();
	if (dir == Vector3()) {
		return Dictionary();
	}
	Dictionary hit;
	_ray(space, p_from, dir, _clamp_distance(p_distance), p_mask, p_triggers, HashSet<RID>(), hit);
	return hit;
}

// Casts a shape from p_xform along p_direction. The hit is the closest collision object that
// the shape does not already overlap at the start.
bool _sweep(PhysicsDirectSpaceState3D *p_space, RID p_shape, const Transform3D &p_xform, const Vector3 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers, const HashSet<RID> &p_exclude, Dictionary &r_hit) {
	PhysicsServer3DTypes::ShapeParameters params;
	params.shape_rid = p_shape;
	params.transform = p_xform;
	params.motion = p_direction * p_distance;
	params.exclude = p_exclude;
	params.collision_mask = p_mask;
	params.collide_with_bodies = true;
	params.collide_with_areas = p_triggers;

	// The engines find the hit fraction by bisection with a fixed number of steps, so over a long distance
	// the result is coarse. Casting again over a little more than the hit distance refines it.
	real_t safe = 1;
	real_t unsafe = 1;
	real_t distance = p_distance;
	real_t hit_distance = -1;
	for (int i = 0; i < MAX_REFINEMENTS; i++) {
		params.motion = p_direction * distance;
		if (!p_space->cast_motion(params, safe, unsafe) || unsafe >= 1) {
			break;
		}
		hit_distance = unsafe * distance;
		const real_t next_distance = hit_distance * 1.5 + CONTACT_MARGIN;
		if (next_distance >= distance * 0.9) {
			break;
		}
		distance = next_distance;
	}
	if (hit_distance < 0) {
		return false;
	}

	// cast_motion only gives fractions; the contact point and normal come from a rest query at the hit.
	PhysicsServer3DTypes::ShapeParameters rest = params;
	rest.motion = Vector3();
	rest.transform.origin = p_xform.origin + p_direction * hit_distance;
	PhysicsServer3DTypes::ShapeRestInfo info;
	bool found = false;
	for (const real_t margin : { CONTACT_MARGIN, CONTACT_MARGIN * 10 }) {
		rest.margin = margin;
		if (p_space->rest_info(rest, &info)) {
			found = true;
			break;
		}
	}
	if (!found) {
		r_hit = _make_hit(rest.transform.origin, -p_direction, hit_distance, RID(), ObjectID(), 0);
		return true;
	}
	r_hit = _make_hit(info.point, info.normal, hit_distance, info.rid, info.collider_id, info.shape);
	return true;
}

Dictionary _sweep_first(const Node *p_context, RID p_shape, const Transform3D &p_xform, const Vector3 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers) {
	PhysicsDirectSpaceState3D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, Dictionary());
	const Vector3 dir = p_direction.normalized();
	if (dir == Vector3()) {
		return Dictionary();
	}
	Dictionary hit;
	_sweep(space, p_shape, p_xform, dir, _clamp_distance(p_distance), p_mask, p_triggers, HashSet<RID>(), hit);
	return hit;
}

TypedArray<Dictionary> _sweep_all(const Node *p_context, RID p_shape, const Transform3D &p_xform, const Vector3 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers) {
	TypedArray<Dictionary> hits;
	PhysicsDirectSpaceState3D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, hits);
	const Vector3 dir = p_direction.normalized();
	if (dir == Vector3()) {
		return hits;
	}
	const real_t distance = _clamp_distance(p_distance);
	HashSet<RID> exclude;
	while (hits.size() < PhysicsQueries::MAX_RESULTS) {
		Dictionary hit;
		if (!_sweep(space, p_shape, p_xform, dir, distance, p_mask, p_triggers, exclude, hit)) {
			break;
		}
		const RID rid = hit["rid"];
		hits.push_back(hit);
		if (!rid.is_valid() || exclude.has(rid)) {
			break;
		}
		exclude.insert(rid);
	}
	return hits;
}

TypedArray<Object> _overlap(const Node *p_context, RID p_shape, const Transform3D &p_xform, uint32_t p_mask, bool p_triggers, int p_max_results) {
	TypedArray<Object> colliders;
	PhysicsDirectSpaceState3D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, colliders);

	PhysicsServer3DTypes::ShapeParameters params;
	params.shape_rid = p_shape;
	params.transform = p_xform;
	params.collision_mask = p_mask;
	params.collide_with_bodies = true;
	params.collide_with_areas = p_triggers;

	Vector<PhysicsServer3DTypes::ShapeResult> results;
	results.resize(p_max_results);
	const int count = space->intersect_shape(params, results.ptrw(), p_max_results);
	HashSet<ObjectID> seen;
	for (int i = 0; i < count; i++) {
		const ObjectID id = results[i].collider_id;
		if (!id.is_valid() || seen.has(id)) {
			continue;
		}
		seen.insert(id);
		Object *collider = ObjectDB::get_instance(id);
		if (collider) {
			colliders.push_back(collider);
		}
	}
	return colliders;
}

Ref<SphereShape3D> _make_sphere(real_t p_radius) {
	Ref<SphereShape3D> shape;
	shape.instantiate();
	shape->set_radius(MAX(p_radius, (real_t)0));
	return shape;
}

Ref<BoxShape3D> _make_box(const Vector3 &p_half_extents) {
	Ref<BoxShape3D> shape;
	shape.instantiate();
	shape->set_size(p_half_extents.abs() * 2);
	return shape;
}

// A capsule between two points: the shape is centered between them with its axis along p1 - p0.
Ref<CapsuleShape3D> _make_capsule(const Vector3 &p_point0, const Vector3 &p_point1, real_t p_radius, Transform3D &r_xform) {
	const real_t radius = MAX(p_radius, (real_t)0);
	const Vector3 axis = p_point1 - p_point0;
	const real_t length = axis.length();
	Ref<CapsuleShape3D> shape;
	shape.instantiate();
	shape->set_radius(radius);
	shape->set_height(length + radius * 2);
	r_xform = Transform3D(Basis(), (p_point0 + p_point1) * 0.5);
	if (length > CMP_EPSILON) {
		r_xform.basis = Basis(Quaternion(Vector3(0, 1, 0), axis / length));
	}
	return shape;
}

} //namespace

Dictionary PhysicsQueries::raycast(const Node *p_context, const Vector3 &p_origin, const Vector3 &p_direction, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	return _ray_first(p_context, p_origin, p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries::raycast_all(const Node *p_context, const Vector3 &p_origin, const Vector3 &p_direction, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	TypedArray<Dictionary> hits;
	PhysicsDirectSpaceState3D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, hits);
	const Vector3 dir = p_direction.normalized();
	if (dir == Vector3()) {
		return hits;
	}
	const real_t distance = _clamp_distance(p_max_distance);
	// The ray is cast again after each hit with the hit object left out, so the hits come sorted by distance.
	// Each physics object is reported once, even when it has several shapes along the ray.
	HashSet<RID> exclude;
	while (hits.size() < MAX_RESULTS) {
		Dictionary hit;
		if (!_ray(space, p_origin, dir, distance, p_layer_mask, p_include_triggers, exclude, hit)) {
			break;
		}
		const RID rid = hit["rid"];
		hits.push_back(hit);
		if (!rid.is_valid() || exclude.has(rid)) {
			break;
		}
		exclude.insert(rid);
	}
	return hits;
}

Dictionary PhysicsQueries::linecast(const Node *p_context, const Vector3 &p_from, const Vector3 &p_to, uint32_t p_layer_mask, bool p_include_triggers) {
	return _ray_first(p_context, p_from, p_to - p_from, p_from.distance_to(p_to), p_layer_mask, p_include_triggers);
}

Dictionary PhysicsQueries::sphere_cast(const Node *p_context, const Vector3 &p_origin, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<SphereShape3D> shape = _make_sphere(p_radius);
	return _sweep_first(p_context, shape->get_rid(), Transform3D(Basis(), p_origin), p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries::sphere_cast_all(const Node *p_context, const Vector3 &p_origin, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<SphereShape3D> shape = _make_sphere(p_radius);
	return _sweep_all(p_context, shape->get_rid(), Transform3D(Basis(), p_origin), p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

Dictionary PhysicsQueries::box_cast(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Vector3 &p_direction, const Quaternion &p_orientation, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<BoxShape3D> shape = _make_box(p_half_extents);
	return _sweep_first(p_context, shape->get_rid(), Transform3D(Basis(p_orientation.normalized()), p_center), p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries::box_cast_all(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Vector3 &p_direction, const Quaternion &p_orientation, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<BoxShape3D> shape = _make_box(p_half_extents);
	return _sweep_all(p_context, shape->get_rid(), Transform3D(Basis(p_orientation.normalized()), p_center), p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

Dictionary PhysicsQueries::capsule_cast(const Node *p_context, const Vector3 &p_point1, const Vector3 &p_point2, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Transform3D xform;
	Ref<CapsuleShape3D> shape = _make_capsule(p_point1, p_point2, p_radius, xform);
	return _sweep_first(p_context, shape->get_rid(), xform, p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries::capsule_cast_all(const Node *p_context, const Vector3 &p_point1, const Vector3 &p_point2, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Transform3D xform;
	Ref<CapsuleShape3D> shape = _make_capsule(p_point1, p_point2, p_radius, xform);
	return _sweep_all(p_context, shape->get_rid(), xform, p_direction, p_max_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Object> PhysicsQueries::overlap_sphere(const Node *p_context, const Vector3 &p_position, real_t p_radius, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<SphereShape3D> shape = _make_sphere(p_radius);
	return _overlap(p_context, shape->get_rid(), Transform3D(Basis(), p_position), p_layer_mask, p_include_triggers, MAX_RESULTS);
}

TypedArray<Object> PhysicsQueries::overlap_box(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Quaternion &p_orientation, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<BoxShape3D> shape = _make_box(p_half_extents);
	return _overlap(p_context, shape->get_rid(), Transform3D(Basis(p_orientation.normalized()), p_center), p_layer_mask, p_include_triggers, MAX_RESULTS);
}

TypedArray<Object> PhysicsQueries::overlap_capsule(const Node *p_context, const Vector3 &p_point0, const Vector3 &p_point1, real_t p_radius, uint32_t p_layer_mask, bool p_include_triggers) {
	Transform3D xform;
	Ref<CapsuleShape3D> shape = _make_capsule(p_point0, p_point1, p_radius, xform);
	return _overlap(p_context, shape->get_rid(), xform, p_layer_mask, p_include_triggers, MAX_RESULTS);
}

bool PhysicsQueries::check_sphere(const Node *p_context, const Vector3 &p_position, real_t p_radius, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<SphereShape3D> shape = _make_sphere(p_radius);
	return !_overlap(p_context, shape->get_rid(), Transform3D(Basis(), p_position), p_layer_mask, p_include_triggers, 1).is_empty();
}

bool PhysicsQueries::check_box(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Quaternion &p_orientation, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<BoxShape3D> shape = _make_box(p_half_extents);
	return !_overlap(p_context, shape->get_rid(), Transform3D(Basis(p_orientation.normalized()), p_center), p_layer_mask, p_include_triggers, 1).is_empty();
}

bool PhysicsQueries::check_capsule(const Node *p_context, const Vector3 &p_point0, const Vector3 &p_point1, real_t p_radius, uint32_t p_layer_mask, bool p_include_triggers) {
	Transform3D xform;
	Ref<CapsuleShape3D> shape = _make_capsule(p_point0, p_point1, p_radius, xform);
	return !_overlap(p_context, shape->get_rid(), xform, p_layer_mask, p_include_triggers, 1).is_empty();
}

Vector3 PhysicsQueries::closest_point(const Vector3 &p_point, const Object *p_collider) {
	const CollisionObject3D *collider = Object::cast_to<CollisionObject3D>(p_collider);
	ERR_FAIL_NULL_V_MSG(collider, p_point, "closest_point needs a CollisionObject3D (a body or an area).");
	PhysicsDirectSpaceState3D *space = _get_space(collider);
	ERR_FAIL_NULL_V(space, p_point);

	// The engine returns the closest point on the surface; a point inside the object is its own closest point.
	PhysicsServer3DTypes::PointParameters params;
	params.position = p_point;
	params.collide_with_bodies = true;
	params.collide_with_areas = true;
	Vector<PhysicsServer3DTypes::ShapeResult> results;
	results.resize(MAX_RESULTS);
	const int count = space->intersect_point(params, results.ptrw(), MAX_RESULTS);
	for (int i = 0; i < count; i++) {
		if (results[i].collider_id == collider->get_instance_id()) {
			return p_point;
		}
	}
	return space->get_closest_point_to_object_volume(collider->get_rid(), p_point);
}

void PhysicsQueries::_bind_methods() {
	BIND_CONSTANT(ALL_LAYERS);
	BIND_CONSTANT(DEFAULT_RAYCAST_LAYERS);
	BIND_CONSTANT(MAX_RESULTS);

	const Variant inf = Math::INF;
	const Variant default_mask = (int64_t)DEFAULT_RAYCAST_LAYERS;
	const Variant all_mask = (int64_t)ALL_LAYERS;

	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("raycast", "context", "origin", "direction", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::raycast, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("raycast_all", "context", "origin", "direction", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::raycast_all, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("linecast", "context", "from", "to", "layer_mask", "include_triggers"), &PhysicsQueries::linecast, DEFVAL(default_mask), DEFVAL(true));

	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("sphere_cast", "context", "origin", "radius", "direction", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::sphere_cast, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("sphere_cast_all", "context", "origin", "radius", "direction", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::sphere_cast_all, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("box_cast", "context", "center", "half_extents", "direction", "orientation", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::box_cast, DEFVAL(Quaternion()), DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("box_cast_all", "context", "center", "half_extents", "direction", "orientation", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::box_cast_all, DEFVAL(Quaternion()), DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("capsule_cast", "context", "point1", "point2", "radius", "direction", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::capsule_cast, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("capsule_cast_all", "context", "point1", "point2", "radius", "direction", "max_distance", "layer_mask", "include_triggers"), &PhysicsQueries::capsule_cast_all, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));

	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("overlap_sphere", "context", "position", "radius", "layer_mask", "include_triggers"), &PhysicsQueries::overlap_sphere, DEFVAL(all_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("overlap_box", "context", "center", "half_extents", "orientation", "layer_mask", "include_triggers"), &PhysicsQueries::overlap_box, DEFVAL(Quaternion()), DEFVAL(all_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("overlap_capsule", "context", "point0", "point1", "radius", "layer_mask", "include_triggers"), &PhysicsQueries::overlap_capsule, DEFVAL(all_mask), DEFVAL(true));

	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("check_sphere", "context", "position", "radius", "layer_mask", "include_triggers"), &PhysicsQueries::check_sphere, DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("check_box", "context", "center", "half_extents", "orientation", "layer_mask", "include_triggers"), &PhysicsQueries::check_box, DEFVAL(Quaternion()), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("check_capsule", "context", "point0", "point1", "radius", "layer_mask", "include_triggers"), &PhysicsQueries::check_capsule, DEFVAL(default_mask), DEFVAL(true));

	ClassDB::bind_static_method("PhysicsQueries", D_METHOD("closest_point", "point", "collider"), &PhysicsQueries::closest_point);
}

#endif // PHYSICS_3D_DISABLED
