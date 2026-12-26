/**************************************************************************/
/*  dedicated_server_export_plugin.cpp                                    */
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

#include "dedicated_server_export_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/object/class_db.h"
#include "core/os/os.h"

static const char *EXAMPLE_FILES_OPTION = "godot_noa/server_example_files";

EditorExportPreset::FileExportMode DedicatedServerExportPlugin::_get_export_mode_for_path(const String &p_path) {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED);

	_scan_scripts();

	EditorExportPreset::FileExportMode mode = preset->get_file_export_mode(p_path);
	if (mode == EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
		String path = p_path;
		if (path.begins_with("res://")) {
			path = path.substr(6);
		}

		Vector<String> parts = path.split("/");

		while (parts.size() > 0) {
			parts.resize(parts.size() - 1);

			String test_path = "res://";
			if (parts.size() > 0) {
				test_path += String("/").join(parts) + "/";
			}

			mode = preset->get_file_export_mode(test_path);
			if (mode != EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
				break;
			}
		}
	}

	// Godot-Noa: a file that a script names and reads as data (a height map, a collision mesh) is kept.
	if (mode == EditorExportPreset::MODE_FILE_STRIP && script_kept_paths.has(p_path)) {
		mode = EditorExportPreset::MODE_FILE_KEEP;
	}
	return mode;
}

PackedStringArray DedicatedServerExportPlugin::_get_export_features(const Ref<EditorExportPlatform> &p_platform, bool p_debug) const {
	PackedStringArray ret;

	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), ret);

	if (preset->is_dedicated_server()) {
		ret.append("dedicated_server");
	}
	return ret;
}

uint64_t DedicatedServerExportPlugin::_get_customization_configuration_hash() const {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), 0);

	if (preset->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		return 0;
	}

	// Godot-Noa: the files that scripts read as data and the kinds of placeholders change what is exported, too.
	_scan_scripts();
	Vector<String> kept;
	for (const KeyValue<String, String> &E : script_kept_paths) {
		kept.push_back(E.key);
	}
	kept.sort();
	return hash_murmur3_one_64(preset->get_customized_files().hash(), hash_murmur3_one_64(String("|").join(kept).hash64(), 2));
}

bool DedicatedServerExportPlugin::_begin_customize_scenes(const Ref<EditorExportPlatform> &p_platform, const Vector<String> &p_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), false);

	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;

	return preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
}

bool DedicatedServerExportPlugin::_begin_customize_resources(const Ref<EditorExportPlatform> &p_platform, const Vector<String> &p_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), false);

	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;

	return preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
}

Node *DedicatedServerExportPlugin::_customize_scene(Node *p_root, const String &p_path) {
	// Simply set the export mode based on the scene path. All the real
	// customization happens in _customize_resource().
	current_export_mode = _get_export_mode_for_path(p_path);
	return nullptr;
}

Ref<Resource> DedicatedServerExportPlugin::_customize_resource(const Ref<Resource> &p_resource, const String &p_path) {
	// If the resource has a path, we use that to get our export mode. But if it
	// doesn't, we assume that this resource is embedded in the last resource with
	// a path.
	if (p_path != "") {
		current_export_mode = _get_export_mode_for_path(p_path);
	}

	if (p_resource.is_valid() && current_export_mode == EditorExportPreset::MODE_FILE_STRIP) {
		Callable::CallError err;
		Ref<Resource> result = p_resource->callp("create_placeholder", nullptr, 0, err);
		if (err.error == Callable::CallError::CALL_OK) {
			return result;
		}
		// Godot-Noa: sounds and fonts have no placeholder in Godot. A server plays no sound and draws no text.
		const StringName cls = p_resource->get_class_name();
		if (cls == "AudioStreamWAV" || cls == "AudioStreamOggVorbis" || cls == "AudioStreamMP3" || cls == "AudioStreamQOA") {
			return _make_audio_placeholder(p_resource);
		}
		if (cls == "FontFile") {
			Ref<Resource> font(Object::cast_to<Resource>(ClassDB::instantiate("FontFile")));
			return font;
		}
	}

	return Ref<Resource>();
}

void DedicatedServerExportPlugin::_end_customize_scenes() {
	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
}

void DedicatedServerExportPlugin::_end_customize_resources() {
	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
}

// ---------------------------------------------------------------------------------------------------------------------
// Godot-Noa additions: sound and font placeholders, what scripts read as data, and the export report.

Ref<Resource> DedicatedServerExportPlugin::_make_audio_placeholder(const Ref<Resource> &p_stream) {
	// A short silent 8 bit sound with the length of the original, so that code that waits for get_length() keeps working.
	double length = 0.0;
	Callable::CallError err;
	Variant ret = p_stream->callp("get_length", nullptr, 0, err);
	if (err.error == Callable::CallError::CALL_OK && (ret.get_type() == Variant::FLOAT || ret.get_type() == Variant::INT)) {
		length = ret;
	}
	length = CLAMP(length, 0.0, 86400.0);
	const int rate = length > 4096.0 ? 1 : MAX(1, (int)(4096.0 / MAX(length, 0.001)));
	const int count = MAX(1, (int)Math::round(length * rate));

	Object *obj = ClassDB::instantiate("AudioStreamWAV");
	ERR_FAIL_NULL_V(obj, Ref<Resource>());
	Ref<Resource> placeholder(Object::cast_to<Resource>(obj));
	PackedByteArray data;
	data.resize(count);
	data.fill(0);
	placeholder->set("format", 0); // 8 bits.
	placeholder->set("mix_rate", rate);
	placeholder->set("stereo", false);
	placeholder->set("data", data);
	return placeholder;
}

String DedicatedServerExportPlugin::_removal_kind(const String &p_type) {
	if (p_type.is_empty() || !ClassDB::class_exists(p_type)) {
		return String();
	}
	if (ClassDB::is_parent_class(p_type, "Texture")) {
		return "Textures";
	}
	if (ClassDB::is_parent_class(p_type, "Mesh")) {
		return "Meshes";
	}
	if (ClassDB::is_parent_class(p_type, "Material")) {
		return "Materials";
	}
	if (p_type == "AudioStreamWAV" || p_type == "AudioStreamOggVorbis" || p_type == "AudioStreamMP3" || p_type == "AudioStreamQOA") {
		return "Sounds";
	}
	if (p_type == "FontFile") {
		return "Fonts";
	}
	return String();
}

uint64_t DedicatedServerExportPlugin::_stored_size(const String &p_path) {
	String stored = p_path;
	if (FileAccess::exists(p_path + ".import")) {
		const String internal = ResourceFormatImporter::get_singleton()->get_internal_resource_path(p_path);
		if (!internal.is_empty()) {
			stored = internal;
		}
	}
	Ref<FileAccess> f = FileAccess::open(stored, FileAccess::READ);
	return f.is_valid() ? f->get_length() : 0;
}

static bool _is_data_path_char(char32_t p_c) {
	return !(p_c == '"' || p_c == '\'' || p_c == ' ' || p_c == '\t' || p_c == '\n' || p_c == '\r' || p_c == ')' || p_c == '(' || p_c == ',' || p_c == ']' || p_c == '[' || p_c == '}' || p_c == '{' || p_c == ';' || p_c == '`');
}

static bool _has_data_extension(const String &p_path, bool &r_is_mesh) {
	const String ext = p_path.get_extension().to_lower();
	static const char *image_ext[] = { "png", "jpg", "jpeg", "webp", "bmp", "tga", "exr", "hdr", "svg", "ktx", "dds", nullptr };
	static const char *mesh_ext[] = { "res", "tres", "mesh", "obj", "glb", "gltf", "fbx", nullptr };
	for (int i = 0; image_ext[i]; i++) {
		if (ext == image_ext[i]) {
			r_is_mesh = false;
			return true;
		}
	}
	for (int i = 0; mesh_ext[i]; i++) {
		if (ext == mesh_ext[i]) {
			r_is_mesh = true;
			return true;
		}
	}
	return false;
}

void DedicatedServerExportPlugin::_scan_script(const String &p_path) const {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null() || f->get_length() > 4 * 1024 * 1024) {
		return;
	}
	const String text = f->get_as_text();
	// Compare without case and underscores, so that GDScript (get_image) and C# (GetImage) match the same token.
	const String normalized = text.to_lower().replace("_", "");

	static const char *image_tokens[] = { "getimage(", "image.load", "loadfromfile(", nullptr };
	static const char *mesh_tokens[] = { "createtrimeshshape", "createconvexshape", "createmultipleconvexshapes", "createoutline", "generatetrianglemesh", "getfaces(", "surfacegetarrays", "surfacegetblendshapearrays", "meshdatatool", "getmesharrays", nullptr };
	static const char *nav_tokens[] = { "parsesourcegeometrydata", "bakefromsourcegeometrydata", "bakenavigationmesh", nullptr };

	String image_token, mesh_token, nav_token;
	for (int i = 0; image_tokens[i] && image_token.is_empty(); i++) {
		if (normalized.contains(image_tokens[i])) {
			image_token = image_tokens[i];
		}
	}
	for (int i = 0; mesh_tokens[i] && mesh_token.is_empty(); i++) {
		if (normalized.contains(mesh_tokens[i])) {
			mesh_token = mesh_tokens[i];
		}
	}
	for (int i = 0; nav_tokens[i] && nav_token.is_empty(); i++) {
		if (normalized.contains(nav_tokens[i])) {
			nav_token = nav_tokens[i];
		}
	}
	if (image_token.is_empty() && mesh_token.is_empty() && nav_token.is_empty()) {
		return;
	}

	// Files this script names with a path.
	int named_images = 0;
	int named_meshes = 0;
	int from = 0;
	while (true) {
		const int at = text.find("res://", from);
		if (at < 0) {
			break;
		}
		int end = at + 6;
		while (end < text.length() && _is_data_path_char(text[end])) {
			end++;
		}
		const String path = text.substr(at, end - at);
		from = end;
		bool is_mesh = false;
		if (!_has_data_extension(path, is_mesh) || !FileAccess::exists(path)) {
			continue;
		}
		if (is_mesh && !mesh_token.is_empty()) {
			script_kept_paths[path] = p_path;
			named_meshes++;
		} else if (!is_mesh && !image_token.is_empty()) {
			script_kept_paths[path] = p_path;
			named_images++;
		}
	}
	if (!image_token.is_empty() && named_images == 0) {
		scan_warnings.push_back(vformat("%s reads image data (%s) but names no image file. Images that scenes or exported variables give it are replaced by placeholders on the server. Set them to \"Keep\" in the export dialog if it needs their pixels.", p_path, image_token));
	}
	if (!mesh_token.is_empty() && named_meshes == 0) {
		scan_warnings.push_back(vformat("%s reads mesh data (%s) but names no mesh file. Meshes that scenes give it are replaced by placeholders on the server (no triangles). Set them to \"Keep\" in the export dialog if it needs them, for example to build a collision shape.", p_path, mesh_token));
	}
	if (!nav_token.is_empty()) {
		scan_warnings.push_back(vformat("%s builds a navigation mesh at runtime (%s) from meshes. Meshes are placeholders on the server, so the result would be empty. Bake in the editor, or set the meshes to \"Keep\".", p_path, nav_token));
	}
}

void DedicatedServerExportPlugin::_scan_directory(const String &p_dir, int p_depth) const {
	if (p_depth > 24) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (name.begins_with(".")) {
			name = da->get_next();
			continue;
		}
		const String path = p_dir.path_join(name);
		if (da->current_is_dir()) {
			// A folder with its own project.godot is another project.
			if (!FileAccess::exists(path.path_join("project.godot"))) {
				_scan_directory(path, p_depth + 1);
			}
		} else {
			const String ext = name.get_extension().to_lower();
			if (ext == "gd" || ext == "cs") {
				_scan_script(path);
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

void DedicatedServerExportPlugin::_scan_scripts() const {
	if (scanned) {
		return;
	}
	scanned = true;
	script_kept_paths.clear();
	scan_warnings.clear();
	_scan_directory("res://", 0);
}

void DedicatedServerExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	scanned = false;
	_scan_scripts();
	report_removed.clear();
	report_kept.clear();
	report_kept_files.clear();
	report_path = p_path;
}

void DedicatedServerExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || preset->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		return;
	}
	const String kind = _removal_kind(p_type);
	if (kind.is_empty()) {
		return;
	}
	const EditorExportPreset::FileExportMode mode = _get_export_mode_for_path(p_path);
	if (mode == EditorExportPreset::MODE_FILE_STRIP) {
		ReportEntry &e = report_removed[kind];
		e.count++;
		e.bytes += _stored_size(p_path);
	} else if (mode == EditorExportPreset::MODE_FILE_KEEP) {
		const String reason = script_kept_paths.has(p_path) ? String("read as data by ") + script_kept_paths[p_path] : String("set to Keep");
		ReportEntry &e = report_kept[reason.begins_with("read as data") ? String("read as data by a script") : reason];
		e.count++;
		e.bytes += _stored_size(p_path);
		report_kept_files.push_back(p_path + " (" + reason + ")");
	}
}

String DedicatedServerExportPlugin::_build_report() const {
	String text = "Dedicated server export report\n";
	uint64_t removed_total = 0;
	const char *order[] = { "Textures", "Meshes", "Materials", "Sounds", "Fonts" };
	text += "\nReplaced by placeholders (size before; a placeholder takes a few hundred bytes to a few KB):\n";
	bool any = false;
	for (const char *kind : order) {
		if (!report_removed.has(kind)) {
			continue;
		}
		any = true;
		const ReportEntry &e = report_removed[kind];
		removed_total += e.bytes;
		text += vformat("  %s: %d files, %s\n", kind, e.count, String::humanize_size(e.bytes));
	}
	if (!any) {
		text += "  nothing\n";
	}
	text += vformat("  Together about %s less than a normal export.\n", String::humanize_size(removed_total));

	text += "\nKept although visual (and why):\n";
	if (report_kept.is_empty()) {
		text += "  nothing\n";
	}
	for (const KeyValue<String, ReportEntry> &E : report_kept) {
		text += vformat("  %s: %d files, %s\n", E.key, E.value.count, String::humanize_size(E.value.bytes));
	}
	for (const String &f : report_kept_files) {
		text += "    " + f + "\n";
	}
	text += "\nStays in any case: collision shapes, navigation data, animations, scenes, scripts and everything the export dialog marks as Keep.\n";

	if (!scan_warnings.is_empty()) {
		text += "\nWarnings:\n";
		for (const String &w : scan_warnings) {
			text += "  - " + w + "\n";
		}
	}
	text += "\nThe project files were not changed. To see the real sizes, compare the size of this pack with an export of a normal preset.\n";
	return text;
}

void DedicatedServerExportPlugin::_export_end() {
	Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || preset->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		return;
	}
	const String text = _build_report();
	print_line(text);
	for (const String &w : scan_warnings) {
		WARN_PRINT("Dedicated server export: " + w);
	}
	if (!report_path.is_empty()) {
		Ref<FileAccess> f = FileAccess::open(report_path + ".server-report.txt", FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(text);
		}
	}
	if (bool(preset->get(EXAMPLE_FILES_OPTION))) {
		_write_example_files(report_path);
	}
	scanned = false;
}

void DedicatedServerExportPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, EXAMPLE_FILES_OPTION), true));
}

bool DedicatedServerExportPlugin::_get_export_option_visibility(const Ref<EditorExportPlatform> &p_platform, const String &p_option_name) const {
	if (p_option_name == EXAMPLE_FILES_OPTION) {
		Ref<EditorExportPreset> preset = get_export_preset();
		return preset.is_valid() && preset->is_dedicated_server();
	}
	return true;
}

void DedicatedServerExportPlugin::_write_example_files(const String &p_export_path) const {
	if (p_export_path.is_empty()) {
		return;
	}
	Ref<EditorExportPlatform> platform = get_export_platform();
	const bool windows = platform.is_valid() && platform->get_os_name() == "Windows";
	const String dir = p_export_path.get_base_dir();
	String exe = p_export_path.get_file();
	String project = String(GLOBAL_GET("application/config/name")).strip_edges();
	if (project.is_empty()) {
		project = "game";
	}
	if (exe.get_extension().to_lower() == "pck" || exe.get_extension().to_lower() == "zip") {
		exe = exe.get_basename() + (windows ? ".exe" : ".x86_64");
	}
	String service_name = exe.get_basename().to_lower().replace(" ", "-");
	if (service_name.is_empty()) {
		service_name = "game-server";
	}

	// Existing files are never overwritten: the developer may have changed them.
	auto write = [&](const String &p_name, const String &p_text) {
		const String path = dir.path_join(p_name);
		if (FileAccess::exists(path)) {
			return;
		}
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(p_text);
			print_line("Dedicated server export: wrote example file " + path);
		}
	};

	write("server.cfg", "; Settings of the server. ServerRuntime reads this file (next to the program), command line options and\n; SERVER_<NAME> environment variables win over it. Remove the semicolon to use a line.\n[server]\n;port=7777\n;max_players=16\n;password=\n");
	if (windows) {
		write("start-server.bat", "@echo off\r\nrem Starts the dedicated server of " + project + ". Options after -- are read by the game (see server.cfg).\r\ncd /d \"%~dp0\"\r\n\"" + exe + "\" -- --server %*\r\n");
		return;
	}
	write("start-server.sh", "#!/bin/sh\n# Starts the dedicated server of " + project + ". Options after -- are read by the game (see server.cfg).\ncd \"$(dirname \"$0\")\" || exit 1\nexec ./" + exe + " -- --server \"$@\"\n");
	write(service_name + ".service", "# systemd unit. Copy the folder to /opt/" + service_name + ", then:\n#   sudo cp " + service_name + ".service /etc/systemd/system/ && sudo systemctl enable --now " + service_name + "\n# Stopping sends SIGTERM; the game gets time to save (see ServerRuntime.shutdown_requested).\n[Unit]\nDescription=" + project + " dedicated server\nAfter=network-online.target\nWants=network-online.target\n\n[Service]\nType=simple\nUser=gameserver\nWorkingDirectory=/opt/" + service_name + "\nExecStart=/opt/" + service_name + "/" + exe + " -- --server --config=/opt/" + service_name + "/server.cfg\nRestart=on-failure\nKillSignal=SIGTERM\nTimeoutStopSec=45\nStandardInput=null\nNoNewPrivileges=true\nProtectSystem=strict\nReadWritePaths=/opt/" + service_name + "\n\n[Install]\nWantedBy=multi-user.target\n");
	write("Dockerfile", "# Build:  docker build -t " + service_name + " .\n# Run:    docker run -d -i --name " + service_name + " -p 7777:7777/udp " + service_name + "\n# (-i keeps the terminal commands of ServerRuntime working, docker stop sends SIGTERM)\nFROM debian:stable-slim\nRUN useradd --create-home gameserver\nWORKDIR /srv/game\nCOPY --chown=gameserver:gameserver . /srv/game\nRUN chmod +x /srv/game/" + exe + "\nUSER gameserver\nEXPOSE 7777/udp\nSTOPSIGNAL SIGTERM\nENTRYPOINT [\"/srv/game/" + exe + "\", \"--\", \"--server\"]\n");
}
