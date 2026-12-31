/**************************************************************************/
/*  godot_noa_streaming_convert.cpp                                       */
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

#include "godot_noa_streaming_convert.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/image_loader.h"
#include "core/io/marshalls.h"
#include "core/templates/hash_set.h"
#include "editor/translations/editor_translation.h"

// ----------------------------------------------------------------------------------------------------------------
// Qualify.

GodotNoaStreamingConvert::Settings GodotNoaStreamingConvert::Settings::from_project_settings() {
	Settings s;
	if (ProjectSettings::get_singleton()->has_setting(SETTING_MIN_SIZE)) {
		s.min_size = GLOBAL_GET(SETTING_MIN_SIZE);
	}
	if (ProjectSettings::get_singleton()->has_setting(SETTING_EXCLUDE)) {
		s.exclude = GLOBAL_GET(SETTING_EXCLUDE);
	}
	return s;
}

static Variant _param(const Ref<ConfigFile> &p_import, const String &p_key, const Variant &p_default) {
	return p_import->get_value("params", p_key, p_default);
}

// The options of the texture importer that the streamed importer cannot do. The streamed importer always makes
// mipmaps and VRAM compresses, so only the settings that change the picture or the file are listed.
bool GodotNoaStreamingConvert::can_carry_over_options(const Ref<ConfigFile> &p_import, String &r_unsupported) {
	r_unsupported = String();
	struct Check {
		const char *key;
		Variant default_value;
	};
	const Check checks[] = {
		{ "mipmaps/limit", -1 },
		{ "mipmaps/preserve_alpha_test_coverage", false },
		{ "process/channel_remap/red", 0 },
		{ "process/channel_remap/green", 1 },
		{ "process/channel_remap/blue", 2 },
		{ "process/channel_remap/alpha", 3 },
		{ "process/premult_alpha", false },
		{ "process/normal_map_invert_y", false },
		{ "process/hdr_as_srgb", false },
		{ "process/hdr_clamp_exposure", false },
		{ "process/size_limit", 0 },
		{ "export/lower_resolution", 0 },
	};
	for (const Check &c : checks) {
		if (_param(p_import, c.key, c.default_value) != c.default_value) {
			r_unsupported = c.key;
			return false;
		}
	}
	if (bool(_param(p_import, "compress/high_quality", false)) && int(_param(p_import, "compress/high_quality_mode", 0)) != 0) {
		r_unsupported = "compress/high_quality_mode";
		return false;
	}
	return true;
}

GodotNoaStreamingConvert::Decision GodotNoaStreamingConvert::qualify(const Input &p_input, const Settings &p_settings) {
	Decision d;
	ERR_FAIL_COND_V(p_input.import.is_null(), d);
	const Ref<ConfigFile> &cf = p_input.import;

	const String importer = cf->get_value("remap", "importer", "");
	if (importer == "streamed_texture_2d") {
		d.reason = REASON_ALREADY_STREAMED;
		return d;
	}
	if (importer != "texture") {
		d.reason = REASON_NOT_TEXTURE;
		return d;
	}
	for (const String &pattern : p_settings.exclude) {
		if (!pattern.is_empty() && p_input.source_path.match(pattern)) {
			d.reason = REASON_EXCLUDED;
			d.detail = pattern;
			return d;
		}
	}
	if (p_input.width <= 0 || p_input.height <= 0) {
		d.reason = REASON_UNKNOWN_SIZE;
		return d;
	}
	if (MAX(p_input.width, p_input.height) < p_settings.min_size) {
		d.reason = REASON_TOO_SMALL;
		return d;
	}
	if (int(_param(cf, "compress/mode", 0)) != 2) {
		d.reason = REASON_NOT_VRAM_COMPRESSED;
		return d;
	}
	if (!bool(_param(cf, "mipmaps/generate", false))) {
		d.reason = REASON_NO_MIPMAPS;
		return d;
	}
	String unsupported;
	if (!can_carry_over_options(cf, unsupported)) {
		d.reason = REASON_UNSUPPORTED_OPTION;
		d.detail = unsupported;
		return d;
	}
	if (bool(_param(cf, "process/fix_alpha_border", false)) && p_input.has_alpha) {
		d.reason = REASON_ALPHA_BORDER;
		return d;
	}
	if (p_input.usage.used_outside_3d) {
		d.reason = REASON_USED_OUTSIDE_3D;
		d.detail = p_input.usage.outside_detail;
		return d;
	}
	if (p_input.usage.used_by_script) {
		d.reason = REASON_USED_BY_SCRIPT;
		return d;
	}
	if (!p_input.usage.used_in_3d) {
		d.reason = REASON_NO_3D_USE;
		return d;
	}
	d.reason = REASON_OK;
	return d;
}

String GodotNoaStreamingConvert::get_reason_text(const Decision &p_decision) {
	switch (p_decision.reason) {
		case REASON_OK:
			return TTR("Can be converted.");
		case REASON_NOT_TEXTURE:
			return TTR("Not imported as a plain texture (other importer).");
		case REASON_ALREADY_STREAMED:
			return TTR("Already streamed.");
		case REASON_EXCLUDED:
			return vformat(TTR("Excluded by \"%s\" in the project settings."), p_decision.detail);
		case REASON_UNKNOWN_SIZE:
			return TTR("Not imported yet, or the imported file cannot be read.");
		case REASON_TOO_SMALL:
			return TTR("Smaller than the minimum size; streaming saves little here.");
		case REASON_NOT_VRAM_COMPRESSED:
			return TTR("Not VRAM compressed, so it is not a 3D texture yet (the importer converts it when it first appears in 3D).");
		case REASON_NO_MIPMAPS:
			return TTR("Has no mipmaps; streaming needs them.");
		case REASON_UNSUPPORTED_OPTION:
			return vformat(TTR("The import option \"%s\" is not supported by the streamed importer."), p_decision.detail);
		case REASON_ALPHA_BORDER:
			return TTR("Has transparency and \"Fix Alpha Border\" is on; the streamed importer cannot do that, the edges would change.");
		case REASON_USED_OUTSIDE_3D:
			return vformat(TTR("Also used outside of 3D materials (%s); streaming could leave it blurry there."), p_decision.detail);
		case REASON_USED_BY_SCRIPT:
			return TTR("Its path appears in a script, so how it is used is not known.");
		case REASON_NO_3D_USE:
			return TTR("No 3D material that uses it was found in the text scenes and resources.");
	}
	return String();
}

// ----------------------------------------------------------------------------------------------------------------
// Files.

Error GodotNoaStreamingConvert::write_file_atomic(const String &p_path, const Vector<uint8_t> &p_data) {
	const String tmp = p_path + ".tmp";
	{
		Error err;
		Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::WRITE, &err);
		if (f.is_null()) {
			return err;
		}
		f->store_buffer(p_data.ptr(), p_data.size());
		if (f->get_error() != OK) {
			const Error werr = f->get_error();
			f.unref();
			Ref<DirAccess> da = DirAccess::create_for_path(tmp);
			da->remove(tmp);
			return werr;
		}
	}
	Ref<DirAccess> da = DirAccess::create_for_path(p_path);
	ERR_FAIL_COND_V(da.is_null(), ERR_CANT_CREATE);
	const Error err = da->rename(tmp, p_path);
	if (err != OK) {
		da->remove(tmp);
	}
	return err;
}

static Vector<uint8_t> _string_to_bytes(const String &p_text) {
	const CharString cs = p_text.utf8();
	Vector<uint8_t> bytes;
	bytes.resize(cs.length());
	memcpy(bytes.ptrw(), cs.get_data(), cs.length());
	return bytes;
}

bool GodotNoaStreamingConvert::read_texture_size(const String &p_imported_path, int &r_width, int &r_height) {
	Ref<FileAccess> f = FileAccess::open(p_imported_path, FileAccess::READ);
	if (f.is_null()) {
		return false;
	}
	uint8_t header[16];
	if (f->get_buffer(header, 16) != 16) {
		return false;
	}
	// "GST2" (compressed texture) or "GSTF"-less ctex: magic, version, width, height.
	if (header[0] != 'G' || header[1] != 'S' || header[2] != 'T' || header[3] != '2') {
		return false;
	}
	r_width = decode_uint32(&header[8]);
	r_height = decode_uint32(&header[12]);
	return r_width > 0 && r_height > 0;
}

String GodotNoaStreamingConvert::make_streamed_import_text(const Ref<ConfigFile> &p_import) {
	Ref<ConfigFile> out;
	out.instantiate();

	// [remap] and [deps] stay as they are, only the importer changes. The old `path` and `type` stay until the
	// editor has reimported the file, so the texture keeps loading while that happens.
	for (const String &section : { String("remap"), String("deps") }) {
		if (!p_import->has_section(section)) {
			continue;
		}
		for (const String &key : p_import->get_section_keys(section)) {
			out->set_value(section, key, p_import->get_value(section, key));
		}
	}
	out->set_value("remap", "importer", "streamed_texture_2d");

	out->set_value("params", "compress/high_quality", _param(p_import, "compress/high_quality", false));
	out->set_value("params", "compress/hdr_compression", _param(p_import, "compress/hdr_compression", 1));
	out->set_value("params", "compress/normal_map", _param(p_import, "compress/normal_map", 0));
	out->set_value("params", "compress/channel_pack", _param(p_import, "compress/channel_pack", 0));
	out->set_value("params", "roughness/mode", _param(p_import, "roughness/mode", 0));
	out->set_value("params", "roughness/src_normal", _param(p_import, "roughness/src_normal", ""));
	out->set_value("params", "streaming/min_lod_override", 0);
	out->set_value("params", "streaming/max_lod_override", 0);
	return out->encode_to_text();
}

// The editor rewrites a `.import` file when it reimports (new `path`, `dest_files`, ...), so "did the person change
// something" is judged on the import options only.
static String _params_signature(const Ref<ConfigFile> &p_import) {
	String signature;
	if (p_import->has_section("params")) {
		for (const String &key : p_import->get_section_keys("params")) {
			signature += key + "=" + String(p_import->get_value("params", key).get_construct_string()) + "\n";
		}
	}
	return signature.md5_text();
}

// Backup file: [backup] version, then one [entry_N] per file with the source path, the original bytes (Base64) and
// a signature of the import options that were written in their place.
static Ref<ConfigFile> _load_backup(const String &p_backup_path) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (FileAccess::exists(p_backup_path)) {
		if (cf->load(p_backup_path) != OK) {
			return Ref<ConfigFile>();
		}
	}
	return cf;
}

static Vector<String> _backup_sections(const Ref<ConfigFile> &p_backup) {
	Vector<String> sections;
	for (const String &s : p_backup->get_sections()) {
		if (s.begins_with("entry_")) {
			sections.push_back(s);
		}
	}
	return sections;
}

static Vector<uint8_t> _base64_decode(const String &p_text) {
	const CharString cs = p_text.ascii();
	Vector<uint8_t> out;
	out.resize(cs.length() / 4 * 3 + 3);
	size_t len = 0;
	if (CryptoCore::b64_decode(out.ptrw(), out.size(), &len, (const uint8_t *)cs.get_data(), cs.length()) != OK) {
		return Vector<uint8_t>();
	}
	out.resize(len);
	return out;
}

GodotNoaStreamingConvert::AutoMode GodotNoaStreamingConvert::get_auto_mode() {
	if (!ProjectSettings::get_singleton()->has_setting(SETTING_MODE)) {
		return AUTO_OFF;
	}
	return AutoMode(CLAMP(int(GLOBAL_GET(SETTING_MODE)), int(AUTO_OFF), int(AUTO_CONVERT)));
}

HashSet<String> GodotNoaStreamingConvert::load_skip_list(const String &p_skip_path) {
	HashSet<String> skip;
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (!p_skip_path.is_empty() && FileAccess::exists(p_skip_path) && cf->load(p_skip_path) == OK) {
		for (const String &s : PackedStringArray(cf->get_value("skip", "sources", PackedStringArray()))) {
			skip.insert(s);
		}
	}
	return skip;
}

static Error _save_skip_list(const String &p_skip_path, const HashSet<String> &p_skip) {
	Vector<String> sorted;
	for (const String &s : p_skip) {
		sorted.push_back(s);
	}
	sorted.sort();
	if (sorted.is_empty()) {
		if (FileAccess::exists(p_skip_path)) {
			Ref<DirAccess> da = DirAccess::create_for_path(p_skip_path);
			return da->remove(p_skip_path);
		}
		return OK;
	}
	Ref<ConfigFile> cf;
	cf.instantiate();
	cf->set_value("skip", "sources", PackedStringArray(sorted));
	Ref<DirAccess> da = DirAccess::create_for_path(p_skip_path);
	da->make_dir_recursive(p_skip_path.get_base_dir());
	return GodotNoaStreamingConvert::write_file_atomic(p_skip_path, _string_to_bytes(cf->encode_to_text()));
}

Vector<String> GodotNoaStreamingConvert::get_backed_up_sources(const String &p_backup_path) {
	Vector<String> result;
	Ref<ConfigFile> backup = _load_backup(p_backup_path);
	if (backup.is_null()) {
		return result;
	}
	for (const String &s : _backup_sections(backup)) {
		result.push_back(backup->get_value(s, "source", ""));
	}
	return result;
}

Error GodotNoaStreamingConvert::convert(const Vector<String> &p_sources, const String &p_backup_path, Vector<String> *r_converted, const Callable &p_progress, const String &p_skip_path) {
	if (r_converted) {
		r_converted->clear();
	}
	Ref<ConfigFile> backup = _load_backup(p_backup_path);
	ERR_FAIL_COND_V_MSG(backup.is_null(), ERR_FILE_CORRUPT, vformat("The backup file \"%s\" cannot be read; not converting anything.", p_backup_path));

	HashMap<String, String> section_of_source;
	int next_entry = 0;
	for (const String &s : _backup_sections(backup)) {
		section_of_source[backup->get_value(s, "source", "")] = s;
		next_entry = MAX(next_entry, s.substr(6).to_int() + 1);
	}

	struct Job {
		String import_path;
		String text;
	};
	Vector<Job> jobs;
	Vector<String> sources;

	// Step 1: everything is checked and prepared before any file is written.
	for (const String &source : p_sources) {
		const String import_path = source + ".import";
		Error err;
		const Vector<uint8_t> original = FileAccess::get_file_as_bytes(import_path, &err);
		if (err != OK) {
			return err;
		}
		Ref<ConfigFile> cf;
		cf.instantiate();
		if (cf->parse(String::utf8((const char *)original.ptr(), original.size())) != OK) {
			return ERR_PARSE_ERROR;
		}
		const String importer = cf->get_value("remap", "importer", "");
		if (importer == "streamed_texture_2d" && section_of_source.has(source)) {
			continue; // Converted by an earlier (maybe interrupted) run.
		}
		if (importer != "texture") {
			return ERR_INVALID_DATA;
		}
		String unsupported;
		if (!can_carry_over_options(cf, unsupported)) {
			return ERR_UNAVAILABLE;
		}

		const String text = make_streamed_import_text(cf);
		const String section = section_of_source.has(source) ? section_of_source[source] : vformat("entry_%d", next_entry++);
		section_of_source[source] = section;
		backup->set_value(section, "source", source);
		backup->set_value(section, "original", CryptoCore::b64_encode_str(original.ptr(), original.size()));
		Ref<ConfigFile> converted_cf;
		converted_cf.instantiate();
		converted_cf->parse(text);
		backup->set_value(section, "converted_params", _params_signature(converted_cf));
		jobs.push_back({ import_path, text });
		sources.push_back(source);
	}
	if (jobs.is_empty()) {
		return OK;
	}
	backup->set_value("backup", "version", 1);

	// Step 2: the backup, atomically. From here on a stop leaves a restorable state.
	Ref<DirAccess> da = DirAccess::create_for_path(p_backup_path);
	ERR_FAIL_COND_V(da.is_null(), ERR_CANT_CREATE);
	da->make_dir_recursive(p_backup_path.get_base_dir());
	Error err = write_file_atomic(p_backup_path, _string_to_bytes(backup->encode_to_text()));
	if (err != OK) {
		return err;
	}

	// Step 3: one `.import` file after the other, each replaced atomically.
	for (int i = 0; i < jobs.size(); i++) {
		err = write_file_atomic(jobs[i].import_path, _string_to_bytes(jobs[i].text));
		if (err != OK) {
			return err;
		}
		if (p_progress.is_valid()) {
			p_progress.call(i + 1, jobs.size(), sources[i]);
		}
	}
	if (r_converted) {
		*r_converted = sources;
	}
	if (!p_skip_path.is_empty()) {
		HashSet<String> skip = load_skip_list(p_skip_path);
		bool changed = false;
		for (const String &source : sources) {
			changed = skip.erase(source) || changed;
		}
		if (changed) {
			_save_skip_list(p_skip_path, skip);
		}
	}
	return OK;
}

Error GodotNoaStreamingConvert::revert(const String &p_backup_path, Vector<String> *r_restored, int *r_edited, const Callable &p_progress, const String &p_skip_path) {
	if (!FileAccess::exists(p_backup_path)) {
		return ERR_FILE_NOT_FOUND;
	}
	Ref<ConfigFile> backup = _load_backup(p_backup_path);
	ERR_FAIL_COND_V(backup.is_null(), ERR_FILE_CORRUPT);

	const Vector<String> sections = _backup_sections(backup);
	// Check the whole backup first, so a damaged entry cannot stop a revert halfway.
	for (const String &s : sections) {
		const String source = backup->get_value(s, "source", "");
		if (source.is_empty() || _base64_decode(backup->get_value(s, "original", "")).is_empty()) {
			return ERR_FILE_CORRUPT;
		}
	}

	int edited = 0;
	Vector<String> restored;
	for (int i = 0; i < sections.size(); i++) {
		const String source = backup->get_value(sections[i], "source", "");
		const String import_path = source + ".import";
		if (FileAccess::exists(import_path)) {
			Ref<ConfigFile> current;
			current.instantiate();
			if (current->load(import_path) != OK || _params_signature(current) != String(backup->get_value(sections[i], "converted_params", ""))) {
				edited++;
			}
		}
		const Error err = write_file_atomic(import_path, _base64_decode(backup->get_value(sections[i], "original", "")));
		if (err != OK) {
			return err; // The backup stays, so "revert" can be run again.
		}
		restored.push_back(source);
		if (p_progress.is_valid()) {
			p_progress.call(i + 1, sections.size(), source);
		}
	}

	if (!p_skip_path.is_empty()) {
		HashSet<String> skip = load_skip_list(p_skip_path);
		for (const String &source : restored) {
			skip.insert(source);
		}
		_save_skip_list(p_skip_path, skip);
	}
	Ref<DirAccess> da = DirAccess::create_for_path(p_backup_path);
	da->remove(p_backup_path);
	if (r_restored) {
		*r_restored = restored;
	}
	if (r_edited) {
		*r_edited = edited;
	}
	return OK;
}

// ----------------------------------------------------------------------------------------------------------------
// Scan.

static bool _is_canceled(const Callable &p_is_canceled) {
	return p_is_canceled.is_valid() && bool(p_is_canceled.call());
}

static void _collect_files(const String &p_dir, const HashSet<String> &p_extensions, Vector<String> &r_files, const Callable &p_is_canceled) {
	if (_is_canceled(p_is_canceled)) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null() || da->file_exists(".gdignore")) {
		return;
	}
	Vector<String> subdirs;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (!name.begins_with(".")) {
			if (da->current_is_dir()) {
				subdirs.push_back(name);
			} else if (p_extensions.has(name.get_extension().to_lower())) {
				r_files.push_back(p_dir.path_join(name));
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
	subdirs.sort();
	for (const String &sub : subdirs) {
		_collect_files(p_dir.path_join(sub), p_extensions, r_files, p_is_canceled);
	}
}

// Value of `key="..."` or `key=123` in a tag line such as `[ext_resource type="Texture2D" path="res://a.png" id="1_x"]`.
static String _tag_attribute(const String &p_line, const String &p_key) {
	const String needle = " " + p_key + "=";
	int at = p_line.find(needle);
	if (at < 0) {
		return String();
	}
	at += needle.length();
	if (at < p_line.length() && p_line[at] == '"') {
		const int end = p_line.find_char('"', at + 1);
		return end < 0 ? String() : p_line.substr(at + 1, end - at - 1);
	}
	int end = at;
	while (end < p_line.length() && p_line[end] != ' ' && p_line[end] != ']') {
		end++;
	}
	return p_line.substr(at, end - at);
}

// The ids in `ExtResource("id")` / `ExtResource( 3 )` / `SubResource("id")` on a line.
static Vector<String> _resource_refs(const String &p_line, const String &p_kind) {
	Vector<String> ids;
	const String needle = p_kind + "(";
	int from = 0;
	while (true) {
		const int at = p_line.find(needle, from);
		if (at < 0) {
			break;
		}
		const int end = p_line.find_char(')', at);
		if (end < 0) {
			break;
		}
		ids.push_back(p_line.substr(at + needle.length(), end - at - needle.length()).strip_edges().trim_prefix("\"").trim_suffix("\""));
		from = end;
	}
	return ids;
}

struct _SceneSection {
	String kind; // node, sub_resource, resource.
	String type;
	String id;
	Vector<String> ext_refs; // Everything but the shader line.
	String shader_ext;
	String shader_sub;
	String shader_type; // From inline shader code.
};

static String _shader_type_of_file(const String &p_path, HashMap<String, String> &r_cache) {
	if (r_cache.has(p_path)) {
		return r_cache[p_path];
	}
	String type;
	const String code = FileAccess::get_file_as_string(p_path);
	const int at = code.find("shader_type");
	if (at >= 0) {
		type = code.substr(at + 11).strip_edges().get_slicec(';', 0).strip_edges();
	}
	r_cache[p_path] = type;
	return type;
}

static bool _is_3d_shader_type(const String &p_type) {
	return p_type == "spatial" || p_type == "sky" || p_type == "fog";
}

static void _scan_scene_text(const String &p_text, const HashSet<String> &p_textures, HashMap<String, GodotNoaStreamingConvert::Usage> &r_usage, HashMap<String, String> &r_shader_cache) {
	if (!p_text.contains("ExtResource")) {
		return;
	}
	HashMap<String, String> ext_paths; // id -> path
	Vector<_SceneSection> sections;
	String resource_type; // Type of the main [resource] of a .tres.

	const Vector<String> lines = p_text.split("\n");
	for (const String &raw : lines) {
		const String line = raw.strip_edges(false, true);
		if (line.begins_with("[")) {
			const String tag = line.substr(1).get_slicec(' ', 0).trim_suffix("]");
			if (tag == "gd_resource") {
				resource_type = _tag_attribute(line, "type");
			} else if (tag == "ext_resource") {
				ext_paths[_tag_attribute(line, "id")] = _tag_attribute(line, "path");
			} else if (tag == "sub_resource" || tag == "node" || tag == "resource") {
				_SceneSection sec;
				sec.kind = tag;
				sec.type = tag == "resource" ? resource_type : _tag_attribute(line, "type");
				sec.id = _tag_attribute(line, "id");
				if (tag == "node" && sec.type.is_empty()) {
					sec.type = "instance";
				}
				sections.push_back(sec);
			} else if (tag == "connection" || tag == "editable") {
				// Not a section with properties.
				sections.push_back(_SceneSection());
			}
			continue;
		}
		if (sections.is_empty()) {
			continue;
		}
		_SceneSection &sec = sections.write[sections.size() - 1];
		if (sec.kind.is_empty()) {
			continue;
		}
		if (line.begins_with("shader = ")) {
			const Vector<String> e = _resource_refs(line, "ExtResource");
			const Vector<String> s = _resource_refs(line, "SubResource");
			if (!e.is_empty()) {
				sec.shader_ext = e[0];
			}
			if (!s.is_empty()) {
				sec.shader_sub = s[0];
			}
			continue;
		}
		if (sec.type == "Shader" && line.contains("shader_type")) {
			const int at = line.find("shader_type");
			sec.shader_type = line.substr(at + 11).strip_edges().get_slicec(';', 0).strip_edges();
		}
		if (line.contains("ExtResource")) {
			for (const String &id : _resource_refs(line, "ExtResource")) {
				sec.ext_refs.push_back(id);
			}
		}
	}

	HashMap<String, String> sub_shader_type;
	for (const _SceneSection &sec : sections) {
		if (sec.kind == "sub_resource" && sec.type == "Shader") {
			sub_shader_type[sec.id] = sec.shader_type;
		}
	}

	for (const _SceneSection &sec : sections) {
		for (const String &id : sec.ext_refs) {
			const String *path = ext_paths.getptr(id);
			if (!path || !p_textures.has(*path)) {
				continue;
			}
			GodotNoaStreamingConvert::Usage &u = r_usage[*path];
			bool is_3d = false;
			String detail = sec.type;
			if (sec.kind == "node") {
				is_3d = sec.type.ends_with("3D");
			} else if (sec.type.ends_with("Material3D") || sec.type == "PanoramaSkyMaterial") {
				is_3d = true;
			} else if (sec.type == "ShaderMaterial") {
				String shader_type;
				if (!sec.shader_sub.is_empty() && sub_shader_type.has(sec.shader_sub)) {
					shader_type = sub_shader_type[sec.shader_sub];
				} else if (!sec.shader_ext.is_empty() && ext_paths.has(sec.shader_ext)) {
					shader_type = _shader_type_of_file(ext_paths[sec.shader_ext], r_shader_cache);
				}
				is_3d = _is_3d_shader_type(shader_type);
				detail = shader_type.is_empty() ? String("ShaderMaterial") : vformat("ShaderMaterial, %s", shader_type);
			}
			if (is_3d) {
				u.used_in_3d = true;
			} else if (!u.used_outside_3d) {
				u.used_outside_3d = true;
				u.outside_detail = detail;
			}
		}
	}
}

// Every path in a script that starts with the project prefix ("res://").
static void _scan_script_text(const String &p_text, const String &p_prefix, const HashSet<String> &p_textures, HashMap<String, GodotNoaStreamingConvert::Usage> &r_usage) {
	int from = 0;
	while (true) {
		const int at = p_text.find(p_prefix, from);
		if (at < 0) {
			break;
		}
		int end = at;
		while (end < p_text.length() && p_text[end] != '"' && p_text[end] != '\'' && p_text[end] != ' ' && p_text[end] != '\n' && p_text[end] != ')') {
			end++;
		}
		const String path = p_text.substr(at, end - at);
		if (p_textures.has(path)) {
			r_usage[path].used_by_script = true;
		}
		from = MAX(end, at + p_prefix.length());
	}
}

void GodotNoaStreamingConvert::scan_usage(const String &p_root, const HashSet<String> &p_textures, HashMap<String, Usage> &r_usage, const Callable &p_is_canceled) {
	HashSet<String> text_ext;
	for (const char *e : { "tscn", "tres", "gd", "cs" }) {
		text_ext.insert(e);
	}
	Vector<String> files;
	_collect_files(p_root, text_ext, files, p_is_canceled);

	const String prefix = p_root.begins_with("res://") ? String("res://") : p_root;
	HashMap<String, String> shader_cache;
	for (const String &file : files) {
		if (_is_canceled(p_is_canceled)) {
			return;
		}
		const String text = FileAccess::get_file_as_string(file);
		const String ext = file.get_extension().to_lower();
		if (ext == "tscn" || ext == "tres") {
			_scan_scene_text(text, p_textures, r_usage, shader_cache);
		} else {
			_scan_script_text(text, prefix, p_textures, r_usage);
		}
	}
}

Vector<GodotNoaStreamingConvert::Entry> GodotNoaStreamingConvert::scan_project(const String &p_root, const Settings &p_settings, const Callable &p_progress, const Callable &p_is_canceled) {
	Vector<Entry> entries;

	HashSet<String> import_ext;
	import_ext.insert("import");
	Vector<String> import_files;
	_collect_files(p_root, import_ext, import_files, p_is_canceled);

	struct Candidate {
		String source;
		Ref<ConfigFile> import;
		int width = 0;
		int height = 0;
		int64_t bytes = 0;
	};
	Vector<Candidate> candidates;
	HashSet<String> texture_sources;

	// Step 1: the textures of the texture importer, with their size.
	for (int i = 0; i < import_files.size(); i++) {
		if (_is_canceled(p_is_canceled)) {
			return entries;
		}
		Ref<ConfigFile> cf;
		cf.instantiate();
		if (cf->load(import_files[i]) != OK) {
			continue;
		}
		const String importer = cf->get_value("remap", "importer", "");
		if (importer != "texture" && importer != "streamed_texture_2d") {
			continue;
		}
		Candidate c;
		c.source = import_files[i].trim_suffix(".import");
		c.import = cf;
		// VRAM compressed textures have one imported file per format: `path.s3tc`, `path.etc2`, ...
		for (const String &key : cf->get_section_keys("remap")) {
			if (key != "path" && !key.begins_with("path.")) {
				continue;
			}
			const String imported = cf->get_value("remap", key, "");
			if (!imported.is_empty() && read_texture_size(imported, c.width, c.height)) {
				Ref<FileAccess> f = FileAccess::open(imported, FileAccess::READ);
				c.bytes = f.is_valid() ? int64_t(f->get_length()) : 0;
				break;
			}
		}
		if (importer == "texture") {
			texture_sources.insert(c.source);
		}
		candidates.push_back(c);
		if (p_progress.is_valid()) {
			p_progress.call(i, import_files.size() * 2, c.source);
		}
	}

	// Step 2: where the textures are used.
	HashMap<String, Usage> usage;
	scan_usage(p_root, texture_sources, usage, p_is_canceled);

	// Step 3: the decision. Only the textures that pass everything else need their source image looked at for alpha.
	for (int i = 0; i < candidates.size(); i++) {
		if (_is_canceled(p_is_canceled)) {
			return entries;
		}
		const Candidate &c = candidates[i];
		Input in;
		in.source_path = c.source;
		in.import = c.import;
		in.width = c.width;
		in.height = c.height;
		if (usage.has(c.source)) {
			in.usage = usage[c.source];
		}
		Decision d = qualify(in, p_settings);
		if (bool(c.import->get_value("params", "process/fix_alpha_border", false)) && (d.is_ok() || d.is_overridable())) {
			Ref<Image> img;
			img.instantiate();
			if (ImageLoader::load_image(c.source, img) != OK) {
				in.has_alpha = true; // Unknown: keep the texture rather than risk its edges.
			} else {
				in.has_alpha = img->detect_alpha() != Image::ALPHA_NONE;
			}
			d = qualify(in, p_settings);
		}
		Entry e;
		e.source_path = c.source;
		e.width = c.width;
		e.height = c.height;
		e.decision = d;
		e.imported_bytes = c.bytes;
		entries.push_back(e);
		if (p_progress.is_valid()) {
			p_progress.call(candidates.size() + i, candidates.size() * 2, c.source);
		}
	}
	return entries;
}
