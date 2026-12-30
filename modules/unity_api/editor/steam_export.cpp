/**************************************************************************/
/*  steam_export.cpp                                                      */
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

#include "steam_export.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"

const char *SteamExport::SETTING_ENABLED = "godot_noa/steam/create_build_scripts";
const char *SteamExport::SETTING_APP_ID = "godot_noa/steam/app_id";
const char *SteamExport::SETTING_DEPOT_ID = "godot_noa/steam/depot_id";

void SteamExport::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, SETTING_ENABLED), false);
	GLOBAL_DEF(PropertyInfo(Variant::STRING, SETTING_APP_ID), "");
	GLOBAL_DEF(PropertyInfo(Variant::STRING, SETTING_DEPOT_ID), "");
}

bool SteamExport::is_valid_id(const String &p_id) {
	if (p_id.is_empty() || p_id.length() > 10 || p_id == "0") {
		return false;
	}
	for (int i = 0; i < p_id.length(); i++) {
		if (p_id[i] < '0' || p_id[i] > '9') {
			return false;
		}
	}
	return !p_id.begins_with("0");
}

// A folder name is written into a script file between quotes: refuse anything that could end the quote
// or start a new line.
bool SteamExport::is_safe_folder_name(const String &p_name) {
	if (p_name.is_empty() || p_name.length() > 200) {
		return false;
	}
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		if (c < 32 || c == '"' || c == '\\' || c == '{' || c == '}') {
			return false;
		}
	}
	return true;
}

String SteamExport::make_app_build_script(const String &p_app_id, const String &p_depot_id, const String &p_content_folder) {
	String s;
	s += "\"AppBuild\"\n{\n";
	s += "\t\"AppID\" \"" + p_app_id + "\"\n";
	s += "\t\"Desc\" \"Godot export\"\n";
	s += "\t\"BuildOutput\" \"output/\"\n";
	s += "\t\"ContentRoot\" \"../" + p_content_folder + "/\"\n";
	s += "\t\"Depots\"\n\t{\n";
	s += "\t\t\"" + p_depot_id + "\"\n\t\t{\n";
	s += "\t\t\t\"FileMapping\"\n\t\t\t{\n";
	s += "\t\t\t\t\"LocalPath\" \"*\"\n";
	s += "\t\t\t\t\"DepotPath\" \".\"\n";
	s += "\t\t\t\t\"recursive\" \"1\"\n";
	s += "\t\t\t}\n\t\t}\n\t}\n}\n";
	return s;
}

String SteamExport::make_readme(const String &p_app_id) {
	String s;
	s += "Steam upload of this export\n\n";
	s += "1. Install the SteamCMD tool from Valve.\n";
	s += "2. Run, with your own Steamworks account:\n\n";
	s += "   steamcmd +login <your account name> +run_app_build \"<full path to>/app_build_" + p_app_id + ".vdf\" +quit\n\n";
	s += "SteamCMD asks for your password and Steam Guard code itself. No account name, password or\n";
	s += "token is stored in this folder or in your Godot project; do not add any.\n";
	return s;
}

Dictionary SteamExport::write_files(const String &p_export_file, bool p_debug) {
	Dictionary result;
	result["error"] = OK;
	result["message"] = "";
	const String app_id = String(GLOBAL_GET(SETTING_APP_ID)).strip_edges();
	String depot_id = String(GLOBAL_GET(SETTING_DEPOT_ID)).strip_edges();
	if (!is_valid_id(app_id)) {
		result["error"] = ERR_INVALID_PARAMETER;
		result["message"] = "The Steam app ID is missing or not a number.";
		return result;
	}
	if (depot_id.is_empty()) {
		// Valve's usual numbering: the first depot of an app is the app ID + 1.
		depot_id = itos(app_id.to_int() + 1);
	}
	if (!is_valid_id(depot_id)) {
		result["error"] = ERR_INVALID_PARAMETER;
		result["message"] = "The Steam depot ID is not a number.";
		return result;
	}
	const String export_dir = p_export_file.get_base_dir().simplify_path();
	const String folder = export_dir.get_file();
	if (export_dir.begins_with("res://") || !is_safe_folder_name(folder)) {
		result["error"] = ERR_INVALID_PARAMETER;
		result["message"] = "The export folder is inside the project or has a name that cannot be used in a Steam script.";
		return result;
	}
	const String scripts_dir = export_dir.get_base_dir().path_join("steam_build");
	Error err = DirAccess::make_dir_recursive_absolute(scripts_dir);
	if (err != OK) {
		result["error"] = err;
		result["message"] = "Could not create " + scripts_dir;
		return result;
	}
	struct Out {
		String path;
		String text;
	} outs[] = {
		{ scripts_dir.path_join("app_build_" + app_id + ".vdf"), make_app_build_script(app_id, depot_id, folder) },
		{ scripts_dir.path_join("README.txt"), make_readme(app_id) },
	};
	for (const Out &o : outs) {
		Ref<FileAccess> f = FileAccess::open(o.path, FileAccess::WRITE);
		if (f.is_null()) {
			result["error"] = ERR_CANT_CREATE;
			result["message"] = "Could not write " + o.path;
			return result;
		}
		f->store_string(o.text);
	}
	// Outside Steam a game only finds its app ID in this file. Release builds started by Steam do not need it.
	if (p_debug) {
		Ref<FileAccess> f = FileAccess::open(export_dir.path_join("steam_appid.txt"), FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(app_id + "\n");
		}
	}
	result["message"] = "Steam build scripts written to " + scripts_dir;
	return result;
}

void SteamExport::_bind_methods() {
	ClassDB::bind_static_method("SteamExport", D_METHOD("is_valid_id", "id"), &SteamExport::is_valid_id);
	ClassDB::bind_static_method("SteamExport", D_METHOD("is_safe_folder_name", "name"), &SteamExport::is_safe_folder_name);
	ClassDB::bind_static_method("SteamExport", D_METHOD("make_app_build_script", "app_id", "depot_id", "content_folder"), &SteamExport::make_app_build_script);
	ClassDB::bind_static_method("SteamExport", D_METHOD("write_files", "export_file", "debug"), &SteamExport::write_files);
}

#endif // TOOLS_ENABLED
