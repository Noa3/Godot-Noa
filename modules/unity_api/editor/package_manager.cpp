/**************************************************************************/
/*  package_manager.cpp                                                   */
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

#include "package_manager.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"

String PackageManager::_manifest_path() {
	return "res://packages.json";
}

Dictionary PackageManager::_read_manifest() {
	Dictionary manifest;
	if (FileAccess::exists(_manifest_path())) {
		const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(_manifest_path()));
		if (parsed.get_type() == Variant::DICTIONARY) {
			manifest = parsed;
		}
	}
	if (!manifest.has("dependencies")) {
		manifest["dependencies"] = Dictionary();
	}
	return manifest;
}

Error PackageManager::_write_manifest(const Dictionary &p_manifest) {
	Dictionary deps = p_manifest["dependencies"];
	if (deps.is_empty() && !FileAccess::exists(_manifest_path())) {
		return OK;
	}
	Ref<FileAccess> f = FileAccess::open(_manifest_path(), FileAccess::WRITE);
	ERR_FAIL_COND_V_MSG(f.is_null(), ERR_CANT_CREATE, "Could not write packages.json.");
	f->store_string(JSON::stringify(p_manifest, "\t", true) + "\n");
	return OK;
}

Dictionary PackageManager::_result(Error p_error, const String &p_message, const String &p_name) {
	Dictionary d;
	d["error"] = (int)p_error;
	d["message"] = p_message;
	d["name"] = p_name;
	return d;
}

// Name, display name and version of a package folder: package.json first, then plugin.cfg.
Dictionary PackageManager::_package_info(const String &p_dir) {
	Dictionary info;
	info["name"] = p_dir.trim_suffix("/").get_file();
	info["display_name"] = info["name"];
	info["version"] = "";
	if (FileAccess::exists(p_dir.path_join("package.json"))) {
		const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(p_dir.path_join("package.json")));
		if (parsed.get_type() == Variant::DICTIONARY) {
			Dictionary pj = parsed;
			if (pj.has("name")) {
				info["name"] = String(pj["name"]);
				info["display_name"] = String(pj.get("displayName", pj["name"]));
			}
			info["version"] = String(pj.get("version", ""));
			return info;
		}
	}
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	if (cfg->load(p_dir.path_join("plugin.cfg")) == OK) {
		info["display_name"] = String(cfg->get_value("plugin", "name", info["name"]));
		info["version"] = String(cfg->get_value("plugin", "version", ""));
	}
	return info;
}

String PackageManager::_temp_dir() {
	const String dir = OS::get_singleton()->get_cache_path().path_join("godot_noa_packages_" + itos(Time::get_singleton()->get_ticks_usec()));
	DirAccess::make_dir_recursive_absolute(dir);
	return dir;
}

Error PackageManager::_run_git(const Vector<String> &p_args, String *r_output) {
	List<String> args;
	for (const String &a : p_args) {
		args.push_back(a);
	}
	String output;
	int exit_code = -1;
	const Error err = OS::get_singleton()->execute("git", args, &output, &exit_code, true);
	if (r_output) {
		*r_output = output.strip_edges();
	}
	if (err != OK) {
		if (r_output) {
			*r_output = "Could not run git. Is it installed and in the PATH?";
		}
		return ERR_UNAVAILABLE;
	}
	return exit_code == 0 ? OK : FAILED;
}

String PackageManager::_name_from_url(const String &p_url) {
	String name = p_url.trim_suffix("/").trim_suffix(".git");
	name = name.get_file();
	if (name.contains(":")) {
		name = name.get_slice(":", name.get_slice_count(":") - 1).get_file();
	}
	return name.validate_filename();
}

// Clones into a temporary folder and removes the .git folder. r_dir is the folder with the files.
Dictionary PackageManager::_clone(const String &p_url, const String &p_ref, const String &p_rev, String &r_dir, String &r_rev) {
	const String tmp = _temp_dir();
	r_dir = tmp.path_join("repo");
	Vector<String> args;
	args.push_back("clone");
	if (p_rev.is_empty()) {
		args.push_back("--depth");
		args.push_back("1");
		if (!p_ref.is_empty()) {
			args.push_back("--branch");
			args.push_back(p_ref);
		}
	}
	args.push_back(p_url);
	args.push_back(r_dir);
	String output;
	Error err = _run_git(args, &output);
	if (err != OK) {
		return _result(err, "git clone failed: " + output);
	}
	if (!p_rev.is_empty()) {
		Vector<String> co;
		co.push_back("-C");
		co.push_back(r_dir);
		co.push_back("checkout");
		co.push_back(p_rev);
		err = _run_git(co, &output);
		if (err != OK) {
			return _result(err, "git checkout failed: " + output);
		}
	}
	Vector<String> rp;
	rp.push_back("-C");
	rp.push_back(r_dir);
	rp.push_back("rev-parse");
	rp.push_back("HEAD");
	_run_git(rp, &r_rev);
	Ref<DirAccess> da = DirAccess::open(r_dir.path_join(".git"));
	if (da.is_valid()) {
		da->erase_contents_recursive();
		DirAccess::remove_absolute(r_dir.path_join(".git"));
	}
	return _result(OK, "");
}

// Copies a folder into res://packages/<name> (replacing an older copy) and records it in packages.json.
Dictionary PackageManager::_install_dir(const String &p_source_dir, const String &p_name_hint, Dictionary p_entry) {
	Dictionary info = _package_info(p_source_dir);
	String name = String(info["name"]);
	if (name.is_empty() || name == p_source_dir.trim_suffix("/").get_file()) {
		// No name in the package itself: use the hint (e.g. the repository name).
		if (!p_name_hint.is_empty()) {
			name = p_name_hint;
		}
	}
	name = name.validate_filename();
	ERR_FAIL_COND_V(name.is_empty(), _result(ERR_INVALID_DATA, "Could not find a name for the package."));

	const String target = get_packages_dir().path_join(name);
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(get_packages_dir()));
	Ref<DirAccess> target_da = DirAccess::open(target);
	if (target_da.is_valid()) {
		target_da->erase_contents_recursive();
	} else {
		DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(target));
	}
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	const Error err = da->copy_dir(p_source_dir, ProjectSettings::get_singleton()->globalize_path(target));
	if (err != OK) {
		return _result(err, "Could not copy the package files.", name);
	}

	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	p_entry["version"] = String(_package_info(target)["version"]);
	deps[name] = p_entry;
	manifest["dependencies"] = deps;
	_write_manifest(manifest);
	return _result(OK, "Installed " + name + ".", name);
}

Dictionary PackageManager::add_from_git(const String &p_url, const String &p_ref) {
	ERR_FAIL_COND_V(p_url.strip_edges().is_empty(), _result(ERR_INVALID_PARAMETER, "No Git address given."));
	String dir, rev;
	Dictionary res = _clone(p_url.strip_edges(), p_ref, String(), dir, rev);
	if (int(res["error"]) != OK) {
		return res;
	}
	Dictionary entry;
	entry["source"] = "git";
	entry["url"] = p_url.strip_edges();
	if (!p_ref.is_empty()) {
		entry["ref"] = p_ref;
	}
	entry["rev"] = rev;
	return _install_dir(dir, _name_from_url(p_url), entry);
}

Dictionary PackageManager::add_from_folder(const String &p_folder) {
	const String folder = ProjectSettings::get_singleton()->globalize_path(p_folder);
	ERR_FAIL_COND_V(!DirAccess::dir_exists_absolute(folder), _result(ERR_FILE_NOT_FOUND, "Folder not found: " + p_folder));
	Dictionary entry;
	entry["source"] = "folder";
	entry["path"] = folder;
	return _install_dir(folder, folder.trim_suffix("/").get_file(), entry);
}

Dictionary PackageManager::update(const String &p_name) {
	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	if (!deps.has(p_name)) {
		return _result(ERR_DOES_NOT_EXIST, "Package is not listed in packages.json.", p_name);
	}
	Dictionary entry = deps[p_name];
	const String source = entry.get("source", "");
	if (source == "git") {
		String dir, rev;
		Dictionary res = _clone(entry["url"], entry.get("ref", ""), String(), dir, rev);
		if (int(res["error"]) != OK) {
			return res;
		}
		if (rev == String(entry.get("rev", "")) && DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(get_packages_dir().path_join(p_name)))) {
			return _result(OK, p_name + " is up to date.", p_name);
		}
		entry["rev"] = rev;
		return _install_dir(dir, p_name, entry);
	}
	if (source == "folder") {
		return add_from_folder(entry["path"]);
	}
	return _result(ERR_UNAVAILABLE, "This package has no source to update from.", p_name);
}

Dictionary PackageManager::remove(const String &p_name) {
	ERR_FAIL_COND_V(p_name.is_empty() || p_name.contains("/") || p_name.contains(".."), _result(ERR_INVALID_PARAMETER, "Invalid package name."));
	const String listed_dir = get_packages_dir().path_join(p_name);
	const String addon_dir = String("res://addons").path_join(p_name);
	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	String dir;
	if (deps.has(p_name) && DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(listed_dir))) {
		dir = listed_dir;
	} else if (DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(addon_dir))) {
		dir = addon_dir;
	}
	if (dir.is_empty() && !deps.has(p_name)) {
		return _result(ERR_DOES_NOT_EXIST, "Package not found.", p_name);
	}
	if (!dir.is_empty()) {
		Ref<DirAccess> da = DirAccess::open(dir);
		ERR_FAIL_COND_V(da.is_null(), _result(ERR_CANT_OPEN, "Could not open the package folder.", p_name));
		da->erase_contents_recursive();
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(dir));
	}
	deps.erase(p_name);
	manifest["dependencies"] = deps;
	_write_manifest(manifest);
	return _result(OK, "Removed " + p_name + ".", p_name);
}

Dictionary PackageManager::restore() {
	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	int restored = 0;
	String failures;
	for (const KeyValue<Variant, Variant> &kv : deps) {
		const String name = kv.key;
		if (DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(get_packages_dir().path_join(name)))) {
			continue;
		}
		Dictionary entry = kv.value;
		Dictionary res;
		if (String(entry.get("source", "")) == "git") {
			String dir, rev;
			res = _clone(entry["url"], entry.get("ref", ""), entry.get("rev", ""), dir, rev);
			if (int(res["error"]) == OK) {
				res = _install_dir(dir, name, entry);
			}
		} else if (String(entry.get("source", "")) == "folder") {
			res = add_from_folder(entry["path"]);
		} else {
			continue;
		}
		if (int(res["error"]) == OK) {
			restored++;
		} else {
			failures += name + ": " + String(res["message"]) + "\n";
		}
	}
	if (!failures.is_empty()) {
		return _result(FAILED, failures.strip_edges());
	}
	return _result(OK, vformat("Restored %d package(s).", restored));
}

Array PackageManager::list_installed() {
	Array out;
	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	HashSet<String> seen;
	for (const KeyValue<Variant, Variant> &kv : deps) {
		const String name = kv.key;
		Dictionary entry = kv.value;
		const String dir = get_packages_dir().path_join(name);
		const bool installed = DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(dir));
		Dictionary info = installed ? _package_info(dir) : Dictionary();
		Dictionary row;
		row["name"] = name;
		row["display_name"] = installed ? String(info["display_name"]) : name;
		row["version"] = installed ? String(info["version"]) : String(entry.get("version", ""));
		row["source"] = entry.get("source", "");
		row["path"] = dir;
		row["url"] = entry.get("url", entry.get("path", ""));
		row["ref"] = entry.get("ref", "");
		row["installed"] = installed;
		out.push_back(row);
		seen.insert(name);
	}
	// Plugins that are not managed here (Asset Library, copied by hand).
	Ref<DirAccess> da = DirAccess::open("res://addons");
	if (da.is_valid()) {
		for (const String &d : da->get_directories()) {
			if (seen.has(d) || d.begins_with(".")) {
				continue;
			}
			const String dir = String("res://addons").path_join(d);
			Dictionary info = _package_info(dir);
			Dictionary row;
			row["name"] = d;
			row["display_name"] = String(info["display_name"]);
			row["version"] = String(info["version"]);
			row["source"] = "addon";
			row["path"] = dir;
			row["url"] = "";
			row["ref"] = "";
			row["installed"] = true;
			out.push_back(row);
		}
	}
	return out;
}

void PackageManager::_bind_methods() {
	ClassDB::bind_static_method("PackageManager", D_METHOD("list_installed"), &PackageManager::list_installed);
	ClassDB::bind_static_method("PackageManager", D_METHOD("add_from_git", "url", "ref"), &PackageManager::add_from_git, DEFVAL(String()));
	ClassDB::bind_static_method("PackageManager", D_METHOD("add_from_folder", "folder"), &PackageManager::add_from_folder);
	ClassDB::bind_static_method("PackageManager", D_METHOD("update", "name"), &PackageManager::update);
	ClassDB::bind_static_method("PackageManager", D_METHOD("remove", "name"), &PackageManager::remove);
	ClassDB::bind_static_method("PackageManager", D_METHOD("restore"), &PackageManager::restore);
}

#endif // TOOLS_ENABLED
