/**************************************************************************/
/*  physics_queries_2d.h                                                  */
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

#include "core/math/transform_2d.h"
#include "core/math/vector2.h"
#include "core/object/object.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

class Node;

// Physics queries with the names and defaults of Unity's static `Physics2D` class
// (Raycast, RaycastAll, Linecast, CircleCast, BoxCast, OverlapPoint, OverlapCircle, OverlapBox, OverlapArea).
// See PhysicsQueries for the 3D version; the conventions are the same: the first argument is any node inside
// the scene tree, layer masks are bit masks (layer N is bit N) whose default leaves out layer 2, and a hit
// is a dictionary with collider, collider_id, rid, shape, position, normal, distance and fraction.
// Angles are in degrees, in the rotation direction of Godot's 2D transforms. Sizes are full sizes, like in Unity.
class PhysicsQueries2D : public Object {
	GDCLASS(PhysicsQueries2D, Object);

protected:
	static void _bind_methods();

public:
	static constexpr uint32_t ALL_LAYERS = 0xFFFFFFFF;
	static constexpr uint32_t DEFAULT_RAYCAST_LAYERS = 0xFFFFFFFB; // All but layer 2.
	static constexpr int MAX_RESULTS = 1024; // Upper limit for the "All" casts and overlaps.

	static Dictionary raycast(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_direction, real_t p_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> raycast_all(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_direction, real_t p_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static Dictionary linecast(const Node *p_context, const Vector2 &p_from, const Vector2 &p_to, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);

	static Dictionary circle_cast(const Node *p_context, const Vector2 &p_origin, real_t p_radius, const Vector2 &p_direction, real_t p_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> circle_cast_all(const Node *p_context, const Vector2 &p_origin, real_t p_radius, const Vector2 &p_direction, real_t p_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static Dictionary box_cast(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_size, real_t p_angle, const Vector2 &p_direction, real_t p_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Dictionary> box_cast_all(const Node *p_context, const Vector2 &p_origin, const Vector2 &p_size, real_t p_angle, const Vector2 &p_direction, real_t p_distance = Math::INF, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);

	static TypedArray<Object> overlap_point(const Node *p_context, const Vector2 &p_point, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Object> overlap_circle(const Node *p_context, const Vector2 &p_point, real_t p_radius, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Object> overlap_box(const Node *p_context, const Vector2 &p_point, const Vector2 &p_size, real_t p_angle = 0, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
	static TypedArray<Object> overlap_area(const Node *p_context, const Vector2 &p_point_a, const Vector2 &p_point_b, uint32_t p_layer_mask = DEFAULT_RAYCAST_LAYERS, bool p_include_triggers = true);
};
