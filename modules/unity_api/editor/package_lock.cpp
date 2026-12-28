/**************************************************************************/
/*  package_lock.cpp                                                      */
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

#include "package_lock.h"

#include "extension_catalog.h"
#include "package_manager.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_db.h"

static bool _dir_exists(const String &p_res_dir) {
	return DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(p_res_dir));
}

Array PackageLock::get_missing() {
	Array out;
	const Dictionary manifest = PackageManager::_read_manifest();
	const Dictionary deps = manifest.get("dependencies", Dictionary());
	for (const KeyValue<Variant, Variant> &kv : deps) {
		const String name = kv.key;
		if (!PackageManager::is_valid_name(name) || kv.value.get_type() != Variant::DICTIONARY) {
			continue;
		}
		if (_dir_exists(PackageManager::get_packages_dir().path_join(name))) {
			continue;
		}
		const Dictionary entry = kv.value;
		const String kind = entry.get("source", String());
		if (kind != "git" && kind != "folder") {
			continue;
		}
		Dictionary m;
		m["id"] = name;
		m["kind"] = kind;
		m["name"] = name;
		m["version"] = String(entry.get("version", String()));
		m["source"] = String(entry.get(kind == "git" ? "url" : "path", String()));
		m["size_bytes"] = -1;
		m["sha256"] = String();
		m["license"] = String();
		out.push_back(m);
	}
	const Dictionary exts = manifest.get("extensions", Dictionary());
	for (const KeyValue<Variant, Variant> &kv : exts) {
		const String id = kv.key;
		if (!PackageManager::is_valid_name(id) || kv.value.get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary rec = kv.value;
		const Dictionary entry = ExtensionCatalog::entry_from_record(id, rec);
		if (entry.is_empty() || _dir_exists(entry["install_to"])) {
			continue;
		}
		Dictionary m;
		m["id"] = id;
		m["kind"] = "extension";
		m["name"] = entry["name"];
		m["version"] = entry["version"];
		m["source"] = entry["download_url"];
		m["size_bytes"] = entry["size_bytes"];
		m["sha256"] = entry["sha256"];
		m["license"] = entry["license"];
		out.push_back(m);
	}
	return out;
}

static const char *WANTED_FILE = "res://packages.wanted.json";

void PackageLock::remove_wanted_file() {
	if (FileAccess::exists(WANTED_FILE)) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(WANTED_FILE));
	}
}

PackedStringArray PackageLock::get_wanted() {
	PackedStringArray out;
	if (!FileAccess::exists(WANTED_FILE)) {
		return out;
	}
	const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(WANTED_FILE));
	if (parsed.get_type() == Variant::DICTIONARY && Dictionary(parsed).get("wanted", Variant()).get_type() == Variant::ARRAY) {
		const Dictionary have = PackageManager::_read_manifest().get("extensions", Dictionary());
		for (const Variant &v : Array(Dictionary(parsed)["wanted"])) {
			if (v.get_type() == Variant::STRING && PackageManager::is_valid_name(v) && !have.has(v) && !out.has(v) && out.size() < 50) {
				out.push_back(v);
			}
		}
	}
	if (out.is_empty()) {
		remove_wanted_file();
	}
	return out;
}

Dictionary PackageLock::get_total_size(const Array &p_missing) {
	int64_t total = 0;
	int unknown = 0;
	for (int i = 0; i < p_missing.size(); i++) {
		const int64_t s = Dictionary(p_missing[i]).get("size_bytes", -1);
		if (s < 0) {
			unknown++;
		} else {
			total += s;
		}
	}
	Dictionary d;
	d["bytes"] = total;
	d["unknown"] = unknown;
	return d;
}

String PackageLock::describe(const Array &p_missing) {
	const Dictionary size = get_total_size(p_missing);
	String size_text = String::humanize_size(int64_t(size["bytes"]));
	if (int(size["unknown"]) > 0) {
		size_text += vformat(" + %d of unknown size", int(size["unknown"]));
	}
	String text = vformat("This project needs %d package(s) that are not on this computer (%s):\n\n", p_missing.size(), size_text);
	for (int i = 0; i < p_missing.size(); i++) {
		const Dictionary m = p_missing[i];
		text += vformat("- %s %s", m["name"], m["version"]);
		if (!String(m["license"]).is_empty()) {
			text += vformat(" (%s)", m["license"]);
		}
		text += vformat("\n  %s\n", m["source"]);
	}
	text += "\nThe packages contain code that runs in the editor. Only load them if you trust the source of this project. Nothing was loaded or run so far.";
	return text;
}

void PackageLock::_bind_methods() {
	ClassDB::bind_static_method("PackageLock", D_METHOD("get_missing"), &PackageLock::get_missing);
	ClassDB::bind_static_method("PackageLock", D_METHOD("describe", "missing"), &PackageLock::describe);
	ClassDB::bind_static_method("PackageLock", D_METHOD("get_wanted"), &PackageLock::get_wanted);
	ClassDB::bind_static_method("PackageLock", D_METHOD("remove_wanted_file"), &PackageLock::remove_wanted_file);
	ClassDB::bind_static_method("PackageLock", D_METHOD("get_total_size", "missing"), &PackageLock::get_total_size);
}

#endif // TOOLS_ENABLED
