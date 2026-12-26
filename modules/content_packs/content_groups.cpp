/**************************************************************************/
/*  content_groups.cpp                                                    */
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

#include "content_groups.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"

void ContentEntry::set_asset_path(const String &p_path) {
	asset_path = p_path;
	emit_changed();
}

void ContentEntry::set_address(const String &p_address) {
	address = p_address;
	emit_changed();
}

void ContentEntry::set_labels(const PackedStringArray &p_labels) {
	labels = p_labels;
	emit_changed();
}

void ContentEntry::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_asset_path", "path"), &ContentEntry::set_asset_path);
	ClassDB::bind_method(D_METHOD("get_asset_path"), &ContentEntry::get_asset_path);
	ClassDB::bind_method(D_METHOD("set_address", "address"), &ContentEntry::set_address);
	ClassDB::bind_method(D_METHOD("get_address"), &ContentEntry::get_address);
	ClassDB::bind_method(D_METHOD("set_labels", "labels"), &ContentEntry::set_labels);
	ClassDB::bind_method(D_METHOD("get_labels"), &ContentEntry::get_labels);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "asset_path"), "set_asset_path", "get_asset_path");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "address"), "set_address", "get_address");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "labels"), "set_labels", "get_labels");
}

void ContentGroup::set_group_name(const String &p_name) {
	group_name = p_name;
	emit_changed();
}

void ContentGroup::set_delivery(Delivery p_delivery) {
	delivery = p_delivery;
	emit_changed();
}

void ContentGroup::set_entries(const TypedArray<ContentEntry> &p_entries) {
	entries = p_entries;
	emit_changed();
}

void ContentGroup::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_group_name", "name"), &ContentGroup::set_group_name);
	ClassDB::bind_method(D_METHOD("get_group_name"), &ContentGroup::get_group_name);
	ClassDB::bind_method(D_METHOD("set_delivery", "delivery"), &ContentGroup::set_delivery);
	ClassDB::bind_method(D_METHOD("get_delivery"), &ContentGroup::get_delivery);
	ClassDB::bind_method(D_METHOD("set_entries", "entries"), &ContentGroup::set_entries);
	ClassDB::bind_method(D_METHOD("get_entries"), &ContentGroup::get_entries);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "group_name"), "set_group_name", "get_group_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "delivery", PROPERTY_HINT_ENUM, "Bundled,Local Pack,Remote Pack"), "set_delivery", "get_delivery");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "entries", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("ContentEntry")), "set_entries", "get_entries");

	BIND_ENUM_CONSTANT(DELIVERY_BUNDLED);
	BIND_ENUM_CONSTANT(DELIVERY_LOCAL_PACK);
	BIND_ENUM_CONSTANT(DELIVERY_REMOTE_PACK);
}

void ContentGroups::set_groups(const TypedArray<ContentGroup> &p_groups) {
	groups = p_groups;
	emit_changed();
}

void ContentGroups::set_keep_in_main_pack(const PackedStringArray &p_paths) {
	keep_in_main_pack = p_paths;
	emit_changed();
}

void ContentGroups::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_groups", "groups"), &ContentGroups::set_groups);
	ClassDB::bind_method(D_METHOD("get_groups"), &ContentGroups::get_groups);
	ClassDB::bind_method(D_METHOD("set_keep_in_main_pack", "paths"), &ContentGroups::set_keep_in_main_pack);
	ClassDB::bind_method(D_METHOD("get_keep_in_main_pack"), &ContentGroups::get_keep_in_main_pack);
	ClassDB::bind_method(D_METHOD("find_group", "name"), &ContentGroups::find_group);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "groups", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("ContentGroup")), "set_groups", "get_groups");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "keep_in_main_pack"), "set_keep_in_main_pack", "get_keep_in_main_pack");
}

String ContentGroups::get_default_path() {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	if (ps->has_setting(SETTING_PATH)) {
		const String path = ps->get_setting(SETTING_PATH);
		if (!path.is_empty()) {
			return path;
		}
	}
	return DEFAULT_PATH;
}

Ref<ContentGroups> ContentGroups::load_default() {
	const String path = get_default_path();
	if (!FileAccess::exists(path)) {
		return Ref<ContentGroups>();
	}
	return ResourceLoader::load(path, "ContentGroups");
}

Ref<ContentGroup> ContentGroups::find_group(const String &p_name) const {
	for (int i = 0; i < groups.size(); i++) {
		Ref<ContentGroup> g = groups[i];
		if (g.is_valid() && g->get_group_name() == p_name) {
			return g;
		}
	}
	return Ref<ContentGroup>();
}

bool ContentGroups::is_valid_group_name(const String &p_name) {
	// The name becomes part of a file name.
	if (p_name.is_empty() || p_name.length() > 48) {
		return false;
	}
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
		if (!ok) {
			return false;
		}
	}
	return true;
}

void ContentGroups::list_files(const String &p_dir, Vector<String> &r_files) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	Vector<String> dirs;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (!name.begins_with(".")) {
			if (da->current_is_dir()) {
				dirs.push_back(name);
			} else if (!name.ends_with(".import") && !name.ends_with(".uid") && !name.ends_with(".remap")) {
				r_files.push_back(p_dir.path_join(name));
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
	dirs.sort();
	for (const String &d : dirs) {
		list_files(p_dir.path_join(d), r_files);
	}
}

Vector<ContentGroups::Item> ContentGroups::collect_items(Vector<String> *r_problems) const {
	Vector<Item> items;
	HashMap<String, String> address_owner; // Address -> path.
	HashSet<String> group_names;

	for (int gi = 0; gi < groups.size(); gi++) {
		Ref<ContentGroup> group = groups[gi];
		if (group.is_null()) {
			continue;
		}
		const String gname = group->get_group_name();
		if (!is_valid_group_name(gname)) {
			if (r_problems) {
				r_problems->push_back(vformat("Group %d has no valid name (letters, digits, \"_\" and \"-\", up to 48 characters).", gi + 1));
			}
			continue;
		}
		if (group_names.has(gname)) {
			if (r_problems) {
				r_problems->push_back(vformat("Two groups are called \"%s\".", gname));
			}
			continue;
		}
		group_names.insert(gname);

		TypedArray<ContentEntry> entries = group->get_entries();
		for (int ei = 0; ei < entries.size(); ei++) {
			Ref<ContentEntry> entry = entries[ei];
			if (entry.is_null()) {
				continue;
			}
			String path = entry->get_asset_path().strip_edges();
			if (path.is_empty()) {
				continue;
			}
			if (!path.begins_with("res://")) {
				path = "res://" + path;
			}
			path = path.simplify_path();
			const String address = entry->get_address().strip_edges();

			Vector<String> files;
			String prefix;
			if (DirAccess::dir_exists_absolute(path)) {
				list_files(path.trim_suffix("/"), files);
				prefix = address;
				if (files.is_empty() && r_problems) {
					r_problems->push_back(vformat("Group \"%s\": the folder \"%s\" has no files.", gname, path));
				}
			} else if (FileAccess::exists(path)) {
				files.push_back(path);
			} else {
				if (r_problems) {
					r_problems->push_back(vformat("Group \"%s\": \"%s\" does not exist.", gname, path));
				}
				continue;
			}

			const bool is_folder = DirAccess::dir_exists_absolute(path);
			for (const String &file : files) {
				Item item;
				item.path = file;
				item.group = gname;
				item.labels = entry->get_labels();
				if (is_folder) {
					const String rel = file.trim_prefix(path.trim_suffix("/") + "/");
					item.address = prefix.is_empty() ? file.trim_prefix("res://") : prefix.trim_suffix("/").path_join(rel);
				} else {
					item.address = address.is_empty() ? file.trim_prefix("res://") : address;
				}
				if (address_owner.has(item.address) && address_owner[item.address] != item.path) {
					if (r_problems) {
						r_problems->push_back(vformat("The address \"%s\" is used for \"%s\" and for \"%s\".", item.address, address_owner[item.address], item.path));
					}
					continue;
				}
				address_owner[item.address] = item.path;
				items.push_back(item);
			}
		}
	}
	return items;
}
