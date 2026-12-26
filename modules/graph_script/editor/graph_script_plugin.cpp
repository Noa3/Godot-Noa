/**************************************************************************/
/*  graph_script_plugin.cpp                                               */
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

#include "graph_script_plugin.h"

#include "graph_script_view.h"

#include "core/input/shortcut.h"
#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/texture.h"

void GraphScriptContextMenu::_open(const Dictionary &p_context) {
	String path;
	if (p_context.has("selected_files")) {
		const PackedStringArray files = p_context["selected_files"];
		if (files.size() == 1) {
			path = files[0];
		}
	} else if (p_context.has("path")) {
		path = p_context["path"];
	}
	if (!path.is_empty() && open_callback.is_valid()) {
		open_callback.call(path);
	}
}

void GraphScriptContextMenu::get_options(const OptionsData &p_data) {
	EditorContextMenuPlugin::get_options(p_data);

	String path;
	if (p_data.has("selected_files")) {
		const PackedStringArray files = p_data["selected_files"];
		if (files.size() == 1) {
			path = files[0];
		}
	} else if (p_data.has("path")) {
		path = p_data["path"];
	}
	if (path.get_extension().to_lower() != "gd") {
		return;
	}

	Ref<Texture2D> icon = EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("GraphEdit"), EditorStringName(EditorIcons));
	add_context_menu_item(TTR("Open as Visual Graph"), callable_mp(this, &GraphScriptContextMenu::_open), icon);
}

void GraphScriptPlugin::open_in_graph(const String &p_path) {
	if (singleton) {
		singleton->_open_script(p_path);
	}
}

void GraphScriptPlugin::_open_script(const String &p_path) {
	view->show_script(p_path);
	// The graph lives in the main area next to 2D, 3D and Script (it can be moved like any dock).
	EditorDockManager::get_singleton()->force_focus_dock(dock);
}

void GraphScriptPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, script_menu);
		} break;

		case NOTIFICATION_EXIT_TREE: {
			remove_context_menu_plugin(script_menu);
		} break;
	}
}

GraphScriptPlugin::~GraphScriptPlugin() {
	if (singleton == this) {
		singleton = nullptr;
	}
	// The dock may already be gone when the editor shuts down.
	EditorDock *live_dock = ObjectDB::get_instance<EditorDock>(dock_id);
	if (live_dock && EditorDockManager::get_singleton()) {
		EditorDockManager::get_singleton()->remove_dock(live_dock);
		memdelete(live_dock);
	}
}

GraphScriptPlugin::GraphScriptPlugin() {
	singleton = this;
	view = memnew(GraphScriptView);

	dock = memnew(EditorDock);
	dock->set_title(TTR("Visual Script"));
	dock->set_layout_key("VisualScript");
	dock->set_icon_name("GraphEdit");
	dock->set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	dock->set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN | EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_VERTICAL | EditorDock::DOCK_LAYOUT_FLOATING);
	dock->add_child(view);
	view->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	dock_id = dock->get_instance_id();
	EditorDockManager::get_singleton()->add_dock(dock);

	script_menu.instantiate();
	script_menu->set_open_callback(callable_mp(this, &GraphScriptPlugin::_open_script));
}
