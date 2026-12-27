/**************************************************************************/
/*  godot_noa_streaming_convert_dialog.h                                  */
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

#include "core/templates/vector.h"
#include "editor/gui/editor_background_tasks.h"
#include "editor/import/godot_noa_streaming_convert.h"
#include "scene/gui/dialogs.h"

class CheckBox;
class Label;
class Tree;

// Project > Tools > Convert 3D Textures to Streamed...: lists the textures of the project, says which can use
// texture streaming and why the others are kept, and converts or reverts them. The work runs as background tasks.
class GodotNoaStreamingConvertDialog : public ConfirmationDialog {
	GDCLASS(GodotNoaStreamingConvertDialog, ConfirmationDialog);

	Label *summary = nullptr;
	Label *status = nullptr;
	Tree *tree = nullptr;
	CheckBox *show_kept = nullptr;
	Button *revert_button = nullptr;
	ConfirmationDialog *revert_confirm = nullptr;

	Vector<GodotNoaStreamingConvert::Entry> entries;
	Ref<EditorBackgroundTask> task;
	// Written by the worker, read by the done callback; the task state orders the two.
	Vector<GodotNoaStreamingConvert::Entry> scan_result;
	Vector<String> backed_up;
	bool busy = false;
	bool auto_pass_done = false;
	GodotNoaStreamingConvert::AutoMode auto_mode = GodotNoaStreamingConvert::AUTO_OFF;

	void _start_scan();
	void _scan_work(Ref<EditorBackgroundTask> p_task);
	void _scan_done(Ref<EditorBackgroundTask> p_task);
	void _convert_work(Ref<EditorBackgroundTask> p_task, Vector<String> p_sources);
	void _convert_done(Ref<EditorBackgroundTask> p_task);
	void _revert_work(Ref<EditorBackgroundTask> p_task);
	void _revert_done(Ref<EditorBackgroundTask> p_task);
	void _auto_scan_done(Ref<EditorBackgroundTask> p_task);
	void _auto_convert_done(Ref<EditorBackgroundTask> p_task);
	void _progress(int p_step, int p_steps, const String &p_text, Ref<EditorBackgroundTask> p_task);

	void _fill_tree();
	void _update_buttons();
	void _confirmed();
	void _revert_pressed();
	void _revert_confirmed();
	void _set_busy(bool p_busy, const String &p_status = String());

	String task_message;
	Error task_error = OK;
	int task_count = 0;
	int task_edited = 0;

protected:
	void _notification(int p_what);

public:
	void popup_dialog();
	// The mode in the project settings (Off, Suggest, Convert): called once the project has been imported. Does nothing
	// while the mode is Off, so projects that never turned it on are not scanned.
	void run_auto_pass();

	GodotNoaStreamingConvertDialog();
};
