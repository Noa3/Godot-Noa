/**************************************************************************/
/*  noa_layout_menu.h                                                   */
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

#include "scene/gui/menu_button.h"

class ConfirmationDialog;
class EditorFileDialog;
class EditorNode;

// Unity-style "Layout" dropdown for the top right of the editor (Unity UI mode only). It reuses the editor's own layout
// storage (editor_layouts.cfg, EditorDockManager) and EditorNode's layout code; it only adds the entry point and the
// file and reset commands.
class NoaLayoutMenu : public MenuButton {
	GDCLASS(NoaLayoutMenu, MenuButton);

	enum {
		ID_DEFAULT = 0,
		ID_PRESET_FIRST = 1, // 3 presets.
		ID_SAVE = 10,
		ID_DELETE,
		ID_LOAD_FILE,
		ID_SAVE_FILE,
		ID_RESET,
		ID_USER_FIRST = 100,
	};

	EditorNode *editor = nullptr;
	String layout_name;
	Vector<String> user_layouts;

	EditorFileDialog *file_dialog = nullptr;
	bool file_dialog_saves = false;
	ConfirmationDialog *reset_dialog = nullptr;

	void _rebuild_menu();
	void _id_pressed(int p_id);
	void _file_selected(const String &p_path);
	void _reset_confirmed();

protected:
	void _notification(int p_what);

public:
	// Shows p_name as the current layout (also remembered for the project).
	void set_layout_name(const String &p_name);
	String get_layout_name() const { return layout_name; }

	explicit NoaLayoutMenu(EditorNode *p_editor);
};
