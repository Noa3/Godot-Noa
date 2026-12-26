/**************************************************************************/
/*  extension_catalog.cpp                                                 */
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

#include "extension_catalog.h"

#include "package_manager.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/zip_io.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"

static Variant _parse(const String &p_json) {
	Ref<JSON> json;
	json.instantiate();
	return json->parse(p_json) == OK ? json->get_data() : Variant();
}

Dictionary ExtensionCatalog::_result(Error p_error, const String &p_message, const String &p_id) {
	Dictionary d;
	d["error"] = p_error;
	d["message"] = p_message;
	d["id"] = p_id;
	return d;
}

bool ExtensionCatalog::is_allowed_download_url(const String &p_url) {
	if (!p_url.begins_with("https://") || p_url.length() > 2048) {
		return false;
	}
	for (int i = 0; i < p_url.length(); i++) {
		const char32_t c = p_url[i];
		if (c <= 32 || c >= 127) {
			return false;
		}
	}
	// No credentials in the address.
	const String rest = p_url.substr(8);
	const String host = rest.get_slice("/", 0);
	return !host.is_empty() && !host.contains("@");
}

bool ExtensionCatalog::is_valid_install_dir(const String &p_dir) {
	String rest;
	if (p_dir.begins_with("res://addons/")) {
		rest = p_dir.trim_prefix("res://addons/");
	} else if (p_dir.begins_with("res://packages/")) {
		rest = p_dir.trim_prefix("res://packages/");
	} else {
		return false;
	}
	rest = rest.trim_suffix("/");
	// One folder below addons or packages, with a plain name.
	return !rest.contains("/") && PackageManager::is_valid_name(rest);
}

bool ExtensionCatalog::is_valid_sha256(const String &p_hash) {
	if (p_hash.length() != 64) {
		return false;
	}
	for (int i = 0; i < 64; i++) {
		const char32_t c = p_hash[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

bool ExtensionCatalog::is_valid_entry_file(const String &p_file) {
	return p_file.ends_with(".json") && p_file.length() > 5 && PackageManager::is_valid_name(p_file);
}

PackedStringArray ExtensionCatalog::parse_index(const String &p_json) {
	PackedStringArray files;
	const Variant parsed = _parse(p_json);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return files;
	}
	const Variant entries = Dictionary(parsed).get("entries", Variant());
	if (entries.get_type() != Variant::ARRAY) {
		return files;
	}
	for (const Variant &v : Array(entries)) {
		if (v.get_type() == Variant::STRING && is_valid_entry_file(v)) {
			files.push_back(v);
		}
	}
	return files;
}

Dictionary ExtensionCatalog::parse_entry(const String &p_json) {
	Dictionary result = _result(ERR_INVALID_DATA, "The catalog entry is not valid JSON.");
	const Variant parsed = _parse(p_json);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return result;
	}
	const Dictionary src = parsed;
	Dictionary entry;
	for (const String key : { "id", "name", "kind", "version", "description" }) {
		const Variant v = src.get(key, String());
		entry[key] = v.get_type() == Variant::STRING ? String(v) : String();
	}
	if (!PackageManager::is_valid_name(entry["id"])) {
		result["message"] = "The entry has no valid id.";
		return result;
	}
	if (String(entry["name"]).is_empty()) {
		entry["name"] = entry["id"];
	}
	const String install_to = String(src.get("install_to", String()));
	if (!is_valid_install_dir(install_to)) {
		result["message"] = "install_to must be one folder below res://addons/ or res://packages/.";
		return result;
	}
	entry["install_to"] = install_to.trim_suffix("/");
	const String url = String(src.get("download_url", String()));
	if (!is_allowed_download_url(url)) {
		result["message"] = "download_url must be an https:// address.";
		return result;
	}
	entry["download_url"] = url;
	// Without a hash nothing is installed: the file could have been replaced on the server.
	const String sha = String(src.get("sha256", String())).to_lower();
	if (!is_valid_sha256(sha)) {
		result["message"] = "The entry has no valid sha256, so it cannot be installed.";
		return result;
	}
	entry["sha256"] = sha;
	const Variant consent = src.get("requires_user_consent", Variant());
	if (consent.get_type() == Variant::DICTIONARY) {
		Dictionary c;
		c["title"] = String(Dictionary(consent).get("title", String()));
		c["text"] = String(Dictionary(consent).get("text", String()));
		entry["requires_user_consent"] = c;
	}
	result["error"] = OK;
	result["message"] = "";
	result["id"] = entry["id"];
	result["entry"] = entry;
	return result;
}

static bool _is_safe_zip_path(const String &p_path) {
	if (p_path.is_empty() || p_path.begins_with("/") || p_path.contains("\\") || p_path.contains(":") || p_path.contains("//")) {
		return false;
	}
	for (const String &part : p_path.split("/", false)) {
		if (part == ".." || part == ".") {
			return false;
		}
	}
	return true;
}

Dictionary ExtensionCatalog::install_archive(const Dictionary &p_entry, const String &p_zip_path, bool p_consent) {
	const String id = p_entry.get("id", String());
	const String install_to = p_entry.get("install_to", String());
	const String sha = String(p_entry.get("sha256", String())).to_lower();
	if (!PackageManager::is_valid_name(id) || !is_valid_install_dir(install_to) || !is_valid_sha256(sha)) {
		return _result(ERR_INVALID_PARAMETER, "The catalog entry is not valid.", id);
	}
	if (p_entry.has("requires_user_consent") && !p_consent) {
		return _result(ERR_UNAUTHORIZED, "The developer has not agreed yet.", id);
	}
	if (!FileAccess::exists(p_zip_path)) {
		return _result(ERR_FILE_NOT_FOUND, "The downloaded file is missing.", id);
	}
	if (FileAccess::get_sha256(p_zip_path).to_lower() != sha) {
		return _result(ERR_FILE_CORRUPT, "The SHA-256 of the download does not match the catalog. Nothing was installed.", id);
	}

	Ref<FileAccess> io_fa;
	zlib_filefunc64_def io = zipio_create_io(&io_fa);
	unzFile pkg = unzOpen2_64(p_zip_path.utf8().get_data(), &io);
	if (!pkg) {
		return _result(ERR_FILE_UNRECOGNIZED, "The download is not a ZIP file.", id);
	}

	// First pass: collect and check the names.
	struct Item {
		String name;
		bool is_dir = false;
	};
	Vector<Item> items;
	uint64_t total = 0;
	const uint64_t max_total = 2ULL * 1024 * 1024 * 1024;
	int ret = unzGoToFirstFile(pkg);
	while (ret == UNZ_OK) {
		unz_file_info64 info;
		char fname[16384];
		unzGetCurrentFileInfo64(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
		Item item;
		item.name = String::utf8(fname);
		item.is_dir = item.name.ends_with("/");
		if (!_is_safe_zip_path(item.name)) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive contains an unsafe path: " + item.name, id);
		}
		// Links are not unpacked, they could point out of the folder.
		if ((info.version >> 8) == 3 && ((info.external_fa >> 16) & 0170000) == 0120000) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive contains a symbolic link: " + item.name, id);
		}
		total += info.uncompressed_size;
		if (total > max_total) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive is too large.", id);
		}
		items.push_back(item);
		ret = unzGoToNextFile(pkg);
	}

	// A single common top-level folder is removed, like GitHub release archives have.
	String root;
	bool strip = !items.is_empty();
	for (const Item &item : items) {
		const String first = item.name.get_slice("/", 0);
		const bool has_more = item.name.find("/") != -1 && !(item.is_dir && item.name == first + "/");
		if (!has_more && !item.is_dir) {
			strip = false;
			break;
		}
		if (root.is_empty()) {
			root = first;
		} else if (root != first) {
			strip = false;
			break;
		}
	}

	// Archives laid out like a project (addons/<folder>/...) are common: the files of the folder that
	// install_to names are unpacked into install_to. Anything else in such an archive is refused, so the
	// catalog entry decides where files can go.
	String skip_prefix = strip ? root + "/" : String();
	if (strip && root == "addons") {
		if (!install_to.begins_with("res://addons/")) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive is laid out as addons/<folder>, but install_to is not below res://addons/.", id);
		}
		const String inner = "addons/" + install_to.trim_suffix("/").get_file() + "/";
		for (const Item &item : items) {
			if (item.name != "addons/" && !item.name.begins_with(inner)) {
				unzClose(pkg);
				return _result(ERR_INVALID_DATA, "The archive contains files outside " + inner + ": " + item.name, id);
			}
		}
		skip_prefix = inner;
	}

	const String stage = OS::get_singleton()->get_cache_path().path_join("godot_noa_ext_" + itos(Time::get_singleton()->get_ticks_usec()));
	DirAccess::make_dir_recursive_absolute(stage);
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	int written = 0;
	ret = unzGoToFirstFile(pkg);
	while (ret == UNZ_OK) {
		unz_file_info64 info;
		char fname[16384];
		unzGetCurrentFileInfo64(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
		String name = String::utf8(fname);
		if (!skip_prefix.is_empty()) {
			name = name.begins_with(skip_prefix) ? name.substr(skip_prefix.length()) : String();
		}
		if (!name.is_empty()) {
			const String target = stage.path_join(name);
			if (name.ends_with("/")) {
				da->make_dir_recursive(target);
			} else {
				Vector<uint8_t> data;
				data.resize(info.uncompressed_size);
				bool ok = unzOpenCurrentFile(pkg) == UNZ_OK;
				if (ok) {
					const int n = unzReadCurrentFile(pkg, data.ptrw(), data.size());
					ok = n == data.size();
					unzCloseCurrentFile(pkg);
				}
				if (!ok) {
					unzClose(pkg);
					da->change_dir(stage);
					da->erase_contents_recursive();
					return _result(ERR_FILE_CORRUPT, "Could not unpack " + name, id);
				}
				da->make_dir_recursive(target.get_base_dir());
				Ref<FileAccess> f = FileAccess::open(target, FileAccess::WRITE);
				if (f.is_null()) {
					unzClose(pkg);
					return _result(ERR_CANT_CREATE, "Could not write " + name, id);
				}
				f->store_buffer(data.ptr(), data.size());
				written++;
			}
		}
		ret = unzGoToNextFile(pkg);
	}
	unzClose(pkg);
	if (written == 0) {
		return _result(ERR_INVALID_DATA, "The archive has no files.", id);
	}

	const String target_abs = ProjectSettings::get_singleton()->globalize_path(install_to);
	Ref<DirAccess> old_da = DirAccess::open(install_to);
	if (old_da.is_valid()) {
		old_da->erase_contents_recursive();
	} else {
		DirAccess::make_dir_recursive_absolute(target_abs);
	}
	const Error err = da->copy_dir(stage, target_abs);
	Ref<DirAccess> stage_da = DirAccess::open(stage);
	if (stage_da.is_valid()) {
		stage_da->erase_contents_recursive();
	}
	if (err != OK) {
		return _result(err, "Could not copy the files into " + install_to, id);
	}

	Dictionary manifest = PackageManager::_read_manifest();
	Dictionary exts = manifest.get("extensions", Dictionary());
	Dictionary rec;
	rec["name"] = p_entry.get("name", id);
	rec["version"] = p_entry.get("version", String());
	rec["install_to"] = install_to;
	rec["sha256"] = sha;
	rec["consent_given"] = p_entry.has("requires_user_consent");
	exts[id] = rec;
	manifest["extensions"] = exts;
	PackageManager::_write_manifest(manifest);
	return _result(OK, "Installed " + String(p_entry.get("name", id)) + ". Enable it in Project Settings > Plugins if it is a plugin.", id);
}

Dictionary ExtensionCatalog::remove_extension(const String &p_id) {
	if (!PackageManager::is_valid_name(p_id)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid extension id.", p_id);
	}
	Dictionary manifest = PackageManager::_read_manifest();
	Dictionary exts = manifest.get("extensions", Dictionary());
	if (!exts.has(p_id)) {
		return _result(ERR_DOES_NOT_EXIST, "This extension is not listed in packages.json.", p_id);
	}
	const String dir = String(Dictionary(exts[p_id]).get("install_to", String()));
	// The path comes from a file in the project: check it again before deleting anything.
	if (!is_valid_install_dir(dir)) {
		return _result(ERR_INVALID_DATA, "The install folder in packages.json is not valid.", p_id);
	}
	Ref<DirAccess> da = DirAccess::open(dir);
	if (da.is_valid()) {
		da->erase_contents_recursive();
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(dir));
	}
	exts.erase(p_id);
	manifest["extensions"] = exts;
	PackageManager::_write_manifest(manifest);
	return _result(OK, "Removed " + p_id + ".", p_id);
}

Array ExtensionCatalog::list_extensions() {
	Array out;
	Dictionary exts = PackageManager::_read_manifest().get("extensions", Dictionary());
	for (const Variant &k : exts.keys()) {
		Dictionary rec = exts[k];
		Dictionary e;
		e["id"] = k;
		e["name"] = rec.get("name", k);
		e["version"] = rec.get("version", String());
		e["install_to"] = rec.get("install_to", String());
		out.push_back(e);
	}
	return out;
}

void ExtensionCatalog::_bind_methods() {
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("is_allowed_download_url", "url"), &ExtensionCatalog::is_allowed_download_url);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("is_valid_install_dir", "dir"), &ExtensionCatalog::is_valid_install_dir);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("parse_index", "json"), &ExtensionCatalog::parse_index);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("parse_entry", "json"), &ExtensionCatalog::parse_entry);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("install_archive", "entry", "zip_path", "consent"), &ExtensionCatalog::install_archive);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("remove_extension", "id"), &ExtensionCatalog::remove_extension);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("list_extensions"), &ExtensionCatalog::list_extensions);
}

#endif // TOOLS_ENABLED
