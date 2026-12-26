/**************************************************************************/
/*  projectile_tracer_3d.h                                                */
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

#include "world_position.h"

#include "core/object/ref_counted.h"
#include "core/templates/rid.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

class FloatingOrigin;
class PhysicsDirectSpaceState3D;

// Follows a fast moving shot (bullet, arrow, laser) through the physics world in short straight pieces.
// The position and speed are kept in 64-bit floats, relative to where the shot started, so a shot that
// flies for kilometers does not lose precision, and a shot that is faster than one physics step per wall
// cannot tunnel, because every piece is a ray from the last position to the next.
class ProjectileTracer3D : public RefCounted {
	GDCLASS(ProjectileTracer3D, RefCounted);

	Vector3 gravity;
	double drag_linear = 0.0;
	double drag_quadratic = 0.0;
	double max_segment_length = 50.0;
	double max_step_time = 0.1;
	double max_time = 30.0;
	uint32_t collision_mask = UINT32_MAX;
	bool collide_with_bodies = true;
	bool collide_with_areas = false;
	bool hit_from_inside = false;
	bool record_path = false;
	TypedArray<RID> exclude;
	ObjectID origin_id;

	// State, in the absolute coordinates of the world (cell * cell size + offset), 64 bit.
	double pos[3] = { 0, 0, 0 };
	double vel[3] = { 0, 0, 0 };
	double time = 0.0;
	double distance = 0.0;
	int segments = 0;
	bool started = false;
	PackedVector3Array path;

	FloatingOrigin *_get_origin() const;
	void _origin_cell(double r_cell_origin[3]) const;
	Vector3 _to_local(const double p_abs[3]) const;
	void _from_local(const Vector3 &p_local, double r_abs[3]) const;
	Dictionary _make_result(bool p_hit) const;

protected:
	static void _bind_methods();

public:
	void set_gravity(const Vector3 &p_gravity) { gravity = p_gravity; }
	Vector3 get_gravity() const { return gravity; }
	void set_drag_linear(double p_drag) { drag_linear = MAX(p_drag, 0.0); }
	double get_drag_linear() const { return drag_linear; }
	void set_drag_quadratic(double p_drag) { drag_quadratic = MAX(p_drag, 0.0); }
	double get_drag_quadratic() const { return drag_quadratic; }
	void set_max_segment_length(double p_length) { max_segment_length = MAX(p_length, 0.01); }
	double get_max_segment_length() const { return max_segment_length; }
	void set_max_step_time(double p_time) { max_step_time = MAX(p_time, 0.0001); }
	double get_max_step_time() const { return max_step_time; }
	void set_max_time(double p_time) { max_time = MAX(p_time, 0.0); }
	double get_max_time() const { return max_time; }
	void set_collision_mask(uint32_t p_mask) { collision_mask = p_mask; }
	uint32_t get_collision_mask() const { return collision_mask; }
	void set_collide_with_bodies(bool p_enable) { collide_with_bodies = p_enable; }
	bool is_collide_with_bodies_enabled() const { return collide_with_bodies; }
	void set_collide_with_areas(bool p_enable) { collide_with_areas = p_enable; }
	bool is_collide_with_areas_enabled() const { return collide_with_areas; }
	void set_hit_from_inside(bool p_enable) { hit_from_inside = p_enable; }
	bool is_hit_from_inside_enabled() const { return hit_from_inside; }
	void set_record_path(bool p_enable) { record_path = p_enable; }
	bool is_record_path_enabled() const { return record_path; }
	void set_exclude(const TypedArray<RID> &p_exclude) { exclude = p_exclude; }
	TypedArray<RID> get_exclude() const { return exclude; }
	void set_origin(Object *p_origin);
	Object *get_origin() const;

	void start(const Vector3 &p_position, const Vector3 &p_velocity);
	void start_at(const Ref<WorldPosition> &p_position, const Vector3 &p_velocity);
	Dictionary advance(Object *p_space, double p_delta);
	Dictionary trace(Object *p_space, const Vector3 &p_position, const Vector3 &p_velocity, double p_max_time = -1.0);

	Vector3 get_position() const;
	Ref<WorldPosition> get_world_position() const;
	Vector3 get_velocity() const { return Vector3((real_t)vel[0], (real_t)vel[1], (real_t)vel[2]); }
	double get_time() const { return time; }
	double get_distance() const { return distance; }
	PackedVector3Array get_path() const { return path; }

	ProjectileTracer3D();
};
