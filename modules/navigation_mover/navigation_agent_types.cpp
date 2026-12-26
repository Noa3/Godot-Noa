/**************************************************************************/
/*  navigation_agent_types.cpp                                            */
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

#ifndef NAVIGATION_3D_DISABLED

#include "navigation_agent_types.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/navigation_3d/navigation_server_3d.h"

HashMap<ObjectID, HashMap<String, RID>> NavigationAgentTypes::maps;

static String _slot_path(int p_slot, const String &p_field) {
	return vformat("navigation/agent_types/type_%d/%s", p_slot + 1, p_field);
}

void NavigationAgentTypes::register_settings() {
	for (int i = 0; i < MAX_TYPES; i++) {
		// The first slot holds a ready-made humanoid type, the others are empty.
		const bool first = i == 0;
		GLOBAL_DEF(PropertyInfo(Variant::STRING, _slot_path(i, "name")), first ? String("Humanoid") : String());
		GLOBAL_DEF(PropertyInfo(Variant::FLOAT, _slot_path(i, "radius"), PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:m"), 0.5);
		GLOBAL_DEF(PropertyInfo(Variant::FLOAT, _slot_path(i, "height"), PROPERTY_HINT_RANGE, "0,20,0.01,or_greater,suffix:m"), 2.0);
		GLOBAL_DEF(PropertyInfo(Variant::FLOAT, _slot_path(i, "max_climb"), PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:m"), 0.75);
		GLOBAL_DEF(PropertyInfo(Variant::FLOAT, _slot_path(i, "max_slope"), PROPERTY_HINT_RANGE, U"0,90,0.1,suffix:\u00B0"), 45.0);
	}
}

Vector<NavigationAgentTypes::TypeSettings> NavigationAgentTypes::get_types() {
	Vector<TypeSettings> types;
	for (int i = 0; i < MAX_TYPES; i++) {
		TypeSettings type;
		type.name = String(GLOBAL_GET(_slot_path(i, "name"))).strip_edges();
		if (type.name.is_empty()) {
			continue;
		}
		type.radius = GLOBAL_GET(_slot_path(i, "radius"));
		type.height = GLOBAL_GET(_slot_path(i, "height"));
		type.max_climb = GLOBAL_GET(_slot_path(i, "max_climb"));
		type.max_slope = GLOBAL_GET(_slot_path(i, "max_slope"));
		types.push_back(type);
	}
	return types;
}

bool NavigationAgentTypes::find_type(const String &p_name, TypeSettings &r_type) {
	if (p_name.is_empty()) {
		return false;
	}
	for (const TypeSettings &type : get_types()) {
		if (type.name == p_name) {
			r_type = type;
			return true;
		}
	}
	return false;
}

PackedStringArray NavigationAgentTypes::get_type_names() {
	PackedStringArray names;
	for (const TypeSettings &type : get_types()) {
		names.push_back(type.name);
	}
	return names;
}

RID NavigationAgentTypes::get_map(World3D *p_world, const String &p_type) {
	ERR_FAIL_NULL_V(p_world, RID());
	const RID default_map = p_world->get_navigation_map();
	TypeSettings type;
	if (!find_type(p_type, type)) {
		return default_map;
	}

	// Every node of the same type in the same world shares one map.
	HashMap<String, RID> *world_maps = maps.getptr(p_world->get_instance_id());
	if (world_maps && world_maps->has(type.name)) {
		return (*world_maps)[type.name];
	}

	NavigationServer3D *server = NavigationServer3D::get_singleton();
	ERR_FAIL_NULL_V(server, default_map);
	_free_maps_of_gone_worlds();
	const RID map = server->map_create();
	// Same settings as the default map, so that meshes baked for the default map fit.
	server->map_set_cell_size(map, server->map_get_cell_size(default_map));
	server->map_set_use_edge_connections(map, server->map_get_use_edge_connections(default_map));
	server->map_set_edge_connection_margin(map, server->map_get_edge_connection_margin(default_map));
	server->map_set_link_connection_radius(map, server->map_get_link_connection_radius(default_map));
	server->map_set_up(map, server->map_get_up(default_map));
	server->map_set_active(map, true);
	maps[p_world->get_instance_id()][type.name] = map;
	return map;
}

void NavigationAgentTypes::_free_maps_of_gone_worlds() {
	NavigationServer3D *server = NavigationServer3D::get_singleton();
	Vector<ObjectID> gone;
	for (const KeyValue<ObjectID, HashMap<String, RID>> &entry : maps) {
		if (!ObjectDB::get_instance(entry.key)) {
			gone.push_back(entry.key);
		}
	}
	for (const ObjectID &id : gone) {
		if (server) {
			for (const KeyValue<String, RID> &map : maps[id]) {
				server->free_rid(map.value);
			}
		}
		maps.erase(id);
	}
}

void NavigationAgentTypes::free_all_maps() {
	NavigationServer3D *server = NavigationServer3D::get_singleton();
	if (server) {
		for (const KeyValue<ObjectID, HashMap<String, RID>> &entry : maps) {
			for (const KeyValue<String, RID> &map : entry.value) {
				server->free_rid(map.value);
			}
		}
	}
	maps.clear();
}

RID NavigationAgentTypes::get_world_map(const Ref<World3D> &p_world, const String &p_type) {
	return get_map(p_world.ptr(), p_type);
}

void NavigationAgentTypes::_bind_methods() {
	ClassDB::bind_static_method("NavigationAgentTypes", D_METHOD("get_type_names"), &NavigationAgentTypes::get_type_names);
	ClassDB::bind_static_method("NavigationAgentTypes", D_METHOD("get_map", "world", "type"), &NavigationAgentTypes::get_world_map);
}

#endif // NAVIGATION_3D_DISABLED
