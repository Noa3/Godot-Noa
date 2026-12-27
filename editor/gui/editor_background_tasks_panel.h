/**************************************************************************/
/*  editor_background_tasks_panel.h                                       */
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

#include "editor/gui/editor_background_tasks.h"
#include "scene/gui/button.h"

class Control;
class Label;
class PopupPanel;
class ProgressBar;
class VBoxContainer;

// Button for the title bar plus the list of background tasks that opens below it.
// The button is only visible while something runs in the background.
class EditorBackgroundTasksButton : public Button {
	GDCLASS(EditorBackgroundTasksButton, Button);

	struct Row {
		Ref<EditorBackgroundTask> task;
		Control *entry = nullptr;
		Label *label = nullptr;
		ProgressBar *bar = nullptr;
		Button *cancel = nullptr;
	};

	PopupPanel *popup = nullptr;
	VBoxContainer *rows_box = nullptr;
	Label *empty_label = nullptr;
	LocalVector<Row> rows;
	uint32_t shown_version = UINT32_MAX;

	void _tasks_changed();
	void _rebuild_rows();
	void _update_values();
	void _update_button();
	void _cancel_pressed(const Ref<EditorBackgroundTask> &p_task);
	void _popup_visibility_changed();
	void _on_pressed();

protected:
	void _notification(int p_what);

public:
	// Opens the list. With `p_below_button` it hangs from the title bar button, otherwise it opens centered.
	void show_panel(bool p_below_button = false);

	EditorBackgroundTasksButton();
};
