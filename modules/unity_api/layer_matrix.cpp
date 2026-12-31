/**************************************************************************/
/*  layer_matrix.cpp                                                      */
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

#include "layer_matrix.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#ifndef PHYSICS_2D_DISABLED
#include "scene/2d/physics/collision_object_2d.h"
#endif
#ifndef PHYSICS_3D_DISABLED
#include "scene/3d/physics/collision_object_3d.h"
#endif
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

const char *LayerMatrix::setting_enabled(Space p_space) {
	return p_space == SPACE_2D ? "godot_noa/physics/layer_matrix_2d/enabled" : "godot_noa/physics/layer_matrix_3d/enabled";
}

const char *LayerMatrix::setting_rows(Space p_space) {
	return p_space == SPACE_2D ? "godot_noa/physics/layer_matrix_2d/rows" : "godot_noa/physics/layer_matrix_3d/rows";
}

void LayerMatrix::register_settings() {
	PackedInt32Array all;
	all.resize(LAYER_COUNT);
	all.fill((int32_t)0xFFFFFFFF);
	for (Space space : { SPACE_2D, SPACE_3D }) {
		GLOBAL_DEF(setting_enabled(space), false);
		GLOBAL_DEF(PropertyInfo(Variant::PACKED_INT32_ARRAY, setting_rows(space)), all);
	}
}

bool LayerMatrix::is_enabled(Space p_space) {
	return GLOBAL_GET(setting_enabled(p_space));
}

void LayerMatrix::set_enabled(Space p_space, bool p_enabled) {
	ProjectSettings::get_singleton()->set_setting(setting_enabled(p_space), p_enabled);
}

Vector<uint32_t> LayerMatrix::get_rows(Space p_space) {
	PackedInt32Array arr = GLOBAL_GET(setting_rows(p_space));
	Vector<uint32_t> rows;
	rows.resize(LAYER_COUNT);
	for (int i = 0; i < LAYER_COUNT; i++) {
		rows.write[i] = i < arr.size() ? (uint32_t)arr[i] : 0xFFFFFFFF;
	}
	return rows;
}

void LayerMatrix::set_rows(Space p_space, const Vector<uint32_t> &p_rows) {
	PackedInt32Array arr;
	arr.resize(LAYER_COUNT);
	for (int i = 0; i < LAYER_COUNT && i < p_rows.size(); i++) {
		arr.write[i] = (int32_t)p_rows[i];
	}
	ProjectSettings::get_singleton()->set_setting(setting_rows(p_space), arr);
}

uint32_t LayerMatrix::mask_for(const Vector<uint32_t> &p_rows, uint32_t p_layer, uint32_t p_current_mask) {
	// Exactly one bit set?
	if (p_layer == 0 || (p_layer & (p_layer - 1)) != 0 || p_rows.size() < LAYER_COUNT) {
		return p_current_mask;
	}
	int index = 0;
	while (!(p_layer & (1u << index))) {
		index++;
	}
	return p_rows[index];
}

namespace {

Vector<uint32_t> rows_2d;
Vector<uint32_t> rows_3d;
bool enabled_2d = false;
bool enabled_3d = false;

struct Hook : public Object {
	void on_node_added(Node *p_node) {
		if (p_node->has_meta("ignore_layer_matrix")) {
			return;
		}
#ifndef PHYSICS_2D_DISABLED
		if (enabled_2d) {
			CollisionObject2D *co = Object::cast_to<CollisionObject2D>(p_node);
			if (co) {
				co->set_collision_mask(LayerMatrix::mask_for(rows_2d, co->get_collision_layer(), co->get_collision_mask()));
				return;
			}
		}
#endif
#ifndef PHYSICS_3D_DISABLED
		if (enabled_3d) {
			CollisionObject3D *co = Object::cast_to<CollisionObject3D>(p_node);
			if (co) {
				co->set_collision_mask(LayerMatrix::mask_for(rows_3d, co->get_collision_layer(), co->get_collision_mask()));
			}
		}
#endif
	}
	void apply_all(Node *p_node) {
		on_node_added(p_node);
		for (int i = 0; i < p_node->get_child_count(); i++) {
			apply_all(p_node->get_child(i));
		}
	}
};

Hook *hook = nullptr;

void idle_install() {
	// The editor edits scenes and saves them; the matrix only applies to running games.
	if (hook || !SceneTree::get_singleton() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	enabled_2d = LayerMatrix::is_enabled(LayerMatrix::SPACE_2D);
	enabled_3d = LayerMatrix::is_enabled(LayerMatrix::SPACE_3D);
	if (!enabled_2d && !enabled_3d) {
		return;
	}
	rows_2d = LayerMatrix::get_rows(LayerMatrix::SPACE_2D);
	rows_3d = LayerMatrix::get_rows(LayerMatrix::SPACE_3D);
	hook = memnew(Hook);
	SceneTree *tree = SceneTree::get_singleton();
	tree->connect("node_added", callable_mp(hook, &Hook::on_node_added));
	// Nodes that were added before the first frame.
	hook->apply_all(tree->get_root());
}

} // namespace

void LayerMatrix::remove_runtime_hook() {
	// The hook is an Object; freeing it with the module keeps it out of the exit leak report and off the tree's signal.
	if (hook) {
		memdelete(hook);
		hook = nullptr;
	}
}

void LayerMatrix::install_runtime_hook() {
	SceneTree::add_idle_callback(&idle_install);
}
