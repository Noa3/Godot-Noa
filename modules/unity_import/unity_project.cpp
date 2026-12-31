/**************************************************************************/
/*  unity_project.cpp                                                     */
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

#include "unity_project.h"

#include "unity_import_report.h"
#include "unity_input.h"
#include "unity_physics_converter.h"
#include "unity_yaml.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/os.h"
#include "core/templates/hash_set.h"
#include "core/version.h"

Mutex UnityProject::mutex;
HashMap<String, String> UnityProject::guid_to_path;
HashMap<String, Dictionary> UnityProject::meta_cache;
HashMap<String, String> UnityProject::test_paths;
bool UnityProject::scanned = false;
uint64_t UnityProject::last_scan_msec = 0;

#include "unity_package_map.gen.inc"

const char *UnityProject::BUILTIN_EXTRA_GUID = "0000000000000000f000000000000000";

static bool _skip_dir(const String &p_name) {
	return p_name.begins_with(".") || p_name == "Temp" || p_name == "Logs" || p_name == "obj" || p_name == "Library";
}

void UnityProject::_scan_dir(const String &p_dir) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	if (da->file_exists(".gdignore")) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	Vector<String> subdirs;
	while (!name.is_empty()) {
		if (da->current_is_dir()) {
			if (!_skip_dir(name)) {
				subdirs.push_back(name);
			}
		} else if (name.ends_with(".meta")) {
			const String meta_path = p_dir.path_join(name);
			Ref<FileAccess> f = FileAccess::open(meta_path, FileAccess::READ);
			if (f.is_valid()) {
				// The GUID is always one of the first lines.
				for (int i = 0; i < 12 && !f->eof_reached(); i++) {
					String line = f->get_line();
					if (line.begins_with("guid:")) {
						String guid = line.substr(5).strip_edges();
						if (!guid.is_empty()) {
							guid_to_path[guid] = meta_path.substr(0, meta_path.length() - 5);
						}
						break;
					}
				}
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
	for (const String &s : subdirs) {
		_scan_dir(p_dir.path_join(s));
	}
}

void UnityProject::invalidate() {
	MutexLock lock(mutex);
	scanned = false;
	meta_cache.clear();
}

String UnityProject::get_path(const String &p_guid) {
	if (p_guid.is_empty()) {
		return String();
	}
	MutexLock lock(mutex);
	if (const String *t = test_paths.getptr(p_guid)) {
		return *t;
	}
	if (!scanned) {
		guid_to_path.clear();
		_scan_dir("res://");
		scanned = true;
		last_scan_msec = OS::get_singleton()->get_ticks_msec();
	}
	const String *p = guid_to_path.getptr(p_guid);
	if (!p) {
		// Possibly a newly added asset; rescan at most every few seconds.
		const uint64_t now = OS::get_singleton()->get_ticks_msec();
		if (now - last_scan_msec > 5000) {
			_scan_dir("res://");
			last_scan_msec = now;
			p = guid_to_path.getptr(p_guid);
		}
	}
	return p ? *p : String();
}

Dictionary UnityProject::get_meta(const String &p_asset_path) {
	{
		MutexLock lock(mutex);
		const Dictionary *d = meta_cache.getptr(p_asset_path);
		if (d) {
			return *d;
		}
	}
	Dictionary meta = UnityYAML::parse_map_file(p_asset_path + ".meta");
	MutexLock lock(mutex);
	meta_cache[p_asset_path] = meta;
	return meta;
}

String UnityProject::get_sub_asset_name(const String &p_asset_path, int64_t p_file_id) {
	Dictionary meta = get_meta(p_asset_path);
	Dictionary importer;
	for (const Variant &key : meta.get_key_list()) {
		if (String(key).ends_with("Importer") && meta[key].get_type() == Variant::DICTIONARY) {
			importer = meta[key];
		}
	}
	if (importer.has("fileIDToRecycleName") && importer["fileIDToRecycleName"].get_type() == Variant::DICTIONARY) {
		Dictionary table = importer["fileIDToRecycleName"];
		const String key = itos(p_file_id);
		if (table.has(key)) {
			return table[key];
		}
	}
	if (importer.has("internalIDToNameTable") && importer["internalIDToNameTable"].get_type() == Variant::ARRAY) {
		Array table = importer["internalIDToNameTable"];
		for (const Variant &entry : table) {
			if (entry.get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary e = entry;
			if (e.has("first") && e["first"].get_type() == Variant::DICTIONARY) {
				Dictionary first = e["first"];
				for (const Variant &k : first.get_key_list()) {
					if (UnityYAML::to_int(first[k]) == p_file_id) {
						return e.get("second", "");
					}
				}
			}
		}
	}
	return String();
}

bool UnityProject::is_unity_project(const String &p_dir) {
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	return da->dir_exists(p_dir.path_join("Assets")) && da->file_exists(p_dir.path_join("ProjectSettings").path_join("ProjectVersion.txt"));
}

static String _assembly_name(const String &p_name) {
	String assembly = p_name;
	for (int i = 0; i < assembly.length(); i++) {
		const char32_t ch = assembly[i];
		if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_')) {
			assembly[i] = '_';
		}
	}
	if (assembly.is_empty() || (assembly[0] >= '0' && assembly[0] <= '9')) {
		assembly = "Unity_" + assembly;
	}
	return assembly;
}

bool UnityProject::has_scripts(const String &p_dir) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return false;
	}
	for (const String &file : da->get_files()) {
		if (file.get_extension().to_lower() == "cs") {
			return true;
		}
	}
	for (const String &dir : da->get_directories()) {
		if (!dir.begins_with(".") && has_scripts(p_dir.path_join(dir))) {
			return true;
		}
	}
	return false;
}

String UnityProject::find_compat_dir() {
	Vector<String> candidates;
	const String env = OS::get_singleton()->get_environment("GODOTN_UNITY_COMPAT");
	if (!env.is_empty()) {
		candidates.push_back(env);
	}
	const String exe_dir = OS::get_singleton()->get_executable_path().get_base_dir();
	candidates.push_back(exe_dir.path_join("unity_compat"));
	candidates.push_back(exe_dir.path_join("../unity_compat"));
	candidates.push_back(exe_dir.path_join("../../unity_compat"));
	for (const String &c : candidates) {
		if (DirAccess::dir_exists_absolute(c.path_join("UnityEngine.Godot")) && DirAccess::dir_exists_absolute(c.path_join("UnityEngine.Core"))) {
			return c.simplify_path();
		}
	}
	return String();
}

String UnityProject::define_constants([[maybe_unused]] const String &p_unity_version) {
	// Only the platform and runtime symbols. The version symbols (UNITY_2021_3_OR_NEWER ...) are left undefined on purpose:
	// code behind them uses the newest Unity APIs, while the branches for older Unity use APIs the compatibility layer
	// has. Defining them cost 126 of 397 runtime scripts of the largest test project (measured), so the older branches
	// are what compiles. A project that needs a version symbol can add it to its .csproj.
	return "UNITY_STANDALONE;UNITY_STANDALONE_LINUX;ENABLE_MONO;UNITY_ASSERTIONS";
}

bool UnityProject::setup_csharp(const String &p_dir, const String &p_project_name) {
	const String compat = find_compat_dir();
	if (compat.is_empty()) {
		UnityImportReport::count("script:C# compatibility sources not found (scripts are not attached)");
		WARN_PRINT("Unity scripts found, but the UnityEngine compatibility sources (folder unity_compat) were not found. Set GODOTN_UNITY_COMPAT.");
		return false;
	}
	const String target = p_dir.path_join("addons/unity_compat");
	DirAccess::make_dir_recursive_absolute(target);
	// A re-import replaces the copy: files that the compatibility layer no longer has are removed, so an old copy cannot linger.
	HashSet<String> fresh;
	int copied = 0;
	for (const String &sub : { "UnityEngine.Core", "UnityEngine.Godot", "UnityEngine.UIElements" }) {
		Ref<DirAccess> da = DirAccess::open(compat.path_join(sub));
		if (da.is_null()) {
			continue;
		}
		for (const String &file : da->get_files()) {
			if (file.get_extension() == "cs") {
				DirAccess::copy_absolute(compat.path_join(sub).path_join(file), target.path_join(file));
				fresh.insert(file);
				copied++;
			}
		}
	}
	{
		Ref<DirAccess> old = DirAccess::open(target);
		if (old.is_valid()) {
			for (const String &file : old->get_files()) {
				if (file.get_extension() == "cs" && !fresh.has(file)) {
					old->remove(file);
				}
			}
		}
	}
	print_line(vformat("Unity import: %d C# compatibility files copied from %s to addons/unity_compat.", copied, compat));
	UnityImportReport::count("script:C# compatibility layer copied (" + itos(copied) + " files)");
	String sdk_version = itos(GODOT_VERSION_MAJOR) + "." + itos(GODOT_VERSION_MINOR) + "." + itos(GODOT_VERSION_PATCH);
	if (String(GODOT_VERSION_STATUS) != "stable") {
		sdk_version += "-" + String(GODOT_VERSION_STATUS);
	}
	const String assembly = _assembly_name(p_project_name);
	const String csproj = p_dir.path_join(assembly + ".csproj");
	// Packages the project's own package list names and that exist as NuGet packages too (Unity's Newtonsoft package is the
	// same library).
	String packages;
	if (FileAccess::get_file_as_string(p_dir.path_join("Packages/manifest.json")).to_lower().contains("newtonsoft")) {
		packages = "  <!-- The project's package list names Newtonsoft.Json. -->\n  <ItemGroup>\n    <PackageReference Include=\"Newtonsoft.Json\" Version=\"13.0.3\" />\n  </ItemGroup>\n";
	}
	if (!FileAccess::exists(csproj)) {
		Ref<FileAccess> f = FileAccess::open(csproj, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(
					"<Project Sdk=\"Godot.NET.Sdk/" + sdk_version + "\">\n"
																	"  <PropertyGroup>\n"
																	"    <TargetFramework>net10.0</TargetFramework>\n"
																	"    <EnableDynamicLoading>true</EnableDynamicLoading>\n"
																	"    <ImplicitUsings>disable</ImplicitUsings>\n"
																	"    <Nullable>disable</Nullable>\n"
																	"    <GenerateAssemblyInfo>false</GenerateAssemblyInfo>\n"
																	"    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>\n"
																	"    <!-- BinaryFormatter and friends are obsolete in .NET 10 (SYSLIB0011); Unity code still uses them. -->\n"
																	"    <NoWarn>$(NoWarn);SYSLIB0011;SYSLIB0050;SYSLIB0051;CS0618;CS0649;CS0169;CS0414</NoWarn>\n"
																	"    <DefineConstants>$(DefineConstants);" +
					define_constants(UnityYAML::parse_map_file(p_dir.path_join("ProjectSettings/ProjectVersion.txt")).get("m_EditorVersion", "")) + "</DefineConstants>\n"
																																					"    <AssemblyName>" +
					assembly + "</AssemblyName>\n"
							   "  </PropertyGroup>\n"
							   "  <!-- Scripts that did not compile are listed here by tools/godot-noa/unity_build_scripts.py and left out. -->\n"
							   "  <Import Project=\"unity_excluded_scripts.props\" Condition=\"Exists('unity_excluded_scripts.props')\" />\n" +
					packages + "</Project>\n");
		}
	}
	return true;
}

// Unity writes a .csproj per assembly and a solution next to Assets. Next to the Godot project's own .csproj they make
// "dotnet build" fail (MSB1011: more than one project or solution file), so they are moved out of the way into
// .unity_generated/ (a hidden folder the engine does not scan). This runs on the converted copy only.
void UnityProject::move_generated_project_files(const String &p_dir) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	if (da->file_exists("project.godot")) {
		return; // Already converted: these are the project's own files now.
	}
	// Godot's own project and solution (a second import, or a Godot project that holds Unity files) are never touched:
	// a .csproj of the Godot SDK, and a solution that lists one.
	Vector<String> godot_projects;
	Vector<String> candidates;
	for (const String &f : da->get_files()) {
		const String lower = f.to_lower();
		if (lower.ends_with(".csproj")) {
			if (FileAccess::get_file_as_string(p_dir.path_join(f)).contains("Godot.NET.Sdk")) {
				godot_projects.push_back(f);
			} else {
				candidates.push_back(f);
			}
		} else if (lower.ends_with(".sln") || lower.ends_with(".slnx") || lower.ends_with(".csproj.user") || lower.ends_with(".sln.dotsettings") || lower.ends_with(".vbproj")) {
			candidates.push_back(f);
		}
	}
	Vector<String> found;
	for (const String &f : candidates) {
		const String lower = f.to_lower();
		if (lower.ends_with(".sln") || lower.ends_with(".slnx")) {
			const String text = FileAccess::get_file_as_string(p_dir.path_join(f));
			bool lists_godot_project = false;
			for (const String &g : godot_projects) {
				lists_godot_project = lists_godot_project || text.contains(g);
			}
			if (lists_godot_project) {
				continue;
			}
		}
		found.push_back(f);
	}
	if (found.is_empty()) {
		return;
	}
	const String target = p_dir.path_join(".unity_generated");
	DirAccess::make_dir_recursive_absolute(target);
	for (const String &f : found) {
		da->rename(p_dir.path_join(f), target.path_join(f));
	}
	UnityImportReport::count("project:Unity's generated project and solution files moved to .unity_generated", found.size());
}

// Texture files below p_dir whose .meta gives a single sprite a border: res:// path to [left, top, right, bottom] in pixels.
static void _collect_sprite_borders(const String &p_root, const String &p_dir, Dictionary &r_borders) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	for (const String &d : da->get_directories()) {
		if (!d.begins_with(".")) {
			_collect_sprite_borders(p_root, p_dir.path_join(d), r_borders);
		}
	}
	for (const String &file : da->get_files()) {
		const String ext = file.get_extension().to_lower();
		if (ext != "png" && ext != "jpg" && ext != "jpeg" && ext != "tga" && ext != "psd") {
			continue;
		}
		const String path = p_dir.path_join(file);
		if (!FileAccess::exists(path + ".meta")) {
			continue;
		}
		const Dictionary meta = UnityYAML::parse_map_file(path + ".meta");
		Dictionary importer = meta.get("TextureImporter", Dictionary());
		if (importer.is_empty() || UnityYAML::to_int(importer.get("spriteMode", 0)) != 1) {
			continue;
		}
		const Variant border = importer.get("spriteBorder", Variant());
		if (border.get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary bd = border;
		// Unity's border vector is (left, bottom, right, top).
		const int l = (int)UnityYAML::to_float(bd.get("x", 0));
		const int bottom = (int)UnityYAML::to_float(bd.get("y", 0));
		const int r = (int)UnityYAML::to_float(bd.get("z", 0));
		const int t = (int)UnityYAML::to_float(bd.get("w", 0));
		if (l == 0 && bottom == 0 && r == 0 && t == 0) {
			continue;
		}
		Array out;
		out.push_back(l);
		out.push_back(t);
		out.push_back(r);
		out.push_back(bottom);
		r_borders["res://" + path.trim_prefix(p_root).trim_prefix("/")] = out;
	}
}

Error UnityProject::prepare_godot_project(const String &p_dir) {
	ERR_FAIL_COND_V(!is_unity_project(p_dir), ERR_FILE_NOT_FOUND);

	move_generated_project_files(p_dir);

	String product_name = p_dir.get_file();
	String unity_version;
	{
		Dictionary version = UnityYAML::parse_map_file(p_dir.path_join("ProjectSettings/ProjectVersion.txt"));
		unity_version = version.get("m_EditorVersion", "");
	}
	{
		Vector<UnityYAML::Document> docs;
		if (UnityYAML::parse_file(p_dir.path_join("ProjectSettings/ProjectSettings.asset"), docs) == OK) {
			for (const UnityYAML::Document &d : docs) {
				if (d.type_name == "PlayerSettings" && d.data.has("productName")) {
					String n = d.data["productName"];
					if (!n.strip_edges().is_empty()) {
						product_name = n;
					}
				}
			}
		}
	}
	String main_scene;
	Vector<String> build_scenes; // All enabled scenes in build order (SceneManager.LoadScene by index).
	{
		Vector<UnityYAML::Document> docs;
		if (UnityYAML::parse_file(p_dir.path_join("ProjectSettings/EditorBuildSettings.asset"), docs) == OK) {
			for (const UnityYAML::Document &d : docs) {
				if (d.type_name != "EditorBuildSettings" || !d.data.has("m_Scenes")) {
					continue;
				}
				Array scenes = d.data["m_Scenes"];
				for (const Variant &s : scenes) {
					Dictionary sd = s;
					if (UnityYAML::to_int(sd.get("enabled", 0)) != 0 && String(sd.get("path", "")).begins_with("Assets/")) {
						if (main_scene.is_empty()) {
							main_scene = "res://" + String(sd["path"]);
						}
						build_scenes.push_back("res://" + String(sd["path"]));
					}
				}
			}
		}
	}

	// Keep the engine away from Unity's generated folders.
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	for (const String ignored : { "Library", "Temp", "Logs", "obj", "UserSettings", "Builds", "Build" }) {
		const String dir = p_dir.path_join(ignored);
		if (da->dir_exists(dir) && !da->file_exists(dir.path_join(".gdignore"))) {
			Ref<FileAccess> f = FileAccess::open(dir.path_join(".gdignore"), FileAccess::WRITE);
		}
	}

	const String project_file = p_dir.path_join("project.godot");
	ERR_FAIL_COND_V_MSG(da->file_exists(project_file), ERR_ALREADY_EXISTS, "project.godot already exists.");

	Ref<FileAccess> f = FileAccess::open(project_file, FileAccess::WRITE);
	ERR_FAIL_COND_V_MSG(f.is_null(), ERR_CANT_CREATE, "Cannot write " + project_file);
	f->store_line("; Created by GodotN from a Unity project. Unity version: " + unity_version);
	f->store_line("config_version=5");
	f->store_line("");
	f->store_line("[application]");
	f->store_line("");
	f->store_line("config/name=\"" + product_name.c_escape() + "\"");
	if (!main_scene.is_empty()) {
		f->store_line("run/main_scene=\"" + main_scene.c_escape() + "\"");
	}
	f->store_line("config/features=PackedStringArray(\"" GODOT_VERSION_BRANCH "\", \"Forward Plus\")");
	f->store_line("");
	const bool with_scripts = has_scripts(p_dir.path_join("Assets")) && !find_compat_dir().is_empty();
	if (!with_scripts && has_scripts(p_dir.path_join("Assets"))) {
		setup_csharp(p_dir, product_name); // Only reports that the sources are missing.
	}
	if (with_scripts) {
		f->store_line("[autoload]");
		f->store_line("");
		f->store_line("UnityBootstrap=\"*res://addons/unity_compat/UnityBootstrap.cs\"");
		f->store_line("");
		f->store_line("[dotnet]");
		f->store_line("");
		f->store_line("project/assembly_name=\"" + _assembly_name(product_name) + "\"");
		f->store_line("");
	}
	f->store_line("[unity_import]");
	f->store_line("");
	f->store_line("source_unity_version=\"" + unity_version.c_escape() + "\"");
	{
		// Borders of single sprites (Sprite Editor 9-slice): UI Toolkit uses them for a background image whose slice values are 0.
		Dictionary borders;
		_collect_sprite_borders(p_dir, p_dir.path_join("Assets"), borders);
		if (!borders.is_empty()) {
			String list;
			for (const Variant &key : borders.get_key_list()) {
				const Array b = borders[key];
				list += String(list.is_empty() ? "" : ", ") + "\"" + String(key).c_escape() + "\": [" + itos(b[0]) + ", " + itos(b[1]) + ", " + itos(b[2]) + ", " + itos(b[3]) + "]";
			}
			f->store_line("sprite_borders={" + list + "}");
		}
	}
	{
		// The collision matrices, for layers and Physics.IgnoreLayerCollision changed at run time (32 rows each).
		for (const char *kind : { "2D", "3D" }) {
			uint32_t rows[32];
			const String file = p_dir.path_join(String(kind) == "2D" ? "ProjectSettings/Physics2DSettings.asset" : "ProjectSettings/DynamicsManager.asset");
			if (UnityPhysicsConverter::read_layer_matrix(file, rows)) {
				String list;
				for (int i = 0; i < 32; i++) {
					list += String(i ? ", " : "") + itos((int32_t)rows[i]);
				}
				f->store_line(String("layer_matrix_") + String(kind).to_lower() + "=PackedInt32Array(" + list + ")");
			}
		}
	}
	if (!build_scenes.is_empty()) {
		String list;
		for (const String &scene : build_scenes) {
			list += String(list.is_empty() ? "" : ", ") + "\"" + scene.c_escape() + "\"";
		}
		f->store_line("build_scenes=PackedStringArray(" + list + ")");
	}
	f->store_line("");
	// Input: the old Input Manager axes and the Input System action asset (a no-op for the engine without the
	// input_system module, where these settings are only stored).
	Vector<String> input_warnings;
	for (const String &line : UnityInput::make_project_settings(p_dir, input_warnings)) {
		f->store_line(line);
	}
	for (const String &warning : input_warnings) {
		WARN_PRINT(warning);
	}
	// 2D sorting layers (ProjectSettings/TagManager.asset), back to front, for CanvasItem.sorting_layer.
	{
		Vector<UnityYAML::Document> tag_docs;
		if (UnityYAML::parse_file(p_dir.path_join("ProjectSettings/TagManager.asset"), tag_docs) == OK) {
			Vector<String> layer_names;
			for (const UnityYAML::Document &d : tag_docs) {
				Array list = d.data.get("m_SortingLayers", Array());
				for (int i = 0; i < list.size(); i++) {
					if (list[i].get_type() == Variant::DICTIONARY) {
						const String name = Dictionary(list[i]).get("name", "");
						if (!name.is_empty()) {
							layer_names.push_back(name);
						}
					}
				}
			}
			if (!layer_names.is_empty()) {
				String line;
				for (int i = 0; i < layer_names.size(); i++) {
					line += String(i ? ", " : "") + "\"" + layer_names[i].c_escape() + "\"";
				}
				f->store_line("");
				f->store_line("[rendering]");
				f->store_line("");
				f->store_line("2d/sorting/layers=PackedStringArray(" + line + ")");
			}
		}
	}
	// Time settings (TimeManager): Unity runs physics and FixedUpdate at the Fixed Timestep (0.02 s = 50 Hz by default), Godot at
	// 60 Hz unless told otherwise.
	{
		Vector<UnityYAML::Document> time_docs;
		if (UnityYAML::parse_file(p_dir.path_join("ProjectSettings/TimeManager.asset"), time_docs) == OK) {
			for (const UnityYAML::Document &d : time_docs) {
				const double step = UnityYAML::to_float(d.data.get("Fixed Timestep", d.data.get("m_FixedTimestep", 0.0)), 0.0);
				if (step > 0.0005 && step < 1.0) {
					f->store_line("");
					f->store_line("[physics]");
					f->store_line("");
					f->store_line("common/physics_ticks_per_second=" + itos((int)Math::round(1.0 / step)));
					UnityImportReport::count("converted:Fixed Timestep " + String::num(step) + " s -> " + itos((int)Math::round(1.0 / step)) + " physics ticks per second");
					break;
				}
			}
		}
	}
	// Layer names (TagManager "layers", index = layer number) for the physics and render layers, which LayerMask.LayerToName and
	// NameToLayer read. Unity's built-in names (0 to 7) are not listed there and are filled in by the scripts.
	{
		Vector<UnityYAML::Document> tag_docs;
		if (UnityYAML::parse_file(p_dir.path_join("ProjectSettings/TagManager.asset"), tag_docs) == OK) {
			String lines;
			for (const UnityYAML::Document &d : tag_docs) {
				Array list = d.data.get("layers", Array());
				for (int i = 0; i < list.size() && i < 32; i++) {
					const String name = String(list[i]).strip_edges();
					if (name.is_empty()) {
						continue;
					}
					for (const char *kind : { "2d_physics", "3d_physics", "2d_render", "3d_render" }) {
						lines += String(kind) + "/layer_" + itos(i + 1) + "=\"" + name.c_escape() + "\"\n";
					}
				}
			}
			if (!lines.is_empty()) {
				f->store_line("");
				f->store_line("[layer_names]");
				f->store_line("");
				f->store_string(lines);
			}
		}
	}
	f.unref();

	// C# scripts: compatibility sources and the project file (the autoload and assembly name were written above).
	if (with_scripts) {
		setup_csharp(p_dir, product_name);
	}

	// Package section of unity_import_report.md (the counted report adds the rest as scenes are imported).
	Vector<String> wanted;
	const String packages = build_package_report(p_dir, &wanted);
	// Third-party package names can reveal private work, so summary mode only reports that the list exists.
	UnityImportReport::add_section(p_dir, "packages", UnityImportReport::is_summary_only() ? String("## Packages\n\nThe package list is hidden in summary mode.\n") : packages);
	if (!wanted.is_empty()) {
		// The package manager reads this on opening, resolves the ids in the extension catalog and asks once.
		Array ids;
		for (const String &w : wanted) {
			ids.push_back(w);
		}
		Dictionary d;
		d["wanted"] = ids;
		Ref<FileAccess> wf = FileAccess::open(p_dir.path_join("packages.wanted.json"), FileAccess::WRITE);
		if (wf.is_valid()) {
			wf->store_string(JSON::stringify(d, "\t"));
		}
	}
	return OK;
}

String UnityProject::build_package_report(const String &p_dir, Vector<String> *r_wanted) {
	String out = "## Packages\n\n";
	Ref<FileAccess> f = FileAccess::open(p_dir.path_join("Packages/manifest.json"), FileAccess::READ);
	if (f.is_null()) {
		return out + "No `Packages/manifest.json` found.\n";
	}
	Variant manifest = JSON::parse_string(f->get_as_text());
	if (manifest.get_type() != Variant::DICTIONARY || !Dictionary(manifest).has("dependencies")) {
		return out + "`Packages/manifest.json` could not be read.\n";
	}
	Dictionary deps = Dictionary(manifest)["dependencies"];
	Variant map_variant = JSON::parse_string(String::utf8((const char *)UNITY_PACKAGE_MAP_JSON));
	Dictionary map;
	if (map_variant.get_type() == Variant::DICTIONARY && Dictionary(map_variant).has("packages")) {
		map = Dictionary(map_variant)["packages"];
	}

	Vector<String> builtin, mapped, dropped, missing, unknown;
	LocalVector<Variant> keys = deps.get_key_list();
	for (const Variant &k : keys) {
		const String id = k;
		const String version = String(deps[k]);
		if (id.begins_with("com.unity.modules.")) {
			builtin.push_back(id);
			continue;
		}
		if (!map.has(id)) {
			unknown.push_back(vformat("`%s` %s", id, version));
			continue;
		}
		Dictionary entry = map[id];
		const String status = entry.get("status", "");
		const String counterpart = entry.get("counterpart", "");
		const String note = entry.get("note", "");
		const String catalog_id = entry.get("catalog_id", "");
		String line = vformat("`%s` %s", id, version);
		if (!counterpart.is_empty()) {
			line += " -> " + counterpart;
		}
		if (!note.is_empty()) {
			line += " (" + note + ")";
		}
		if (!catalog_id.is_empty() && (status == "ok" || status == "partial")) {
			line += vformat(" [catalog: %s]", catalog_id);
			if (r_wanted && !r_wanted->has(catalog_id)) {
				r_wanted->push_back(catalog_id);
			}
		}
		if (status == "ok") {
			mapped.push_back(line);
		} else if (status == "partial") {
			mapped.push_back(line + " [partly]");
		} else if (status == "no") {
			dropped.push_back(line);
		} else {
			missing.push_back(line);
		}
	}
	auto section = [&](const String &p_title, const Vector<String> &p_lines) {
		if (p_lines.is_empty()) {
			return;
		}
		out += "### " + p_title + "\n\n";
		for (const String &l : p_lines) {
			out += "- " + l + "\n";
		}
		out += "\n";
	};
	section("Covered by Godot-Noa", mapped);
	section("Not taken over (no Godot-Noa counterpart planned)", dropped);
	section("Missing so far", missing);
	section("Not in the package map (third party or unknown)", unknown);
	if (!builtin.is_empty()) {
		out += vformat("%d built-in Unity modules (`com.unity.modules.*`) are not listed.\n", builtin.size());
	}
	return out;
}
