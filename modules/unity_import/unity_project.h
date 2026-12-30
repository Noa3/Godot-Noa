/**************************************************************************/
/*  unity_project.h                                                       */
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

#pragma once

#include "core/os/mutex.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/variant/dictionary.h"

// GUID database of a Unity project that was copied to res:// (built from the ".meta" files).
class UnityProject {
	static Mutex mutex;
	static HashMap<String, String> guid_to_path;
	static HashMap<String, Dictionary> meta_cache;
	static bool scanned;
	static uint64_t last_scan_msec;

	static void _scan_dir(const String &p_dir);

public:
	// Tests: guid -> path entries that take precedence over the scanned project.
	static HashMap<String, String> test_paths;
	static const char *BUILTIN_EXTRA_GUID; // Unity's built-in "Library/unity default resources" GUID.

	// Forces a rescan on the next lookup.
	static void invalidate();
	// Returns the res:// path of the asset with this GUID, or an empty string.
	static String get_path(const String &p_guid);
	// Parsed ".meta" file of an asset (cached).
	static Dictionary get_meta(const String &p_asset_path);
	// Name of a sub asset (e.g. a mesh inside an FBX) from the importer's name tables.
	static String get_sub_asset_name(const String &p_asset_path, int64_t p_file_id);

	// Detection and conversion of a whole Unity project folder (filesystem paths, not res://).
	static bool is_unity_project(const String &p_dir);
	static void move_generated_project_files(const String &p_dir);
	static Error prepare_godot_project(const String &p_dir);
	// Folder with the UnityEngine compatibility sources (UnityEngine.Core, UnityEngine.Godot): the environment
	// variable GODOTN_UNITY_COMPAT, or "unity_compat" next to the editor or one folder above it. Empty if not found.
	static String find_compat_dir();
	// Copies the compatibility sources to addons/unity_compat and writes the project's .csproj; returns false if the
	// sources were not found (the scripts then stay unattached and the report says so).
	static bool setup_csharp(const String &p_dir, const String &p_project_name);
	// The preprocessor symbols a Unity player build of that editor version defines (UNITY_2022_3_OR_NEWER, UNITY_STANDALONE ...),
	// as a semicolon separated list for the project file. Scripts select code by them (#if UNITY_6000_0_OR_NEWER).
	static String define_constants(const String &p_unity_version);
	static bool has_scripts(const String &p_dir);
	// Markdown section that names what happens to each package of Packages/manifest.json (filesystem path).
	// r_wanted receives the catalog ids of packages the project needs (for packages.wanted.json).
	static String build_package_report(const String &p_dir, Vector<String> *r_wanted = nullptr);
};
