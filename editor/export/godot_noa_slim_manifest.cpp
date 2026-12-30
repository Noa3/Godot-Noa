/**************************************************************************/
/*  godot_noa_slim_manifest.cpp                                           */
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

#include "godot_noa_slim_manifest.h"

#include <initializer_list>

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/zip_io.h"
#include "core/object/class_db.h"
#include "core/os/time.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/version.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_build_profile.h"

String GodotNoaSlimManifest::get_engine_version() {
	return vformat("%d.%d.%s", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, GODOT_VERSION_STATUS);
}

Dictionary GodotNoaSlimManifest::read(const String &p_zip_path) {
	Dictionary result;
	Ref<FileAccess> io_fa;
	zlib_filefunc64_def io = zipio_create_io(&io_fa);
	unzFile pkg = unzOpen2_64(p_zip_path.utf8().get_data(), &io);
	if (!pkg) {
		return result;
	}
	if (unzLocateFile(pkg, FILE_NAME, 1) == UNZ_OK) {
		unz_file_info64 info;
		unzGetCurrentFileInfo64(pkg, &info, nullptr, 0, nullptr, 0, nullptr, 0);
		bool ok = false;
		if (info.uncompressed_size > 0 && info.uncompressed_size < 4 * 1024 * 1024 && unzOpenCurrentFile(pkg) == UNZ_OK) {
			Vector<uint8_t> data;
			data.resize(info.uncompressed_size);
			const int read = unzReadCurrentFile(pkg, data.ptrw(), data.size());
			unzCloseCurrentFile(pkg);
			if (read == data.size()) {
				Ref<JSON> json;
				json.instantiate();
				if (json->parse(String::utf8(reinterpret_cast<const char *>(data.ptr()), data.size())) == OK && json->get_data().get_type() == Variant::DICTIONARY) {
					result = json->get_data();
					ok = true;
				}
			}
		}
		if (!ok) {
			// The file is there but cannot be used: report it as a template of an unknown format, never as a stock template.
			result = Dictionary();
			result["format"] = -1;
		}
	}
	unzClose(pkg);
	return result;
}

Error GodotNoaSlimManifest::write(const String &p_zip_path, const Dictionary &p_manifest) {
	if (!read(p_zip_path).is_empty()) {
		return ERR_ALREADY_EXISTS;
	}
	const CharString text = JSON::stringify(p_manifest, "\t").utf8();

	Ref<FileAccess> fa;
	zlib_filefunc64_def io = zipio_create_io(&fa);
	zipFile zf = zipOpen2_64(p_zip_path.utf8().get_data(), APPEND_STATUS_ADDINZIP, nullptr, &io);
	if (!zf) {
		return ERR_FILE_CANT_OPEN;
	}
	zip_fileinfo zipfi;
	memset(&zipfi, 0, sizeof(zipfi));
	const Dictionary now = Time::get_singleton()->get_datetime_dict_from_system();
	zipfi.tmz_date.tm_year = now["year"];
	zipfi.tmz_date.tm_mon = int(now["month"]) - 1;
	zipfi.tmz_date.tm_mday = now["day"];
	zipfi.tmz_date.tm_hour = now["hour"];
	zipfi.tmz_date.tm_min = now["minute"];
	zipfi.tmz_date.tm_sec = now["second"];
	zipfi.external_fa = (0100644 << 16L);

	int err = zipOpenNewFileInZip4_64(zf, FILE_NAME, &zipfi, nullptr, 0, nullptr, 0, nullptr, Z_DEFLATED, Z_DEFAULT_COMPRESSION, 0, -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY, nullptr, 0, 0x032D, 1 << 11, 0);
	if (err == ZIP_OK) {
		err = godot_zip_write_file(zf, reinterpret_cast<const uint8_t *>(text.get_data()), text.length());
		const int close_file = zipCloseFileInZip(zf);
		if (err == ZIP_OK) {
			err = close_file;
		}
	}
	const int close_zip = zipClose(zf, nullptr);
	return (err == ZIP_OK && close_zip == ZIP_OK) ? OK : FAILED;
}

Dictionary GodotNoaSlimManifest::make(const Dictionary &p_profile, const Dictionary &p_left_out_modules, bool p_threads, bool p_extensions, bool p_debug) {
	Dictionary m;
	m["format"] = FORMAT;
	m["kind"] = "slim";
	m["platform"] = "web";
	m["target"] = p_debug ? "template_debug" : "template_release";
	m["engine_version"] = get_engine_version();
	m["engine_hash"] = String(GODOT_VERSION_HASH);
	m["webgpu"] = false; // Slim templates are built for the WebGL renderer only.
	m["threads"] = p_threads;
	m["extensions"] = p_extensions;
	m["scan_complete"] = p_profile.get("scan_complete", true);
	m["disabled_classes"] = p_profile.get("disabled_classes", Array());
	m["used_classes"] = p_profile.get("used_classes", Array());
	m["disabled_build_options"] = p_profile.get("disabled_build_options", Dictionary());
	m["keep_modules"] = p_profile.get("keep_modules", "");
	m["left_out_modules"] = p_left_out_modules;
	m["parts_dropped"] = Array(); // Only build_slim_template.py leaves engine parts out (modules the class scan cannot judge).
	m["fallback_text_server"] = false;
	m["built_by"] = "editor";
	return m;
}

// Everything below checks a project against a manifest.

static const char *TEXT_EXTENSIONS[] = { "gd", "tscn", "tres", "cs", "gdextension", "godot", "cfg", "txt", "json", "shader", nullptr };

static bool _is_text_ext(const String &p_ext) {
	for (int i = 0; TEXT_EXTENSIONS[i]; i++) {
		if (p_ext == TEXT_EXTENSIONS[i]) {
			return true;
		}
	}
	return false;
}

static void _collect_files(const String &p_dir, Vector<String> &r_files) {
	for (const String &f : DirAccess::get_files_at(p_dir)) {
		if (!f.begins_with("godot-noa-build-profile")) { // Written by the slim build into the project; it names every engine class.
			r_files.push_back(p_dir.path_join(f));
		}
	}
	for (const String &d : DirAccess::get_directories_at(p_dir)) {
		if (!d.begins_with(".") && d != "node_modules") {
			_collect_files(p_dir.path_join(d), r_files);
		}
	}
}

static bool _slim_manifest_is_ident_char(char32_t c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Lower case, without white space: "Image . load" and "image.load" look the same.
static String _compact(const String &p_text) {
	String out;
	const String lower = p_text.to_lower();
	const char32_t *s = lower.ptr();
	for (int i = 0; i < lower.length(); i++) {
		if (s[i] != ' ' && s[i] != '\t' && s[i] != '\n' && s[i] != '\r') {
			out += s[i];
		}
	}
	return out;
}

// True when p_needle (lower case) occurs in the compact text and, when p_word_end is set, is not followed by a name character.
static bool _has(const String &p_compact, const String &p_needle, bool p_word_end = false) {
	int from = 0;
	while (true) {
		const int at = p_compact.find(p_needle, from);
		if (at < 0) {
			return false;
		}
		const int end = at + p_needle.length();
		if (!p_word_end || end >= p_compact.length() || !_slim_manifest_is_ident_char(p_compact[end])) {
			return true;
		}
		from = at + 1;
	}
}

struct _ProjectView {
	Vector<String> files;
	HashMap<String, String> texts; // Path (res://) to the text of the files that the scan reads.
	HashSet<String> words; // Every name that appears in those texts.

	// Paths of code and scene files (the rules look for engine use there).
	Vector<String> code;

	String first_with_ext(const char *p_a, const char *p_b = nullptr, const char *p_c = nullptr, const char *p_d = nullptr) const {
		for (const String &f : files) {
			const String e = f.get_extension().to_lower();
			if (e == p_a || (p_b && e == p_b) || (p_c && e == p_c) || (p_d && e == p_d)) {
				return f;
			}
		}
		return String();
	}
};

static void _build_view(_ProjectView &r_view) {
	_collect_files("res://", r_view.files);
	for (const String &f : r_view.files) {
		const String ext = f.get_extension().to_lower();
		if (!_is_text_ext(ext)) {
			continue;
		}
		Ref<FileAccess> fa = FileAccess::open(f, FileAccess::READ);
		if (fa.is_null() || fa->get_length() > 8 * 1024 * 1024) {
			continue;
		}
		const String text = fa->get_as_text();
		r_view.texts[f] = text;
		if (ext == "gd" || ext == "cs" || ext == "tscn" || ext == "tres") {
			r_view.code.push_back(f);
		}
		const int len = text.length();
		const char32_t *s = text.ptr();
		int i = 0;
		while (i < len) {
			if (_slim_manifest_is_ident_char(s[i]) && !(s[i] >= '0' && s[i] <= '9')) {
				int j = i + 1;
				while (j < len && _slim_manifest_is_ident_char(s[j])) {
					j++;
				}
				r_view.words.insert(text.substr(i, j - i));
				i = j;
			} else {
				i++;
			}
		}
	}
}

static String _first_code_with(const _ProjectView &p_view, const Vector<String> &p_literals, bool p_compact_rules, const Vector<String> &p_word_end_literals, bool p_user_load) {
	for (const String &f : p_view.code) {
		const String &text = p_view.texts[f];
		for (const String &l : p_literals) {
			if (text.contains(l)) {
				return f;
			}
		}
		if (p_compact_rules) {
			const String c = _compact(text);
			for (const String &l : p_literals) {
				if (!l.is_empty() && c.contains(l.to_lower())) {
					return f;
				}
			}
			for (const String &l : p_word_end_literals) {
				if (_has(c, l, true)) {
					return f;
				}
			}
			if (p_user_load && c.contains(".load(\"user://")) {
				return f;
			}
		}
	}
	return String();
}

static Vector<String> _vec(std::initializer_list<const char *> p_list) {
	Vector<String> v;
	for (const char *s : p_list) {
		v.push_back(s);
	}
	return v;
}

// The rules of tools/godot-noa/slim_parts_scan.py. Returns one line for every dropped part that the project needs.
static void _check_parts(const Dictionary &p_manifest, const _ProjectView &p_view, bool p_has_gdextension, Vector<String> &r_problems) {
	const Array parts = p_manifest.get("parts_dropped", Array());
	if (parts.is_empty()) {
		return;
	}
	if (p_has_gdextension) {
		r_problems.push_back(TTR("The project has a GDExtension, which can use any engine part, but the template leaves some out."));
		return;
	}
	const String pack_code = _first_code_with(p_view, _vec({ "load_resource_pack", "ContentPacks", "ContentGroups", "ContentDownloadScreen", "ContentOperation" }), false, Vector<String>(), false);
	const String model_code = _first_code_with(p_view, _vec({ "GLTFDocument", "GLTFState", "FBXDocument", "FBXState", "append_from_file", "append_from_buffer" }), false, Vector<String>(), false);
	// Same words as JPEG_USE in the Python scan: "jpg", "jpeg", "load_from_file", "load_jpg", "save_jpg", Image.load, ResourceLoader.load, load("user://...").
	const String jpeg_code = _first_code_with(p_view, _vec({ "jpg", "jpeg", "load_from_file", "load_jpg", "save_jpg" }), true, _vec({ "image.load", "resourceloader.load" }), true);
	const String image_code = _first_code_with(p_view, _vec({ "exr", "basis", "ktx", "load_from_file" }), true, _vec({ "image.load" }), true);

	for (int i = 0; i < parts.size(); i++) {
		Dictionary part = parts[i];
		const String id = part.get("id", "");
		if (id == "jpg") {
			String file = !pack_code.is_empty() ? pack_code : model_code;
			if (file.is_empty()) {
				file = p_view.first_with_ext("jpg", "jpeg");
			}
			if (file.is_empty()) {
				file = jpeg_code;
			}
			if (!file.is_empty()) {
				r_problems.push_back(vformat(TTR("JPEG decoder (module jpg): %s may need it."), file));
			}
		} else if (id == "mbedtls") {
			Array classes = part.get("classes", Array());
			String used_class;
			for (int j = 0; j < classes.size() && used_class.is_empty(); j++) {
				if (p_view.words.has(String(classes[j]))) {
					used_class = classes[j];
				}
			}
			if (!used_class.is_empty()) {
				r_problems.push_back(vformat(TTR("TLS and crypto (module mbedtls): the project uses %s."), used_class));
			} else if (!pack_code.is_empty()) {
				r_problems.push_back(vformat(TTR("TLS and crypto (module mbedtls): %s loads extra packs whose scripts are unknown."), pack_code));
			}
		} else if (id == "gltf") {
			String gltf_name;
			for (const String &w : p_view.words) {
				if (w.begins_with("GLTF") || w.begins_with("FBX")) {
					gltf_name = w;
					break;
				}
			}
			if (!pack_code.is_empty()) {
				r_problems.push_back(vformat(TTR("glTF and FBX loading (module gltf): %s loads extra packs whose content is unknown."), pack_code));
			} else if (!model_code.is_empty() || !gltf_name.is_empty()) {
				r_problems.push_back(vformat(TTR("glTF and FBX loading (module gltf): the project uses %s."), model_code.is_empty() ? gltf_name : model_code));
			}
		} else if (id == "tinyexr") {
			String file = pack_code;
			if (file.is_empty()) {
				file = p_view.first_with_ext("exr", "basis", "ktx", "ktx2");
			}
			if (file.is_empty()) {
				for (const String &f : p_view.files) {
					if (f.get_extension().to_lower() == "import") {
						const String text = FileAccess::get_file_as_string(f);
						if (text.contains("\ncompress/mode=4")) {
							file = f;
							break;
						}
					}
				}
			}
			if (file.is_empty()) {
				file = image_code;
			}
			if (!file.is_empty()) {
				r_problems.push_back(vformat(TTR("EXR, Basis Universal and KTX pictures (modules tinyexr, basis_universal, ktx): %s may need them."), file));
			}
		} else if (id == "option:disable_advanced_gui") {
			Array classes = part.get("classes", Array());
			String used_class;
			for (int j = 0; j < classes.size() && used_class.is_empty(); j++) {
				if (p_view.words.has(String(classes[j]))) {
					used_class = classes[j];
				}
			}
			String why;
			if (!used_class.is_empty()) {
				why = vformat(TTR("the project uses %s"), used_class);
			} else {
				const String binary = p_view.first_with_ext("scn", "res");
				if (!binary.is_empty()) {
					why = vformat(TTR("%s is a binary scene or resource that the scan cannot read"), binary);
				} else if (p_view.words.has("ClassDB")) {
					why = TTR("a script uses ClassDB");
				} else if (!pack_code.is_empty()) {
					why = vformat(TTR("%s loads extra packs whose scenes are unknown"), pack_code);
				}
			}
			if (!why.is_empty()) {
				r_problems.push_back(vformat(TTR("Advanced GUI classes (Tree, RichTextLabel, PopupMenu, ...): %s."), why));
			}
		}
	}
}

struct _ScriptRange {
	int lo, hi;
};

// Unicode blocks that need shaping or bidirectional layout (the same as text_server_scan.py).
static const _ScriptRange COMPLEX_SCRIPTS[] = {
	{ 0x0590, 0x08FF }, // Hebrew, Arabic, Syriac, Thaana, Arabic extended.
	{ 0x0900, 0x0DFF }, // Indic scripts and Sinhala.
	{ 0x0E00, 0x0FFF }, // Thai, Lao, Tibetan.
	{ 0x1000, 0x109F }, // Myanmar.
	{ 0x1780, 0x18AF }, // Khmer, Mongolian.
	{ 0x19E0, 0x19FF }, // Khmer symbols.
	{ 0xFB1D, 0xFDFF }, // Hebrew and Arabic presentation forms.
	{ 0xFE70, 0xFEFF }, // Arabic presentation forms B.
};

static bool _has_complex_script(const String &p_text) {
	const char32_t *s = p_text.ptr();
	for (int i = 0; i < p_text.length(); i++) {
		if ((int)s[i] < 0x0590) {
			continue;
		}
		for (const _ScriptRange &r : COMPLEX_SCRIPTS) {
			if ((int)s[i] >= r.lo && (int)s[i] <= r.hi) {
				return true;
			}
		}
	}
	return false;
}

// Looks at the scripts, scenes and resources, and at translation files (language codes in them are not looked at).
static String _find_complex_script(const _ProjectView &p_view) {
	for (const KeyValue<String, String> &kv : p_view.texts) {
		if (_has_complex_script(kv.value)) {
			return kv.key;
		}
	}
	for (const String &f : p_view.files) {
		const String ext = f.get_extension().to_lower();
		if (ext == "po" || ext == "pot" || ext == "csv" || ext == "ini") {
			Ref<FileAccess> fa = FileAccess::open(f, FileAccess::READ);
			if (fa.is_valid() && fa->get_length() <= 8 * 1024 * 1024 && _has_complex_script(fa->get_as_text())) {
				return f;
			}
		}
	}
	return String();
}

static String _readable_option(const String &p_key) {
	if (p_key.begins_with("module_") && p_key.ends_with("_enabled")) {
		return vformat(TTR("module %s"), p_key.trim_prefix("module_").trim_suffix("_enabled"));
	}
	if (p_key == "disable_3d") {
		return TTR("3D (disable_3d)");
	}
	if (p_key == "disable_advanced_gui") {
		return TTR("advanced GUI (disable_advanced_gui)");
	}
	return p_key;
}

static String _join_limited(const Vector<String> &p_items, int p_limit = 12) {
	String out;
	for (int i = 0; i < p_items.size() && i < p_limit; i++) {
		out += String(i ? ", " : "") + p_items[i];
	}
	if (p_items.size() > p_limit) {
		out += vformat(TTR(" and %d more"), p_items.size() - p_limit);
	}
	return out;
}

String GodotNoaSlimManifest::check_project(const Dictionary &p_manifest, bool p_threads, bool p_extensions, bool p_webgpu) {
	if (int(p_manifest.get("format", 0)) != FORMAT) {
		return TTR("The slim template has a manifest in a format that this editor does not know. Build the template again with this version, or use the Full template.");
	}
	if (String(p_manifest.get("platform", "")) != "web") {
		return TTR("The slim template is not made for Web.");
	}
	const String built = p_manifest.get("engine_version", "");
	if (built != get_engine_version()) {
		return vformat(TTR("The slim template was built from engine version %s, this editor is %s. Build it again, or use the Full template."), built, get_engine_version());
	}
	if (bool(p_manifest.get("webgpu", false)) != p_webgpu) {
		return p_webgpu ? TTR("The project renders with WebGPU, but the slim template was built for WebGL. Use the full WebGPU template.") : TTR("The slim template was built for WebGPU, but the project renders with WebGL.");
	}
	if (bool(p_manifest.get("threads", false)) != p_threads) {
		return p_threads ? TTR("The preset asks for Thread Support, but the slim template was built without it.") : TTR("The slim template was built with Thread Support, but the preset has it turned off.");
	}
	if (bool(p_manifest.get("extensions", false)) != p_extensions) {
		return p_extensions ? TTR("The preset asks for Extensions Support, but the slim template was built without it.") : TTR("The slim template was built with Extensions Support, but the preset has it turned off.");
	}

	const Array disabled_classes = p_manifest.get("disabled_classes", Array());
	const Dictionary left_out = p_manifest.get("left_out_modules", Dictionary());
	const Dictionary template_options = p_manifest.get("disabled_build_options", Dictionary());
	const Array parts = p_manifest.get("parts_dropped", Array());
	const bool fallback_text = p_manifest.get("fallback_text_server", false);
	if (disabled_classes.is_empty() && left_out.is_empty() && template_options.is_empty() && parts.is_empty() && !fallback_text) {
		return String(); // Nothing is left out.
	}

	// Scan the project the way the template build did.
	const String cache_dir = EditorPaths::get_singleton()->get_cache_dir().path_join("godot_noa_slim");
	DirAccess::make_dir_recursive_absolute(cache_dir);
	const String profile_path = cache_dir.path_join("check_profile.json");
	if (EditorBuildProfileManager::get_singleton()->detect_and_save(profile_path) != OK) {
		return TTR("The project could not be scanned for the engine classes it uses, so the slim template cannot be checked.");
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(profile_path)) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return TTR("The scan of the project gave no usable result, so the slim template cannot be checked.");
	}
	const Dictionary project = json->get_data();

	_ProjectView view;
	_build_view(view);
	const bool has_gdextension = !view.first_with_ext("gdextension").is_empty();

	Vector<String> problems;
	if (!bool(project.get("scan_complete", true))) {
		problems.push_back(TTR("The project has C# code, which can use any engine class. A slim template is only safe for projects that the scan can read completely."));
	}
	if (has_gdextension && parts.is_empty()) {
		problems.push_back(vformat(TTR("The project has a GDExtension (%s), which can use any engine class."), view.first_with_ext("gdextension")));
	}

	// 1. Engine classes: the template misses the ones in its list of disabled classes (with every class that inherits from
	// them) and the classes of the modules that were left out.
	// The scan also lists classes that only come in as dependencies of editor classes (Button, Tree, ... in a 2D game), whatever
	// the project does. Everything that the template's own scan listed was accepted when it was built.
	const Array used_classes = project.get("used_classes", Array());
	const Array template_used = p_manifest.get("used_classes", Array());
	HashSet<String> template_used_set;
	for (int i = 0; i < template_used.size(); i++) {
		template_used_set.insert(String(template_used[i]));
	}
	Vector<String> missing_classes;
	for (int i = 0; i < used_classes.size(); i++) {
		const StringName used = String(used_classes[i]);
		if (template_used_set.has(String(used))) {
			continue;
		}
		bool absent = false;
		for (int j = 0; j < disabled_classes.size() && !absent; j++) {
			const StringName d = String(disabled_classes[j]);
			absent = used == d || ClassDB::is_parent_class(used, d);
		}
		String module_name;
		if (!absent) {
			for (const KeyValue<Variant, Variant> &kv : left_out) {
				const Array module_classes = kv.value;
				if (module_classes.has(String(used))) {
					absent = true;
					module_name = kv.key;
					break;
				}
			}
		}
		if (absent) {
			missing_classes.push_back(module_name.is_empty() ? String(used) : vformat("%s (module %s)", String(used), module_name));
		}
	}
	missing_classes.sort();
	if (!missing_classes.is_empty()) {
		problems.push_back(vformat(TTR("Engine classes that the project uses but the template does not have: %s."), _join_limited(missing_classes)));
	}

	// 2. Build options: what the template turned off, the project's own scan must turn off too. Parts that the Python tool
	// left out on its own rules are checked by those rules below.
	HashSet<String> part_options;
	for (int i = 0; i < parts.size(); i++) {
		const String id = Dictionary(parts[i]).get("id", "");
		if (id.begins_with("option:")) {
			part_options.insert(id.trim_prefix("option:"));
		} else {
			part_options.insert("module_" + id + "_enabled");
			if (id == "tinyexr") {
				part_options.insert("module_basis_universal_enabled");
				part_options.insert("module_ktx_enabled");
			} else if (id == "gltf") {
				part_options.insert("module_fbx_enabled");
			}
		}
	}
	if (fallback_text) {
		part_options.insert("module_text_server_adv_enabled");
		part_options.insert("module_text_server_fb_enabled");
	}
	const Dictionary project_options = project.get("disabled_build_options", Dictionary());
	Vector<String> missing_options;
	for (const KeyValue<Variant, Variant> &kv : template_options) {
		const String key = kv.key;
		if (part_options.has(key)) {
			continue;
		}
		if (!project_options.has(key) || bool(project_options[key]) != bool(kv.value)) {
			missing_options.push_back(_readable_option(key));
		}
	}
	missing_options.sort();
	if (!missing_options.is_empty()) {
		problems.push_back(vformat(TTR("Engine features that the project needs but the template has turned off: %s."), _join_limited(missing_options)));
	}

	// 3. Engine parts the Python tool left out by reading the project's files.
	_check_parts(p_manifest, view, has_gdextension, problems);
	if (fallback_text) {
		const String file = _find_complex_script(view);
		if (!file.is_empty()) {
			problems.push_back(vformat(TTR("The template has no advanced text server, but %s has right-to-left or complex script text."), file));
		}
	}

	if (problems.is_empty()) {
		return String();
	}
	String text;
	for (const String &p : problems) {
		text += "- " + p + "\n";
	}
	return text;
}
