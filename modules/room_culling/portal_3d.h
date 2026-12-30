/**************************************************************************/
/*  portal_3d.h                                                           */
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

#include "scene/3d/node_3d.h"

// An opening between two rooms: a door, a window, an archway. The portal is a rectangle in the local XY plane of the node.
// Its normal is the local +Z axis. The rooms on the two sides are found from the position of the portal, or set by hand.
class Portal3D : public Node3D {
	GDCLASS(Portal3D, Node3D);

	Vector2 size = Vector2(1.2f, 2.2f);
	bool open = true;
	NodePath room_a_path;
	NodePath room_b_path;
	real_t link_margin = 0.5;

	void _changed();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_size(const Vector2 &p_size);
	Vector2 get_size() const { return size; }

	void set_open(bool p_open);
	bool is_open() const { return open; }

	void set_room_a(const NodePath &p_path);
	NodePath get_room_a() const { return room_a_path; }
	void set_room_b(const NodePath &p_path);
	NodePath get_room_b() const { return room_b_path; }

	void set_link_margin(real_t p_margin);
	real_t get_link_margin() const { return link_margin; }

	// The four corners in global space, in order around the rectangle.
	void get_global_corners(Vector3 *r_corners) const;
	Vector3 get_global_normal() const;

	Portal3D();
};
