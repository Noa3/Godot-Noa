/**************************************************************************/
/*  world_anchor_3d.h                                                     */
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

#include "scene/main/node.h"

class FloatingOrigin;
class Node3D;

// Makes a networked object easy to replicate in a large world. Add it as a child of the object. It has only plain
// properties (space_id, cell, offset), so a MultiplayerSynchronizer can send them. The side that owns the object
// writes its exact position into them, every other side moves the object there, using its own FloatingOrigin.
class WorldAnchor3D : public Node {
	GDCLASS(WorldAnchor3D, Node);

public:
	enum Mode {
		MODE_AUTO,
		MODE_SEND,
		MODE_RECEIVE,
	};

private:
	Mode mode = MODE_AUTO;
	NodePath origin_path;
	int space_id = 0;
	Vector3i cell;
	Vector3 offset;
	ObjectID origin_id;

	FloatingOrigin *_find_origin();
	Node3D *_get_object() const;
	bool _is_sending() const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_mode(Mode p_mode);
	Mode get_mode() const { return mode; }
	void set_origin(const NodePath &p_path) {
		origin_path = p_path;
		origin_id = ObjectID();
	}
	NodePath get_origin() const { return origin_path; }
	void set_space_id(int p_space_id) { space_id = p_space_id; }
	int get_space_id() const { return space_id; }
	void set_cell(const Vector3i &p_cell) { cell = p_cell; }
	Vector3i get_cell() const { return cell; }
	void set_offset(const Vector3 &p_offset) { offset = p_offset; }
	Vector3 get_offset() const { return offset; }
	void set_world_position(const Ref<WorldPosition> &p_position);
	Ref<WorldPosition> get_world_position() const;

	// Writes the position of the object into the properties.
	void update_from_object();
	// Moves the object to the position in the properties.
	void apply_to_object();

	WorldAnchor3D();
};

VARIANT_ENUM_CAST(WorldAnchor3D::Mode);
