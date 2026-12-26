/**************************************************************************/
/*  room_3d.h                                                             */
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
#include "scene/3d/node_3d.h"

class RoomCulling3D;

// A space that the player can be in: a room of a building, a cave, a corridor. Everything below the room in the scene tree
// belongs to it and is not drawn while the room cannot be seen through open portals (see Portal3D and RoomCulling3D).
class Room3D : public Node3D {
	GDCLASS(Room3D, Node3D);

	friend class RoomCulling3D;

	Vector3 size = Vector3(6, 3, 6);
	bool hide_lights = true;
	bool pause_when_hidden = false;
	bool cast_shadows_when_hidden = true;
	TypedArray<NodePath> never_show_rooms;
	TypedArray<NodePath> always_show_rooms;

	// State that RoomCulling3D keeps for the room.
	HashMap<ObjectID, RID> members;
	bool culling_hidden = false;
	bool members_scanned = false;
	uint32_t hidden_frames = 0;
	uint32_t stable_frames = 0;
	uint32_t hide_delay = 0;
	uint64_t last_hidden_frame = 0;
	Node::ProcessMode saved_process_mode = Node::PROCESS_MODE_INHERIT;

	void _changed();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_size(const Vector3 &p_size);
	Vector3 get_size() const { return size; }

	void set_hide_lights(bool p_hide);
	bool get_hide_lights() const { return hide_lights; }

	void set_cast_shadows_when_hidden(bool p_cast);
	bool get_cast_shadows_when_hidden() const { return cast_shadows_when_hidden; }

	void set_pause_when_hidden(bool p_pause);
	bool get_pause_when_hidden() const { return pause_when_hidden; }

	void set_never_show_rooms(const TypedArray<NodePath> &p_rooms);
	TypedArray<NodePath> get_never_show_rooms() const { return never_show_rooms; }

	void set_always_show_rooms(const TypedArray<NodePath> &p_rooms);
	TypedArray<NodePath> get_always_show_rooms() const { return always_show_rooms; }

	bool contains_point(const Vector3 &p_global_point) const;
	// The volume of the box in global space, used to pick the smaller room when boxes overlap.
	real_t get_volume() const;

	bool is_culling_visible() const { return !culling_hidden; }
	int get_member_count() const { return members.size(); }

	Room3D();
};
