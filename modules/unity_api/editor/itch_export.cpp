/**************************************************************************/
/*  itch_export.cpp                                                       */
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

#include "itch_export.h"

#include "extension_catalog.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "editor/settings/editor_settings.h"

const char *ItchExport::SETTING_TARGET = "godot_noa/itch/target";
const char *ItchExport::SETTING_VERSION = "godot_noa/itch/version";
const char *ItchExport::TOOL_ID = "butler";

static String record_file_override;

static const char *CHANNEL_SETTINGS[][3] = {
	{ "Windows", "godot_noa/itch/channel_windows", "windows" },
	{ "Linux", "godot_noa/itch/channel_linux", "linux" },
	{ "macOS", "godot_noa/itch/channel_macos", "osx" },
	{ "Web", "godot_noa/itch/channel_web", "html5" },
	{ "Android", "godot_noa/itch/channel_android", "android" },
};

void ItchExport::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::STRING, SETTING_TARGET), "");
	GLOBAL_DEF(PropertyInfo(Variant::STRING, SETTING_VERSION), "");
	for (const auto &c : CHANNEL_SETTINGS) {
		GLOBAL_DEF(PropertyInfo(Variant::STRING, c[1]), c[2]);
	}
}

static bool _is_name_char(char32_t c, bool p_allow_dot) {
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || (p_allow_dot && c == '.');
}

bool ItchExport::is_valid_target(const String &p_target) {
	if (p_target.length() > 100 || p_target.count("/") != 1) {
		return false;
	}
	const PackedStringArray parts = p_target.split("/");
	for (const String &part : parts) {
		if (part.is_empty() || part.begins_with("-")) {
			return false;
		}
		for (int i = 0; i < part.length(); i++) {
			if (!_is_name_char(part[i], false)) {
				return false;
			}
		}
	}
	return true;
}

bool ItchExport::is_valid_channel(const String &p_channel) {
	if (p_channel.is_empty() || p_channel.length() > 64 || p_channel.begins_with("-")) {
		return false;
	}
	for (int i = 0; i < p_channel.length(); i++) {
		if (!_is_name_char(p_channel[i], false)) {
			return false;
		}
	}
	return true;
}

bool ItchExport::is_valid_version(const String &p_version) {
	if (p_version.length() > 64 || p_version.begins_with("-") || p_version != p_version.strip_edges()) {
		return false;
	}
	for (int i = 0; i < p_version.length(); i++) {
		if (p_version[i] < 32 || p_version[i] == 127) {
			return false;
		}
	}
	return true;
}

String ItchExport::get_page_url(const String &p_target) {
	if (!is_valid_target(p_target)) {
		return String();
	}
	return "https://" + p_target.get_slice("/", 0) + ".itch.io/" + p_target.get_slice("/", 1);
}

String ItchExport::get_channel(const String &p_os) {
	for (const auto &c : CHANNEL_SETTINGS) {
		if (p_os == c[0]) {
			String channel = String(GLOBAL_GET(c[1])).strip_edges();
			return is_valid_channel(channel) ? channel : String(c[2]);
		}
	}
	return String();
}

static void _count_files(const String &p_dir, int &r_files, int64_t &r_bytes, bool &r_has_project_file, int p_depth) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null() || p_depth > 16) {
		return;
	}
	for (const String &f : da->get_files()) {
		r_files++;
		if (f == "project.godot") {
			r_has_project_file = true;
		}
		Ref<FileAccess> fa = FileAccess::open(p_dir.path_join(f), FileAccess::READ);
		if (fa.is_valid()) {
			r_bytes += int64_t(fa->get_length());
		}
	}
	for (const String &d : da->get_directories()) {
		_count_files(p_dir.path_join(d), r_files, r_bytes, r_has_project_file, p_depth + 1);
	}
}

Dictionary ItchExport::check_export(const String &p_export_file, const String &p_os, bool p_debug) {
	Dictionary r;
	r["error"] = ERR_INVALID_PARAMETER;
	r["message"] = "";
	r["source"] = "";
	r["files"] = 0;
	r["bytes"] = int64_t(0);
	if (get_channel(p_os).is_empty()) {
		r["message"] = "itch.io cannot take exports for " + p_os + ".";
		return r;
	}
	if (p_debug) {
		r["message"] = "The last " + p_os + " export is a debug export. Export it again as a release before it goes online.";
		return r;
	}
	if (p_export_file.is_empty() || p_export_file.begins_with("res://") || p_export_file.begins_with("user://")) {
		r["message"] = "The export of " + p_os + " is not in a normal folder on the computer.";
		return r;
	}
	const String dir = p_export_file.get_base_dir().simplify_path();
	if (!DirAccess::dir_exists_absolute(dir)) {
		r["message"] = "The export folder " + dir + " does not exist (any more).";
		return r;
	}
	String source = dir;
	if (p_os == "Web" && !FileAccess::exists(dir.path_join("index.html"))) {
		r["message"] = "itch.io needs a file called index.html in the export folder. Export the Web preset as index.html.";
		return r;
	}
	if (p_os == "Android" && p_export_file.get_extension().to_lower() == "aab") {
		r["message"] = "itch.io needs an APK. An Android app bundle (.aab) is only for Google Play.";
		return r;
	}
	if (p_os == "macOS" && p_export_file.get_extension().to_lower() == "zip" && FileAccess::exists(p_export_file)) {
		// The app is inside the zip; butler pushes the files inside it, itch.io's app unpacks nothing on its own.
		source = p_export_file;
	}
	int files = 0;
	int64_t bytes = 0;
	bool has_project_file = false;
	if (source == dir) {
		_count_files(dir, files, bytes, has_project_file, 0);
		if (has_project_file) {
			r["message"] = "The export folder " + dir + " contains a project.godot, so it looks like a project and not like a game. Nothing is uploaded from it.";
			return r;
		}
	} else {
		files = 1;
		Ref<FileAccess> fa = FileAccess::open(source, FileAccess::READ);
		bytes = fa.is_valid() ? int64_t(fa->get_length()) : 0;
	}
	if (files == 0) {
		r["message"] = "The export folder " + dir + " is empty.";
		return r;
	}
	r["error"] = OK;
	r["source"] = source;
	r["files"] = files;
	r["bytes"] = bytes;
	return r;
}

PackedStringArray ItchExport::make_push_args(const String &p_source, const String &p_target, const String &p_channel, const String &p_version, bool p_dry_run) {
	PackedStringArray args;
	if (p_source.is_empty() || p_source.begins_with("-") || !is_valid_target(p_target) || !is_valid_channel(p_channel) || !is_valid_version(p_version)) {
		return args;
	}
	args.push_back("push");
	// Linux and macOS programs keep their "executable" flag even when the export was made on Windows.
	args.push_back("--fix-permissions");
	if (p_dry_run) {
		args.push_back("--dry-run");
	}
	if (!p_version.is_empty()) {
		args.push_back("--userversion");
		args.push_back(p_version);
	}
	args.push_back(p_source);
	args.push_back(p_target + ":" + p_channel);
	return args;
}

String ItchExport::get_butler_version(const String &p_butler) {
	if (p_butler.is_empty()) {
		return String();
	}
	List<String> args;
	args.push_back("--version");
	String out;
	int code = -1;
	const Error err = OS::get_singleton()->execute(p_butler, args, &out, &code, true);
	out = out.strip_edges().get_slice("\n", 0).get_slice(",", 0).strip_edges();
	if (err != OK || code != 0 || !out.begins_with("v")) {
		return String();
	}
	return out;
}

String ItchExport::find_butler() {
	Vector<String> candidates;
	if (EditorSettings::get_singleton() && EditorSettings::get_singleton()->has_setting("export/godot_noa/butler_path")) {
		const String set = String(EditorSettings::get_singleton()->get("export/godot_noa/butler_path")).strip_edges();
		if (!set.is_empty()) {
			candidates.push_back(set);
		}
	}
	const bool windows = OS::get_singleton()->has_feature("windows");
	const String tool_file = ExtensionCatalog::find_tool_file(TOOL_ID, windows ? "butler.exe" : "butler", ExtensionCatalog::get_tools_dir());
	if (!tool_file.is_empty()) {
		candidates.push_back(tool_file);
	}
	candidates.push_back("butler");
	for (const String &c : candidates) {
		if (!get_butler_version(c).is_empty()) {
			return c;
		}
	}
	return String();
}

bool ItchExport::has_butler_login() {
	if (!OS::get_singleton()->get_environment("BUTLER_API_KEY").is_empty()) {
		return true;
	}
	String file;
	if (OS::get_singleton()->has_feature("windows")) {
		file = OS::get_singleton()->get_environment("USERPROFILE").path_join(".config/itch/butler_creds");
	} else if (OS::get_singleton()->has_feature("macos")) {
		file = OS::get_singleton()->get_environment("HOME").path_join("Library/Application Support/itch/butler_creds");
	} else {
		const String config = OS::get_singleton()->get_environment("XDG_CONFIG_HOME");
		file = (config.is_empty() ? OS::get_singleton()->get_environment("HOME").path_join(".config") : config).path_join("itch/butler_creds");
	}
	return FileAccess::exists(file);
}

static String _record_path() {
	if (!record_file_override.is_empty()) {
		return record_file_override;
	}
	return ProjectSettings::get_singleton()->get_project_data_path().path_join("godot_noa_itch_exports.json");
}

void ItchExport::set_record_file(const String &p_path) {
	record_file_override = p_path;
}

void ItchExport::record_export(const String &p_os, const String &p_export_file, bool p_debug) {
	if (get_channel(p_os).is_empty() || p_export_file.is_empty()) {
		return;
	}
	Dictionary all;
	{
		Ref<FileAccess> f = FileAccess::open(_record_path(), FileAccess::READ);
		if (f.is_valid()) {
			Variant v = JSON::parse_string(f->get_as_text());
			if (v.get_type() == Variant::DICTIONARY) {
				all = v;
			}
		}
	}
	Dictionary e;
	e["path"] = p_export_file;
	e["debug"] = p_debug;
	e["time"] = Time::get_singleton()->get_datetime_string_from_system(false, true);
	all[p_os] = e;
	DirAccess::make_dir_recursive_absolute(_record_path().get_base_dir());
	Ref<FileAccess> f = FileAccess::open(_record_path(), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(JSON::stringify(all, "\t"));
	}
}

Array ItchExport::get_recorded_exports() {
	Array out;
	Ref<FileAccess> f = FileAccess::open(_record_path(), FileAccess::READ);
	if (f.is_null()) {
		return out;
	}
	Variant v = JSON::parse_string(f->get_as_text());
	if (v.get_type() != Variant::DICTIONARY) {
		return out;
	}
	Dictionary all = v;
	for (const auto &c : CHANNEL_SETTINGS) {
		const String os = c[0];
		if (!all.has(os) || all[os].get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary e = all[os];
		Dictionary d;
		d["os"] = os;
		d["path"] = String(e.get("path", String()));
		d["debug"] = bool(e.get("debug", false));
		d["time"] = String(e.get("time", String()));
		out.push_back(d);
	}
	return out;
}

String ItchExport::redact(const String &p_text) {
	const String key = OS::get_singleton()->get_environment("BUTLER_API_KEY");
	if (key.length() < 8) {
		return p_text;
	}
	return p_text.replace(key, "***");
}

void ItchExport::_bind_methods() {
	ClassDB::bind_static_method("ItchExport", D_METHOD("is_valid_target", "target"), &ItchExport::is_valid_target);
	ClassDB::bind_static_method("ItchExport", D_METHOD("is_valid_channel", "channel"), &ItchExport::is_valid_channel);
	ClassDB::bind_static_method("ItchExport", D_METHOD("is_valid_version", "version"), &ItchExport::is_valid_version);
	ClassDB::bind_static_method("ItchExport", D_METHOD("get_page_url", "target"), &ItchExport::get_page_url);
	ClassDB::bind_static_method("ItchExport", D_METHOD("get_channel", "os"), &ItchExport::get_channel);
	ClassDB::bind_static_method("ItchExport", D_METHOD("check_export", "export_file", "os", "debug"), &ItchExport::check_export);
	ClassDB::bind_static_method("ItchExport", D_METHOD("make_push_args", "source", "target", "channel", "version", "dry_run"), &ItchExport::make_push_args);
	ClassDB::bind_static_method("ItchExport", D_METHOD("find_butler"), &ItchExport::find_butler);
	ClassDB::bind_static_method("ItchExport", D_METHOD("get_butler_version", "butler"), &ItchExport::get_butler_version);
	ClassDB::bind_static_method("ItchExport", D_METHOD("has_butler_login"), &ItchExport::has_butler_login);
	ClassDB::bind_static_method("ItchExport", D_METHOD("record_export", "os", "export_file", "debug"), &ItchExport::record_export);
	ClassDB::bind_static_method("ItchExport", D_METHOD("get_recorded_exports"), &ItchExport::get_recorded_exports);
	ClassDB::bind_static_method("ItchExport", D_METHOD("set_record_file", "path"), &ItchExport::set_record_file);
	ClassDB::bind_static_method("ItchExport", D_METHOD("redact", "text"), &ItchExport::redact);
}

#endif // TOOLS_ENABLED
