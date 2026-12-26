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

#include "extension_catalog.h"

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
	Dictionary exts = p_manifest.get("extensions", Dictionary());
	if (deps.is_empty() && exts.is_empty() && !FileAccess::exists(_manifest_path())) {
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

// Package names become folder names below res://packages and res://addons: letters, digits, dot,
// underscore and dash only, no leading dot or dash, so they can never leave those folders.
bool PackageManager::is_valid_name(const String &p_name) {
	if (p_name.is_empty() || p_name.length() > 64 || p_name.begins_with(".") || p_name.begins_with("-") || p_name.contains("..")) {
		return false;
	}
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
		if (!ok) {
			return false;
		}
	}
	return true;
}

// Only https, ssh (also the scp-like git@host:path form) and existing local folders are accepted as Git sources.
// Everything else (http, git://, ext::, file transports with options, a leading dash that git would read as an option) is refused.
bool PackageManager::is_allowed_git_source(const String &p_url) {
	const String url = p_url.strip_edges();
	if (url.is_empty() || url.begins_with("-") || url.contains("\n") || url.contains("\r") || url.contains("\t")) {
		return false;
	}
	// A local folder is passed to git as a separate argument after "--", so spaces in its path are harmless.
	if (url.is_absolute_path() && !url.begins_with("res://") && !url.begins_with("user://")) {
		return DirAccess::dir_exists_absolute(url);
	}
	if (url.contains("::") || url.contains(" ")) {
		return false;
	}
	if (url.begins_with("https://") || url.begins_with("ssh://")) {
		return url.find("/", url.find("://") + 3) > 0;
	}
	// scp-like address: user@host:path
	const int at = url.find("@");
	const int colon = url.find(":");
	return at > 0 && colon > at + 1 && colon < url.length() - 1 && !url.contains("//");
}

// A branch or tag name: no leading dash, no characters that git or a shell could read specially.
bool PackageManager::is_valid_ref(const String &p_ref) {
	if (p_ref.is_empty()) {
		return true;
	}
	if (p_ref.length() > 100 || p_ref.begins_with("-") || p_ref.contains("..")) {
		return false;
	}
	for (int i = 0; i < p_ref.length(); i++) {
		const char32_t c = p_ref[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' || c == '/';
		if (!ok) {
			return false;
		}
	}
	return true;
}

static bool _is_commit_id(const String &p_rev) {
	if (p_rev.length() < 7 || p_rev.length() > 64) {
		return false;
	}
	for (int i = 0; i < p_rev.length(); i++) {
		const char32_t c = p_rev[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
			return false;
		}
	}
	return true;
}

// Removes symbolic links below a folder, so that a package cannot pull in files from outside of itself.
static void _strip_links(const String &p_dir) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String n = da->get_next();
	Vector<String> links, dirs;
	while (!n.is_empty()) {
		if (n != "." && n != "..") {
			if (da->is_link(n)) {
				links.push_back(n);
			} else if (da->current_is_dir()) {
				dirs.push_back(n);
			}
		}
		n = da->get_next();
	}
	da->list_dir_end();
	for (const String &l : links) {
		DirAccess::remove_absolute(p_dir.path_join(l));
	}
	for (const String &d : dirs) {
		_strip_links(p_dir.path_join(d));
	}
}

String PackageManager::_name_from_url(const String &p_url) {
	String name = p_url.trim_suffix("/").trim_suffix(".git");
	name = name.get_file();
	if (name.contains(":")) {
		name = name.get_slice(":", name.get_slice_count(":") - 1).get_file();
	}
	return is_valid_name(name) ? name : String();
}

// Clones into a temporary folder and removes the .git folder. r_dir is the folder with the files.
Dictionary PackageManager::_clone(const String &p_url, const String &p_ref, const String &p_rev, String &r_dir, String &r_rev) {
	const String tmp = _temp_dir();
	r_dir = tmp.path_join("repo");
	if (!is_allowed_git_source(p_url)) {
		return _result(ERR_INVALID_PARAMETER, "This address is not allowed. Use https://, ssh:// or git@host:path, or a local folder.");
	}
	if (!is_valid_ref(p_ref)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid branch or tag name.");
	}
	if (!p_rev.is_empty() && !_is_commit_id(p_rev)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid commit id in packages.json.");
	}
	// Never ask for credentials on a terminal the editor cannot show.
	OS::get_singleton()->set_environment("GIT_TERMINAL_PROMPT", "0");
	Vector<String> args;
	// No transport helpers (ext::), no templates (and so no hooks), no submodules: only the files of the repository.
	args.push_back("-c");
	args.push_back("protocol.ext.allow=never");
	args.push_back("clone");
	args.push_back("--template=");
	if (p_rev.is_empty()) {
		args.push_back("--depth");
		args.push_back("1");
		if (!p_ref.is_empty()) {
			args.push_back("--branch");
			args.push_back(p_ref);
		}
	}
	args.push_back("--");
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
		co.push_back("--detach");
		co.push_back(p_rev);
		co.push_back("--");
		err = _run_git(co, &output);
		if (err != OK) {
			return _result(err, "git checkout failed: " + output);
		}
	}
	_strip_links(r_dir);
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
	if (!is_valid_name(name)) {
		// The package's own name is not usable as a folder name: fall back to the hint.
		name = p_name_hint;
	}
	if (!is_valid_name(name)) {
		return _result(ERR_INVALID_DATA, "The package name is empty or contains characters that are not allowed (letters, digits, . _ - only).");
	}

	const String target = get_packages_dir().path_join(name);
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(get_packages_dir()));
	Ref<DirAccess> target_da = DirAccess::open(target);
	// An update keeps what the folder had: no .gitignore stays none (and a taken-over package stays taken over).
	const bool existed = target_da.is_valid();
	const bool had_ignore = existed && FileAccess::exists(target.path_join(".gitignore"));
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
	if (!existed || had_ignore) {
		protect_from_git(target, had_ignore);
	}
	const Dictionary old_entry = deps.get(name, Dictionary());
	if (bool(old_entry.get("adopted", false))) {
		p_entry["adopted"] = true;
	}
	p_entry["tree_hash"] = tree_hash(target);
	deps[name] = p_entry;
	manifest["dependencies"] = deps;
	_write_manifest(manifest);
	return _result(OK, "Installed " + name + ".", name);
}

Dictionary PackageManager::add_from_git(const String &p_url, const String &p_ref) {
	if (p_url.strip_edges().is_empty()) {
		return _result(ERR_INVALID_PARAMETER, "No Git address given.");
	}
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
	if (!DirAccess::dir_exists_absolute(folder)) {
		return _result(ERR_FILE_NOT_FOUND, "Folder not found: " + p_folder);
	}
	Dictionary entry;
	entry["source"] = "folder";
	entry["path"] = folder;
	return _install_dir(folder, folder.trim_suffix("/").get_file(), entry);
}

Dictionary PackageManager::update(const String &p_name) {
	if (!is_valid_name(p_name)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid package name.");
	}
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

// Finds the extension record (packages.json > extensions) whose install folder is res://addons/<name>.
String PackageManager::_extension_id_for_addon(const String &p_name) {
	Dictionary exts = _read_manifest().get("extensions", Dictionary());
	const String dir = String("res://addons").path_join(p_name);
	for (const Variant &k : exts.keys()) {
		if (String(Dictionary(exts[k]).get("install_to", String())).trim_suffix("/") == dir) {
			return k;
		}
	}
	return String();
}

// Only removes what the package manager installed itself: packages of packages.json (res://packages)
// and extensions installed from a catalog. Folders in res://addons that were copied by hand or came
// from the Asset Library are never touched.
Dictionary PackageManager::remove(const String &p_name) {
	if (!is_valid_name(p_name)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid package name.");
	}
	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	if (!deps.has(p_name)) {
		const String ext_id = _extension_id_for_addon(p_name);
		if (!ext_id.is_empty()) {
			return ExtensionCatalog::remove_extension(ext_id);
		}
		if (DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(String("res://addons").path_join(p_name)))) {
			return _result(ERR_UNAUTHORIZED, "\"" + p_name + "\" was not installed by the package manager, so it is not removed. Delete the folder yourself if you want it gone.", p_name);
		}
		return _result(ERR_DOES_NOT_EXIST, "Package not found.", p_name);
	}
	const String dir = get_packages_dir().path_join(p_name);
	if (DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(dir))) {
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

bool PackageManager::keep_in_git() {
	return bool(ProjectSettings::get_singleton()->get_setting("godot_noa/packages/keep_in_git", false));
}

void PackageManager::protect_from_git(const String &p_res_dir, bool p_force_ignore) {
	if (keep_in_git() && !p_force_ignore) {
		return;
	}
	Ref<FileAccess> f = FileAccess::open(p_res_dir.path_join(".gitignore"), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string("# Written by the Godot-Noa package manager: this package is loaded again from packages.json.\n# Delete this file (Package Manager > Take Over) to commit the package like your own code.\n*\n");
	}
}

static void _collect_files(const String &p_dir, const String &p_rel, Vector<String> &r_files) {
	Ref<DirAccess> da = DirAccess::open(p_dir.path_join(p_rel));
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	for (String n = da->get_next(); !n.is_empty(); n = da->get_next()) {
		if (n == "." || n == "..") {
			continue;
		}
		const String rel = p_rel.is_empty() ? n : p_rel.path_join(n);
		if (da->current_is_dir()) {
			_collect_files(p_dir, rel, r_files);
		} else if (rel != ".gitignore") {
			r_files.push_back(rel);
		}
	}
	da->list_dir_end();
}

String PackageManager::tree_hash(const String &p_res_dir) {
	Vector<String> files;
	_collect_files(p_res_dir, String(), files);
	files.sort();
	String all;
	for (const String &rel : files) {
		all += rel + String::chr(0) + FileAccess::get_sha256(p_res_dir.path_join(rel)) + "\n";
	}
	return all.sha256_text();
}

// The folder and the record of a package or an extension, from packages.json.
static bool _record_for(Dictionary &p_manifest, const String &p_id, Dictionary &r_record, String &r_folder, bool &r_is_ext) {
	Dictionary deps = p_manifest.get("dependencies", Dictionary());
	Dictionary exts = p_manifest.get("extensions", Dictionary());
	if (deps.has(p_id) && deps[p_id].get_type() == Variant::DICTIONARY) {
		r_record = deps[p_id];
		r_folder = PackageManager::get_packages_dir().path_join(p_id);
		r_is_ext = false;
		return true;
	}
	if (exts.has(p_id) && exts[p_id].get_type() == Variant::DICTIONARY) {
		r_record = exts[p_id];
		r_folder = String(r_record.get("install_to", String()));
		r_is_ext = true;
		return true;
	}
	return false;
}

PackedStringArray PackageManager::get_modified() {
	PackedStringArray out;
	Dictionary manifest = _read_manifest();
	Vector<String> ids;
	for (const String key : { "dependencies", "extensions" }) {
		Dictionary d = manifest.get(key, Dictionary());
		for (const KeyValue<Variant, Variant> &kv : d) {
			ids.push_back(kv.key);
		}
	}
	for (const String &id : ids) {
		Dictionary rec;
		String folder;
		bool is_ext;
		if (!is_valid_name(id) || !_record_for(manifest, id, rec, folder, is_ext)) {
			continue;
		}
		const String recorded = rec.get("tree_hash", String());
		if (recorded.is_empty() || bool(rec.get("adopted", false)) || !DirAccess::dir_exists_absolute(ProjectSettings::get_singleton()->globalize_path(folder))) {
			continue;
		}
		if (tree_hash(folder) != recorded) {
			out.push_back(id);
		}
	}
	return out;
}

Dictionary PackageManager::adopt(const String &p_name) {
	Dictionary manifest = _read_manifest();
	Dictionary rec;
	String folder;
	bool is_ext;
	if (!is_valid_name(p_name) || !_record_for(manifest, p_name, rec, folder, is_ext)) {
		return _result(ERR_DOES_NOT_EXIST, "This package is not listed in packages.json.", p_name);
	}
	if (is_ext && !ExtensionCatalog::is_valid_install_dir(folder)) {
		return _result(ERR_INVALID_DATA, "The install folder in packages.json is not valid.", p_name);
	}
	if (bool(rec.get("no_redistribute", false))) {
		return _result(ERR_UNAUTHORIZED, "The license of this package does not allow passing it on, so it stays out of Git.", p_name);
	}
	DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(folder.path_join(".gitignore")));
	rec["adopted"] = true;
	rec["tree_hash"] = tree_hash(folder);
	manifest[is_ext ? "extensions" : "dependencies"] = [&]() {
		Dictionary d = manifest.get(is_ext ? "extensions" : "dependencies", Dictionary());
		d[p_name] = rec;
		return d;
	}();
	_write_manifest(manifest);
	return _result(OK, p_name + " is now part of the project and will be committed.", p_name);
}

Dictionary PackageManager::restore() {
	Dictionary manifest = _read_manifest();
	Dictionary deps = manifest["dependencies"];
	int restored = 0;
	String failures;
	for (const KeyValue<Variant, Variant> &kv : deps) {
		const String name = kv.key;
		if (!is_valid_name(name)) {
			failures += "Skipped an entry with an invalid name.\n";
			continue;
		}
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
		if (!is_valid_name(name)) {
			continue;
		}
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
		row["managed"] = true;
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
			const bool is_extension = !_extension_id_for_addon(d).is_empty();
			row["source"] = is_extension ? "extension" : "addon";
			row["managed"] = is_extension;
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
	ClassDB::bind_static_method("PackageManager", D_METHOD("get_modified"), &PackageManager::get_modified);
	ClassDB::bind_static_method("PackageManager", D_METHOD("adopt", "name"), &PackageManager::adopt);
	ClassDB::bind_static_method("PackageManager", D_METHOD("tree_hash", "dir"), &PackageManager::tree_hash);
	ClassDB::bind_static_method("PackageManager", D_METHOD("is_valid_name", "name"), &PackageManager::is_valid_name);
	ClassDB::bind_static_method("PackageManager", D_METHOD("is_allowed_git_source", "url"), &PackageManager::is_allowed_git_source);
}

#endif // TOOLS_ENABLED
