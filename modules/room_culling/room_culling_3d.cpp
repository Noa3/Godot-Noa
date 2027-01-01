/**************************************************************************/
/*  room_culling_3d.cpp                                                   */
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

#include "room_culling_3d.h"

#include "portal_3d.h"
#include "room_3d.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/occluder_instance_3d.h"
#include "scene/3d/reflection_probe.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/main/canvas_item.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "servers/rendering/rendering_server.h"

RoomCulling3D *RoomCulling3D::active_manager = nullptr;

static const real_t PORTAL_EPSILON = 0.01;
static const int MAX_VISITS_PER_ROOM = 4;
static const int MAX_TOTAL_VISITS = 1024;
static const int ROOM_BIT_COUNT = 12; // What the renderer has for room isolation, see RenderingServer.instance_set_room_bits().

void RoomCulling3D::mark_all_dirty(const Node *p_source) {
	if (active_manager) {
		active_manager->dirty = true;
		active_manager->state_dirty = true;
	}
}

void RoomCulling3D::mark_portal_state_changed(const Node *p_source) {
	if (active_manager) {
		active_manager->state_dirty = true;
	}
}

// Geometry helpers. Planes here have their normals pointing inwards: a point is inside when its distance is not negative.

static void _clip_polygon(LocalVector<Vector3> &r_polygon, const Plane &p_plane) {
	if (r_polygon.size() < 3) {
		r_polygon.clear();
		return;
	}
	LocalVector<Vector3> result;
	const uint32_t count = r_polygon.size();
	for (uint32_t i = 0; i < count; i++) {
		const Vector3 &current = r_polygon[i];
		const Vector3 &next = r_polygon[(i + 1) % count];
		const real_t d_current = p_plane.distance_to(current);
		const real_t d_next = p_plane.distance_to(next);
		const bool in_current = d_current >= -1e-5;
		const bool in_next = d_next >= -1e-5;
		if (in_current) {
			result.push_back(current);
		}
		if (in_current != in_next) {
			const real_t t = d_current / (d_current - d_next);
			result.push_back(current.lerp(next, t));
		}
	}
	r_polygon = result;
	if (r_polygon.size() < 3) {
		r_polygon.clear();
	}
}

Room3D *RoomCulling3D::_find_room_ancestor(Node *p_node) {
	Node *node = p_node->get_parent();
	while (node) {
		Room3D *room = Object::cast_to<Room3D>(node);
		if (room) {
			return room;
		}
		node = node->get_parent();
	}
	return nullptr;
}

// Room table.

void RoomCulling3D::_rebuild() {
	dirty = false;
	state_dirty = true;
	last_planes.clear();

	rooms.clear();
	portals.clear();
	room_index.clear();
	rooms.push_back(RoomData()); // The outside.

	SceneTree *tree = get_tree();
	ERR_FAIL_NULL(tree);

	Vector<Node *> room_nodes = tree->get_nodes_in_group(SNAME("_room_culling_rooms"));
	for (Node *node : room_nodes) {
		Room3D *room = Object::cast_to<Room3D>(node);
		if (!room || !room->is_inside_tree()) {
			continue;
		}
		RoomData data;
		data.room = room;
		data.inverse_xform = room->get_global_transform().affine_inverse();
		data.half_size = room->get_size() * 0.5f;
		data.volume = room->get_volume();
		room_index[room->get_instance_id()] = rooms.size();
		rooms.push_back(data);
	}

	for (uint32_t i = 1; i < rooms.size(); i++) {
		Room3D *room = rooms[i].room;
		if (!room->members_scanned) {
			room->members_scanned = true;
			room->hide_delay = hide_delay_frames;
			_scan_room(room, room);
		}
		for (int k = 0; k < 2; k++) {
			const TypedArray<NodePath> &paths = k == 0 ? room->never_show_rooms : room->always_show_rooms;
			LocalVector<int> &target = k == 0 ? rooms[i].never_show : rooms[i].always_show;
			for (int j = 0; j < paths.size(); j++) {
				Room3D *other = Object::cast_to<Room3D>(room->get_node_or_null(paths[j]));
				if (other && room_index.has(other->get_instance_id())) {
					target.push_back(room_index[other->get_instance_id()]);
				}
			}
		}
	}

	Vector<Node *> portal_nodes = tree->get_nodes_in_group(SNAME("_room_culling_portals"));
	for (Node *node : portal_nodes) {
		Portal3D *portal = Object::cast_to<Portal3D>(node);
		if (!portal || !portal->is_inside_tree()) {
			continue;
		}
		PortalData data;
		data.portal = portal;
		portal->get_global_corners(data.corners);
		data.normal = portal->get_global_normal();
		data.center = portal->get_global_transform().origin;

		int sides[2] = { -1, -1 };
		const NodePath explicit_paths[2] = { portal->get_room_a(), portal->get_room_b() };
		for (int s = 0; s < 2; s++) {
			if (!explicit_paths[s].is_empty()) {
				Room3D *room = Object::cast_to<Room3D>(portal->get_node_or_null(explicit_paths[s]));
				if (room && room_index.has(room->get_instance_id())) {
					sides[s] = room_index[room->get_instance_id()];
				} else {
					WARN_PRINT(vformat("Portal3D '%s': the room path '%s' does not lead to a Room3D in the scene.", portal->get_name(), String(explicit_paths[s])));
				}
			}
			if (sides[s] < 0) {
				// Look a little way in front of and behind the portal. Walls can be thick, so try some distances.
				const real_t direction = s == 0 ? 1.0 : -1.0;
				int found = 0;
				const real_t margins[3] = { 1.0, 2.0, 0.5 };
				for (int m = 0; m < 3 && found == 0; m++) {
					found = _room_index_at(data.center + data.normal * direction * portal->get_link_margin() * margins[m], 0);
				}
				sides[s] = found;
			}
		}
		data.a = sides[0];
		data.b = sides[1];
		if (data.a == data.b) {
			// Both sides in the same room or both outside, so this opening connects nothing.
			continue;
		}
		const int index = portals.size();
		portals.push_back(data);
		rooms[data.a].portals.push_back(index);
		rooms[data.b].portals.push_back(index);
	}

	if (rooms.size() > 1 && portals.is_empty()) {
		WARN_PRINT_ONCE("RoomCulling3D: there are rooms but no portals that connect them, so no room is ever hidden.");
	}
	isolation_dirty = true;
}

// Room isolation of reflection probes. A probe below a Room3D lights only the objects of its room, so a probe never shows
// through a wall in the room next to it. The renderer knows 12 room bits: an object gets the bit of its room, a probe the bit
// of its own room. Rooms get their bits so that a probe box never reaches into another room with the same bit. With more than
// 12 rooms around one probe, rooms have to share a bit and the probe can light them (a warning says so).
void RoomCulling3D::_apply_isolation() {
	isolation_dirty = false;
	if (!GLOBAL_GET("rendering/reflections/reflection_probe/room_isolation")) {
		if (isolation_active) {
			_clear_isolation();
		}
		return;
	}
	isolation_active = true;

	const uint32_t count = rooms.size();
	room_colors.clear();
	room_colors.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		room_colors[i] = 0;
	}
	if (count <= 1) {
		return;
	}

	LocalVector<AABB> &room_boxes = room_world_boxes;
	room_boxes.resize(count);
	for (uint32_t i = 1; i < count; i++) {
		const Vector3 size = rooms[i].room->get_size();
		room_boxes[i] = rooms[i].room->get_global_transform().xform(AABB(-size * 0.5f, size));
	}

	LocalVector<uint8_t> conflict;
	conflict.resize(count * count);
	for (uint32_t i = 0; i < count * count; i++) {
		conflict[i] = 0;
	}
	for (uint32_t i = 1; i < count; i++) {
		for (const KeyValue<ObjectID, RID> &E : rooms[i].room->members) {
			ReflectionProbe *probe = Object::cast_to<ReflectionProbe>(ObjectDB::get_instance(E.key));
			if (!probe) {
				continue;
			}
			const Vector3 size = probe->get_size();
			const AABB box = probe->get_global_transform().xform(AABB(-size * 0.5f, size));
			for (uint32_t j = 1; j < count; j++) {
				if (j != i && box.intersects(room_boxes[j])) {
					conflict[i * count + j] = 1;
					conflict[j * count + i] = 1;
				}
			}
		}
	}

	// Greedy coloring, the rooms with the most neighbors first.
	LocalVector<uint32_t> order;
	LocalVector<uint32_t> degree;
	degree.resize(count);
	for (uint32_t i = 1; i < count; i++) {
		degree[i] = 0;
		for (uint32_t j = 1; j < count; j++) {
			degree[i] += conflict[i * count + j];
		}
		order.push_back(i);
	}
	for (uint32_t a = 0; a < order.size(); a++) {
		uint32_t best_at = a;
		for (uint32_t b = a + 1; b < order.size(); b++) {
			if (degree[order[b]] > degree[order[best_at]]) {
				best_at = b;
			}
		}
		SWAP(order[a], order[best_at]);
	}
	LocalVector<int> assigned;
	assigned.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		assigned[i] = -1;
	}
	bool ran_out = false;
	for (uint32_t room : order) {
		uint32_t used_count[ROOM_BIT_COUNT] = {};
		for (uint32_t j = 1; j < count; j++) {
			if (conflict[room * count + j] && assigned[j] >= 0) {
				used_count[assigned[j]]++;
			}
		}
		int best = 0;
		for (int color = 1; color < ROOM_BIT_COUNT; color++) {
			if (used_count[color] < used_count[best]) {
				best = color;
			}
		}
		if (used_count[best] > 0) {
			ran_out = true;
		}
		assigned[room] = best;
		room_colors[room] = best;
	}
	if (ran_out) {
		WARN_PRINT_ONCE(vformat("RoomCulling3D: a reflection probe reaches into more than %d other rooms, so some rooms share a room bit and the probe can still light them. Make the probe box smaller.", ROOM_BIT_COUNT - 1));
	}

	for (uint32_t i = 1; i < count; i++) {
		const uint32_t bits = 1u << room_colors[i];
		for (const KeyValue<ObjectID, RID> &E : rooms[i].room->members) {
			if (ObjectDB::get_instance(E.key)) {
				RS::get_singleton()->instance_set_room_bits(E.value, bits);
			}
		}
	}
}

// A moving object that reaches into more than one room (standing in a doorway) gets the bits of all of them, so that the
// reflection changes over from one probe to the other with the usual probe blending and does not jump. An object that touches no
// room box keeps the room it is assigned to.
void RoomCulling3D::_apply_dynamic_bits(Node *p_node, int p_room) {
	GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(p_node);
	if (geometry) {
		uint32_t bits = 0;
		const AABB box = geometry->get_global_transform().xform(geometry->get_aabb());
		for (uint32_t i = 1; i < room_world_boxes.size() && i < room_colors.size(); i++) {
			if (box.intersects(room_world_boxes[i])) {
				bits |= 1u << room_colors[i];
			}
		}
		if (bits == 0 && p_room > 0 && (uint32_t)p_room < room_colors.size()) {
			bits = 1u << room_colors[p_room];
		}
		RS::get_singleton()->instance_set_room_bits(geometry->get_instance(), bits);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (!Object::cast_to<Room3D>(child)) {
			_apply_dynamic_bits(child, p_room);
		}
	}
}

void RoomCulling3D::_clear_isolation() {
	isolation_active = false;
	for (uint32_t i = 1; i < rooms.size(); i++) {
		if (!rooms[i].room) {
			continue;
		}
		for (const KeyValue<ObjectID, RID> &E : rooms[i].room->members) {
			if (ObjectDB::get_instance(E.key)) {
				RS::get_singleton()->instance_set_room_bits(E.value, 0);
			}
		}
	}
}

void RoomCulling3D::rebuild() {
	dirty = true;
	if (is_inside_tree() && active_manager == this) {
		_rebuild();
	}
}

int RoomCulling3D::_room_index_at(const Vector3 &p_point, int p_hint) const {
	if (p_hint > 0 && p_hint < (int)rooms.size()) {
		const RoomData &hint = rooms[p_hint];
		const Vector3 local = hint.inverse_xform.xform(p_point);
		if (Math::abs(local.x) <= hint.half_size.x && Math::abs(local.y) <= hint.half_size.y && Math::abs(local.z) <= hint.half_size.z) {
			return p_hint;
		}
	}
	int best = 0;
	real_t best_volume = Math::INF;
	for (uint32_t i = 1; i < rooms.size(); i++) {
		const RoomData &data = rooms[i];
		const Vector3 local = data.inverse_xform.xform(p_point);
		if (Math::abs(local.x) <= data.half_size.x && Math::abs(local.y) <= data.half_size.y && Math::abs(local.z) <= data.half_size.z && data.volume < best_volume) {
			best = i;
			best_volume = data.volume;
		}
	}
	return best;
}

// The rooms to start from for an eye position. That is the room that contains it. An eye that is in no room but in the opening
// of a portal (standing in a doorway in a thick wall) starts from both rooms of the portal. Anywhere else it is the outside.
void RoomCulling3D::_find_start_rooms(const Vector3 &p_eye, LocalVector<int> &r_rooms) const {
	const int room = _room_index_at(p_eye, camera_room_hint);
	if (room > 0) {
		r_rooms.push_back(room);
		return;
	}
	for (const PortalData &portal : portals) {
		const Vector3 local = portal.portal->get_global_transform().affine_inverse().xform(p_eye);
		const Vector2 half = portal.portal->get_size() * 0.5f + Vector2(0.15f, 0.15f);
		if (Math::abs(portal.normal.dot(p_eye - portal.center)) < MAX(portal.portal->get_link_margin(), PORTAL_EPSILON) && Math::abs(local.x) <= half.x && Math::abs(local.y) <= half.y) {
			if (!r_rooms.has(portal.a)) {
				r_rooms.push_back(portal.a);
			}
			if (!r_rooms.has(portal.b)) {
				r_rooms.push_back(portal.b);
			}
		}
	}
	if (r_rooms.is_empty()) {
		r_rooms.push_back(0);
	}
}

Room3D *RoomCulling3D::get_room_at(const Vector3 &p_global_point) const {
	const int index = _room_index_at(p_global_point, 0);
	return index > 0 ? rooms[index].room : nullptr;
}

// Room contents.

void RoomCulling3D::_scan_room(Room3D *p_room, Node *p_node) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (Object::cast_to<Room3D>(child)) {
			continue; // A room inside a room has its own contents.
		}
		VisualInstance3D *instance = Object::cast_to<VisualInstance3D>(child);
		if (instance) {
			_register_instance(instance, p_room);
		}
		_scan_room(p_room, child);
	}
}

void RoomCulling3D::_register_instance(VisualInstance3D *p_instance, Room3D *p_room) {
	if (Object::cast_to<OccluderInstance3D>(p_instance)) {
		return; // Occluders only matter when they are not hidden by a room, and they cost nothing to keep.
	}
	if (Object::cast_to<Light3D>(p_instance) && !p_room->get_hide_lights()) {
		return;
	}
	const ObjectID id = p_instance->get_instance_id();
	HashMap<ObjectID, ObjectID>::Iterator existing = instance_owner.find(id);
	if (existing) {
		if (existing->value == p_room->get_instance_id()) {
			return;
		}
		_unregister_instance(id);
	}
	instance_owner[id] = p_room->get_instance_id();
	p_room->members[id] = p_instance->get_instance();
	if (isolation_active) {
		if (Object::cast_to<ReflectionProbe>(p_instance)) {
			isolation_dirty = true; // The probe can change which rooms may share a bit.
		} else {
			HashMap<ObjectID, int>::Iterator at = room_index.find(p_room->get_instance_id());
			if (at && (uint32_t)at->value < room_colors.size()) {
				RS::get_singleton()->instance_set_room_bits(p_instance->get_instance(), 1u << room_colors[at->value]);
			}
		}
	}
	if (p_room->culling_hidden) {
		RS::get_singleton()->instance_set_cull_hidden(p_instance->get_instance(), true, p_room->get_cast_shadows_when_hidden());
	}
}

void RoomCulling3D::_unregister_instance(ObjectID p_instance_id) {
	HashMap<ObjectID, ObjectID>::Iterator owner = instance_owner.find(p_instance_id);
	if (!owner) {
		return;
	}
	Room3D *room = Object::cast_to<Room3D>(ObjectDB::get_instance(owner->value));
	if (room) {
		HashMap<ObjectID, RID>::Iterator member = room->members.find(p_instance_id);
		if (member) {
			if (room->culling_hidden && ObjectDB::get_instance(p_instance_id)) {
				RS::get_singleton()->instance_set_cull_hidden(member->value, false, true);
			}
			if (isolation_active && ObjectDB::get_instance(p_instance_id)) {
				RS::get_singleton()->instance_set_room_bits(member->value, 0);
				isolation_dirty = isolation_dirty || Object::cast_to<ReflectionProbe>(ObjectDB::get_instance(p_instance_id));
			}
			room->members.remove(member);
		}
	}
	instance_owner.remove(owner);
}

void RoomCulling3D::_register_subtree(Node *p_node, Room3D *p_room) {
	VisualInstance3D *instance = Object::cast_to<VisualInstance3D>(p_node);
	if (instance) {
		_register_instance(instance, p_room);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_register_subtree(p_node->get_child(i), p_room);
	}
}

void RoomCulling3D::_unregister_subtree(Node *p_node) {
	VisualInstance3D *instance = Object::cast_to<VisualInstance3D>(p_node);
	if (instance) {
		_unregister_instance(instance->get_instance_id());
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_unregister_subtree(p_node->get_child(i));
	}
}

void RoomCulling3D::_node_added(Node *p_node) {
	Viewport *added_viewport = Object::cast_to<Viewport>(p_node);
	if (added_viewport) {
		viewports.push_back(added_viewport->get_instance_id());
		return;
	}
	if (Object::cast_to<Room3D>(p_node) || Object::cast_to<Portal3D>(p_node)) {
		dirty = true;
		return;
	}
	VisualInstance3D *instance = Object::cast_to<VisualInstance3D>(p_node);
	if (!instance) {
		return;
	}
	Room3D *room = _find_room_ancestor(instance);
	if (room) {
		_register_instance(instance, room);
	}
}

void RoomCulling3D::_node_removed(Node *p_node) {
	if (Object::cast_to<Viewport>(p_node)) {
		const int64_t at = viewports.find(p_node->get_instance_id());
		if (at >= 0) {
			viewports.remove_at(at);
		}
		return;
	}
	Room3D *room = Object::cast_to<Room3D>(p_node);
	if (room) {
		_set_room_hidden(room, false);
		for (const KeyValue<ObjectID, RID> &E : room->members) {
			instance_owner.erase(E.key);
		}
		room->members.clear();
		room->members_scanned = false;
		dirty = true;
		return;
	}
	if (Object::cast_to<Portal3D>(p_node)) {
		dirty = true;
		return;
	}
	if (Object::cast_to<VisualInstance3D>(p_node)) {
		_unregister_instance(p_node->get_instance_id());
	}
	if (dynamic_rooms.has(p_node->get_instance_id())) {
		dynamic_rooms.erase(p_node->get_instance_id());
	}
	pinned_objects.erase(p_node->get_instance_id());
}

void RoomCulling3D::assign_object(Node3D *p_object, Room3D *p_room) {
	ERR_FAIL_NULL(p_object);
	ERR_FAIL_NULL(p_room);
	pinned_objects.insert(p_object->get_instance_id());
	dynamic_rooms.erase(p_object->get_instance_id());
	_register_subtree(p_object, p_room);
}

void RoomCulling3D::release_object(Node3D *p_object) {
	ERR_FAIL_NULL(p_object);
	pinned_objects.erase(p_object->get_instance_id());
	dynamic_rooms.erase(p_object->get_instance_id());
	_unregister_subtree(p_object);
}

void RoomCulling3D::_update_dynamic() {
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (now - last_dynamic_msec < uint64_t(dynamic_interval * 1000.0f)) {
		return;
	}
	last_dynamic_msec = now;

	Vector<Node *> nodes = get_tree()->get_nodes_in_group(dynamic_group);
	for (Node *node : nodes) {
		Node3D *object = Object::cast_to<Node3D>(node);
		if (!object || !object->is_inside_tree() || pinned_objects.has(object->get_instance_id())) {
			continue;
		}
		const ObjectID id = object->get_instance_id();
		int hint = 0;
		HashMap<ObjectID, ObjectID>::Iterator known = dynamic_rooms.find(id);
		if (known && room_index.has(known->value)) {
			hint = room_index[known->value];
		}
		const int index = _room_index_at(object->get_global_position(), hint);
		const ObjectID room_id = index > 0 ? rooms[index].room->get_instance_id() : ObjectID();
		if (!known || known->value != room_id) {
			dynamic_rooms[id] = room_id;
			if (index > 0) {
				_register_subtree(object, rooms[index].room);
			} else {
				// Moved outside of every room, so it is always drawn.
				_unregister_subtree(object);
			}
		}
		if (isolation_active) {
			_apply_dynamic_bits(object, index);
		}
	}
}

// Visibility.

void RoomCulling3D::_collect_viewports(Node *p_node) {
	if (Object::cast_to<Viewport>(p_node)) {
		viewports.push_back(p_node->get_instance_id());
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_viewports(p_node->get_child(i));
	}
}

// True if the viewport draws the world of the manager now, so that its camera must see what it needs.
bool RoomCulling3D::_viewport_renders(Viewport *p_viewport, const Ref<World3D> &p_world) const {
	if (p_viewport->find_world_3d() != p_world) {
		return false; // Another world has its own scenario, our rooms are not in it.
	}
	Window *window = Object::cast_to<Window>(p_viewport);
	if (window) {
		return window->is_visible();
	}
	SubViewport *sub = Object::cast_to<SubViewport>(p_viewport);
	if (sub) {
		if (sub->get_update_mode() == SubViewport::UPDATE_DISABLED || sub->get_size().x <= 0 || sub->get_size().y <= 0) {
			return false;
		}
		// A hidden container does not draw its viewport. Other users of the texture (a mirror on a mesh) are not known, so those count as drawing.
		CanvasItem *parent = Object::cast_to<CanvasItem>(sub->get_parent());
		if (parent && !parent->is_visible_in_tree()) {
			return false;
		}
	}
	return true;
}

void RoomCulling3D::_collect_cameras(LocalVector<CameraData> &r_cameras) const {
	LocalVector<Camera3D *> list;
	if (cameras.is_empty()) {
		// Every camera that renders this world: the main view, split screen, minimaps and mirrors in SubViewports.
		Viewport *own = get_viewport();
		const Ref<World3D> world = own ? own->find_world_3d() : Ref<World3D>();
		for (const ObjectID &id : viewports) {
			Viewport *viewport = Object::cast_to<Viewport>(ObjectDB::get_instance(id));
			if (!viewport || !viewport->is_inside_tree() || !_viewport_renders(viewport, world)) {
				continue;
			}
			Camera3D *camera = viewport->get_camera_3d();
			if (camera && camera->is_inside_tree() && list.find(camera) < 0) {
				list.push_back(camera);
			}
		}
	} else {
		for (int i = 0; i < cameras.size(); i++) {
			Camera3D *camera = Object::cast_to<Camera3D>(get_node_or_null(cameras[i]));
			if (camera) {
				list.push_back(camera);
			}
		}
	}

	for (Camera3D *camera : list) {
		CameraData data;
		if (!camera->is_inside_tree() || camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
			// Not handled: show everything rather than risk hiding something that can be seen.
			r_cameras.clear();
			return;
		}
		data.eye = camera->get_global_transform().origin;
		Vector<Plane> frustum = camera->get_frustum();
		for (const Plane &plane : frustum) {
			data.planes.push_back(Plane(-plane.normal, -plane.d));
		}
		data.valid = true;
		r_cameras.push_back(data);
	}
}

void RoomCulling3D::_visit(int p_room, const LocalVector<Plane> &p_planes, int p_depth, const Vector3 &p_eye, VisitState &r_state) {
	r_state.visible[p_room] = true;
	r_state.visits[p_room]++;
	r_state.total_visits++;
	if (p_depth >= max_depth) {
		return;
	}

	const RoomData &room = rooms[p_room];
	for (int portal_index : room.portals) {
		if (r_state.total_visits > MAX_TOTAL_VISITS) {
			return;
		}
		const PortalData &portal = portals[portal_index];
		if (!portal.portal->is_open()) {
			continue;
		}
		const int other = portal.a == p_room ? portal.b : portal.a;
		if (r_state.blocked[other] || r_state.on_path[other] || r_state.visits[other] >= MAX_VISITS_PER_ROOM) {
			continue;
		}

		const real_t eye_distance = portal.normal.dot(p_eye - portal.center);
		const bool from_front = portal.a == p_room;

		// The eye is in the opening itself, as when standing in a doorway in a thick wall. Everything on both sides can be seen.
		const Transform3D portal_local = portal.portal->get_global_transform().affine_inverse();
		const Vector3 eye_local = portal_local.xform(p_eye);
		const Vector2 half = portal.portal->get_size() * 0.5f + Vector2(0.15f, 0.15f);
		const bool in_opening = Math::abs(eye_distance) < MAX(portal.portal->get_link_margin(), PORTAL_EPSILON) && Math::abs(eye_local.x) <= half.x && Math::abs(eye_local.y) <= half.y;

		// Otherwise the eye must be on the side of the portal that the room is on. A portal that is seen edge-on lets nothing through.
		if (!in_opening) {
			if (Math::abs(eye_distance) < PORTAL_EPSILON || (from_front ? eye_distance < 0 : eye_distance > 0)) {
				continue;
			}
		}

		LocalVector<Plane> next_planes;
		if (in_opening) {
			next_planes = p_planes;
		} else {
			LocalVector<Vector3> polygon;
			for (int i = 0; i < 4; i++) {
				polygon.push_back(portal.corners[i]);
			}
			for (const Plane &plane : p_planes) {
				_clip_polygon(polygon, plane);
				if (polygon.is_empty()) {
					break;
				}
			}
			if (polygon.is_empty()) {
				continue;
			}
			Vector3 centroid;
			for (const Vector3 &v : polygon) {
				centroid += v;
			}
			centroid /= real_t(polygon.size());
			for (uint32_t i = 0; i < polygon.size(); i++) {
				Vector3 normal = (polygon[i] - p_eye).cross(polygon[(i + 1) % polygon.size()] - p_eye);
				if (normal.length_squared() < 1e-10) {
					continue;
				}
				normal.normalize();
				if (normal.dot(centroid - p_eye) < 0) {
					normal = -normal;
				}
				next_planes.push_back(Plane(normal, normal.dot(p_eye)));
			}
			if (next_planes.is_empty()) {
				continue;
			}
		}

		r_state.on_path[other] = true;
		_visit(other, next_planes, p_depth + 1, p_eye, r_state);
		r_state.on_path[other] = false;
	}
}

void RoomCulling3D::_set_room_hidden(Room3D *p_room, bool p_hidden) {
	if (p_room->culling_hidden == p_hidden) {
		return;
	}
	p_room->culling_hidden = p_hidden;

	LocalVector<ObjectID> dead;
	uint32_t changed = 0;
	for (const KeyValue<ObjectID, RID> &E : p_room->members) {
		if (ObjectDB::get_instance(E.key) == nullptr) {
			dead.push_back(E.key);
			continue;
		}
		RS::get_singleton()->instance_set_cull_hidden(E.value, p_hidden, p_room->cast_shadows_when_hidden);
		changed++;
	}
	for (const ObjectID &id : dead) {
		p_room->members.erase(id);
		instance_owner.erase(id);
	}
	last_instances_changed += changed;

	if (p_room->pause_when_hidden) {
		if (p_hidden) {
			p_room->saved_process_mode = p_room->get_process_mode();
			p_room->set_process_mode(Node::PROCESS_MODE_DISABLED);
		} else {
			p_room->set_process_mode(p_room->saved_process_mode);
		}
	}
	p_room->emit_signal(SNAME("culling_visibility_changed"), !p_hidden);
}

void RoomCulling3D::_show_all() {
	for (uint32_t i = 1; i < rooms.size(); i++) {
		if (rooms[i].room) {
			rooms[i].room->hidden_frames = 0;
			_set_room_hidden(rooms[i].room, false);
		}
	}
}

void RoomCulling3D::_release_all() {
	if (isolation_active) {
		_clear_isolation();
	}
	Vector<Node *> nodes = get_tree() ? get_tree()->get_nodes_in_group(SNAME("_room_culling_rooms")) : Vector<Node *>();
	for (Node *node : nodes) {
		Room3D *room = Object::cast_to<Room3D>(node);
		if (!room) {
			continue;
		}
		_set_room_hidden(room, false);
		room->members.clear();
		room->members_scanned = false;
	}
	instance_owner.clear();
	dynamic_rooms.clear();
	rooms.clear();
	portals.clear();
	room_index.clear();
}

void RoomCulling3D::_update() {
	if (!enabled || active_manager != this || !is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	frame_counter++;
	if (update_interval > 1 && !dirty && (frame_counter % update_interval) != 0) {
		return;
	}

	last_instances_changed = 0;

	if (dirty) {
		_rebuild();
	}
	if (isolation_dirty) {
		_apply_isolation();
	}
	if (rooms.size() <= 1) {
		return;
	}
	_update_dynamic();

	// The load check below measures the visibility work only. Rebuilding the tables happens when something changes and is not a per frame cost.
	const uint64_t start_usec = OS::get_singleton()->get_ticks_usec();

	LocalVector<CameraData> camera_list;
	_collect_cameras(camera_list);
	if (camera_list.is_empty()) {
		// No camera that can be handled: nothing is hidden.
		_show_all();
		last_planes.clear();
		return;
	}

	LocalVector<Plane> current_planes;
	for (const CameraData &camera : camera_list) {
		current_planes.push_back(Plane(camera.eye, 0));
		for (const Plane &plane : camera.planes) {
			current_planes.push_back(plane);
		}
	}
	bool changed = state_dirty || last_planes.size() != current_planes.size() || last_visible.size() != rooms.size();
	if (!changed) {
		for (uint32_t i = 0; i < current_planes.size(); i++) {
			if (!current_planes[i].normal.is_equal_approx(last_planes[i].normal) || !Math::is_equal_approx(current_planes[i].d, last_planes[i].d)) {
				changed = true;
				break;
			}
		}
	}

	if (changed) {
		last_planes = current_planes;
		state_dirty = false;

		VisitState state;
		state.visible.resize(rooms.size());
		state.on_path.resize(rooms.size());
		state.blocked.resize(rooms.size());
		state.visits.resize(rooms.size());
		for (uint32_t i = 0; i < rooms.size(); i++) {
			state.visible[i] = false;
			state.on_path[i] = false;
			state.blocked[i] = false;
			state.visits[i] = 0;
		}

		for (const CameraData &camera : camera_list) {
			LocalVector<int> starts;
			_find_start_rooms(camera.eye, starts);
			camera_room_hint = starts[0];
			for (int start : starts) {
				for (uint32_t i = 0; i < rooms.size(); i++) {
					state.blocked[i] = false;
					state.visits[i] = 0;
				}
				for (int blocked : rooms[start].never_show) {
					state.blocked[blocked] = true;
				}
				state.on_path[start] = true;
				_visit(start, camera.planes, 0, camera.eye, state);
				state.on_path[start] = false;
				for (int forced : rooms[start].always_show) {
					state.visible[forced] = true;
				}
			}
		}
		last_visible = state.visible;
	}

	// Show at once, hide only after the room has been out of sight for some frames. This keeps rooms that flicker at the edge of
	// a portal from being switched on and off every frame, and each switch costs a call per object in the room.
	for (uint32_t i = 1; i < rooms.size(); i++) {
		Room3D *room = rooms[i].room;
		// A room that no portal leads to cannot be culled by portals. It is left alone instead of being hidden for good.
		const bool visible = last_visible[i] || rooms[i].portals.is_empty();
		if (visible) {
			room->hidden_frames = 0;
			if (room->culling_hidden) {
				// A room that comes back soon after it was hidden is waited on for longer before it is hidden again.
				if (adaptive_hide_delay && frame_counter - room->last_hidden_frame < 120) {
					room->hide_delay = MIN(MAX(room->hide_delay * 2, 2u), MAX((uint32_t)hide_delay_frames, 60u));
				}
				room->stable_frames = 0;
				flip_count++;
				_set_room_hidden(room, false);
			} else if (++room->stable_frames > 300) {
				room->hide_delay = hide_delay_frames;
			}
		} else {
			room->hidden_frames++;
			if (!room->culling_hidden && room->hidden_frames >= room->hide_delay) {
				room->last_hidden_frame = frame_counter;
				flip_count++;
				_set_room_hidden(room, true);
			}
		}
	}

	// The load check: the work of this node must stay small. When it gets expensive (very many rooms and portals) it runs less often.
	const float usec = float(OS::get_singleton()->get_ticks_usec() - start_usec);
	update_ema_us = update_ema_us == 0.0f ? usec : update_ema_us * 0.9f + usec * 0.1f;
	if (update_ema_us > max_update_ms * 1000.0f && update_interval < 8) {
		update_interval *= 2;
		print_verbose(vformat("RoomCulling3D: an update takes %.2f ms, now updating every %d frames.", update_ema_us / 1000.0f, update_interval));
	} else if (update_ema_us < max_update_ms * 500.0f && update_interval > 1) {
		update_interval /= 2;
	}
}

bool RoomCulling3D::is_room_visible(Room3D *p_room) const {
	ERR_FAIL_NULL_V(p_room, true);
	return p_room->is_culling_visible();
}

Dictionary RoomCulling3D::get_statistics() const {
	int visible_rooms = 0;
	for (uint32_t i = 1; i < rooms.size(); i++) {
		if (rooms[i].room && !rooms[i].room->culling_hidden) {
			visible_rooms++;
		}
	}
	Dictionary stats;
	stats["rooms"] = MAX(int(rooms.size()) - 1, 0);
	stats["portals"] = (int)portals.size();
	stats["visible_rooms"] = visible_rooms;
	stats["hidden_rooms"] = MAX(int(rooms.size()) - 1 - visible_rooms, 0);
	int hidden_count = 0;
	for (uint32_t i = 1; i < rooms.size(); i++) {
		if (rooms[i].room && rooms[i].room->culling_hidden) {
			hidden_count += rooms[i].room->members.size();
		}
	}
	stats["hidden_instances"] = hidden_count;
	stats["switches"] = flip_count;
	stats["update_us"] = update_ema_us;
	stats["update_interval"] = update_interval;
	return stats;
}

// Setters and registration.

void RoomCulling3D::set_enabled(bool p_enabled) {
	if (enabled == p_enabled) {
		return;
	}
	enabled = p_enabled;
	if (!enabled) {
		_show_all();
		if (isolation_active) {
			_clear_isolation();
		}
	} else {
		dirty = true;
		state_dirty = true;
	}
}

void RoomCulling3D::set_max_depth(int p_depth) {
	max_depth = CLAMP(p_depth, 1, 32);
	state_dirty = true;
}

void RoomCulling3D::set_hide_delay_frames(int p_frames) {
	hide_delay_frames = MAX(p_frames, 0);
	for (uint32_t i = 1; i < rooms.size(); i++) {
		rooms[i].room->hide_delay = hide_delay_frames;
	}
}

void RoomCulling3D::set_cameras(const TypedArray<NodePath> &p_cameras) {
	cameras = p_cameras;
	state_dirty = true;
}

void RoomCulling3D::set_dynamic_group(const StringName &p_group) {
	dynamic_group = p_group;
}

void RoomCulling3D::set_dynamic_interval(float p_seconds) {
	dynamic_interval = MAX(p_seconds, 0.0f);
}

void RoomCulling3D::set_max_update_ms(float p_ms) {
	max_update_ms = MAX(p_ms, 0.01f);
}

void RoomCulling3D::_connect_tree() {
	if (connected) {
		return;
	}
	connected = true;
	viewports.clear();
	_collect_viewports(get_tree()->get_root());
	get_tree()->connect(SNAME("node_added"), callable_mp(this, &RoomCulling3D::_node_added));
	get_tree()->connect(SNAME("node_removed"), callable_mp(this, &RoomCulling3D::_node_removed));
	RS::get_singleton()->connect(SNAME("frame_pre_draw"), callable_mp(this, &RoomCulling3D::_update));
}

void RoomCulling3D::_disconnect_tree() {
	if (!connected) {
		return;
	}
	connected = false;
	viewports.clear();
	get_tree()->disconnect(SNAME("node_added"), callable_mp(this, &RoomCulling3D::_node_added));
	get_tree()->disconnect(SNAME("node_removed"), callable_mp(this, &RoomCulling3D::_node_removed));
	RS::get_singleton()->disconnect(SNAME("frame_pre_draw"), callable_mp(this, &RoomCulling3D::_update));
}

void RoomCulling3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			if (active_manager && active_manager != this) {
				WARN_PRINT("There is already a RoomCulling3D in the scene. This one does nothing.");
				return;
			}
			active_manager = this;
			dirty = true;
			state_dirty = true;
			_connect_tree();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (active_manager == this) {
				_release_all();
				_disconnect_tree();
				active_manager = nullptr;
			}
		} break;
	}
}

void RoomCulling3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &RoomCulling3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &RoomCulling3D::is_enabled);
	ClassDB::bind_method(D_METHOD("set_max_depth", "depth"), &RoomCulling3D::set_max_depth);
	ClassDB::bind_method(D_METHOD("get_max_depth"), &RoomCulling3D::get_max_depth);
	ClassDB::bind_method(D_METHOD("set_hide_delay_frames", "frames"), &RoomCulling3D::set_hide_delay_frames);
	ClassDB::bind_method(D_METHOD("get_hide_delay_frames"), &RoomCulling3D::get_hide_delay_frames);
	ClassDB::bind_method(D_METHOD("set_adaptive_hide_delay", "adaptive"), &RoomCulling3D::set_adaptive_hide_delay);
	ClassDB::bind_method(D_METHOD("is_adaptive_hide_delay"), &RoomCulling3D::is_adaptive_hide_delay);
	ClassDB::bind_method(D_METHOD("set_cameras", "cameras"), &RoomCulling3D::set_cameras);
	ClassDB::bind_method(D_METHOD("get_cameras"), &RoomCulling3D::get_cameras);
	ClassDB::bind_method(D_METHOD("set_dynamic_group", "group"), &RoomCulling3D::set_dynamic_group);
	ClassDB::bind_method(D_METHOD("get_dynamic_group"), &RoomCulling3D::get_dynamic_group);
	ClassDB::bind_method(D_METHOD("set_dynamic_interval", "seconds"), &RoomCulling3D::set_dynamic_interval);
	ClassDB::bind_method(D_METHOD("get_dynamic_interval"), &RoomCulling3D::get_dynamic_interval);
	ClassDB::bind_method(D_METHOD("set_max_update_ms", "milliseconds"), &RoomCulling3D::set_max_update_ms);
	ClassDB::bind_method(D_METHOD("get_max_update_ms"), &RoomCulling3D::get_max_update_ms);

	ClassDB::bind_method(D_METHOD("rebuild"), &RoomCulling3D::rebuild);
	ClassDB::bind_method(D_METHOD("is_room_visible", "room"), &RoomCulling3D::is_room_visible);
	ClassDB::bind_method(D_METHOD("get_room_at", "global_point"), &RoomCulling3D::get_room_at);
	ClassDB::bind_method(D_METHOD("assign_object", "object", "room"), &RoomCulling3D::assign_object);
	ClassDB::bind_method(D_METHOD("release_object", "object"), &RoomCulling3D::release_object);
	ClassDB::bind_method(D_METHOD("get_statistics"), &RoomCulling3D::get_statistics);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_depth", PROPERTY_HINT_RANGE, "1,32,1"), "set_max_depth", "get_max_depth");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hide_delay_frames", PROPERTY_HINT_RANGE, "0,120,1,or_greater"), "set_hide_delay_frames", "get_hide_delay_frames");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "adaptive_hide_delay"), "set_adaptive_hide_delay", "is_adaptive_hide_delay");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "cameras", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:%s", Variant::NODE_PATH, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera3D")), "set_cameras", "get_cameras");
	ADD_GROUP("Dynamic Objects", "dynamic_");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "dynamic_group"), "set_dynamic_group", "get_dynamic_group");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "dynamic_interval", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s"), "set_dynamic_interval", "get_dynamic_interval");
	ADD_GROUP("Load", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_update_ms", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater,suffix:ms"), "set_max_update_ms", "get_max_update_ms");
}

RoomCulling3D::RoomCulling3D() {
}

RoomCulling3D::~RoomCulling3D() {
	if (active_manager == this) {
		active_manager = nullptr;
	}
}
