/**************************************************************************/
/*  physics_queries.h                                                     */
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

#pragma once

#include "core/math/basis.h"
#include "core/math/quaternion.h"
#include "core/math/transform_3d.h"
#include "core/math/vector3.h"
#include "core/object/object.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

class Node;
class PhysicsDirectSpaceState3D;

// Physics queries with the names and defaults of Unity's static `Physics` class
// (Raycast, RaycastAll, SphereCast, OverlapSphere, CheckSphere, ClosestPoint, ...).
// The first argument of every query is any node that is inside the scene tree; its world is searched.
// A layer mask is a plain bit mask: layer N is bit N, the same bit as `collision_layer` / `collision_mask`
// (which the Unity importer fills from the Unity layer). Like in the Unity API, the default mask leaves out
// layer 2 ("Ignore Raycast"). Results are dictionaries ("hits") with the keys:
// collider, collider_id, rid, shape, position, normal, distance and face_index (rays only).
// An empty dictionary means "no hit". Like all direct space state queries, they have to be called
// from the physics process (or while the physics server is not stepping).
class PhysicsQueries : public Object {
	GDCLASS(PhysicsQueries, Object);

protected:
	static void _bind_methods();

public:
	static constexpr uint32_t ALL_LAYERS = 0xFFFFFFFF;
	static constexpr uint32_t DEFAULT_RAYCAST_LAYERS = 0xFFFFFFFB; // All but layer 2.
	static constexpr int MAX_RESULTS = 1024; // Upper limit for the "All" casts and overlaps.

	static Dictionary raycast(const Node *p_context, const Vector3 &p_origin, const Vector3 &p_direction, real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> raycast_all(const Node *p_context, const Vector3 &p_origin, const Vector3 &p_direction, real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static Dictionary linecast(const Node *p_context, const Vector3 &p_from, const Vector3 &p_to, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);

	static Dictionary sphere_cast(const Node *p_context, const Vector3 &p_origin, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> sphere_cast_all(const Node *p_context, const Vector3 &p_origin, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static Dictionary box_cast(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Vector3 &p_direction, const Quaternion &p_orientation = Quaternion(), real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> box_cast_all(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Vector3 &p_direction, const Quaternion &p_orientation = Quaternion(), real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static Dictionary capsule_cast(const Node *p_context, const Vector3 &p_point1, const Vector3 &p_point2, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> capsule_cast_all(const Node *p_context, const Vector3 &p_point1, const Vector3 &p_point2, real_t p_radius, const Vector3 &p_direction, real_t p_max_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);

	static TypedArray<Object> overlap_sphere(const Node *p_context, const Vector3 &p_position, real_t p_radius, uint32_t p_layer_mask = ALL_LAYERS, bool p_include_triggers = true);
	static TypedArray<Object> overlap_box(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Quaternion &p_orientation = Quaternion(), uint32_t p_layer_mask = ALL_LAYERS, bool p_include_triggers = true);
	static TypedArray<Object> overlap_capsule(const Node *p_context, const Vector3 &p_point0, const Vector3 &p_point1, real_t p_radius, uint32_t p_layer_mask = ALL_LAYERS, bool p_include_triggers = true);

	static bool check_sphere(const Node *p_context, const Vector3 &p_position, real_t p_radius, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static bool check_box(const Node *p_context, const Vector3 &p_center, const Vector3 &p_half_extents, const Quaternion &p_orientation = Quaternion(), uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static bool check_capsule(const Node *p_context, const Vector3 &p_point0, const Vector3 &p_point1, real_t p_radius, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);

	// The point on (or in) the collision object that is closest to the point. A point inside returns itself.
	static Vector3 closest_point(const Vector3 &p_point, const Object *p_collider);
};
