/**************************************************************************/
/*  itch_upload_dialog.cpp                                                */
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

#include "itch_upload_dialog.h"

#include "itch_export.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_node.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/check_box.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/rich_text_label.h"
#include "scene/main/timer.h"

void ItchUploadDialog::popup_upload(const String &p_butler, const String &p_target, const String &p_version, const Array &p_exports) {
	butler = p_butler;
	target = p_target;
	version = p_version;
	jobs.clear();
	String text;
	text += TTR("Page:") + " " + ItchExport::get_page_url(target) + "\n";
	text += TTR("Version:") + " " + (version.is_empty() ? TTR("counted up by itch.io") : version) + "\n\n";
	for (const Variant &v : p_exports) {
		Dictionary e = v;
		const String os = e.get("os", String());
		Dictionary check = ItchExport::check_export(e.get("path", String()), os, e.get("debug", false));
		if (int(check["error"]) != OK) {
			text += String::utf8("\u2717 ") + os + ": " + String(check["message"]) + "\n";
			continue;
		}
		Job job;
		job.os = os;
		job.source = check["source"];
		job.channel = ItchExport::get_channel(os);
		jobs.push_back(job);
		text += String::utf8("\u2192 ") + os + ", " + TTR("channel") + " \"" + job.channel + "\": " + job.source + " (" + itos(int(check["files"])) + " " + TTR("files") + ", " + String::humanize_size(int64_t(check["bytes"])) + ")\n";
	}
	text += "\n" + TTR("Upload publishes a new build on your itch.io page. Who can see it depends on the visibility of your page. butler uses its own itch.io login; nothing of it is stored or shown by the editor.");
	summary->set_text(text);
	confirm->get_ok_button()->set_disabled(jobs.is_empty());
	dry_run->set_pressed(false);
	confirm->popup_centered(Size2(760, 0) * EDSCALE);
}

void ItchUploadDialog::popup_login(const String &p_butler) {
	butler = p_butler;
	jobs.clear();
	Job job;
	job.os = "login";
	jobs.push_back(job);
	log->clear();
	_show_progress(TTR("Log in to itch.io"));
	_start_job(0);
}

void ItchUploadDialog::_show_progress(const String &p_title) {
	progress->set_title(p_title);
	progress->get_ok_button()->set_text(TTR("Close"));
	progress->get_ok_button()->set_disabled(true);
	progress->get_cancel_button()->set_text(TTR("Stop"));
	progress->get_cancel_button()->set_visible(true);
	progress->popup_centered(Size2(760, 420) * EDSCALE);
}

void ItchUploadDialog::start_upload() {
	confirm->hide();
	log->clear();
	failed = false;
	_show_progress(TTR("Uploading to itch.io"));
	_start_job(0);
}

void ItchUploadDialog::_start_job(int p_index) {
	current = p_index;
	if (current >= jobs.size()) {
		_finish_all();
		return;
	}
	const Job &job = jobs[current];
	List<String> args;
	if (job.os == "login") {
		args.push_back("login");
		_log_line("butler login");
	} else {
		const PackedStringArray push = ItchExport::make_push_args(job.source, target, job.channel, version, dry_run->is_pressed());
		if (push.is_empty()) {
			_log_line(job.os + ": " + TTR("The settings are not valid, nothing was started."));
			failed = true;
			_start_job(current + 1);
			return;
		}
		for (const String &a : push) {
			args.push_back(a);
		}
		_log_line("== " + job.os + " -> " + target + ":" + job.channel + (dry_run->is_pressed() ? " (dry run)" : ""));
	}
	Dictionary proc = OS::get_singleton()->execute_with_pipe(butler, args, false);
	if (proc.is_empty() || !proc.has("pid")) {
		_log_line(TTR("butler could not be started."));
		failed = true;
		_start_job(current + 1);
		return;
	}
	pid = proc["pid"];
	out_pipe = proc.get("stdio", Variant());
	err_pipe = proc.get("stderr", Variant());
	out_pending = String();
	err_pending = String();
	running = true;
	timer->start();
}

void ItchUploadDialog::_drain(Ref<FileAccess> &r_pipe, String &r_pending, bool p_flush) {
	if (r_pipe.is_valid() && r_pipe->is_open()) {
		const uint64_t n = r_pipe->get_length();
		if (n > 0) {
			Vector<uint8_t> buf;
			buf.resize(n);
			r_pipe->get_buffer(buf.ptrw(), n);
			r_pending += String::utf8((const char *)buf.ptr(), buf.size());
		}
	}
	// Progress output rewrites its line with a carriage return: show every piece as a line of its own.
	r_pending = r_pending.replace("\r\n", "\n").replace("\r", "\n");
	int nl = r_pending.find("\n");
	while (nl >= 0) {
		const String line = r_pending.substr(0, nl).strip_edges();
		if (!line.is_empty()) {
			_log_line(line);
		}
		r_pending = r_pending.substr(nl + 1);
		nl = r_pending.find("\n");
	}
	if (p_flush && !r_pending.strip_edges().is_empty()) {
		_log_line(r_pending.strip_edges());
		r_pending = String();
	}
}

void ItchUploadDialog::_log_line(const String &p_line) {
	log->add_text(ItchExport::redact(p_line) + "\n");
}

void ItchUploadDialog::_poll() {
	if (!running) {
		timer->stop();
		return;
	}
	_drain(out_pipe, out_pending, false);
	_drain(err_pipe, err_pending, false);
	if (OS::get_singleton()->is_process_running(pid)) {
		return;
	}
	_drain(out_pipe, out_pending, true);
	_drain(err_pipe, err_pending, true);
	const int code = OS::get_singleton()->get_process_exit_code(pid);
	running = false;
	timer->stop();
	out_pipe.unref();
	err_pipe.unref();
	if (code != 0) {
		failed = true;
		_log_line(TTR("butler stopped with an error (exit code") + " " + itos(code) + ").");
	}
	_start_job(current + 1);
}

void ItchUploadDialog::_finish_all() {
	progress->get_ok_button()->set_disabled(false);
	progress->get_cancel_button()->set_visible(false);
	_log_line(failed ? TTR("Finished with errors. Check the lines above.") : TTR("Finished."));
	current = -1;
	emit_signal("finished", failed);
}

void ItchUploadDialog::_bind_methods() {
	ClassDB::bind_method(D_METHOD("popup_upload", "butler", "target", "version", "exports"), &ItchUploadDialog::popup_upload);
	ClassDB::bind_method(D_METHOD("popup_login", "butler"), &ItchUploadDialog::popup_login);
	ClassDB::bind_method(D_METHOD("start_upload"), &ItchUploadDialog::start_upload);
	ClassDB::bind_method(D_METHOD("get_log_text"), &ItchUploadDialog::get_log_text);
	ClassDB::bind_method(D_METHOD("set_dry_run", "dry_run"), &ItchUploadDialog::set_dry_run);
	ClassDB::bind_method(D_METHOD("is_running"), &ItchUploadDialog::is_running);
	ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::BOOL, "failed")));
}

String ItchUploadDialog::get_log_text() const {
	return log->get_parsed_text();
}

void ItchUploadDialog::set_dry_run(bool p_dry_run) {
	dry_run->set_pressed(p_dry_run);
}

void ItchUploadDialog::_stop() {
	if (running) {
		OS::get_singleton()->kill(pid);
		running = false;
		timer->stop();
		out_pipe.unref();
		err_pipe.unref();
		_log_line(TTR("Stopped."));
	}
	current = -1;
	failed = true;
	progress->get_ok_button()->set_disabled(false);
	progress->get_cancel_button()->set_visible(false);
	emit_signal("finished", true);
}

ItchUploadDialog::ItchUploadDialog() {
	confirm = memnew(ConfirmationDialog);
	confirm->set_title(TTR("Upload to itch.io"));
	confirm->set_ok_button_text(TTR("Upload"));
	confirm->set_hide_on_ok(false);
	confirm->connect(SceneStringName(confirmed), callable_mp(this, &ItchUploadDialog::start_upload));
	add_child(confirm);

	VBoxContainer *box = memnew(VBoxContainer);
	confirm->add_child(box);
	summary = memnew(Label);
	summary->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	summary->set_custom_minimum_size(Size2(700, 0) * EDSCALE);
	box->add_child(summary);
	dry_run = memnew(CheckBox);
	dry_run->set_text(TTR("Dry run (butler checks the upload but sends nothing)"));
	box->add_child(dry_run);

	progress = memnew(ConfirmationDialog);
	progress->set_hide_on_ok(true);
	progress->get_cancel_button()->connect(SceneStringName(pressed), callable_mp(this, &ItchUploadDialog::_stop));
	progress->set_exclusive(false);
	log = memnew(RichTextLabel);
	log->set_scroll_follow(true);
	log->set_selection_enabled(true);
	log->set_custom_minimum_size(Size2(700, 320) * EDSCALE);
	progress->add_child(log);
	add_child(progress);

	timer = memnew(Timer);
	timer->set_wait_time(0.2);
	timer->set_one_shot(false);
	timer->connect("timeout", callable_mp(this, &ItchUploadDialog::_poll));
	add_child(timer);
}

#endif // TOOLS_ENABLED
