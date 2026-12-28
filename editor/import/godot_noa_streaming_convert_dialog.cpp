/**************************************************************************/
/*  godot_noa_streaming_convert_dialog.cpp                                */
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

#include "godot_noa_streaming_convert_dialog.h"

#include "core/config/project_settings.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_toaster.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/tree.h"

enum Column {
	COLUMN_PATH,
	COLUMN_SIZE,
	COLUMN_RESULT,
	COLUMN_MAX,
};

void GodotNoaStreamingConvertDialog::_set_busy(bool p_busy, const String &p_status) {
	busy = p_busy;
	status->set_text(p_status);
	_update_buttons();
}

void GodotNoaStreamingConvertDialog::_update_buttons() {
	bool any_checked = false;
	for (TreeItem *item = tree->get_root() ? tree->get_root()->get_first_child() : nullptr; item; item = item->get_next()) {
		if (item->is_checked(COLUMN_PATH)) {
			any_checked = true;
			break;
		}
	}
	get_ok_button()->set_disabled(busy || !any_checked);
	revert_button->set_disabled(busy || backed_up.is_empty());
}

void GodotNoaStreamingConvertDialog::popup_dialog() {
	popup_centered_clamped(Size2(900, 600) * EDSCALE, 0.8);
	_start_scan();
}

void GodotNoaStreamingConvertDialog::_start_scan() {
	if (busy) {
		return;
	}
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	ERR_FAIL_NULL(tasks);
	tree->clear();
	entries.clear();
	_set_busy(true, TTR("Scanning textures and scenes..."));
	task = tasks->add_task(TTR("Scanning textures for streaming"), callable_mp(this, &GodotNoaStreamingConvertDialog::_scan_work), callable_mp(this, &GodotNoaStreamingConvertDialog::_scan_done), "texture_streaming_convert");
}

void GodotNoaStreamingConvertDialog::run_auto_pass() {
	if (auto_pass_done || busy) {
		return;
	}
	auto_mode = GodotNoaStreamingConvert::get_auto_mode();
	if (auto_mode == GodotNoaStreamingConvert::AUTO_OFF) {
		return;
	}
	auto_pass_done = true; // Once per editor session.
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	ERR_FAIL_NULL(tasks);
	busy = true;
	task = tasks->add_task(TTR("Looking for textures that can stream"), callable_mp(this, &GodotNoaStreamingConvertDialog::_scan_work), callable_mp(this, &GodotNoaStreamingConvertDialog::_auto_scan_done), "texture_streaming_convert");
}

void GodotNoaStreamingConvertDialog::_auto_scan_done(Ref<EditorBackgroundTask> p_task) {
	entries = scan_result;
	scan_result.clear();
	busy = false;
	if (p_task->is_cancel_requested()) {
		return;
	}

	// What the person reverted before is left alone.
	const HashSet<String> skip = GodotNoaStreamingConvert::load_skip_list(GodotNoaStreamingConvert::SKIP_PATH);
	Vector<String> sources;
	int64_t bytes = 0;
	for (const GodotNoaStreamingConvert::Entry &e : entries) {
		if (e.decision.is_ok() && !skip.has(e.source_path)) {
			sources.push_back(e.source_path);
			bytes += e.imported_bytes;
		}
	}
	if (sources.is_empty()) {
		return;
	}

	if (auto_mode == GodotNoaStreamingConvert::AUTO_SUGGEST) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("%d textures of this project can use texture streaming. Open Project > Tools > Convert 3D Textures to Streamed... to see them and convert them (it can be undone)."), sources.size()));
		return;
	}

	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	ERR_FAIL_NULL(tasks);
	busy = true;
	task = tasks->add_task(TTR("Converting textures to streamed"), callable_mp(this, &GodotNoaStreamingConvertDialog::_convert_work).bind(sources), callable_mp(this, &GodotNoaStreamingConvertDialog::_auto_convert_done), "texture_streaming_convert", 0, false);
}

void GodotNoaStreamingConvertDialog::_auto_convert_done(Ref<EditorBackgroundTask> p_task) {
	busy = false;
	if (task_error != OK) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Converting textures to streamed failed (%s). Nothing was left half-converted; Project > Tools > Convert 3D Textures to Streamed... can revert."), error_names[task_error]), EditorToaster::SEVERITY_ERROR);
	} else if (task_count > 0) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Converted %d textures to streamed (rendering/textures/streaming/auto_import/mode). Project > Tools > Convert 3D Textures to Streamed... can revert them."), task_count));
	}
	EditorFileSystem::get_singleton()->scan_changes();
}

void GodotNoaStreamingConvertDialog::_progress(int p_step, int p_steps, const String &p_text, Ref<EditorBackgroundTask> p_task) {
	p_task->set_steps(p_steps);
	p_task->set_progress(p_step, p_text);
}

void GodotNoaStreamingConvertDialog::_scan_work(Ref<EditorBackgroundTask> p_task) {
	// Project settings are read here, before the loops: they do not change while this runs.
	const GodotNoaStreamingConvert::Settings settings = GodotNoaStreamingConvert::Settings::from_project_settings();
	scan_result = GodotNoaStreamingConvert::scan_project("res://", settings, callable_mp(this, &GodotNoaStreamingConvertDialog::_progress).bind(p_task), callable_mp(p_task.ptr(), &EditorBackgroundTask::is_cancel_requested));
	backed_up = GodotNoaStreamingConvert::get_backed_up_sources(GodotNoaStreamingConvert::BACKUP_PATH);
}

void GodotNoaStreamingConvertDialog::_scan_done(Ref<EditorBackgroundTask> p_task) {
	entries = scan_result;
	scan_result.clear();
	_fill_tree();
	_set_busy(false, p_task->is_cancel_requested() ? TTR("Scan canceled.") : String());
}

void GodotNoaStreamingConvertDialog::_fill_tree() {
	tree->clear();
	TreeItem *root = tree->create_item();

	int convertible = 0;
	int kept = 0;
	int streamed = 0;

	// Convertible first, then the ones that only lack evidence, then the rest. Within a group, biggest first.
	Vector<int> order;
	for (int i = 0; i < entries.size(); i++) {
		const GodotNoaStreamingConvert::Reason r = entries[i].decision.reason;
		if (r == GodotNoaStreamingConvert::REASON_ALREADY_STREAMED) {
			streamed++;
			continue;
		}
		if (r == GodotNoaStreamingConvert::REASON_NOT_TEXTURE) {
			continue;
		}
		order.push_back(i);
	}
	struct Rank {
		const Vector<GodotNoaStreamingConvert::Entry> *entries;
		static int group(const GodotNoaStreamingConvert::Entry &e) {
			return e.decision.is_ok() ? 0 : (e.decision.is_overridable() ? 1 : 2);
		}
		bool operator()(int a, int b) const {
			const GodotNoaStreamingConvert::Entry &ea = (*entries)[a];
			const GodotNoaStreamingConvert::Entry &eb = (*entries)[b];
			if (group(ea) != group(eb)) {
				return group(ea) < group(eb);
			}
			const int64_t sa = int64_t(MAX(ea.width, ea.height));
			const int64_t sb = int64_t(MAX(eb.width, eb.height));
			if (sa != sb) {
				return sa > sb;
			}
			return ea.source_path < eb.source_path;
		}
	};
	order.sort_custom<Rank>(Rank{ &entries });

	for (int idx : order) {
		const GodotNoaStreamingConvert::Entry &e = entries[idx];
		const bool ok = e.decision.is_ok();
		if (ok) {
			convertible++;
		} else {
			kept++;
			if (!show_kept->is_pressed()) {
				continue;
			}
		}
		TreeItem *item = tree->create_item(root);
		item->set_metadata(COLUMN_PATH, e.source_path);
		if (ok || e.decision.is_overridable()) {
			item->set_cell_mode(COLUMN_PATH, TreeItem::CELL_MODE_CHECK); // Before the text: a mode change clears it.
		}
		item->set_text(COLUMN_PATH, e.source_path.trim_prefix("res://"));
		item->set_tooltip_text(COLUMN_PATH, e.source_path);
		item->set_text(COLUMN_SIZE, e.width > 0 ? vformat("%d x %d", e.width, e.height) : String("-"));
		item->set_text(COLUMN_RESULT, GodotNoaStreamingConvert::get_reason_text(e.decision));
		item->set_tooltip_text(COLUMN_RESULT, GodotNoaStreamingConvert::get_reason_text(e.decision));
		if (ok || e.decision.is_overridable()) {
			item->set_editable(COLUMN_PATH, true);
			item->set_checked(COLUMN_PATH, ok);
		}
		if (!ok) {
			item->set_custom_color(COLUMN_RESULT, get_theme_color(SNAME("font_disabled_color"), SNAME("Editor")));
		}
	}

	summary->set_text(vformat(TTR("Can be converted: %d. Kept as they are, with the reason: %d. Already streamed: %d. Converted by this tool, can be reverted: %d."), convertible, kept, streamed, backed_up.size()));
	_update_buttons();
}

void GodotNoaStreamingConvertDialog::_confirmed() {
	Vector<String> sources;
	for (TreeItem *item = tree->get_root() ? tree->get_root()->get_first_child() : nullptr; item; item = item->get_next()) {
		if (item->is_checked(COLUMN_PATH)) {
			sources.push_back(item->get_metadata(COLUMN_PATH));
		}
	}
	if (sources.is_empty() || busy) {
		return;
	}
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	ERR_FAIL_NULL(tasks);
	_set_busy(true, TTR("Converting..."));
	task = tasks->add_task(TTR("Converting textures to streamed"), callable_mp(this, &GodotNoaStreamingConvertDialog::_convert_work).bind(sources), callable_mp(this, &GodotNoaStreamingConvertDialog::_convert_done), "texture_streaming_convert", 0, false);
}

void GodotNoaStreamingConvertDialog::_convert_work(Ref<EditorBackgroundTask> p_task, Vector<String> p_sources) {
	Vector<String> converted;
	task_error = GodotNoaStreamingConvert::convert(p_sources, GodotNoaStreamingConvert::BACKUP_PATH, &converted, callable_mp(this, &GodotNoaStreamingConvertDialog::_progress).bind(p_task), GodotNoaStreamingConvert::SKIP_PATH);
	task_count = converted.size();
}

void GodotNoaStreamingConvertDialog::_convert_done(Ref<EditorBackgroundTask> p_task) {
	if (task_error != OK) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Converting textures failed (%s). Nothing was left half-converted; use \"Revert All Converted\" to restore the original settings."), error_names[task_error]), EditorToaster::SEVERITY_ERROR);
	} else {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Converted %d textures. The editor imports them in the background."), task_count));
	}
	// The editor notices the changed `.import` files and reimports them with its own background import.
	EditorFileSystem::get_singleton()->scan_changes();
	_set_busy(false);
	_start_scan();
}

void GodotNoaStreamingConvertDialog::_revert_pressed() {
	if (busy) {
		return;
	}
	revert_confirm->set_text(vformat(TTR("Restore the original import settings of %d textures? Changes made to their import settings after the conversion are lost."), backed_up.size()));
	revert_confirm->popup_centered();
}

void GodotNoaStreamingConvertDialog::_revert_confirmed() {
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	ERR_FAIL_NULL(tasks);
	_set_busy(true, TTR("Reverting..."));
	task = tasks->add_task(TTR("Reverting textures to the original import"), callable_mp(this, &GodotNoaStreamingConvertDialog::_revert_work), callable_mp(this, &GodotNoaStreamingConvertDialog::_revert_done), "texture_streaming_convert", 0, false);
}

void GodotNoaStreamingConvertDialog::_revert_work(Ref<EditorBackgroundTask> p_task) {
	Vector<String> restored;
	task_edited = 0;
	task_error = GodotNoaStreamingConvert::revert(GodotNoaStreamingConvert::BACKUP_PATH, &restored, &task_edited, callable_mp(this, &GodotNoaStreamingConvertDialog::_progress).bind(p_task), GodotNoaStreamingConvert::SKIP_PATH);
	task_count = restored.size();
}

void GodotNoaStreamingConvertDialog::_revert_done(Ref<EditorBackgroundTask> p_task) {
	if (task_error != OK) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Reverting failed (%s). The backup is kept; you can try again."), error_names[task_error]), EditorToaster::SEVERITY_ERROR);
	} else {
		String msg = vformat(TTR("Restored the original import settings of %d textures. The editor imports them again in the background."), task_count);
		if (task_edited > 0) {
			msg += " " + vformat(TTR("%d of them had been changed after the conversion."), task_edited);
		}
		EditorToaster::get_singleton()->popup_str(msg);
	}
	EditorFileSystem::get_singleton()->scan_changes();
	_set_busy(false);
	_start_scan();
}

void GodotNoaStreamingConvertDialog::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible() && task.is_valid() && EditorBackgroundTasks::get_singleton() && !busy) {
				task.unref();
			}
		} break;
	}
}

GodotNoaStreamingConvertDialog::GodotNoaStreamingConvertDialog() {
	set_title(TTR("Convert 3D Textures to Streamed"));
	set_ok_button_text(TTR("Convert Selected"));
	set_cancel_button_text(TTR("Close"));
	set_hide_on_ok(false);
	connect(SceneStringName(confirmed), callable_mp(this, &GodotNoaStreamingConvertDialog::_confirmed));

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	Label *intro = memnew(Label);
	intro->set_text(TTR("Texture streaming loads the small mipmaps of a texture first and the sharp ones when they are needed. It only works on textures imported as \"Texture2D Streamed\". Only the .import files are changed; the original import settings are kept in .noa/ and can be restored."));
	intro->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	intro->set_custom_minimum_size(Size2(600 * EDSCALE, 0));
	vb->add_child(intro);

	summary = memnew(Label);
	summary->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	vb->add_child(summary);

	show_kept = memnew(CheckBox);
	show_kept->set_text(TTR("Show textures that are kept"));
	show_kept->set_pressed(true);
	show_kept->connect(SceneStringName(toggled), callable_mp(this, &GodotNoaStreamingConvertDialog::_fill_tree).unbind(1));
	vb->add_child(show_kept);

	tree = memnew(Tree);
	tree->set_columns(COLUMN_MAX);
	tree->set_column_titles_visible(true);
	tree->set_column_title(COLUMN_PATH, TTR("Texture"));
	tree->set_column_title(COLUMN_SIZE, TTR("Size"));
	tree->set_column_title(COLUMN_RESULT, TTR("Result"));
	tree->set_column_expand(COLUMN_PATH, true);
	tree->set_column_expand_ratio(COLUMN_PATH, 3);
	tree->set_column_expand(COLUMN_SIZE, false);
	tree->set_column_custom_minimum_width(COLUMN_SIZE, 110 * EDSCALE);
	tree->set_column_expand(COLUMN_RESULT, true);
	tree->set_column_expand_ratio(COLUMN_RESULT, 4);
	tree->set_hide_root(true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_custom_minimum_size(Size2(0, 300 * EDSCALE));
	tree->connect("item_edited", callable_mp(this, &GodotNoaStreamingConvertDialog::_update_buttons));
	vb->add_child(tree);

	status = memnew(Label);
	vb->add_child(status);

	revert_button = add_button(TTR("Revert All Converted..."));
	revert_button->connect(SceneStringName(pressed), callable_mp(this, &GodotNoaStreamingConvertDialog::_revert_pressed));

	revert_confirm = memnew(ConfirmationDialog);
	revert_confirm->set_ok_button_text(TTR("Revert"));
	revert_confirm->connect(SceneStringName(confirmed), callable_mp(this, &GodotNoaStreamingConvertDialog::_revert_confirmed));
	add_child(revert_confirm);
}
