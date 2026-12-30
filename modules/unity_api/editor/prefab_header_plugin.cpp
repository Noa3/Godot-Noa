/**************************************************************************/
/*  prefab_header_plugin.cpp                                                   */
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

#include "prefab_header_plugin.h"

#include "prefab_tools.h"

#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/settings/noa_ui_mode.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/main/node.h"

// The instance that defines the node: the node itself or its closest ancestor with a scene file (never the edited scene).
static Node *_find_instance(Node *p_node) {
	Node *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	for (Node *n = p_node; n && n != edited_scene; n = n->get_parent()) {
		if (!n->get_scene_file_path().is_empty()) {
			return n;
		}
	}
	return nullptr;
}

class PrefabHeader : public VBoxContainer {
	GDCLASS(PrefabHeader, VBoxContainer);

	String path;

	void _open() {
		EditorNode::get_singleton()->load_scene_or_resource(path);
	}

	void _select() {
		FileSystemDock::get_singleton()->navigate_to_path(path);
	}

	void _overrides() {
		PrefabToolsPlugin::show_overrides_dialog();
	}

public:
	PrefabHeader(const String &p_path, bool p_is_root) {
		path = p_path;
		HBoxContainer *title_row = memnew(HBoxContainer);
		add_child(title_row);
		HBoxContainer *button_row = memnew(HBoxContainer);
		add_child(button_row);

		Label *label = memnew(Label(TTR("Prefab")));
		label->set_theme_type_variation("HeaderSmall");
		title_row->add_child(label);

		Label *file = memnew(Label(path.get_file()));
		file->set_h_size_flags(SIZE_EXPAND_FILL);
		file->set_clip_text(true);
		file->set_tooltip_text(path);
		file->set_mouse_filter(MOUSE_FILTER_STOP);
		title_row->add_child(file);

		Button *open = memnew(Button(TTR("Open")));
		open->set_tooltip_text(TTR("Open the prefab in its own tab."));
		open->connect(SceneStringName(pressed), callable_mp(this, &PrefabHeader::_open));
		open->set_h_size_flags(SIZE_EXPAND_FILL);
		button_row->add_child(open);

		Button *select = memnew(Button(TTR("Select")));
		select->set_tooltip_text(TTR("Show the prefab file in the Project window."));
		select->connect(SceneStringName(pressed), callable_mp(this, &PrefabHeader::_select));
		select->set_h_size_flags(SIZE_EXPAND_FILL);
		button_row->add_child(select);

		Button *overrides = memnew(Button(TTR("Overrides...")));
		overrides->set_tooltip_text(p_is_root ? TTR("List the changes of this instance. Apply them to the prefab or revert them.") : TTR("Select the root of the instance to see its overrides."));
		overrides->set_disabled(!p_is_root);
		overrides->connect(SceneStringName(pressed), callable_mp(this, &PrefabHeader::_overrides));
		overrides->set_h_size_flags(SIZE_EXPAND_FILL);
		button_row->add_child(overrides);
	}
};

bool PrefabHeaderInspectorPlugin::can_handle(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	return NoaUIMode::is_unity() && node && EditorNode::get_singleton()->get_edited_scene() && EditorNode::get_singleton()->get_edited_scene()->is_ancestor_of(node) && _find_instance(node);
}

void PrefabHeaderInspectorPlugin::parse_begin(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	Node *instance = _find_instance(node);
	ERR_FAIL_NULL(instance);
	add_custom_control(memnew(PrefabHeader(instance->get_scene_file_path(), instance == node)));
}
