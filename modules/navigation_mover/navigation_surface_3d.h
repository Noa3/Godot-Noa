/**************************************************************************/
/*  navigation_surface_3d.h                                               */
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

#include "scene/3d/navigation/navigation_obstacle_3d.h"
#include "scene/3d/navigation/navigation_region_3d.h"

// A NavigationRegion3D that belongs to an agent type (see NavigationAgentTypes): it bakes with the size of
// that type and lives on the navigation map of that type. The "NavMesh Surface" of other engines.
class NavigationSurface3D : public NavigationRegion3D {
	GDCLASS(NavigationSurface3D, NavigationRegion3D);

	String agent_type;
	int area = 0;

	// Runtime carving: bake again when an obstacle that cuts the mesh changes.
	bool rebake_on_obstacle_change = false;
	real_t rebake_delay = 0.5;
	uint32_t obstacle_hash = 0;
	bool obstacles_dirty = true;
	real_t time_since_bake = 0.0;
	Vector<ObjectID> obstacles;
	bool rebake_requested = false;

	void _apply_map();
	void _update_carving();
	void _carving_step(double p_delta);
	void _collect_obstacles(Node *p_node, Vector<ObjectID> &r_obstacles) const;
	uint32_t _hash_obstacles();
	void _mark_obstacles_dirty(Node *p_node);

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	// Writes the size of the agent type into the navigation mesh (radius, height, step height, slope).
	// Returns false if there is no mesh or no such type.
	bool apply_agent_type_to_mesh();

	void set_agent_type(const String &p_type);
	String get_agent_type() const;

	// Puts the region on the navigation layer of the area and gives it the cost of the area.
	// Area 0 leaves layers and cost alone.
	void set_area(int p_area);
	int get_area() const;
	void apply_area();

	void set_rebake_on_obstacle_change(bool p_enabled);
	bool get_rebake_on_obstacle_change() const;
	void set_rebake_delay(real_t p_seconds);
	real_t get_rebake_delay() const;
	// Bakes again soon, at the earliest after the rebake delay. Works also if the automatic rebake is off.
	void request_rebake();

	NavigationSurface3D() {}
};
