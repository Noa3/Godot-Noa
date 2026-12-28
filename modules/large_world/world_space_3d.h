/**************************************************************************/
/*  world_space_3d.h                                                      */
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

#include "core/templates/hash_map.h"
#include "scene/3d/node_3d.h"

// A space inside another space, with its own unit. For example a solar system (1 unit = 1 m) holds a planet space,
// the planet holds a ship space, the ship holds the interior. Inside a space the numbers stay small and normal
// (a door is 2 units high), however big or small the space is seen from outside. The registry knows how the spaces
// are placed in each other, so a WorldPosition can be converted from one space to another.
class WorldSpace3D : public Node3D {
	GDCLASS(WorldSpace3D, Node3D);

	struct SpaceInfo {
		int parent_id = 0;
		double origin_abs[3] = { 0, 0, 0 }; // Where this space's zero point is, in absolute units of the parent space.
		double scale = 1.0; // Units of the parent space per unit of this space.
		ObjectID node;
	};
	static HashMap<int, SpaceInfo> registry;

	int space_id = 1;
	int parent_space_id = 0;
	Ref<WorldPosition> origin_in_parent;
	double unit_scale = 1.0;

	void _register();
	void _unregister();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_space_id(int p_id);
	int get_space_id() const { return space_id; }
	void set_parent_space_id(int p_id);
	int get_parent_space_id() const { return parent_space_id; }
	void set_origin_in_parent(const Ref<WorldPosition> &p_origin);
	Ref<WorldPosition> get_origin_in_parent() const { return origin_in_parent; }
	void set_unit_scale(double p_scale);
	double get_unit_scale() const { return unit_scale; }

	static bool has_space(int p_id);
	// Units of the parent space per unit of the given space (1 for the main world).
	static double get_scale_to_parent(int p_id);
	static int get_parent_of(int p_id);
	// Converts a position to another space. Works over any number of levels; returns null (and prints an error) if the spaces are not connected.
	static Ref<WorldPosition> convert_position(const Ref<WorldPosition> &p_position, int p_to_space);
	// Converts a length or direction vector (only the scale changes, there is no rotation).
	static Vector3 convert_vector(const Vector3 &p_vector, int p_from_space, int p_to_space);
	// How many units of to_space make one unit of from_space.
	static double get_relative_scale(int p_from_space, int p_to_space);
	static void clear_registry();

	WorldSpace3D();
};
