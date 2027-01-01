/**************************************************************************/
/*  room_culling_3d.h                                                     */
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
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "core/variant/typed_array.h"
#include "scene/main/node.h"

class Viewport;
class World3D;

class Camera3D;
class Node3D;
class Portal3D;
class Room3D;
class VisualInstance3D;

// Decides every frame which rooms can be seen from the camera, by following the open portals out of the room that the camera
// is in, and hides everything in the other rooms. Put one RoomCulling3D into the scene. Without one, rooms and portals do nothing.
//
// What is hidden is hidden for the camera and for shadows (see RenderingServer.instance_set_cull_hidden), without touching the
// visibility of the nodes themselves. Objects that are not below any Room3D are always drawn.
class RoomCulling3D : public Node {
	GDCLASS(RoomCulling3D, Node);

public:
	// Marks the room and portal tables as outdated. Called by Room3D and Portal3D when they change.
	static void mark_all_dirty(const Node *p_source);
	// An open/closed state changed, the tables stay valid.
	static void mark_portal_state_changed(const Node *p_source);

private:
	static RoomCulling3D *active_manager;

	// Index 0 is the outside: everything that is not in a room. It has portals to rooms like any other room.
	struct RoomData {
		Room3D *room = nullptr;
		Transform3D inverse_xform;
		Vector3 half_size;
		real_t volume = 0.0;
		LocalVector<int> portals;
		LocalVector<int> never_show;
		LocalVector<int> always_show;
	};

	struct PortalData {
		Portal3D *portal = nullptr;
		int a = 0; // Room on the +Z side. 0 is the outside.
		int b = 0; // Room on the -Z side.
		Vector3 corners[4];
		Vector3 normal;
		Vector3 center;
	};

	struct CameraData {
		Vector3 eye;
		LocalVector<Plane> planes; // Frustum planes, normals pointing inwards.
		bool valid = false;
	};

	struct VisitState {
		LocalVector<bool> visible;
		LocalVector<bool> on_path;
		LocalVector<uint8_t> visits;
		LocalVector<bool> blocked;
		int total_visits = 0;
	};

	bool enabled = true;
	int max_depth = 6;
	int hide_delay_frames = 8;
	bool adaptive_hide_delay = true;
	TypedArray<NodePath> cameras;
	StringName dynamic_group = SNAME("room_dynamic");
	float dynamic_interval = 0.25f;
	float max_update_ms = 0.5f;

	bool dirty = true;
	bool state_dirty = true;
	bool connected = false;
	uint64_t frame_counter = 0;

	LocalVector<RoomData> rooms;
	LocalVector<PortalData> portals;
	HashMap<ObjectID, int> room_index;
	HashMap<ObjectID, ObjectID> instance_owner; // VisualInstance3D -> Room3D.
	HashMap<ObjectID, ObjectID> dynamic_rooms; // Node3D in the dynamic group -> Room3D (0: outside).
	HashSet<ObjectID> pinned_objects;
	LocalVector<ObjectID> viewports; // Every Viewport (windows and SubViewports) in the tree, to find the cameras that render.
	int camera_room_hint = 0;
	LocalVector<Plane> last_planes;
	LocalVector<bool> last_visible;
	uint64_t last_dynamic_msec = 0;

	// Room isolation of reflection probes (project setting rendering/reflections/reflection_probe/room_isolation).
	bool isolation_active = false;
	bool isolation_dirty = false;
	LocalVector<int> room_colors; // Bit number of every room (index 0, the outside, is unused).
	LocalVector<AABB> room_world_boxes;

	// Load check.
	float update_ema_us = 0.0f;
	int update_interval = 1;
	uint64_t flip_count = 0;
	uint64_t flips_window_start_msec = 0;
	uint32_t flips_in_window = 0;
	uint32_t last_instances_changed = 0;

	void _node_added(Node *p_node);
	void _node_removed(Node *p_node);
	void _connect_tree();
	void _disconnect_tree();

	void _rebuild();
	void _scan_room(Room3D *p_room, Node *p_node);
	void _register_instance(VisualInstance3D *p_instance, Room3D *p_room);
	void _unregister_instance(ObjectID p_instance_id);
	void _register_subtree(Node *p_node, Room3D *p_room);
	void _unregister_subtree(Node *p_node);
	static Room3D *_find_room_ancestor(Node *p_node);
	int _room_index_at(const Vector3 &p_point, int p_hint) const;
	void _find_start_rooms(const Vector3 &p_eye, LocalVector<int> &r_rooms) const;
	void _update_dynamic();
	void _apply_isolation();
	void _apply_dynamic_bits(Node *p_node, int p_room);
	void _clear_isolation();

	void _update();
	void _collect_viewports(Node *p_node);
	bool _viewport_renders(Viewport *p_viewport, const Ref<World3D> &p_world) const;
	void _collect_cameras(LocalVector<CameraData> &r_cameras) const;
	void _visit(int p_room, const LocalVector<Plane> &p_planes, int p_depth, const Vector3 &p_eye, VisitState &r_state);
	void _set_room_hidden(Room3D *p_room, bool p_hidden);
	void _show_all();
	void _release_all();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_max_depth(int p_depth);
	int get_max_depth() const { return max_depth; }
	void set_hide_delay_frames(int p_frames);
	int get_hide_delay_frames() const { return hide_delay_frames; }
	void set_adaptive_hide_delay(bool p_adaptive) { adaptive_hide_delay = p_adaptive; }
	bool is_adaptive_hide_delay() const { return adaptive_hide_delay; }
	void set_cameras(const TypedArray<NodePath> &p_cameras);
	TypedArray<NodePath> get_cameras() const { return cameras; }
	void set_dynamic_group(const StringName &p_group);
	StringName get_dynamic_group() const { return dynamic_group; }
	void set_dynamic_interval(float p_seconds);
	float get_dynamic_interval() const { return dynamic_interval; }
	void set_max_update_ms(float p_ms);
	float get_max_update_ms() const { return max_update_ms; }

	void rebuild();
	bool is_room_visible(Room3D *p_room) const;
	Room3D *get_room_at(const Vector3 &p_global_point) const;
	void assign_object(Node3D *p_object, Room3D *p_room);
	void release_object(Node3D *p_object);
	Dictionary get_statistics() const;

	RoomCulling3D();
	~RoomCulling3D();
};
