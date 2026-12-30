/**************************************************************************/
/*  physics_queries_2d.cpp                                                */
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

#include "physics_queries_2d.h"

#ifndef PHYSICS_2D_DISABLED
#include "core/object/class_db.h"
#include "scene/main/node.h"
#include "scene/main/viewport.h"
#include "scene/resources/2d/circle_shape_2d.h"
#include "scene/resources/2d/rectangle_shape_2d.h"
#include "scene/resources/world_2d.h"
#include "servers/physics_2d/physics_server_2d.h"

namespace {

// Distance used for an unlimited ray. Large, but small enough to keep float precision usable.
constexpr real_t UNLIMITED_DISTANCE = 1.0e7;
// Margin used to find the contact of a sweep that just touches a shape.
constexpr real_t CONTACT_MARGIN = 0.2;
// Upper limit of casts used to refine the distance of a sweep hit.
constexpr int MAX_REFINEMENTS = 12;

PhysicsDirectSpaceState2D *_get_space(const Node *p_context) {
	ERR_FAIL_NULL_V_MSG(p_context, nullptr, "The context node of a physics query must not be null.");
	Viewport *viewport = p_context->get_viewport();
	ERR_FAIL_NULL_V_MSG(viewport, nullptr, "The context node of a physics query has to be inside the scene tree.");
	Ref<World2D> world = viewport->find_world_2d();
	ERR_FAIL_COND_V(world.is_null(), nullptr);
	return world->get_direct_space_state();
}

real_t _clamp_distance(real_t p_distance) {
	if (Math::is_nan(p_distance)) {
		return 0;
	}
	return MIN(MAX(p_distance, (real_t)0), UNLIMITED_DISTANCE);
}

Dictionary _make_hit(const Vector2 &p_position, const Vector2 &p_normal, real_t p_distance, real_t p_total, RID p_rid, ObjectID p_collider_id, int p_shape) {
	Dictionary hit;
	hit["collider"] = p_collider_id.is_valid() ? Variant(ObjectDB::get_instance(p_collider_id)) : Variant();
	hit["collider_id"] = p_collider_id;
	hit["rid"] = p_rid;
	hit["shape"] = p_shape;
	hit["position"] = p_position;
	hit["normal"] = p_normal;
	hit["distance"] = p_distance;
	hit["fraction"] = p_total > 0 ? p_distance / p_total : (real_t)0;
	return hit;
}

bool _ray(PhysicsDirectSpaceState2D *p_space, const Vector2 &p_from, const Vector2 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers, const HashSet<RID> &p_exclude, Dictionary &r_hit) {
	PhysicsServer2DTypes::RayParameters params;
	params.from = p_from;
	params.to = p_from + p_direction * p_distance;
	params.exclude = p_exclude;
	params.collision_mask = p_mask;
	params.collide_with_bodies = true;
	params.collide_with_areas = p_triggers;
	params.hit_from_inside = false;

	PhysicsServer2DTypes::RayResult result;
	if (!p_space->intersect_ray(params, result)) {
		return false;
	}
	r_hit = _make_hit(result.position, result.normal, p_from.distance_to(result.position), p_distance, result.rid, result.collider_id, result.shape);
	return true;
}

Dictionary _ray_first(const Node *p_context, const Vector2 &p_from, const Vector2 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers) {
	PhysicsDirectSpaceState2D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, Dictionary());
	const Vector2 dir = p_direction.normalized();
	if (dir == Vector2()) {
		return Dictionary();
	}
	Dictionary hit;
	_ray(space, p_from, dir, _clamp_distance(p_distance), p_mask, p_triggers, HashSet<RID>(), hit);
	return hit;
}

// Casts a shape from p_xform along p_direction. The hit is the closest collision object that
// the shape does not already overlap at the start.
bool _sweep(PhysicsDirectSpaceState2D *p_space, RID p_shape, const Transform2D &p_xform, const Vector2 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers, const HashSet<RID> &p_exclude, Dictionary &r_hit) {
	PhysicsServer2DTypes::ShapeParameters params;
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
	PhysicsServer2DTypes::ShapeParameters rest = params;
	rest.motion = Vector2();
	rest.transform.columns[2] = p_xform.columns[2] + p_direction * hit_distance;
	PhysicsServer2DTypes::ShapeRestInfo info;
	bool found = false;
	for (const real_t margin : { CONTACT_MARGIN, CONTACT_MARGIN * 10 }) {
		rest.margin = margin;
		if (p_space->rest_info(rest, &info)) {
			found = true;
			break;
		}
	}
	if (!found) {
		r_hit = _make_hit(rest.transform.get_origin(), -p_direction, hit_distance, p_distance, RID(), ObjectID(), 0);
		return true;
	}
	r_hit = _make_hit(info.point, info.normal, hit_distance, p_distance, info.rid, info.collider_id, info.shape);
	return true;
}

Dictionary _sweep_first(const Node *p_context, RID p_shape, const Transform2D &p_xform, const Vector2 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers) {
	PhysicsDirectSpaceState2D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, Dictionary());
	const Vector2 dir = p_direction.normalized();
	if (dir == Vector2()) {
		return Dictionary();
	}
	Dictionary hit;
	_sweep(space, p_shape, p_xform, dir, _clamp_distance(p_distance), p_mask, p_triggers, HashSet<RID>(), hit);
	return hit;
}

TypedArray<Dictionary> _sweep_all(const Node *p_context, RID p_shape, const Transform2D &p_xform, const Vector2 &p_direction, real_t p_distance, uint32_t p_mask, bool p_triggers) {
	TypedArray<Dictionary> hits;
	PhysicsDirectSpaceState2D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, hits);
	const Vector2 dir = p_direction.normalized();
	if (dir == Vector2()) {
		return hits;
	}
	const real_t distance = _clamp_distance(p_distance);
	HashSet<RID> exclude;
	while (hits.size() < PhysicsQueries2D::MAX_RESULTS) {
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

TypedArray<Object> _collect(const PhysicsServer2DTypes::ShapeResult *p_results, int p_count) {
	TypedArray<Object> colliders;
	HashSet<ObjectID> seen;
	for (int i = 0; i < p_count; i++) {
		const ObjectID id = p_results[i].collider_id;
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

TypedArray<Object> _overlap(const Node *p_context, RID p_shape, const Transform2D &p_xform, uint32_t p_mask, bool p_triggers) {
	PhysicsDirectSpaceState2D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, TypedArray<Object>());

	PhysicsServer2DTypes::ShapeParameters params;
	params.shape_rid = p_shape;
	params.transform = p_xform;
	params.collision_mask = p_mask;
	params.collide_with_bodies = true;
	params.collide_with_areas = p_triggers;

	Vector<PhysicsServer2DTypes::ShapeResult> results;
	results.resize(PhysicsQueries2D::MAX_RESULTS);
	const int count = space->intersect_shape(params, results.ptrw(), PhysicsQueries2D::MAX_RESULTS);
	return _collect(results.ptr(), count);
}

Ref<CircleShape2D> _make_circle(real_t p_radius) {
	Ref<CircleShape2D> shape;
	shape.instantiate();
	shape->set_radius(MAX(p_radius, (real_t)0));
	return shape;
}

Ref<RectangleShape2D> _make_box(const Vector2 &p_size) {
	Ref<RectangleShape2D> shape;
	shape.instantiate();
	shape->set_size(p_size.abs());
	return shape;
}

} //namespace

Dictionary PhysicsQueries2D::raycast(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_direction, real_t p_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	return _ray_first(p_context, p_origin, p_direction, p_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries2D::raycast_all(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_direction, real_t p_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	TypedArray<Dictionary> hits;
	PhysicsDirectSpaceState2D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, hits);
	const Vector2 dir = p_direction.normalized();
	if (dir == Vector2()) {
		return hits;
	}
	const real_t distance = _clamp_distance(p_distance);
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

Dictionary PhysicsQueries2D::linecast(const Node *p_context, const Vector2 &p_from, const Vector2 &p_to, uint32_t p_layer_mask, bool p_include_triggers) {
	return _ray_first(p_context, p_from, p_to - p_from, p_from.distance_to(p_to), p_layer_mask, p_include_triggers);
}

Dictionary PhysicsQueries2D::circle_cast(const Node *p_context, const Vector2 &p_origin, real_t p_radius, const Vector2 &p_direction, real_t p_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<CircleShape2D> shape = _make_circle(p_radius);
	return _sweep_first(p_context, shape->get_rid(), Transform2D(0, p_origin), p_direction, p_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries2D::circle_cast_all(const Node *p_context, const Vector2 &p_origin, real_t p_radius, const Vector2 &p_direction, real_t p_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<CircleShape2D> shape = _make_circle(p_radius);
	return _sweep_all(p_context, shape->get_rid(), Transform2D(0, p_origin), p_direction, p_distance, p_layer_mask, p_include_triggers);
}

Dictionary PhysicsQueries2D::box_cast(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_size, real_t p_angle, const Vector2 &p_direction, real_t p_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<RectangleShape2D> shape = _make_box(p_size);
	return _sweep_first(p_context, shape->get_rid(), Transform2D(Math::deg_to_rad(p_angle), p_origin), p_direction, p_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Dictionary> PhysicsQueries2D::box_cast_all(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_size, real_t p_angle, const Vector2 &p_direction, real_t p_distance, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<RectangleShape2D> shape = _make_box(p_size);
	return _sweep_all(p_context, shape->get_rid(), Transform2D(Math::deg_to_rad(p_angle), p_origin), p_direction, p_distance, p_layer_mask, p_include_triggers);
}

TypedArray<Object> PhysicsQueries2D::overlap_point(const Node *p_context, const Vector2 &p_point, uint32_t p_layer_mask, bool p_include_triggers) {
	PhysicsDirectSpaceState2D *space = _get_space(p_context);
	ERR_FAIL_NULL_V(space, TypedArray<Object>());

	PhysicsServer2DTypes::PointParameters params;
	params.position = p_point;
	params.collision_mask = p_layer_mask;
	params.collide_with_bodies = true;
	params.collide_with_areas = p_include_triggers;

	Vector<PhysicsServer2DTypes::ShapeResult> results;
	results.resize(MAX_RESULTS);
	const int count = space->intersect_point(params, results.ptrw(), MAX_RESULTS);
	return _collect(results.ptr(), count);
}

TypedArray<Object> PhysicsQueries2D::overlap_circle(const Node *p_context, const Vector2 &p_point, real_t p_radius, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<CircleShape2D> shape = _make_circle(p_radius);
	return _overlap(p_context, shape->get_rid(), Transform2D(0, p_point), p_layer_mask, p_include_triggers);
}

TypedArray<Object> PhysicsQueries2D::overlap_box(const Node *p_context, const Vector2 &p_point, const Vector2 &p_size, real_t p_angle, uint32_t p_layer_mask, bool p_include_triggers) {
	Ref<RectangleShape2D> shape = _make_box(p_size);
	return _overlap(p_context, shape->get_rid(), Transform2D(Math::deg_to_rad(p_angle), p_point), p_layer_mask, p_include_triggers);
}

TypedArray<Object> PhysicsQueries2D::overlap_area(const Node *p_context, const Vector2 &p_point_a, const Vector2 &p_point_b, uint32_t p_layer_mask, bool p_include_triggers) {
	const Rect2 rect = Rect2(p_point_a, Vector2()).expand(p_point_b);
	Ref<RectangleShape2D> shape = _make_box(rect.size);
	return _overlap(p_context, shape->get_rid(), Transform2D(0, rect.get_center()), p_layer_mask, p_include_triggers);
}

void PhysicsQueries2D::_bind_methods() {
	BIND_CONSTANT(ALL_LAYERS);
	BIND_CONSTANT(DEFAULT_RAYCAST_LAYERS);
	BIND_CONSTANT(MAX_RESULTS);

	const Variant inf = Math::INF;
	const Variant default_mask = (int64_t)DEFAULT_RAYCAST_LAYERS;

	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("raycast", "context", "origin", "direction", "distance", "layer_mask", "include_triggers"), &PhysicsQueries2D::raycast, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("raycast_all", "context", "origin", "direction", "distance", "layer_mask", "include_triggers"), &PhysicsQueries2D::raycast_all, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("linecast", "context", "from", "to", "layer_mask", "include_triggers"), &PhysicsQueries2D::linecast, DEFVAL(default_mask), DEFVAL(true));

	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("circle_cast", "context", "origin", "radius", "direction", "distance", "layer_mask", "include_triggers"), &PhysicsQueries2D::circle_cast, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("circle_cast_all", "context", "origin", "radius", "direction", "distance", "layer_mask", "include_triggers"), &PhysicsQueries2D::circle_cast_all, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("box_cast", "context", "origin", "size", "angle", "direction", "distance", "layer_mask", "include_triggers"), &PhysicsQueries2D::box_cast, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("box_cast_all", "context", "origin", "size", "angle", "direction", "distance", "layer_mask", "include_triggers"), &PhysicsQueries2D::box_cast_all, DEFVAL(inf), DEFVAL(default_mask), DEFVAL(true));

	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("overlap_point", "context", "point", "layer_mask", "include_triggers"), &PhysicsQueries2D::overlap_point, DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("overlap_circle", "context", "point", "radius", "layer_mask", "include_triggers"), &PhysicsQueries2D::overlap_circle, DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("overlap_box", "context", "point", "size", "angle", "layer_mask", "include_triggers"), &PhysicsQueries2D::overlap_box, DEFVAL(0.0), DEFVAL(default_mask), DEFVAL(true));
	ClassDB::bind_static_method("PhysicsQueries2D", D_METHOD("overlap_area", "context", "point_a", "point_b", "layer_mask", "include_triggers"), &PhysicsQueries2D::overlap_area, DEFVAL(default_mask), DEFVAL(true));
}

#endif // PHYSICS_2D_DISABLED
