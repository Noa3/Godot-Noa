/**************************************************************************/
/*  navigation_agent_types.h                                              */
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

#include "core/object/object.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/rid.h"
#include "core/variant/variant.h"

class World3D;

// "Agent types": named sizes of agents (radius, height, step height, slope), defined in the project settings
// under navigation/agent_types. Every type that is in use gets a navigation map of its own per world, so that
// small and big characters walk on different meshes of the same level.
class NavigationAgentTypes : public Object {
	GDCLASS(NavigationAgentTypes, Object);

public:
	static constexpr int MAX_TYPES = 8;

	struct TypeSettings {
		String name;
		real_t radius = 0.5;
		real_t height = 2.0;
		real_t max_climb = 0.75;
		real_t max_slope = 45.0; // Degrees.
	};

private:
	static HashMap<ObjectID, HashMap<String, RID>> maps;
	static void _free_maps_of_gone_worlds();

protected:
	static void _bind_methods();

public:
	static void register_settings();

	// All defined types, in slot order. Slots without a name are not types.
	static Vector<TypeSettings> get_types();
	static bool find_type(const String &p_name, TypeSettings &r_type);
	static PackedStringArray get_type_names();

	// The navigation map for the type in this world. The type "" or an unknown type gives the default map.
	static RID get_map(World3D *p_world, const String &p_type);
	// Frees all maps created for agent types. Called when the module shuts down.
	static void free_all_maps();
	static RID get_world_map(const Ref<World3D> &p_world, const String &p_type);
};
