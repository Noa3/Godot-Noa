/**************************************************************************/
/*  itch_upload_dialog.h                                                  */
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

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"
#include "core/os/os.h"
#include "scene/main/node.h"

class CheckBox;
class ConfirmationDialog;
class Label;
class RichTextLabel;
class Timer;

// A node that owns two dialogs. Asks one clear question before anything goes online (page, channel, version, folder and size of every build),
// then runs butler and shows its output. Only started by pressing "Upload".
class ItchUploadDialog : public Node {
	GDCLASS(ItchUploadDialog, Node);

	struct Job {
		String os;
		String source;
		String channel;
	};

	ConfirmationDialog *confirm = nullptr;
	ConfirmationDialog *progress = nullptr;
	RichTextLabel *log = nullptr;
	Timer *timer = nullptr;
	Label *summary = nullptr;
	CheckBox *dry_run = nullptr;

	String butler;
	String target;
	String version;
	Vector<Job> jobs;
	int current = -1;
	bool running = false;
	bool failed = false;
	ProcessID pid = 0;
	Ref<FileAccess> out_pipe;
	Ref<FileAccess> err_pipe;
	String out_pending;
	String err_pending;

	void _start_job(int p_index);
	void _poll();
	void _drain(Ref<FileAccess> &r_pipe, String &r_pending, bool p_flush);
	void _log_line(const String &p_line);
	void _finish_all();
	void _stop();
	void _show_progress(const String &p_title);

protected:
	static void _bind_methods();

public:
	// Starts what popup_upload asked about (what the Upload button does).
	void start_upload();
	String get_log_text() const;
	void set_dry_run(bool p_dry_run);
	bool is_running() const { return running || (current >= 0 && current < jobs.size()); }
	// p_exports: Array of {os, path, debug} (see ItchExport::get_recorded_exports).
	void popup_upload(const String &p_butler, const String &p_target, const String &p_version, const Array &p_exports);
	// Runs "butler login" and shows what it prints (the browser opens by itself).
	void popup_login(const String &p_butler);
	ItchUploadDialog();
};

#endif // TOOLS_ENABLED
