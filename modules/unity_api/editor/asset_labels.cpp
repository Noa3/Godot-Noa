/**************************************************************************/
/*  asset_labels.cpp                                                      */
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

#include "asset_labels.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"

#define ASSET_LABELS_FILE "res://asset_labels.json"

AssetLabels *AssetLabels::singleton = nullptr;

String AssetLabels::_key_for_path(const String &p_path) const {
	const ResourceUID::ID id = ResourceLoader::get_resource_uid(p_path);
	if (id != ResourceUID::INVALID_ID) {
		return ResourceUID::get_singleton()->id_to_text(id);
	}
	return p_path;
}

void AssetLabels::_load() {
	stored.clear();
	if (FileAccess::exists(ASSET_LABELS_FILE)) {
		const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(ASSET_LABELS_FILE));
		if (parsed.get_type() == Variant::DICTIONARY) {
			stored = parsed;
		}
	}
	loaded = true;
	_resolve();
}

void AssetLabels::_save() const {
	if (stored.is_empty()) {
		// Do not leave an empty file behind in projects that do not use labels.
		if (FileAccess::exists(ASSET_LABELS_FILE)) {
			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
			da->remove(ASSET_LABELS_FILE);
		}
		return;
	}
	Ref<FileAccess> f = FileAccess::open(ASSET_LABELS_FILE, FileAccess::WRITE);
	ERR_FAIL_COND_MSG(f.is_null(), "Could not save asset labels.");
	f->store_string(JSON::stringify(stored, "\t", true) + "\n");
}

void AssetLabels::_resolve() {
	by_path.clear();
	for (const KeyValue<Variant, Variant> &kv : stored) {
		const String key = kv.key;
		String path = key;
		if (key.begins_with("uid://")) {
			const ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(key);
			if (id == ResourceUID::INVALID_ID || !ResourceUID::get_singleton()->has_id(id)) {
				continue;
			}
			path = ResourceUID::get_singleton()->get_id_path(id);
		}
		Vector<String> labels;
		const Array arr = kv.value;
		for (const Variant &v : arr) {
			labels.push_back(String(v));
		}
		by_path[path] = labels;
	}
}

void AssetLabels::_ensure_loaded() {
	if (!loaded) {
		_load();
		EditorFileSystem *efs = EditorFileSystem::get_singleton();
		if (efs) {
			// Files may have moved or got new UIDs; resolve the stored keys again.
			efs->connect("filesystem_changed", callable_mp(this, &AssetLabels::refresh));
		}
	}
}

void AssetLabels::refresh() {
	if (loaded) {
		_load();
	}
}

Vector<String> AssetLabels::_parse_labels(const String &p_text) {
	Vector<String> out;
	for (const String &part : p_text.split(",", false)) {
		const String label = part.strip_edges();
		if (!label.is_empty() && !out.has(label)) {
			out.push_back(label);
		}
	}
	return out;
}

bool AssetLabels::path_has_label(const String &p_path, const String &p_label) {
	_ensure_loaded();
	const Vector<String> *labels = by_path.getptr(p_path);
	if (!labels) {
		return false;
	}
	const String wanted = p_label.to_lower();
	for (const String &l : *labels) {
		if (wanted.is_empty() || l.to_lower().contains(wanted)) {
			return true;
		}
	}
	return false;
}

Vector<String> AssetLabels::get_labels(const String &p_path) {
	_ensure_loaded();
	const Vector<String> *labels = by_path.getptr(p_path);
	return labels ? *labels : Vector<String>();
}

Vector<String> AssetLabels::get_all_labels() {
	_ensure_loaded();
	Vector<String> all;
	for (const KeyValue<String, Vector<String>> &kv : by_path) {
		for (const String &l : kv.value) {
			if (!all.has(l)) {
				all.push_back(l);
			}
		}
	}
	all.sort();
	return all;
}

void AssetLabels::set_labels(const Vector<String> &p_paths, const Vector<String> &p_labels) {
	_ensure_loaded();
	for (const String &path : p_paths) {
		const String key = _key_for_path(path);
		// A path may also have been stored under its path key before it got a UID.
		stored.erase(path);
		if (p_labels.is_empty()) {
			stored.erase(key);
		} else {
			Array arr;
			for (const String &l : p_labels) {
				arr.push_back(l);
			}
			stored[key] = arr;
		}
	}
	_save();
	_resolve();
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	if (efs) {
		efs->emit_signal(SNAME("filesystem_changed"));
	}
}

void AssetLabels::_dialog_confirmed() {
	set_labels(dialog_paths, _parse_labels(edit->get_text()));
}

void AssetLabels::edit_labels(const Vector<String> &p_paths) {
	if (p_paths.is_empty()) {
		return;
	}
	if (!dialog) {
		dialog = memnew(AcceptDialog);
		dialog->set_title(TTR("Asset Labels"));
		dialog->set_ok_button_text(TTR("Apply"));
		VBoxContainer *vb = memnew(VBoxContainer);
		dialog->add_child(vb);
		Label *l = memnew(Label(TTR("Labels, separated by commas:")));
		vb->add_child(l);
		edit = memnew(LineEdit);
		edit->set_custom_minimum_size(Size2(320, 0) * EDSCALE);
		edit->set_placeholder(TTR("e.g. Boss, Environment"));
		vb->add_child(edit);
		hint = memnew(Label);
		hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		hint->set_custom_minimum_size(Size2(320, 0) * EDSCALE);
		vb->add_child(hint);
		dialog->connect("confirmed", callable_mp(this, &AssetLabels::_dialog_confirmed));
		EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	}
	dialog_paths = p_paths;
	edit->set_text(String(", ").join(get_labels(p_paths[0])));
	const Vector<String> all = get_all_labels();
	hint->set_text(all.is_empty() ? String() : vformat(TTR("Existing labels: %s"), String(", ").join(all)));
	if (p_paths.size() > 1) {
		hint->set_text(hint->get_text() + "\n" + vformat(TTR("Applies to %d selected files."), p_paths.size()));
	}
	dialog->popup_centered();
	edit->grab_focus();
	edit->select_all();
}

void AssetLabels::_bind_methods() {
	ClassDB::bind_method(D_METHOD("path_has_label", "path", "label"), &AssetLabels::path_has_label);
	ClassDB::bind_method(D_METHOD("get_labels", "path"), &AssetLabels::get_labels);
	ClassDB::bind_method(D_METHOD("set_labels", "paths", "labels"), &AssetLabels::set_labels);
	ClassDB::bind_method(D_METHOD("get_all_labels"), &AssetLabels::get_all_labels);
	ClassDB::bind_method(D_METHOD("edit_labels", "paths"), &AssetLabels::edit_labels);
	ClassDB::bind_method(D_METHOD("refresh"), &AssetLabels::refresh);
}

AssetLabels::AssetLabels() {
	singleton = this;
}

AssetLabels::~AssetLabels() {
	if (singleton == this) {
		singleton = nullptr;
	}
}

#endif // TOOLS_ENABLED
