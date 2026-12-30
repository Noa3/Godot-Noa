/**************************************************************************/
/*  net_lag_compensator.h                                                 */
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

#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "core/variant/dictionary.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/node.h"

// Hit tests against the world as the shooter saw it.
//
// A shot reaches the server a moment after the shooter pressed the button, and the shooter saw the other players
// where they were about 100 to 200 ms earlier. The server remembers where every registered target and its hitboxes
// were in the last fraction of a second and tests the shot against that moment ("rewind"). The hitboxes are simple
// shapes (sphere, capsule, box) that are tested by calculation, so the server needs no physics world for it, and it
// works in 2D and 3D. The server stays in charge: it clamps how far it goes back, checks where the shot starts and
// how often a player shoots, and only then reports a hit.
//
// For very large worlds the shot can start at a WorldPosition: then the targets are measured against it with the
// exact difference of two world positions, and there is no rounding error at long range.

// The geometry is separate and static so that it can be tested without a scene.
struct NetHitMath {
	// Ray against a sphere. Returns the distance along the ray (direction must have length 1) or -1.
	static real_t ray_sphere(const Vector3 &p_origin, const Vector3 &p_direction, const Vector3 &p_center, real_t p_radius, Vector3 *r_normal = nullptr);
	// Ray against a capsule whose axis is the local Y axis of p_xform; p_height includes both caps.
	static real_t ray_capsule(const Vector3 &p_origin, const Vector3 &p_direction, const Transform3D &p_xform, real_t p_radius, real_t p_height, Vector3 *r_normal = nullptr);
	// Ray against a box (full size in p_size) in the space of p_xform.
	static real_t ray_box(const Vector3 &p_origin, const Vector3 &p_direction, const Transform3D &p_xform, const Vector3 &p_size, Vector3 *r_normal = nullptr);
};

class NetLagCompensator : public Node {
	GDCLASS(NetLagCompensator, Node);

public:
	enum HitShape {
		SHAPE_SPHERE, // size.x = radius
		SHAPE_CAPSULE, // size.x = radius, size.y = total height (axis = local Y)
		SHAPE_BOX, // size = full extents
	};

private:
	struct Hitbox {
		StringName name;
		HitShape shape = SHAPE_SPHERE;
		Vector3 size = Vector3(0.5, 1.0, 0.5);
		Transform3D offset; // In the space of the target.
	};

	struct Frame {
		int64_t tick = -1;
		Transform3D xform;
		Variant world_position; // A copy (WorldPosition), or nil.
	};

	struct Target {
		ObjectID id;
		String world_position_property;
		int owner_peer = 0; // 0 = multiplayer authority of the node.
		LocalVector<Hitbox> hitboxes;
		LocalVector<Frame> frames; // Ring buffer, newest at (head).
		int head = 0;
		int count = 0;
	};

	HashMap<ObjectID, Target> targets;
	double max_rewind = 0.3;
	double max_origin_distance = 4.0;
	double min_shot_interval = 0.01;
	double max_range = 1000.0;
	double view_delay = 0.1;
	bool enabled = true;
	int64_t last_recorded_tick = -1;

	HashMap<int, double> last_shot_time;
	int64_t stat_shots = 0;
	int64_t stat_hits = 0;
	int64_t stat_rejected = 0;
	int64_t stat_clamped = 0;
	bool warned_no_clock = false;
	int local_sender = 0; // Set while the host's own shot goes through _net_shot().
	Ref<MultiplayerAPI> connected_api; // The API whose peer_disconnected signal is connected (only while in the tree).

	void _on_peer_disconnected(int p_id);

	int _frame_capacity() const;
	bool _read_node(Node *p_node, const Target &p_target, Frame &r_frame) const;
	void _record(int64_t p_tick);
	const Frame *_frame_at(const Target &p_target, int64_t p_tick) const;
	int _owner_of(const Target &p_target, Node *p_node) const;

	Dictionary _raycast_impl(const Variant &p_origin, const Variant &p_direction, double p_max_distance, int64_t p_tick, Node *p_ignore) const;

	void _net_shot(const Variant &p_origin, const Variant &p_direction, double p_max_distance, int64_t p_view_tick);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_enabled(bool p_enabled) { enabled = p_enabled; }
	bool is_enabled() const { return enabled; }
	void set_max_rewind(double p_seconds) { max_rewind = CLAMP(p_seconds, 0.0, 2.0); }
	double get_max_rewind() const { return max_rewind; }
	void set_max_origin_distance(double p_distance) { max_origin_distance = MAX(0.0, p_distance); }
	double get_max_origin_distance() const { return max_origin_distance; }
	void set_min_shot_interval(double p_seconds) { min_shot_interval = MAX(0.0, p_seconds); }
	double get_min_shot_interval() const { return min_shot_interval; }
	void set_max_range(double p_range) { max_range = MAX(0.001, p_range); }
	double get_max_range() const { return max_range; }
	void set_view_delay(double p_seconds) { view_delay = CLAMP(p_seconds, 0.0, 1.0); }
	double get_view_delay() const { return view_delay; }

	void register_target(Node *p_node, const String &p_world_position_property = String(), int p_owner_peer = 0);
	void unregister_target(Node *p_node);
	void add_hitbox(Node *p_node, const StringName &p_name, HitShape p_shape, const Vector3 &p_size, const Vector3 &p_offset = Vector3());
	void clear_hitboxes(Node *p_node);
	bool has_target(Node *p_node) const;

	// Remembers where everything is now, as the state of the given tick. Done by itself every tick; only a game that
	// runs its own tick loop (or a test) needs to call it.
	void record_frame(int64_t p_tick) { _record(p_tick); }
	int64_t get_view_tick() const;
	Dictionary raycast(const Variant &p_origin, const Variant &p_direction, double p_max_distance = 1000.0, int64_t p_tick = -1, Node *p_ignore = nullptr) const;
	Array overlap_sphere(const Variant &p_center, double p_radius, int64_t p_tick = -1) const;
	void fire(const Variant &p_origin, const Variant &p_direction, double p_max_distance = 1000.0);
	Dictionary get_statistics() const;

	NetLagCompensator();
};

VARIANT_ENUM_CAST(NetLagCompensator::HitShape);
