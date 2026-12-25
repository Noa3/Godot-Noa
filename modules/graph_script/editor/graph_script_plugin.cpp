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

void GraphScriptPlugin::_open_script(const String &p_path) {
	view->show_script(p_path);
	make_bottom_panel_item_visible(view);
}

void GraphScriptPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, file_menu);
			add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, script_menu);
		} break;

		case NOTIFICATION_EXIT_TREE: {
			remove_context_menu_plugin(file_menu);
			remove_context_menu_plugin(script_menu);
		} break;
	}
}

GraphScriptPlugin::GraphScriptPlugin() {
	view = memnew(GraphScriptView);
	add_control_to_bottom_panel(view, TTR("Visual Script"));

	file_menu.instantiate();
	file_menu->set_open_callback(callable_mp(this, &GraphScriptPlugin::_open_script));
	script_menu.instantiate();
	script_menu->set_open_callback(callable_mp(this, &GraphScriptPlugin::_open_script));
}
