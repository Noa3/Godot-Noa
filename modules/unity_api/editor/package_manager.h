/**************************************************************************/
/*  package_manager.h                                                     */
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

#ifdef TOOLS_ENABLED

#include "core/object/object.h"
#include "core/variant/dictionary.h"

// Project packages, like the package manifest of other engines: res://packages.json lists the
// packages a project uses and where they come from (a Git address or a folder); each package is
// installed in res://packages/<name>. Packages that came from the Asset Library or were copied into
// res://addons are listed too, with their version, and can be removed.
//
// Every call returns a Dictionary with "error" (an Error code), "message" and, where it fits, "name".
class PackageManager : public Object {
	GDCLASS(PackageManager, Object);
	friend class ExtensionCatalog;
	friend class PackageLock;
	friend class PackageRestorer;
	friend class ProjectShare;

	static String _manifest_path();
	static Dictionary _read_manifest();
	static Error _write_manifest(const Dictionary &p_manifest);
	static Dictionary _package_info(const String &p_dir);
	static String _temp_dir();
	static String _extension_id_for_addon(const String &p_name);
	static Error _run_git(const Vector<String> &p_args, String *r_output = nullptr);
	static Dictionary _result(Error p_error, const String &p_message, const String &p_name = String());
	static String _name_from_url(const String &p_url);
	static Dictionary _install_dir(const String &p_source_dir, const String &p_name_hint, Dictionary p_entry);
	static Dictionary _clone(const String &p_url, const String &p_ref, const String &p_rev, String &r_dir, String &r_rev);

protected:
	static void _bind_methods();

public:
	static String get_packages_dir() { return "res://packages"; }

	static bool is_valid_name(const String &p_name);
	static bool is_valid_ref(const String &p_ref);
	static bool is_allowed_git_source(const String &p_url);

	// Entries: name, display_name, version, source ("git", "folder" or "addon"), path, url, ref, installed.
	static Array list_installed();
	static Dictionary add_from_git(const String &p_url, const String &p_ref = String());
	static Dictionary add_from_folder(const String &p_folder);
	// Fetches a git package again; "message" says whether it changed.
	static Dictionary update(const String &p_name);
	static Dictionary remove(const String &p_name);
	// Installs the packages of packages.json that are missing, e.g. after cloning the project.
	static Dictionary restore();

	// Git and installed packages. A package folder that the package manager creates gets a .gitignore with "*", so
	// Git skips the unchanged package (it can always be loaded again from packages.json). The project setting
	// godot_noa/packages/keep_in_git (default off) turns that off for new packages; a package whose entry says
	// "no_redistribute" (its license forbids passing it on) is ignored in any case. Folders that already
	// exist are left as they are.
	static bool keep_in_git();
	static void protect_from_git(const String &p_res_dir, bool p_force_ignore = false);
	// SHA-256 over the names and file hashes of a folder (the root .gitignore is left out).
	static String tree_hash(const String &p_res_dir);
	// Ids (package names and extension ids) whose folder differs from what was installed and that were not
	// taken over; such changes stay out of Git, so the dialog warns about them.
	static PackedStringArray get_modified();
	// "Take over": removes the .gitignore so that the package is committed like own code, and remembers that.
	static Dictionary adopt(const String &p_name);
};

#endif // TOOLS_ENABLED
