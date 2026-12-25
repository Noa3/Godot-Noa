/**************************************************************************/
/*  error_pause.cpp                                                       */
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

#ifdef TOOLS_ENABLED

#include "error_pause.h"

#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/gui/editor_toaster.h"
#include "editor/settings/editor_settings.h"

static const char *SETTING_ERROR_PAUSE = "godot_noa/console/error_pause";

void ErrorPausePlugin::_toggle() {
	bool on = !EditorSettings::get_singleton()->get_setting(SETTING_ERROR_PAUSE);
	EditorSettings::get_singleton()->set_setting(SETTING_ERROR_PAUSE, on);
	EditorToaster::get_singleton()->popup_str(on ? TTR("Error Pause enabled: the game pauses on new errors.") : TTR("Error Pause disabled."));
}

void ErrorPausePlugin::_notification(int p_what) {
	if (p_what != NOTIFICATION_PROCESS) {
		return;
	}
	EditorDebuggerNode *node = EditorDebuggerNode::get_singleton();
	ScriptEditorDebugger *dbg = node ? node->get_current_debugger() : nullptr;
	bool active = dbg && dbg->is_session_active();
	if (!active) {
		was_active = false;
		last_error_count = 0;
		return;
	}
	int count = dbg->get_error_count();
	if (!was_active) {
		was_active = true;
		last_error_count = count;
		return;
	}
	if (count > last_error_count && bool(EditorSettings::get_singleton()->get_setting(SETTING_ERROR_PAUSE)) && !dbg->is_breaked()) {
		dbg->debug_break();
	}
	last_error_count = count;
}

ErrorPausePlugin::ErrorPausePlugin() {
	EDITOR_DEF(SETTING_ERROR_PAUSE, false);
	add_tool_menu_item(TTRC("Console: Toggle Error Pause"), callable_mp(this, &ErrorPausePlugin::_toggle));
	set_process(true);
}

ErrorPausePlugin::~ErrorPausePlugin() {
	remove_tool_menu_item(TTRC("Console: Toggle Error Pause"));
}

#endif // TOOLS_ENABLED
