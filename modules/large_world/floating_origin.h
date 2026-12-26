/**************************************************************************/
/*  floating_origin.h                                                     */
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

#include "core/templates/local_vector.h"
#include "scene/main/node.h"

class Node3D;

// Keeps the player close to the zero point of the world by moving the whole world instead of the player.
// The world is moved in whole cells (see WorldPosition), so no precision is lost by the move.
class FloatingOrigin : public Node {
	GDCLASS(FloatingOrigin, Node);

	bool enabled = true;
	NodePath target_path;
	NodePath world_root_path;
	double shift_threshold = 1024.0;
	bool shift_vertical = true;
	StringName ignore_group = SNAME("floating_origin_ignore");
	StringName shader_parameter;
	double shader_wrap_size = 65536.0;
	int space_id = 0;
	Vector3i origin_cell;

	Node *_get_world_root() const;
	Node3D *_get_target() const;
	void _collect_roots(Node *p_node, bool p_under_root, LocalVector<Node3D *> &r_roots) const;
	void _fix_after_shift(Node *p_node, const Vector3 &p_shift) const;
	void _update_shader_parameter();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_target(const NodePath &p_path) { target_path = p_path; }
	NodePath get_target() const { return target_path; }
	void set_world_root(const NodePath &p_path) { world_root_path = p_path; }
	NodePath get_world_root() const { return world_root_path; }
	void set_shift_threshold(double p_threshold);
	double get_shift_threshold() const { return shift_threshold; }
	void set_shift_vertical(bool p_enabled) { shift_vertical = p_enabled; }
	bool is_shift_vertical() const { return shift_vertical; }
	void set_ignore_group(const StringName &p_group) { ignore_group = p_group; }
	StringName get_ignore_group() const { return ignore_group; }
	void set_shader_parameter(const StringName &p_name);
	StringName get_shader_parameter() const { return shader_parameter; }
	void set_shader_wrap_size(double p_size);
	double get_shader_wrap_size() const { return shader_wrap_size; }
	void set_space_id(int p_space_id) { space_id = p_space_id; }
	int get_space_id() const { return space_id; }
	void set_origin_cell(const Vector3i &p_cell);
	Vector3i get_origin_cell() const { return origin_cell; }

	Ref<WorldPosition> get_origin_position() const;
	Ref<WorldPosition> to_world_position(const Vector3 &p_local) const;
	Vector3 to_local(const Ref<WorldPosition> &p_position) const;

	// Moves the world by the given number of cells towards the origin of the nodes (every node gets "-cells * cell_size").
	void shift_by_cells(const Vector3i &p_cells);
	// Checks the target now and shifts if it is too far away. Returns true if the world was moved.
	bool recenter();
	// Local-space values of the position a node has to be given after the origin moved (for scripts that store positions).
	Vector3 get_shift_for_cells(const Vector3i &p_cells) const;

	FloatingOrigin();
};
