/**************************************************************************/
/*  editor_scene_recovery.cpp                                             */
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

#include "editor_scene_recovery.h"

#include "core/config/engine.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/os/time.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/dialogs.h"
#include "scene/main/timer.h"
#include "scene/resources/packed_scene.h"
#include "scene/scene_string_names.h"

String EditorSceneRecovery::_get_dir() {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join("scene_recovery");
}

String EditorSceneRecovery::_get_scene_file(const String &p_key) {
	return _get_dir().path_join(p_key + ".scn");
}

String EditorSceneRecovery::_get_info_file(const String &p_key) {
	return _get_dir().path_join(p_key + ".cfg");
}

void EditorSceneRecovery::_remove_file(const String &p_path) {
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (da->file_exists(p_path)) {
		da->remove(p_path);
	}
}

void EditorSceneRecovery::_remove_files(const String &p_key) {
	_remove_file(_get_scene_file(p_key));
	_remove_file(_get_info_file(p_key));
}

void EditorSceneRecovery::_update_timer() {
	const int interval = EDITOR_GET("filesystem/on_save/scene_recovery_interval_secs");
	if (interval > 0) {
		timer->set_wait_time(interval);
		if (timer->is_inside_tree() && timer->is_stopped()) {
			timer->start();
		}
	} else {
		timer->stop();
	}
}

void EditorSceneRecovery::_backup_now() {
	EditorNode *editor_node = EditorNode::get_singleton();
	// Wait until the previous session's backups were offered, they must not be cleaned up before that.
	if (!editor_node || editor_node->exiting || !offered) {
		return;
	}

	EditorData &editor_data = EditorNode::get_editor_data();
	const String dir = _get_dir();

	HashSet<String> keep;
	for (const String &key : protected_keys) {
		keep.insert(key);
	}
	bool dir_ready = false;

	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		Node *root = editor_data.get_edited_scene_root(i);
		if (!root || !editor_node->is_scene_unsaved(i)) {
			continue;
		}

		const String scene_path = editor_data.get_scene_path(i);
		const int history_id = editor_data.get_scene_history_id(i);
		const String key = scene_path.is_empty() ? vformat("new_%d", history_id) : scene_path.md5_text();
		if (protected_keys.has(key)) {
			continue;
		}
		keep.insert(key);

		UndoRedo *undo_redo = EditorUndoRedoManager::get_singleton()->get_history_undo_redo(history_id);
		const uint64_t version = undo_redo ? undo_redo->get_version() : 0;
		const uint64_t *last_version = saved_versions.getptr(key);
		if (last_version && *last_version == version && FileAccess::exists(_get_scene_file(key))) {
			continue;
		}

		if (!dir_ready) {
			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
			if (da->make_dir_recursive(dir) != OK) {
				return;
			}
			dir_ready = true;
		}

		Ref<PackedScene> packed;
		packed.instantiate();
		if (packed->pack(root) != OK) {
			continue;
		}
		// Don't replace the subresource paths: the open scene must keep using its own resources.
		if (ResourceSaver::save(packed, _get_scene_file(key)) != OK) {
			continue;
		}

		Ref<ConfigFile> info;
		info.instantiate();
		info->set_value("scene", "path", scene_path);
		info->set_value("scene", "time", (int64_t)Time::get_singleton()->get_unix_time_from_system());
		if (info->save(_get_info_file(key)) != OK) {
			_remove_files(key);
			continue;
		}
		saved_versions[key] = version;
	}

	// Remove backups of scenes that were saved or closed in the meantime.
	Ref<DirAccess> da = DirAccess::open(dir);
	if (da.is_valid()) {
		Vector<String> to_remove;
		da->list_dir_begin();
		String file = da->get_next();
		while (!file.is_empty()) {
			if (!da->current_is_dir() && !keep.has(file.get_basename())) {
				to_remove.push_back(dir.path_join(file));
			}
			file = da->get_next();
		}
		da->list_dir_end();
		for (const String &path : to_remove) {
			_remove_file(path);
		}
	}

	Vector<String> stale_keys;
	for (const KeyValue<String, uint64_t> &E : saved_versions) {
		if (!keep.has(E.key)) {
			stale_keys.push_back(E.key);
		}
	}
	for (const String &key : stale_keys) {
		saved_versions.erase(key);
	}
}

Vector<EditorSceneRecovery::Entry> EditorSceneRecovery::_read_entries() const {
	Vector<Entry> entries;
	Ref<DirAccess> da = DirAccess::open(_get_dir());
	if (da.is_null()) {
		return entries;
	}

	Vector<String> keys;
	da->list_dir_begin();
	String file = da->get_next();
	while (!file.is_empty()) {
		if (!da->current_is_dir() && file.get_extension() == "cfg") {
			keys.push_back(file.get_basename());
		}
		file = da->get_next();
	}
	da->list_dir_end();
	keys.sort();

	for (const String &key : keys) {
		Ref<ConfigFile> info;
		info.instantiate();
		if (info->load(_get_info_file(key)) != OK || !FileAccess::exists(_get_scene_file(key))) {
			_remove_files(key);
			continue;
		}

		Entry entry;
		entry.key = key;
		entry.scene_path = info->get_value("scene", "path", String());
		entry.time = (int64_t)info->get_value("scene", "time", 0);

		// The scene was saved after the backup was made (the backup was just not cleaned up yet).
		if (!entry.scene_path.is_empty() && FileAccess::exists(entry.scene_path) && FileAccess::get_modified_time(entry.scene_path) >= entry.time) {
			_remove_files(key);
			continue;
		}
		entries.push_back(entry);
	}
	return entries;
}

void EditorSceneRecovery::offer_recovery() {
	if (offered || Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}
	offered = true;

	pending = _read_entries();
	if (pending.is_empty()) {
		return;
	}
	for (const Entry &entry : pending) {
		protected_keys.insert(entry.key);
	}

	const int64_t time_bias = (int64_t)Time::get_singleton()->get_time_zone_from_system()["bias"] * 60;

	String list;
	for (const Entry &entry : pending) {
		const String name = entry.scene_path.is_empty() ? TTR("(new scene, not saved yet)") : entry.scene_path;
		list += vformat("\n- %s (%s)", name, Time::get_singleton()->get_datetime_string_from_unix_time((int64_t)entry.time + time_bias, true));
	}

	dialog = memnew(ConfirmationDialog);
	dialog->set_title(TTR("Recover Unsaved Scenes"));
	dialog->set_text(TTR("The editor was not closed properly last time. These scenes had changes that were not saved. The editor kept a copy of them:") + "\n" + list + "\n\n" + TTR("Recovered scenes open as unsaved tabs. Nothing is overwritten until you save them."));
	dialog->set_ok_button_text(TTR("Recover"));
	dialog->set_cancel_button_text(TTR("Not Now"));
	dialog->add_button(TTR("Discard"), true, "discard");
	dialog->connect(SceneStringName(confirmed), callable_mp(this, &EditorSceneRecovery::_recover));
	dialog->connect("custom_action", callable_mp(this, &EditorSceneRecovery::_dialog_custom_action));
	add_child(dialog);
	dialog->popup_centered(Size2(560, 0) * EDSCALE);
}

void EditorSceneRecovery::_dialog_custom_action(const String &p_action) {
	if (p_action == "discard") {
		dialog->hide();
		_discard();
	}
}

void EditorSceneRecovery::_discard() {
	for (const Entry &entry : pending) {
		_remove_files(entry.key);
		protected_keys.erase(entry.key);
	}
	pending.clear();
}

void EditorSceneRecovery::_recover() {
	EditorNode *editor_node = EditorNode::get_singleton();
	EditorData &editor_data = EditorNode::get_editor_data();
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);

	for (const Entry &entry : pending) {
		// Open a copy, so the backup file itself is not kept in use.
		const String opened_path = _get_dir().path_join(entry.key + ".opened.scn");
		if (da->copy(_get_scene_file(entry.key), opened_path) != OK) {
			continue;
		}

		// Replace the (older) version of the scene that the editor restored from disk.
		if (!entry.scene_path.is_empty()) {
			const int open_idx = editor_data.get_edited_scene_from_path(entry.scene_path);
			if (open_idx >= 0) {
				editor_node->_remove_scene(open_idx);
			}
		}

		const Error err = editor_node->open_scene(opened_path, true);
		_remove_file(opened_path);
		if (err != OK) {
			ERR_PRINT(vformat("Couldn't recover the scene '%s' from its backup.", entry.scene_path));
			continue;
		}

		// The backup was opened under its backup file name: give it its real name back and mark it as unsaved.
		editor_data.set_scene_path(editor_data.get_edited_scene(), entry.scene_path);
		EditorUndoRedoManager::get_singleton()->set_history_as_unsaved(editor_data.get_current_edited_scene_history_id());

		_remove_files(entry.key);
		protected_keys.erase(entry.key);
	}

	pending.clear();
	// The recovered scenes are unsaved again, so make a fresh backup right away.
	callable_mp(this, &EditorSceneRecovery::_backup_now).call_deferred();
	editor_node->_update_title();
	editor_node->scene_tabs->update_scene_tabs();
}

void EditorSceneRecovery::clear_all() {
	timer->stop();
	Ref<DirAccess> da = DirAccess::open(_get_dir());
	if (da.is_null()) {
		return;
	}

	Vector<String> files;
	da->list_dir_begin();
	String file = da->get_next();
	while (!file.is_empty()) {
		if (!da->current_is_dir()) {
			files.push_back(file);
		}
		file = da->get_next();
	}
	da->list_dir_end();
	for (const String &name : files) {
		_remove_file(_get_dir().path_join(name));
	}
}

void EditorSceneRecovery::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			EditorSettings::get_singleton()->connect("settings_changed", callable_mp(this, &EditorSceneRecovery::_update_timer));
			_update_timer();
		} break;
	}
}

EditorSceneRecovery::EditorSceneRecovery() {
	timer = memnew(Timer);
	timer->set_one_shot(false);
	timer->set_autostart(true);
	timer->set_ignore_time_scale(true);
	timer->set_wait_time(120);
	timer->connect("timeout", callable_mp(this, &EditorSceneRecovery::_backup_now));
	add_child(timer);
}
