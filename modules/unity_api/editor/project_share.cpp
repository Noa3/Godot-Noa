/**************************************************************************/
/*  project_share.cpp                                                     */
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

#include "project_share.h"

#include "package_manager.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/zip_io.h"
#include "core/object/class_db.h"
#include "core/os/time.h"

bool ProjectShare::is_secret_file(const String &p_file_name) {
	const String n = p_file_name.to_lower();
	if (n == "export_credentials.cfg" || n == ".env" || n.begins_with(".env.") || n == "mcp.json" || n == ".mcp.json") {
		return true;
	}
	for (const String ext : { ".keystore", ".jks", ".p12", ".pfx", ".pem", ".key", ".p8", ".mobileprovision" }) {
		if (n.ends_with(ext)) {
			return true;
		}
	}
	return false;
}

bool ProjectShare::is_skipped_folder(const String &p_folder_name) {
	return p_folder_name == ".godot" || p_folder_name == ".git" || p_folder_name == ".hg" || p_folder_name == ".svn" || p_folder_name == ".import";
}

String ProjectShare::clean_preset_line(const String &p_line) {
	const int eq = p_line.find_char('=');
	if (eq <= 0) {
		return p_line;
	}
	const String key = p_line.substr(0, eq).strip_edges().to_lower();
	for (const String word : { "password", "passphrase", "encryption_key", "secret", "token", "keystore", "private_key", "api_key" }) {
		if (key.contains(word)) {
			return p_line.substr(0, eq + 1) + "\"\"";
		}
	}
	return p_line;
}

static void _walk(const String &p_abs, const String &p_rel, const HashSet<String> &p_skip_dirs, Dictionary &r_plan) {
	Ref<DirAccess> da = DirAccess::open(p_abs.path_join(p_rel));
	if (da.is_null()) {
		return;
	}
	Array files = r_plan["files"];
	Array secrets = r_plan["secrets_skipped"];
	da->list_dir_begin();
	Vector<String> names;
	Vector<bool> is_dir;
	for (String n = da->get_next(); !n.is_empty(); n = da->get_next()) {
		if (n != "." && n != "..") {
			names.push_back(n);
			is_dir.push_back(da->current_is_dir());
		}
	}
	da->list_dir_end();
	for (int i = 0; i < names.size(); i++) {
		const String rel = p_rel.is_empty() ? names[i] : p_rel.path_join(names[i]);
		if (is_dir[i]) {
			if (ProjectShare::is_skipped_folder(names[i]) || p_skip_dirs.has(rel)) {
				continue;
			}
			_walk(p_abs, rel, p_skip_dirs, r_plan);
		} else if (ProjectShare::is_secret_file(names[i])) {
			secrets.push_back(rel);
		} else {
			files.push_back(rel);
		}
	}
}

Dictionary ProjectShare::plan(bool p_include_packages) {
	Dictionary plan;
	plan["files"] = Array();
	plan["secrets_skipped"] = Array();
	Array packages_skipped;
	Array packages_included;

	// The folders of the packages the package manager installed.
	HashSet<String> skip_dirs;
	const Dictionary manifest = PackageManager::_read_manifest();
	for (const String key : { "dependencies", "extensions" }) {
		const Dictionary d = manifest.get(key, Dictionary());
		for (const KeyValue<Variant, Variant> &kv : d) {
			if (kv.value.get_type() != Variant::DICTIONARY || !PackageManager::is_valid_name(kv.key)) {
				continue;
			}
			const Dictionary rec = kv.value;
			String folder = key == String("dependencies") ? PackageManager::get_packages_dir().path_join(kv.key) : String(rec.get("install_to", String()));
			folder = folder.trim_prefix("res://").trim_suffix("/");
			if (folder.is_empty() || folder.contains("..") || folder.begins_with("/")) {
				continue;
			}
			if (p_include_packages && !bool(rec.get("no_redistribute", false))) {
				packages_included.push_back(kv.key);
			} else {
				skip_dirs.insert(folder);
				packages_skipped.push_back(kv.key);
			}
		}
	}
	plan["packages_skipped"] = packages_skipped;
	plan["packages_included"] = packages_included;

	const String root = ProjectSettings::get_singleton()->get_resource_path();
	_walk(root, String(), skip_dirs, plan);
	int64_t bytes = 0;
	const Array files = plan["files"];
	for (int i = 0; i < files.size(); i++) {
		Ref<FileAccess> f = FileAccess::open(root.path_join(files[i]), FileAccess::READ);
		if (f.is_valid()) {
			bytes += f->get_length();
		}
	}
	plan["bytes"] = bytes;
	return plan;
}

Dictionary ProjectShare::share(const String &p_zip_path, bool p_include_packages) {
	Dictionary result = plan(p_include_packages);
	result["error"] = FAILED;
	if (p_zip_path.is_empty() || !p_zip_path.get_file().to_lower().ends_with(".zip")) {
		result["message"] = "Choose a file name that ends in .zip.";
		return result;
	}
	const String root = ProjectSettings::get_singleton()->get_resource_path();
	if (p_zip_path.simplify_path().begins_with(root.simplify_path() + "/")) {
		// A ZIP inside the project would pack itself the next time.
		result["message"] = "Save the ZIP outside of the project folder.";
		return result;
	}
	Ref<FileAccess> io_fa;
	zlib_filefunc64_def io = zipio_create_io(&io_fa);
	zipFile zip = zipOpen2_64(p_zip_path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &io);
	if (!zip) {
		result["message"] = "Could not create " + p_zip_path;
		return result;
	}
	const String top = root.get_file();
	const Array files = result["files"];
	String failed;
	for (int i = 0; i < files.size(); i++) {
		const String rel = files[i];
		Vector<uint8_t> data;
		if (rel == "export_presets.cfg") {
			String clean;
			for (const String &line : FileAccess::get_file_as_string(root.path_join(rel)).split("\n")) {
				clean += clean_preset_line(line) + "\n";
			}
			data = clean.trim_suffix("\n").to_utf8_buffer();
		} else {
			data = FileAccess::get_file_as_bytes(root.path_join(rel));
		}
		Dictionary tz = Time::get_singleton()->get_time_zone_from_system();
		uint64_t t = FileAccess::get_modified_time(root.path_join(rel));
		if (t == 0) {
			t = Time::get_singleton()->get_unix_time_from_system();
		}
		t += int(tz["bias"]) * 60;
		const Dictionary dt = Time::get_singleton()->get_datetime_dict_from_unix_time(t);
		zip_fileinfo zipfi;
		zipfi.tmz_date.tm_year = dt["year"];
		zipfi.tmz_date.tm_mon = int(dt["month"]) - 1;
		zipfi.tmz_date.tm_mday = dt["day"];
		zipfi.tmz_date.tm_hour = dt["hour"];
		zipfi.tmz_date.tm_min = dt["minute"];
		zipfi.tmz_date.tm_sec = dt["second"];
		zipfi.dosDate = 0;
		uint32_t mode = FileAccess::get_unix_permissions(root.path_join(rel));
		mode = mode == 0 ? 0100644 : (mode | 0100000);
		zipfi.external_fa = (mode << 16L) | ((mode & 0200) ? 0 : 1);
		zipfi.internal_fa = 0;
		const String name = top.path_join(rel);
		if (zipOpenNewFileInZip4_64(zip, name.utf8().get_data(), &zipfi, nullptr, 0, nullptr, 0, nullptr, Z_DEFLATED, Z_DEFAULT_COMPRESSION, 0, -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY, nullptr, 0, 0x032D, 1 << 11, data.size() > UINT_MAX) != ZIP_OK) {
			failed += rel + "\n";
			continue;
		}
		godot_zip_write_file(zip, data.ptr(), data.size());
		zipCloseFileInZip(zip);
	}
	zipClose(zip, nullptr);
	if (!failed.is_empty()) {
		result["message"] = "Could not pack:\n" + failed;
		return result;
	}
	result["error"] = OK;
	result["message"] = vformat("Packed %d files (%s) into %s.", files.size(), String::humanize_size(int64_t(result["bytes"])), p_zip_path);
	return result;
}

void ProjectShare::_bind_methods() {
	ClassDB::bind_static_method("ProjectShare", D_METHOD("is_secret_file", "file_name"), &ProjectShare::is_secret_file);
	ClassDB::bind_static_method("ProjectShare", D_METHOD("is_skipped_folder", "folder_name"), &ProjectShare::is_skipped_folder);
	ClassDB::bind_static_method("ProjectShare", D_METHOD("clean_preset_line", "line"), &ProjectShare::clean_preset_line);
	ClassDB::bind_static_method("ProjectShare", D_METHOD("plan", "include_packages"), &ProjectShare::plan);
	ClassDB::bind_static_method("ProjectShare", D_METHOD("share", "zip_path", "include_packages"), &ProjectShare::share);
}

#endif // TOOLS_ENABLED
