/**************************************************************************/
/*  project_compat_check.cpp                                              */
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

#include "project_compat_check.h"

#include "core/config/project_settings.h"
#include "core/extension/gdextension_library_loader.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/string/char_utils.h"
#include "core/string/translation_server.h"
#include "core/templates/hash_map.h"
#include "core/version.h"
#include "editor/file_system/editor_paths.h"
#include "editor/project_manager/precision_editor.h"
#include "editor/project_manager/project_deprecation_check.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_upgrade/renames_map_3_to_4.h"

struct ProjectCompatCheck::Scan {
	String project_path;
	Vector<String> gdextensions; // Project-relative paths.
	Vector<String> text_resources; // Project-relative paths.
	Vector<String> import_files; // Project-relative paths of ".import" files (the first MAX_IMPORT_FILES).
	Vector<String> scripts; // Project-relative paths of .gd and .cs files.
	Vector<String> csproj_files; // Project-relative paths of C# project files in the project folder itself.
	HashMap<String, Vector<String>> classes; // Class name -> project-relative files using it.
	int visited = 0;
	bool truncated = false;
};

int ProjectCompatCheck::Result::count(Severity p_severity) const {
	int total = 0;
	for (const Finding &finding : findings) {
		if (finding.severity == p_severity) {
			total++;
		}
	}
	return total;
}

String ProjectCompatCheck::Result::to_text() const {
	String text;
	for (const Finding &finding : findings) {
		switch (finding.severity) {
			case SEVERITY_ERROR:
				text += "[ERROR] ";
				break;
			case SEVERITY_WARNING:
				text += "[WARNING] ";
				break;
			case SEVERITY_INFO:
				text += "[INFO] ";
				break;
		}
		text += finding.text + "\n";
	}
	if (truncated) {
		text += TTR("The folder is very large, only part of it was scanned.") + "\n";
	}
	text += "\n" + vformat(TTR("Checked %d files (%d text scenes/resources): %d errors, %d warnings."), scanned_files, scanned_text_resources, count(SEVERITY_ERROR), count(SEVERITY_WARNING));
	return text;
}

void ProjectCompatCheck::parse_version(const String &p_version, int r_parts[3], int p_missing) {
	const Vector<int> parts = p_version.split_ints(".");
	for (int i = 0; i < 3; i++) {
		r_parts[i] = (i < parts.size() && parts[i] >= 0) ? parts[i] : p_missing;
	}
}

int ProjectCompatCheck::compare_version(const int p_a[3], const int p_b[3]) {
	for (int i = 0; i < 3; i++) {
		if (p_a[i] != p_b[i]) {
			return p_a[i] < p_b[i] ? -1 : 1;
		}
	}
	return 0;
}

void ProjectCompatCheck::_walk(const String &p_dir, const String &p_rel, Scan &r_scan) {
	if (r_scan.truncated) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	if (da->file_exists(".gdignore")) {
		return; // Ignored by the editor, so it's not part of the project's resources.
	}

	Vector<String> subdirs;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (name != "." && name != "..") {
			const String rel = p_rel.is_empty() ? name : p_rel + "/" + name;
			if (da->current_is_dir()) {
				// Hidden folders (".godot", ".git", ...) are not resources; links could loop.
				if (!name.begins_with(".") && !da->is_link(name)) {
					subdirs.push_back(name);
				}
			} else {
				r_scan.visited++;
				const String ext = name.get_extension().to_lower();
				if (ext == "gdextension") {
					r_scan.gdextensions.push_back(rel);
				} else if (ext == "tscn" || ext == "tres") {
					r_scan.text_resources.push_back(rel);
				} else if (ext == "gd" || ext == "cs") {
					r_scan.scripts.push_back(rel);
				} else if (ext == "import") {
					if (r_scan.import_files.size() < MAX_IMPORT_FILES) {
						r_scan.import_files.push_back(rel);
					}
				} else if (ext == "csproj" && p_rel.is_empty()) {
					r_scan.csproj_files.push_back(rel);
				}
				if (r_scan.visited >= MAX_VISITED_FILES) {
					r_scan.truncated = true;
					break;
				}
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();

	subdirs.sort();
	for (const String &subdir : subdirs) {
		_walk(p_dir.path_join(subdir), p_rel.is_empty() ? subdir : p_rel + "/" + subdir, r_scan);
	}
}

void ProjectCompatCheck::_check_project_file(const String &p_project_path, Result &r_result) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_project_path.path_join("project.godot")) != OK) {
		r_result.findings.push_back({ SEVERITY_ERROR, TTR("\"project.godot\" is missing or can't be read.") });
		return;
	}

	const int config_version = cf->get_value("", "config_version", 0);
	if (config_version == 0) {
		r_result.findings.push_back({ SEVERITY_WARNING, TTR("\"project.godot\" has no config_version. It will be converted to the current format when opened.") });
	} else if (config_version > ProjectSettings::CONFIG_VERSION) {
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("The project settings come from a newer, incompatible engine version (config_version %d, supported: %d)."), config_version, ProjectSettings::CONFIG_VERSION) });
	} else if (config_version == 4) {
		r_result.findings.push_back({ SEVERITY_WARNING, TTR("This is a Godot 3.x project. Use \"Convert Full Project\" on a copy; scenes and scripts usually still need manual fixes afterwards.") });
	} else if (config_version < ProjectSettings::CONFIG_VERSION) {
		r_result.findings.push_back({ SEVERITY_WARNING, TTR("The project was created by an older engine version and its settings file will be converted.") });
	}

	const PackedStringArray features = cf->get_value("application", "config/features", PackedStringArray());
	const PackedStringArray unsupported = ProjectSettings::get_unsupported_features(features);
	const int current_version[3] = { GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, 0 };
	for (const String &feature : unsupported) {
		if (feature == "C#") {
			r_result.findings.push_back({ SEVERITY_WARNING, TTR("The project uses C#, but this build has no .NET support. C# scripts will not work.") });
		} else if (feature == "Double Precision") {
			String looked_for;
			const String other_editor = PrecisionEditor::get_editor_for_features(features, nullptr, &looked_for);
			if (!other_editor.is_empty()) {
				r_result.findings.push_back({ SEVERITY_INFO, vformat(TTR("The project uses double precision floats. The project manager opens it with the double precision editor \"%s\"."), other_editor) });
			} else {
				r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("The project uses double precision floats, but this build uses single precision. Opening it may lose data. No double precision editor was found next to this one (looked for \"%s\"); see docs/godot-noa/PRECISION.md."), looked_for) });
			}
		} else if (ProjectList::project_feature_looks_like_version(feature)) {
			int project_version[3];
			parse_version(feature, project_version, 0);
			project_version[2] = 0;
			if (compare_version(project_version, current_version) > 0) {
				r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("The project was last edited with Godot %s, which is newer than this version. Opening it here may lose newer settings."), feature) });
			} else {
				r_result.findings.push_back({ SEVERITY_INFO, vformat(TTR("The project was last edited with Godot %s. Opening it will change it to %s."), feature, String(GODOT_VERSION_BRANCH)) });
				r_result.findings.push_back({ SEVERITY_INFO, TTR("After it was opened and saved here, do not open the project with the older Godot version again. Settings of the older editor, such as the Android SDK path, are not taken over.") });
			}
		} else {
			r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("The project uses the feature \"%s\", which this build does not have."), feature) });
		}
	}

#ifdef REAL_T_IS_DOUBLE
	if (!features.has("Double Precision") && !features.is_empty()) {
		const String other_editor = PrecisionEditor::get_editor_for_features(features);
		if (!other_editor.is_empty()) {
			r_result.findings.push_back({ SEVERITY_INFO, vformat(TTR("The project was saved with normal precision. The project manager opens it with the editor \"%s\"."), other_editor) });
		} else {
			r_result.findings.push_back({ SEVERITY_INFO, TTR("The project was saved with normal precision, this build uses double precision. Saving it here marks it as a double precision project; builds with normal precision will warn when they open it.") });
		}
	}
#endif

	const String main_scene = cf->get_value("application", "run/main_scene", "");
	if (!main_scene.is_empty() && !main_scene.begins_with("uid://") && main_scene.begins_with("res://")) {
		if (!FileAccess::exists(p_project_path.path_join(main_scene.trim_prefix("res://")))) {
			r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("The main scene \"%s\" does not exist."), main_scene) });
		}
	}

	if (!DirAccess::dir_exists_absolute(p_project_path.path_join(".godot"))) {
		r_result.findings.push_back({ SEVERITY_INFO, TTR("There is no \".godot\" folder (import cache). The first open imports all assets, which can take a while.") });
	}
}

void ProjectCompatCheck::_check_gdextension(const String &p_project_path, const String &p_rel_path, Result &r_result) {
	const String res_path = "res://" + p_rel_path;
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_project_path.path_join(p_rel_path)) != OK) {
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" can't be read."), res_path) });
		return;
	}

	if (!cf->has_section_key("configuration", "entry_symbol")) {
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" has no configuration/entry_symbol."), res_path) });
		return;
	}

	const int current[3] = { GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, GODOT_VERSION_PATCH };
	if (!cf->has_section_key("configuration", "compatibility_minimum")) {
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" has no configuration/compatibility_minimum."), res_path) });
		return;
	}
	const String minimum_string = cf->get_value("configuration", "compatibility_minimum");
	int minimum[3];
	parse_version(minimum_string, minimum, 0);
	if (minimum[0] < 4 || (minimum[0] == 4 && minimum[1] == 0)) {
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\": compatibility_minimum (%s) must be at least 4.1.0."), res_path, minimum_string) });
		return;
	}
	if (compare_version(current, minimum) < 0) {
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" needs Godot %s or newer, this is %s."), res_path, minimum_string, String(GODOT_VERSION_FULL_BUILD)) });
		return;
	}
	if (cf->has_section_key("configuration", "compatibility_maximum")) {
		const String maximum_string = cf->get_value("configuration", "compatibility_maximum");
		int maximum[3];
		parse_version(maximum_string, maximum, 9999);
		if (compare_version(current, maximum) > 0) {
			r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" only supports Godot %s or older, this is %s. Look for an updated version of the extension."), res_path, maximum_string, String(GODOT_VERSION_FULL_BUILD)) });
			return;
		}
	}

	PackedStringArray library_tags;
	const String library = GDExtensionLibraryLoader::find_extension_library(res_path, cf, [](const String &p_feature) { return OS::get_singleton()->has_feature(p_feature); }, &library_tags);
	if (library.is_empty()) {
#ifndef REAL_T_IS_DOUBLE
		// Entries with a "double" tag never match a normal build; say that instead of "no library".
		if (cf->has_section("libraries")) {
			for (const String &key : cf->get_section_keys("libraries")) {
				if (key.split(".").has("double")) {
					r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" only has libraries for double precision (\"double\" in the entry name), but this build uses normal precision. Use a double precision build of Godot-Noa, or an extension build for normal precision."), res_path) });
					return;
				}
			}
		}
#endif
		r_result.findings.push_back({ SEVERITY_ERROR, vformat(TTR("GDExtension \"%s\" has no library for this platform (%s)."), res_path, OS::get_singleton()->get_name().to_lower()) });
		return;
	}
#ifdef REAL_T_IS_DOUBLE
	if (!library_tags.has("double")) {
		r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("GDExtension \"%s\": this build uses double precision, but the library entry for it has no \"double\" tag. A library built for normal precision crashes or misbehaves here. Build it with precision=double and add a \"double\" entry."), res_path) });
	}
#endif
	const String library_abs = library.begins_with("res://") ? p_project_path.path_join(library.trim_prefix("res://")) : library;
	if (!FileAccess::exists(library_abs) && !DirAccess::dir_exists_absolute(library_abs)) {
		r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("GDExtension \"%s\": the library file \"%s\" does not exist (not built or not downloaded?)."), res_path, library) });
	}
}

void ProjectCompatCheck::_check_csharp(const Scan &p_scan, Result &r_result) {
	// The editor rewrites the SDK line of a C# project to its own version when it opens it. Say so before.
	const String current_prefix = vformat("%d.%d.", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR);
	for (const String &rel : p_scan.csproj_files) {
		const String text = FileAccess::get_file_as_string(p_scan.project_path.path_join(rel));
		const int start = text.find("Godot.NET.Sdk/");
		if (start < 0) {
			continue;
		}
		const int from = start + 14;
		int end = from;
		while (end < text.length() && text[end] != '"' && text[end] != '\'' && text[end] != '<' && !is_whitespace(text[end])) {
			end++;
		}
		const String sdk_version = text.substr(from, end - from);
		if (!sdk_version.is_empty() && !sdk_version.begins_with(current_prefix)) {
			r_result.findings.push_back({ SEVERITY_INFO, vformat(TTR("\"%s\" uses Godot.NET.Sdk %s. The editor changes it to the version of this build when it opens the project, and C# code that uses removed or obsolete members needs fixing (the build lists them as warnings and errors)."), rel, sdk_version) });
		}
	}

	_check_csharp_parallel(p_scan, r_result);
}

// True if the text has a line "using <name>;" or "global using <name>;" (alias and static usings do not count).
static bool _has_using(const String &p_text, const String &p_name) {
	for (const String &raw_line : p_text.split("\n")) {
		String line = raw_line.strip_edges();
		if (line.begins_with("global ")) {
			line = line.substr(7).strip_edges();
		}
		if (line == "using " + p_name + ";") {
			return true;
		}
	}
	return false;
}

void ProjectCompatCheck::_check_csharp_parallel(const Scan &p_scan, Result &r_result) {
	// This fork has a class "Parallel" (Godot.Parallel). A C# file that sees both it and
	// System.Threading.Tasks.Parallel fails to compile with CS0104 where it writes "Parallel.For".
	if (!ClassDB::class_exists("Parallel")) {
		return;
	}
	bool implicit_usings = false;
	for (const String &rel : p_scan.csproj_files) {
		const String text = FileAccess::get_file_as_string(p_scan.project_path.path_join(rel));
		implicit_usings = implicit_usings || text.contains("<ImplicitUsings>enable<") || text.contains("<ImplicitUsings>true<");
	}
	Vector<String> affected;
	int checked = 0;
	for (const String &rel : p_scan.scripts) {
		if (rel.get_extension().to_lower() != "cs") {
			continue;
		}
		if (++checked > MAX_CS_FILES) {
			break;
		}
		const String text = FileAccess::get_file_as_string(p_scan.project_path.path_join(rel));
		if (!text.contains("Parallel") || !_has_using(text, "Godot") || text.contains("using Parallel =")) {
			continue;
		}
		if (!implicit_usings && !_has_using(text, "System.Threading.Tasks")) {
			continue;
		}
		// An unqualified use: "Parallel." that does not follow an identifier character or a dot.
		int from = 0;
		bool unqualified = false;
		while (!unqualified) {
			const int at = text.find("Parallel.", from);
			if (at < 0) {
				break;
			}
			from = at + 9;
			const char32_t before = at > 0 ? text[at - 1] : U' ';
			unqualified = !(is_ascii_alphanumeric_char(before) || before == '_' || before == '.');
		}
		if (unqualified) {
			affected.push_back(rel);
		}
	}
	if (affected.is_empty()) {
		return;
	}
	String list;
	for (int i = 0; i < MIN(affected.size(), 3); i++) {
		list += (i > 0 ? ", " : "") + affected[i];
	}
	if (affected.size() > 3) {
		list += vformat(", ... (%d files)", affected.size());
	}
	r_result.findings.push_back({ SEVERITY_WARNING, vformat(TTR("C# files use \"Parallel\" with both \"using Godot;\" and System.Threading.Tasks (%s). This build has its own Godot.Parallel class, so the compiler reports CS0104 (ambiguous reference). Add \"global using Parallel = System.Threading.Tasks.Parallel;\" to one file, or write the full name."), list) });
}

void ProjectCompatCheck::_check_import_files(const Scan &p_scan, Result &r_result) {
	// This fork writes "export/lower_resolution" into the .import file of every texture it imports.
	int textures_to_update = 0;
	for (const String &rel : p_scan.import_files) {
		const String text = FileAccess::get_file_as_string(p_scan.project_path.path_join(rel));
		if (text.contains("importer=\"texture\"") && !text.contains("export/lower_resolution")) {
			textures_to_update++;
		}
	}
	if (textures_to_update > 0) {
		const String more = p_scan.import_files.size() >= MAX_IMPORT_FILES ? TTR(" (counted in the first files only)") : String();
		r_result.findings.push_back({ SEVERITY_INFO, vformat(TTR("%d texture .import files will get a new line (export/lower_resolution) when the project is opened%s. Version control shows them as changed once."), textures_to_update, more) });
	}
}

void ProjectCompatCheck::_check_export_templates(const String &p_project_path, Result &r_result) {
	// Only when the project has export presets, and only where the editor's paths exist (not in unit tests).
	if (!FileAccess::exists(p_project_path.path_join("export_presets.cfg")) || EditorPaths::get_singleton() == nullptr) {
		return;
	}
	const String version = GODOT_VERSION_FULL_CONFIG;
	const String templates_dir = EditorPaths::get_singleton()->get_export_templates_dir().path_join(version);
	if (!FileAccess::exists(templates_dir.path_join("version.txt"))) {
		r_result.findings.push_back({ SEVERITY_INFO, vformat(TTR("The project has export presets, but no export templates for \"%s\" are installed. Install them (Editor > Manage Export Templates) before exporting."), version) });
	}
}

void ProjectCompatCheck::_collect_classes(const String &p_file, const String &p_rel_path, Scan &r_scan) {
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::READ);
	if (file.is_null() || file->get_length() > MAX_TEXT_RESOURCE_SIZE) {
		return;
	}
	HashSet<String> seen_in_file;
	while (!file->eof_reached()) {
		const String line = file->get_line();
		if (!line.begins_with("[")) {
			continue;
		}
		const int start = line.find(" type=\"");
		if (start < 0) {
			continue;
		}
		const int from = start + 7;
		const int end = line.find_char('"', from);
		if (end <= from) {
			continue;
		}
		const String class_name = line.substr(from, end - from);
		if (seen_in_file.has(class_name)) {
			continue;
		}
		seen_in_file.insert(class_name);
		r_scan.classes[class_name].push_back(p_rel_path);
	}
}

String ProjectCompatCheck::get_renamed_class_hint(const String &p_class) {
#ifndef DISABLE_DEPRECATED
	// Same table the Godot 3 -> 4 converter uses.
	for (unsigned int i = 0; RenamesMap3To4::class_renames[i][0]; i++) {
		if (p_class == RenamesMap3To4::class_renames[i][0]) {
			return RenamesMap3To4::class_renames[i][1];
		}
	}
#endif // DISABLE_DEPRECATED
	return String();
}

ProjectCompatCheck::Result ProjectCompatCheck::check(const String &p_project_path) {
	Result result;
	_check_project_file(p_project_path, result);

	Scan scan;
	scan.project_path = p_project_path;
	_walk(p_project_path, String(), scan);
	result.scanned_files = scan.visited;
	result.truncated = scan.truncated;

	for (const String &rel : scan.gdextensions) {
		_check_gdextension(p_project_path, rel, result);
	}

	_check_csharp(scan, result);
	_check_import_files(scan, result);
	_check_export_templates(p_project_path, result);

	{
		ProjectDeprecationCheck::Input input;
		input.project_path = p_project_path;
		input.scripts = scan.scripts;
		input.text_resources = scan.text_resources;
		Vector<Finding> deprecated;
		ProjectDeprecationCheck::check(input, ProjectDeprecationCheck::get_deprecated_members(), deprecated);
		for (const Finding &finding : deprecated) {
			result.findings.push_back(finding);
		}
	}

	for (const String &rel : scan.text_resources) {
		_collect_classes(p_project_path.path_join(rel), rel, scan);
	}
	result.scanned_text_resources = scan.text_resources.size();

	// Classes of the project's own GDExtensions are not registered in this process, so those
	// cases can't be told apart from really missing classes. Hence only an info then.
	const Severity missing_severity = scan.gdextensions.is_empty() ? SEVERITY_WARNING : SEVERITY_INFO;
	Vector<String> class_names;
	for (const KeyValue<String, Vector<String>> &kv : scan.classes) {
		class_names.push_back(kv.key);
	}
	class_names.sort();
	for (const String &class_name : class_names) {
		const StringName remapped = ClassDB::get_compatibility_remapped_class(class_name);
		if (ClassDB::class_exists(remapped) && ClassDB::is_class_enabled(remapped)) {
			continue;
		}
		const Vector<String> &files = scan.classes[class_name];
		String examples;
		for (int i = 0; i < files.size() && i < 3; i++) {
			examples += (i ? ", " : "") + files[i];
		}
		if (files.size() > 3) {
			examples += vformat(TTR(", +%d more"), files.size() - 3);
		}
		String text = vformat(TTR("The class \"%s\" (used in %s) is not available in this build."), class_name, examples);
		const String renamed = get_renamed_class_hint(class_name);
		if (!renamed.is_empty()) {
			text += " " + vformat(TTR("It was renamed in Godot 4, the new name is \"%s\"."), renamed);
		}
		result.findings.push_back({ missing_severity, text });
	}

	return result;
}
