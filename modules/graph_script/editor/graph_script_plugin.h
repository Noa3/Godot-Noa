/**************************************************************************/
/*  graph_script_plugin.h                                                 */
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

#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/plugins/editor_plugin.h"

class EditorDock;
class GraphScriptView;

// Adds "Open as Visual Graph" to the right-click menu of script editor tabs. The
// FileSystem dock lists the same entry right below "Open" (see FileSystemDock).
class GraphScriptContextMenu : public EditorContextMenuPlugin {
	GDCLASS(GraphScriptContextMenu, EditorContextMenuPlugin);

	Callable open_callback;

	void _open(const Dictionary &p_context);

public:
	using EditorContextMenuPlugin::get_options;
	virtual void get_options(const OptionsData &p_data) override;

	void set_open_callback(const Callable &p_callback) { open_callback = p_callback; }
};

class GraphScriptPlugin : public EditorPlugin {
	GDCLASS(GraphScriptPlugin, EditorPlugin);

	GraphScriptView *view = nullptr;
	EditorDock *dock = nullptr;
	ObjectID dock_id;
	Ref<GraphScriptContextMenu> script_menu;

	static inline GraphScriptPlugin *singleton = nullptr;

	void _open_script(const String &p_path);

protected:
	void _notification(int p_what);

public:
	// Opens a script in the Visual Script panel (used by the FileSystem dock's menu).
	static void open_in_graph(const String &p_path);

	GraphScriptPlugin();
	~GraphScriptPlugin();
};
