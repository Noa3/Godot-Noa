/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "modules/modules_enabled.gen.h"

#if defined(TOOLS_ENABLED) && defined(MODULE_GDSCRIPT_ENABLED)
#include "core/object/class_db.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/graph_script_add_dialog.h"
#include "editor/graph_script_graph_edit.h"
#include "editor/graph_script_plugin.h"
#endif

void initialize_graph_script_module(ModuleInitializationLevel p_level) {
#if defined(TOOLS_ENABLED) && defined(MODULE_GDSCRIPT_ENABLED)
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		// Registered so that the dialog's own signals (like "confirmed") can be connected.
		GDREGISTER_INTERNAL_CLASS(GraphScriptAddDialog);
		GDREGISTER_INTERNAL_CLASS(GraphScriptGraphEdit);
		EditorPlugins::add_by_type<GraphScriptPlugin>();
		// `player.gd.layout` follows `player.gd` when it is moved, renamed or deleted.
		EditorFileSystem::add_companion_extension(".layout");
	}
#endif
}

void uninitialize_graph_script_module(ModuleInitializationLevel p_level) {
}
