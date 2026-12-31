/**************************************************************************/
/*  bb_terrain_state.cpp                                                  */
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

#include "bb_terrain_state.h"

#include "core/config/engine.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"

#include "modules/modules_enabled.gen.h" // For MODULE_SURFACE_STATE_ENABLED.
#ifdef MODULE_SURFACE_STATE_ENABLED
#include "modules/surface_state/surface_state_map.h"
#endif

namespace BBTerrainState {

ObjectID find_map(Node *p_from) {
#ifdef MODULE_SURFACE_STATE_ENABLED
	if (!p_from || !p_from->is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return ObjectID();
	}
	const Vector<Node *> maps = p_from->get_tree()->get_nodes_in_group("surface_state_map");
	for (int i = 0; i < maps.size(); i++) {
		SurfaceStateMap *m = Object::cast_to<SurfaceStateMap>(maps[i]);
		if (m && m->is_enabled() && m->is_inside_tree()) {
			return m->get_instance_id();
		}
	}
#endif
	return ObjectID();
}

bool is_map(Node *p_node) {
	return p_node && (p_node->is_in_group("surface_state_map") || p_node->is_class("SurfaceStateMap"));
}

String include_code() {
#ifdef MODULE_SURFACE_STATE_ENABLED
	return SurfaceStateMap::get_shader_include_code();
#else
	return String();
#endif
}

} // namespace BBTerrainState
