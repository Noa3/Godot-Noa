/**************************************************************************/
/*  editor_background_tasks_panel.cpp                                     */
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

#include "editor_background_tasks_panel.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/label.h"
#include "scene/gui/popup.h"
#include "scene/gui/progress_bar.h"

void EditorBackgroundTasksButton::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
			if (tasks) {
				tasks->connect(SNAME("tasks_changed"), callable_mp(this, &EditorBackgroundTasksButton::_tasks_changed));
			}
			_tasks_changed();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
			if (tasks && tasks->is_connected(SNAME("tasks_changed"), callable_mp(this, &EditorBackgroundTasksButton::_tasks_changed))) {
				tasks->disconnect(SNAME("tasks_changed"), callable_mp(this, &EditorBackgroundTasksButton::_tasks_changed));
			}
		} break;

		case NOTIFICATION_PROCESS: {
			_update_values();
		} break;
	}
}

void EditorBackgroundTasksButton::_tasks_changed() {
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	const int count = tasks ? tasks->get_task_count() : 0;
	set_visible(count > 0);
	set_process(count > 0 || popup->is_visible());
	if (popup->is_visible()) {
		_rebuild_rows();
	}
	_update_button();
}

void EditorBackgroundTasksButton::_update_button() {
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	if (!tasks) {
		return;
	}
	Vector<Ref<EditorBackgroundTask>> list = tasks->get_tasks();
	if (list.is_empty()) {
		return;
	}
	String text;
	if (list.size() == 1) {
		text = list[0]->get_label();
		const float progress = list[0]->get_progress();
		if (progress >= 0.0f) {
			text += vformat(" %d%%", int(progress * 100.0f));
		}
	} else {
		text = vformat(TTR("%d background tasks"), list.size());
	}
	set_text(text);
}

void EditorBackgroundTasksButton::_rebuild_rows() {
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	shown_version = tasks ? tasks->get_version() : 0;

	for (Row &row : rows) {
		rows_box->remove_child(row.entry);
		memdelete(row.entry);
	}
	rows.clear();

	Vector<Ref<EditorBackgroundTask>> list;
	if (tasks) {
		list = tasks->get_tasks();
	}
	empty_label->set_visible(list.is_empty());

	for (const Ref<EditorBackgroundTask> &task : list) {
		VBoxContainer *entry = memnew(VBoxContainer);
		rows_box->add_child(entry);

		HBoxContainer *top = memnew(HBoxContainer);
		entry->add_child(top);

		Row row;
		row.task = task;
		row.entry = entry;
		row.label = memnew(Label);
		row.label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		row.label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
		top->add_child(row.label);

		if (task->is_cancelable()) {
			row.cancel = memnew(Button);
			row.cancel->set_text(TTR("Cancel"));
			row.cancel->connect(SceneStringName(pressed), callable_mp(this, &EditorBackgroundTasksButton::_cancel_pressed).bind(task));
			top->add_child(row.cancel);
		}

		row.bar = memnew(ProgressBar);
		row.bar->set_theme_type_variation("PopupProgressBar");
		row.bar->set_custom_minimum_size(Size2(0, 6) * EDSCALE);
		row.bar->set_show_percentage(false);
		entry->add_child(row.bar);

		rows.push_back(row);
	}
	_update_values();
}

void EditorBackgroundTasksButton::_update_values() {
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	if (tasks && popup->is_visible() && tasks->get_version() != shown_version) {
		_rebuild_rows();
		return;
	}

	for (const Row &row : rows) {
		String text = row.task->get_label();
		const String status = row.task->get_status();
		if (!status.is_empty()) {
			text += " - " + status;
		}
		if (row.task->get_state() == EditorBackgroundTask::STATE_QUEUED) {
			text += " (" + TTR("waiting") + ")";
		}
		row.label->set_text(text);

		const float progress = row.task->get_progress();
		row.bar->set_indeterminate(progress < 0.0f);
		if (progress >= 0.0f) {
			row.bar->set_max(1.0);
			row.bar->set_value(progress);
		}
		if (row.cancel) {
			row.cancel->set_disabled(row.task->is_cancel_requested());
		}
	}
	_update_button();
}

void EditorBackgroundTasksButton::_cancel_pressed(const Ref<EditorBackgroundTask> &p_task) {
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	if (tasks) {
		tasks->cancel_task(p_task);
	}
}

void EditorBackgroundTasksButton::_popup_visibility_changed() {
	_tasks_changed();
}

void EditorBackgroundTasksButton::_on_pressed() {
	show_panel(true);
}

void EditorBackgroundTasksButton::show_panel(bool p_below_button) {
	_rebuild_rows();
	set_process(true);
	popup->reset_size();
	if (p_below_button && is_visible_in_tree()) {
		popup->set_position(Point2i(get_screen_position()) + Point2i(0, int(get_size().y)));
		popup->popup();
	} else {
		popup->popup_centered(Size2(420, 0) * EDSCALE);
	}
}

EditorBackgroundTasksButton::EditorBackgroundTasksButton() {
	set_flat(true);
	set_clip_text(true);
	set_custom_minimum_size(Size2(150, 0) * EDSCALE);
	set_tooltip_text(TTRC("Shows the work the editor does in the background."));
	set_visible(false);
	connect(SceneStringName(pressed), callable_mp(this, &EditorBackgroundTasksButton::_on_pressed));

	popup = memnew(PopupPanel);
	add_child(popup);
	popup->connect(SceneStringName(visibility_changed), callable_mp(this, &EditorBackgroundTasksButton::_popup_visibility_changed));

	VBoxContainer *content = memnew(VBoxContainer);
	content->set_custom_minimum_size(Size2(400, 0) * EDSCALE);
	popup->add_child(content);

	Label *title = memnew(Label);
	title->set_text(TTR("Background Tasks"));
	title->set_theme_type_variation("HeaderSmall");
	content->add_child(title);

	empty_label = memnew(Label);
	empty_label->set_text(TTR("Nothing is running in the background."));
	content->add_child(empty_label);

	rows_box = memnew(VBoxContainer);
	content->add_child(rows_box);
}
