/**************************************************************************/
/*  net_lag_compensator.cpp                                               */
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

#include "net_lag_compensator.h"

#include "net_clock.h"
#include "net_world.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#ifndef _2D_DISABLED
#include "scene/2d/node_2d.h"
#endif // _2D_DISABLED
#ifndef _3D_DISABLED
#include "scene/3d/node_3d.h"
#endif // _3D_DISABLED
#include "scene/main/multiplayer_api.h"

// ---------------------------------------------------------------------------------------------------------------------
// Geometry

// Smallest t >= 0 where origin + t * direction touches the sphere. The direction does not have to be normalized, t
// then counts in lengths of the direction. 0 if the origin is already inside.
static real_t _ray_sphere_t(const Vector3 &p_origin, const Vector3 &p_dir, const Vector3 &p_center, real_t p_radius) {
	const Vector3 m = p_origin - p_center;
	const real_t a = p_dir.dot(p_dir);
	const real_t c = m.dot(m) - p_radius * p_radius;
	if (c <= 0) {
		return 0;
	}
	const real_t b = m.dot(p_dir);
	if (a < CMP_EPSILON || b >= 0) {
		return -1;
	}
	const real_t disc = b * b - a * c;
	if (disc < 0) {
		return -1;
	}
	const real_t t = (-b - Math::sqrt(disc)) / a;
	return t >= 0 ? t : -1;
}

real_t NetHitMath::ray_sphere(const Vector3 &p_origin, const Vector3 &p_direction, const Vector3 &p_center, real_t p_radius, Vector3 *r_normal) {
	const real_t t = _ray_sphere_t(p_origin, p_direction, p_center, p_radius);
	if (t >= 0 && r_normal) {
		*r_normal = t == 0 ? -p_direction : (p_origin + p_direction * t - p_center).normalized();
	}
	return t;
}

real_t NetHitMath::ray_capsule(const Vector3 &p_origin, const Vector3 &p_direction, const Transform3D &p_xform, real_t p_radius, real_t p_height, Vector3 *r_normal) {
	// Work in the space of the capsule, with the same ray parameter.
	const Transform3D inv = p_xform.affine_inverse();
	const Vector3 o = inv.xform(p_origin);
	const Vector3 d = inv.basis.xform(p_direction);
	const real_t h = MAX(real_t(0), p_height * 0.5f - p_radius);
	const real_t r2 = p_radius * p_radius;

	// Inside?
	const real_t cy = CLAMP(o.y, -h, h);
	if (Vector3(o.x, o.y - cy, o.z).length_squared() <= r2) {
		if (r_normal) {
			*r_normal = -p_direction;
		}
		return 0;
	}
	real_t best = -1;
	Vector3 local_hit_center;
	bool on_cylinder = false;
	// The side.
	const real_t a = d.x * d.x + d.z * d.z;
	if (a > CMP_EPSILON) {
		const real_t b = o.x * d.x + o.z * d.z;
		const real_t c = o.x * o.x + o.z * o.z - r2;
		const real_t disc = b * b - a * c;
		if (c > 0 && disc >= 0) {
			const real_t t = (-b - Math::sqrt(disc)) / a;
			if (t >= 0 && Math::abs(o.y + d.y * t) <= h) {
				best = t;
				on_cylinder = true;
			}
		}
	}
	// The two round ends.
	for (int side = -1; side <= 1; side += 2) {
		const Vector3 center(0, h * side, 0);
		const real_t t = _ray_sphere_t(o, d, center, p_radius);
		if (t >= 0 && (best < 0 || t < best)) {
			best = t;
			local_hit_center = center;
			on_cylinder = false;
		}
	}
	if (best >= 0 && r_normal) {
		const Vector3 hit = o + d * best;
		Vector3 n = on_cylinder ? Vector3(hit.x, 0, hit.z) : hit - local_hit_center;
		*r_normal = p_xform.basis.xform(n).normalized();
	}
	return best;
}

real_t NetHitMath::ray_box(const Vector3 &p_origin, const Vector3 &p_direction, const Transform3D &p_xform, const Vector3 &p_size, Vector3 *r_normal) {
	const Transform3D inv = p_xform.affine_inverse();
	const Vector3 o = inv.xform(p_origin);
	const Vector3 d = inv.basis.xform(p_direction);
	const Vector3 half = p_size * 0.5f;
	real_t tmin = 0;
	real_t tmax = Math::INF;
	int axis = -1;
	real_t sign = 1;
	for (int i = 0; i < 3; i++) {
		if (Math::abs(d[i]) < CMP_EPSILON) {
			if (Math::abs(o[i]) > half[i]) {
				return -1;
			}
			continue;
		}
		real_t t1 = (-half[i] - o[i]) / d[i];
		real_t t2 = (half[i] - o[i]) / d[i];
		real_t s = -1; // Entering through the negative side.
		if (t1 > t2) {
			SWAP(t1, t2);
			s = 1;
		}
		if (t1 > tmin) {
			tmin = t1;
			axis = i;
			sign = s;
		}
		tmax = MIN(tmax, t2);
		if (tmin > tmax) {
			return -1;
		}
	}
	if (r_normal) {
		if (axis < 0) {
			*r_normal = -p_direction; // The origin is inside.
		} else {
			Vector3 n;
			n[axis] = sign;
			*r_normal = p_xform.basis.xform(n).normalized();
		}
	}
	return tmin;
}

// ---------------------------------------------------------------------------------------------------------------------
// Helpers

namespace {
enum RayMode {
	MODE_3D,
	MODE_2D,
	MODE_WORLD,
};

bool _is_world_position(const Variant &p_value) {
	if (p_value.get_type() != Variant::OBJECT) {
		return false;
	}
	Object *obj = p_value;
	return obj && obj->has_method(SNAME("relative_to"));
}

Variant _call(const Variant &p_object, const StringName &p_method, const Variant &p_arg, bool p_has_arg) {
	Variant obj = p_object;
	Callable::CallError ce;
	const Variant *args[1] = { &p_arg };
	Variant ret;
	obj.callp(p_method, p_has_arg ? args : nullptr, p_has_arg ? 1 : 0, ret, ce);
	return ret;
}

bool _finite(const Vector3 &p_v) {
	return p_v.is_finite() && p_v.length() < 1e9;
}
} // namespace

NetLagCompensator::NetLagCompensator() {
	Dictionary config;
	config["rpc_mode"] = MultiplayerAPI::RPC_MODE_ANY_PEER;
	config["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_RELIABLE;
	config["call_local"] = false;
	config["channel"] = 0;
	rpc_config(SNAME("_net_shot"), config);
}

void NetLagCompensator::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &NetLagCompensator::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &NetLagCompensator::is_enabled);
	ClassDB::bind_method(D_METHOD("set_max_rewind", "seconds"), &NetLagCompensator::set_max_rewind);
	ClassDB::bind_method(D_METHOD("get_max_rewind"), &NetLagCompensator::get_max_rewind);
	ClassDB::bind_method(D_METHOD("set_max_origin_distance", "distance"), &NetLagCompensator::set_max_origin_distance);
	ClassDB::bind_method(D_METHOD("get_max_origin_distance"), &NetLagCompensator::get_max_origin_distance);
	ClassDB::bind_method(D_METHOD("set_min_shot_interval", "seconds"), &NetLagCompensator::set_min_shot_interval);
	ClassDB::bind_method(D_METHOD("get_min_shot_interval"), &NetLagCompensator::get_min_shot_interval);
	ClassDB::bind_method(D_METHOD("set_max_range", "range"), &NetLagCompensator::set_max_range);
	ClassDB::bind_method(D_METHOD("get_max_range"), &NetLagCompensator::get_max_range);
	ClassDB::bind_method(D_METHOD("set_view_delay", "seconds"), &NetLagCompensator::set_view_delay);
	ClassDB::bind_method(D_METHOD("get_view_delay"), &NetLagCompensator::get_view_delay);

	ClassDB::bind_method(D_METHOD("register_target", "node", "world_position_property", "owner_peer"), &NetLagCompensator::register_target, DEFVAL(String()), DEFVAL(0));
	ClassDB::bind_method(D_METHOD("unregister_target", "node"), &NetLagCompensator::unregister_target);
	ClassDB::bind_method(D_METHOD("add_hitbox", "node", "name", "shape", "size", "offset"), &NetLagCompensator::add_hitbox, DEFVAL(Vector3()));
	ClassDB::bind_method(D_METHOD("clear_hitboxes", "node"), &NetLagCompensator::clear_hitboxes);
	ClassDB::bind_method(D_METHOD("has_target", "node"), &NetLagCompensator::has_target);

	ClassDB::bind_method(D_METHOD("record_frame", "tick"), &NetLagCompensator::record_frame);
	ClassDB::bind_method(D_METHOD("get_view_tick"), &NetLagCompensator::get_view_tick);
	ClassDB::bind_method(D_METHOD("raycast", "origin", "direction", "max_distance", "tick", "ignore"), &NetLagCompensator::raycast, DEFVAL(1000.0), DEFVAL(-1), DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("overlap_sphere", "center", "radius", "tick"), &NetLagCompensator::overlap_sphere, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("fire", "origin", "direction", "max_distance"), &NetLagCompensator::fire, DEFVAL(1000.0));
	ClassDB::bind_method(D_METHOD("get_statistics"), &NetLagCompensator::get_statistics);
	ClassDB::bind_method(D_METHOD("_net_shot", "origin", "direction", "max_distance", "view_tick"), &NetLagCompensator::_net_shot);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_rewind", PROPERTY_HINT_RANGE, "0,2,0.01,suffix:s"), "set_max_rewind", "get_max_rewind");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "view_delay", PROPERTY_HINT_RANGE, "0,1,0.001,suffix:s"), "set_view_delay", "get_view_delay");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_origin_distance", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater"), "set_max_origin_distance", "get_max_origin_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_shot_interval", PROPERTY_HINT_RANGE, "0,5,0.001,suffix:s"), "set_min_shot_interval", "get_min_shot_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_range", PROPERTY_HINT_RANGE, "0.001,100000,0.1,or_greater"), "set_max_range", "get_max_range");

	ADD_SIGNAL(MethodInfo("shot_resolved", PropertyInfo(Variant::INT, "peer_id"), PropertyInfo(Variant::DICTIONARY, "result")));

	BIND_ENUM_CONSTANT(SHAPE_SPHERE);
	BIND_ENUM_CONSTANT(SHAPE_CAPSULE);
	BIND_ENUM_CONSTANT(SHAPE_BOX);
}

// ---------------------------------------------------------------------------------------------------------------------
// Targets

// Nodes that can be targets. A build without 2D or without 3D nodes (disable_2d, disable_3d) has no such nodes, so only the
// other kind counts there (and nothing at all if both are off).
static bool _is_target_node(const Node *p_node) {
#ifndef _3D_DISABLED
	if (Object::cast_to<Node3D>(p_node)) {
		return true;
	}
#endif // _3D_DISABLED
#ifndef _2D_DISABLED
	if (Object::cast_to<Node2D>(p_node)) {
		return true;
	}
#endif // _2D_DISABLED
	return false;
}

static bool _is_3d_node(const Node *p_node) {
#ifndef _3D_DISABLED
	return Object::cast_to<Node3D>(p_node) != nullptr;
#else
	return false;
#endif // _3D_DISABLED
}

// The place of a target as a 3D transform (a 2D node lies in the plane z = 0).
static bool _read_global_transform(Node *p_node, Transform3D &r_xform) {
#ifndef _3D_DISABLED
	if (Node3D *n3 = Object::cast_to<Node3D>(p_node)) {
		r_xform = n3->get_global_transform();
		return true;
	}
#endif // _3D_DISABLED
#ifndef _2D_DISABLED
	if (Node2D *n2 = Object::cast_to<Node2D>(p_node)) {
		const Transform2D x = n2->get_global_transform();
		r_xform = Transform3D(Basis(Vector3(x[0].x, x[0].y, 0), Vector3(x[1].x, x[1].y, 0), Vector3(0, 0, 1)), Vector3(x[2].x, x[2].y, 0));
		return true;
	}
#endif // _2D_DISABLED
	return false;
}

void NetLagCompensator::register_target(Node *p_node, const String &p_world_position_property, int p_owner_peer) {
	ERR_FAIL_NULL_MSG(p_node, "NetLagCompensator: register_target() needs a node.");
	ERR_FAIL_COND_MSG(!_is_target_node(p_node), vformat("NetLagCompensator: '%s' is neither a Node2D nor a Node3D and cannot be a target.", p_node->get_name()));
	Target &t = targets[p_node->get_instance_id()];
	t.id = p_node->get_instance_id();
	t.world_position_property = p_world_position_property;
	t.owner_peer = p_owner_peer;
}

void NetLagCompensator::unregister_target(Node *p_node) {
	ERR_FAIL_NULL(p_node);
	targets.erase(p_node->get_instance_id());
}

bool NetLagCompensator::has_target(Node *p_node) const {
	return p_node && targets.has(p_node->get_instance_id());
}

void NetLagCompensator::add_hitbox(Node *p_node, const StringName &p_name, HitShape p_shape, const Vector3 &p_size, const Vector3 &p_offset) {
	ERR_FAIL_NULL_MSG(p_node, "NetLagCompensator: add_hitbox() needs a node.");
	if (!has_target(p_node)) {
		register_target(p_node);
	}
	ERR_FAIL_COND_MSG(!has_target(p_node), "NetLagCompensator: the node could not be registered as a target.");
	ERR_FAIL_COND_MSG(p_size.x <= 0 || (p_shape != SHAPE_SPHERE && p_size.y <= 0) || (p_shape == SHAPE_BOX && p_size.z <= 0), "NetLagCompensator: the size of a hitbox must be positive.");
	Hitbox h;
	h.name = p_name;
	h.shape = p_shape;
	h.size = p_size;
	h.offset.origin = p_offset;
	targets[p_node->get_instance_id()].hitboxes.push_back(h);
}

void NetLagCompensator::clear_hitboxes(Node *p_node) {
	ERR_FAIL_NULL(p_node);
	Target *t = targets.getptr(p_node->get_instance_id());
	if (t) {
		t->hitboxes.clear();
	}
}

int NetLagCompensator::_frame_capacity() const {
	NetClock *clock = NetClock::get_active();
	const int rate = clock ? clock->get_tick_rate() : 60;
	return int(Math::ceil(max_rewind * rate)) + 3;
}

bool NetLagCompensator::_read_node(Node *p_node, const Target &p_target, Frame &r_frame) const {
	if (!p_node || !p_node->is_inside_tree()) {
		return false;
	}
	if (!_read_global_transform(p_node, r_frame.xform)) {
		return false;
	}
	r_frame.world_position = Variant();
	if (!p_target.world_position_property.is_empty()) {
		const Variant wp = p_node->get(p_target.world_position_property);
		if (_is_world_position(wp)) {
			r_frame.world_position = _call(wp, SNAME("duplicate"), Variant(), false); // A copy: the game may change it later.
		}
	} else if (_is_3d_node(p_node)) {
		// No property named: the exact position the netcode keeps for the character (a NetPredictor on it), or else the
		// node's position seen from this computer's origin (without an origin: from the zero point). Nil without the large
		// world module.
		r_frame.world_position = NetWorld::exact_position(p_node, "global_position");
	}
	return true;
}

void NetLagCompensator::_record(int64_t p_tick) {
	const int capacity = _frame_capacity();
	for (KeyValue<ObjectID, Target> &E : targets) {
		Target &t = E.value;
		Node *node = Object::cast_to<Node>(ObjectDB::get_instance(t.id));
		if (!node) {
			continue;
		}
		if (int(t.frames.size()) != capacity) {
			t.frames.resize(capacity);
			t.head = 0;
			t.count = 0;
		}
		Frame f;
		f.tick = p_tick;
		if (!_read_node(node, t, f)) {
			continue;
		}
		t.head = (t.head + 1) % capacity;
		t.frames[t.head] = f;
		t.count = MIN(t.count + 1, capacity);
	}
	// Forget targets whose node is gone.
	LocalVector<ObjectID> gone;
	for (const KeyValue<ObjectID, Target> &E : targets) {
		if (!ObjectDB::get_instance(E.key)) {
			gone.push_back(E.key);
		}
	}
	for (ObjectID id : gone) {
		targets.erase(id);
	}
}

const NetLagCompensator::Frame *NetLagCompensator::_frame_at(const Target &p_target, int64_t p_tick) const {
	const int capacity = p_target.frames.size();
	const Frame *best = nullptr;
	const Frame *oldest = nullptr;
	for (int i = 0; i < p_target.count; i++) {
		const Frame &f = p_target.frames[(p_target.head - i + capacity) % capacity];
		if (f.tick == p_tick) {
			return &f;
		}
		if (f.tick < p_tick && (!best || f.tick > best->tick)) {
			best = &f;
		}
		if (!oldest || f.tick < oldest->tick) {
			oldest = &f;
		}
	}
	return best ? best : oldest;
}

int NetLagCompensator::_owner_of(const Target &p_target, Node *p_node) const {
	return p_target.owner_peer > 0 ? p_target.owner_peer : (p_node ? p_node->get_multiplayer_authority() : 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Queries

int64_t NetLagCompensator::get_view_tick() const {
	NetClock *clock = NetClock::get_active();
	if (!clock) {
		return -1;
	}
	if (clock->is_server_clock()) {
		return clock->get_tick();
	}
	// The shooter sees the others where they were a moment ago: the interpolation delay, not the newest state.
	return clock->get_server_tick() - int64_t(Math::ceil(view_delay * clock->get_tick_rate()));
}

Dictionary NetLagCompensator::raycast(const Variant &p_origin, const Variant &p_direction, double p_max_distance, int64_t p_tick, Node *p_ignore) const {
	return _raycast_impl(p_origin, p_direction, p_max_distance, p_tick, p_ignore);
}

Dictionary NetLagCompensator::_raycast_impl(const Variant &p_origin, const Variant &p_direction, double p_max_distance, int64_t p_tick, Node *p_ignore) const {
	Dictionary result;
	result["hit"] = false;
	RayMode mode = MODE_3D;
	Vector3 origin;
	Vector3 direction;
	if (p_origin.get_type() == Variant::VECTOR3) {
		origin = p_origin;
	} else if (p_origin.get_type() == Variant::VECTOR2) {
		mode = MODE_2D;
		origin = Vector3(Vector2(p_origin).x, Vector2(p_origin).y, 0);
	} else if (_is_world_position(p_origin)) {
		mode = MODE_WORLD;
	} else {
		ERR_FAIL_V_MSG(result, "NetLagCompensator: the origin must be a Vector2, a Vector3 or a WorldPosition.");
	}
	if (p_direction.get_type() == Variant::VECTOR3) {
		direction = p_direction;
	} else if (p_direction.get_type() == Variant::VECTOR2) {
		direction = Vector3(Vector2(p_direction).x, Vector2(p_direction).y, 0);
	} else {
		ERR_FAIL_V_MSG(result, "NetLagCompensator: the direction must be a Vector2 or a Vector3.");
	}
	if (!_finite(direction) || !_finite(origin) || direction.length_squared() < CMP_EPSILON2) {
		return result;
	}
	direction.normalize();
	const real_t max_distance = CLAMP(p_max_distance, 0.0, max_range);

	NetClock *clock = NetClock::get_active();
	const bool live = p_tick < 0 || (clock && p_tick >= clock->get_tick());

	real_t best = -1;
	Vector3 best_normal;
	Node *best_node = nullptr;
	StringName best_box;
	for (const KeyValue<ObjectID, Target> &E : targets) {
		const Target &t = E.value;
		Node *node = Object::cast_to<Node>(ObjectDB::get_instance(t.id));
		if (!node || node == p_ignore) {
			continue;
		}
		Frame live_frame;
		const Frame *f = nullptr;
		if (live) {
			if (_read_node(node, t, live_frame)) {
				f = &live_frame;
			}
		} else {
			f = _frame_at(t, p_tick);
		}
		if (!f) {
			continue;
		}
		Transform3D xf = f->xform;
		if (mode == MODE_WORLD) {
			if (!_is_world_position(f->world_position)) {
				continue; // This target has no exact position, it cannot be compared with one.
			}
			const Variant rel = _call(f->world_position, SNAME("relative_to"), p_origin, true);
			if (rel.get_type() != Variant::VECTOR3) {
				continue;
			}
			xf.origin = rel;
			origin = Vector3();
		}
		for (const Hitbox &h : t.hitboxes) {
			const Transform3D hx = xf * h.offset;
			Vector3 n;
			real_t d = -1;
			switch (h.shape) {
				case SHAPE_SPHERE:
					d = NetHitMath::ray_sphere(origin, direction, hx.origin, h.size.x, &n);
					break;
				case SHAPE_CAPSULE:
					d = NetHitMath::ray_capsule(origin, direction, hx, h.size.x, h.size.y, &n);
					break;
				case SHAPE_BOX:
					d = NetHitMath::ray_box(origin, direction, hx, h.size, &n);
					break;
			}
			if (d >= 0 && d <= max_distance && (best < 0 || d < best)) {
				best = d;
				best_normal = n;
				best_node = node;
				best_box = h.name;
			}
		}
	}
	if (best < 0) {
		return result;
	}
	const Vector3 hit_offset = origin + direction * best;
	result["hit"] = true;
	result["target"] = best_node;
	result["hitbox"] = best_box;
	result["distance"] = best;
	result["tick"] = live && clock ? clock->get_tick() : p_tick;
	if (mode == MODE_2D) {
		result["position"] = Vector2(hit_offset.x, hit_offset.y);
		result["normal"] = Vector2(best_normal.x, best_normal.y);
	} else if (mode == MODE_3D) {
		result["position"] = hit_offset;
		result["normal"] = best_normal;
	} else {
		result["offset"] = hit_offset; // Measured from the origin; exact because both sides are world positions.
		result["position"] = _call(p_origin, SNAME("moved_by"), hit_offset, true);
		result["normal"] = best_normal;
	}
	return result;
}

Array NetLagCompensator::overlap_sphere(const Variant &p_center, double p_radius, int64_t p_tick) const {
	Array out;
	RayMode mode = MODE_3D;
	Vector3 center;
	if (p_center.get_type() == Variant::VECTOR3) {
		center = p_center;
	} else if (p_center.get_type() == Variant::VECTOR2) {
		mode = MODE_2D;
		center = Vector3(Vector2(p_center).x, Vector2(p_center).y, 0);
	} else if (_is_world_position(p_center)) {
		mode = MODE_WORLD;
	} else {
		ERR_FAIL_V_MSG(out, "NetLagCompensator: the center must be a Vector2, a Vector3 or a WorldPosition.");
	}
	NetClock *clock = NetClock::get_active();
	const bool live = p_tick < 0 || (clock && p_tick >= clock->get_tick());
	for (const KeyValue<ObjectID, Target> &E : targets) {
		const Target &t = E.value;
		Node *node = Object::cast_to<Node>(ObjectDB::get_instance(t.id));
		if (!node) {
			continue;
		}
		Frame live_frame;
		const Frame *f = nullptr;
		if (live) {
			if (_read_node(node, t, live_frame)) {
				f = &live_frame;
			}
		} else {
			f = _frame_at(t, p_tick);
		}
		if (!f) {
			continue;
		}
		Transform3D xf = f->xform;
		Vector3 c = center;
		if (mode == MODE_WORLD) {
			if (!_is_world_position(f->world_position)) {
				continue;
			}
			const Variant rel = _call(f->world_position, SNAME("relative_to"), p_center, true);
			if (rel.get_type() != Variant::VECTOR3) {
				continue;
			}
			xf.origin = rel;
			c = Vector3();
		}
		real_t nearest = -1;
		for (const Hitbox &h : t.hitboxes) {
			const Transform3D hx = xf * h.offset;
			real_t bound = h.size.x;
			if (h.shape == SHAPE_CAPSULE) {
				bound = MAX(h.size.x, h.size.y * 0.5f);
			} else if (h.shape == SHAPE_BOX) {
				bound = h.size.length() * 0.5f;
			}
			const real_t d = hx.origin.distance_to(c);
			if (d <= p_radius + bound && (nearest < 0 || d < nearest)) {
				nearest = d;
			}
		}
		if (nearest >= 0) {
			Dictionary d;
			d["target"] = node;
			d["distance"] = nearest;
			out.push_back(d);
		}
	}
	return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// Shots

void NetLagCompensator::fire(const Variant &p_origin, const Variant &p_direction, double p_max_distance) {
	NetClock *clock = NetClock::get_active();
	ERR_FAIL_NULL_MSG(clock, "NetLagCompensator: there is no NetClock. Add a NetClock node (on server and clients) first.");
	ERR_FAIL_COND_MSG(!is_inside_tree(), "NetLagCompensator: fire() needs the node to be in the scene tree.");
	Variant origin = p_origin;
	if (p_origin.get_type() == Variant::VECTOR3 && NetWorld::find_origin(this)) {
		// A large world: every computer has its own origin, so a Vector3 means something else on the server. Send the
		// exact position instead.
		origin = NetWorld::to_world(NetWorld::find_origin(this), p_origin);
	}
	if (_is_world_position(origin)) {
		origin = _call(origin, SNAME("to_bytes"), Variant(), false); // An object cannot travel; its 29 bytes can.
	}
	if (clock->is_server_clock()) {
		// The host (or a single player game) shoots in its own world. It goes through the same checks and the same
		// signal as a remote shot, so that the game has one place that handles shots.
		Ref<MultiplayerAPI> api = get_multiplayer();
		local_sender = api.is_valid() && api->has_multiplayer_peer() ? api->get_unique_id() : 1;
		_net_shot(origin, p_direction, p_max_distance, clock->get_tick());
		local_sender = 0;
		return;
	}
	rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_net_shot"), origin, p_direction, p_max_distance, get_view_tick());
}

void NetLagCompensator::_net_shot(const Variant &p_origin, const Variant &p_direction, double p_max_distance, int64_t p_view_tick) {
	NetClock *clock = NetClock::get_active();
	if (!enabled || !clock || !clock->is_server_clock()) {
		return; // Only the server decides about shots.
	}
	Ref<MultiplayerAPI> api = get_multiplayer();
	const int sender = local_sender > 0 ? local_sender : (api.is_valid() ? api->get_remote_sender_id() : 0);
	if (sender <= 0) {
		return;
	}
	stat_shots++;

	Dictionary result;
	result["hit"] = false;
	result["valid"] = false;
	auto reject = [&](const char *p_reason) {
		stat_rejected++;
		result["reason"] = String(p_reason);
		emit_signal(SNAME("shot_resolved"), sender, result);
	};

	// What came over the wire is not trusted: a WorldPosition arrives as bytes, everything else as plain numbers.
	Variant origin = p_origin;
	if (p_origin.get_type() == Variant::PACKED_BYTE_ARRAY) {
		if (!ClassDB::class_exists("WorldPosition")) {
			return reject("unknown_origin");
		}
		Variant wp = ClassDB::instantiate("WorldPosition");
		Object *obj = wp;
		if (!obj || !obj->has_method(SNAME("from_bytes"))) {
			return reject("unknown_origin");
		}
		const Variant parsed = _call(wp, SNAME("from_bytes"), p_origin, true);
		if (!_is_world_position(parsed)) {
			return reject("bad_origin");
		}
		origin = parsed;
	} else if (p_origin.get_type() != Variant::VECTOR3 && p_origin.get_type() != Variant::VECTOR2) {
		return reject("bad_origin");
	}
	if ((p_direction.get_type() != Variant::VECTOR3 && p_direction.get_type() != Variant::VECTOR2) || !Math::is_finite(p_max_distance)) {
		return reject("bad_direction");
	}

	// Not faster than the weapon allows.
	const double now = double(OS::get_singleton()->get_ticks_usec()) / 1000000.0;
	if (min_shot_interval > 0.0) {
		const double *last = last_shot_time.getptr(sender);
		if (last && now - *last < min_shot_interval) {
			return reject("too_fast");
		}
	}
	last_shot_time[sender] = now;

	// The shot has to start near the shooter's own character (the server's copy, which is the one that counts).
	Node *shooter = nullptr;
	for (const KeyValue<ObjectID, Target> &E : targets) {
		Node *node = Object::cast_to<Node>(ObjectDB::get_instance(E.key));
		if (node && _owner_of(E.value, node) == sender) {
			shooter = node;
			if (max_origin_distance > 0.0) {
				Frame f;
				if (_read_node(node, E.value, f)) {
					real_t distance = -1;
					if (_is_world_position(origin)) {
						if (_is_world_position(f.world_position)) {
							const Variant rel = _call(f.world_position, SNAME("relative_to"), origin, true);
							distance = rel.get_type() == Variant::VECTOR3 ? Vector3(rel).length() : -1;
						}
					} else {
						const Vector3 o = origin.get_type() == Variant::VECTOR2 ? Vector3(Vector2(origin).x, Vector2(origin).y, 0) : Vector3(origin);
						if (!_finite(o)) {
							return reject("bad_origin");
						}
						distance = f.xform.origin.distance_to(o);
					}
					if (distance > max_origin_distance) {
						return reject("origin_too_far");
					}
				}
			}
			break;
		}
	}
	if (!shooter && max_origin_distance > 0.0 && local_sender == 0) {
		// A remote peer without a registered character cannot be checked against anything. (The host's own shot may have
		// no character and keeps working.)
		return reject("no_shooter");
	}

	// How far back? The shooter says which moment they saw, but never further than the limit.
	const int64_t now_tick = clock->get_tick();
	const int64_t oldest = now_tick - int64_t(Math::ceil(max_rewind * clock->get_tick_rate()));
	int64_t tick = p_view_tick;
	if (local_sender > 0) {
		tick = now_tick;
	} else if (tick > now_tick || tick < oldest) {
		tick = CLAMP(tick, oldest, now_tick);
		stat_clamped++;
	}

	result = _raycast_impl(origin, p_direction, p_max_distance, tick, shooter);
	result["valid"] = true;
	result["origin"] = origin;
	result["direction"] = p_direction;
	result["max_distance"] = p_max_distance;
	result["rewound_ticks"] = now_tick - tick;
	if (bool(result["hit"])) {
		stat_hits++;
	}
	emit_signal(SNAME("shot_resolved"), sender, result);
}

Dictionary NetLagCompensator::get_statistics() const {
	Dictionary d;
	d["shots"] = stat_shots;
	d["hits"] = stat_hits;
	d["rejected"] = stat_rejected;
	d["clamped"] = stat_clamped;
	return d;
}

void NetLagCompensator::_on_peer_disconnected(int p_id) {
	last_shot_time.erase(p_id);
}

void NetLagCompensator::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_physics_process_internal(true);
				connected_api = get_multiplayer();
				if (connected_api.is_valid() && !connected_api->is_connected(SNAME("peer_disconnected"), callable_mp(this, &NetLagCompensator::_on_peer_disconnected))) {
					connected_api->connect(SNAME("peer_disconnected"), callable_mp(this, &NetLagCompensator::_on_peer_disconnected));
				}
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_physics_process_internal(false);
			if (connected_api.is_valid() && connected_api->is_connected(SNAME("peer_disconnected"), callable_mp(this, &NetLagCompensator::_on_peer_disconnected))) {
				connected_api->disconnect(SNAME("peer_disconnected"), callable_mp(this, &NetLagCompensator::_on_peer_disconnected));
			}
			connected_api.unref();
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			if (!enabled) {
				return;
			}
			NetClock *clock = NetClock::get_active();
			if (!clock) {
				if (!warned_no_clock) {
					warned_no_clock = true;
					WARN_PRINT("NetLagCompensator: there is no NetClock in the scene, so no history is kept. Add a NetClock node.");
				}
				return;
			}
			if (!clock->is_server_clock()) {
				return; // Only the server keeps a history; clients just send the tick they saw.
			}
			const int64_t tick = clock->get_tick();
			if (tick != last_recorded_tick) {
				last_recorded_tick = tick;
				_record(tick);
			}
		} break;
	}
}
