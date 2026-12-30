/**************************************************************************/
/*  pso_trace.cpp                                                         */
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

#include "pso_trace.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_db.h"
#include "core/variant/typed_array.h"
#include "core/version.h"
#include "servers/rendering/pso_trace_recorder.h"
#include "servers/rendering/rendering_server.h"

PSOTrace *PSOTrace::singleton = nullptr;

static const int TRACE_FORMAT = 1;

Dictionary PSOTrace::_make_empty() {
	Dictionary d;
	d["format"] = TRACE_FORMAT;
	d["godot_version"] = String(GODOT_VERSION_FULL_BUILD);
	d["game_version"] = String(GLOBAL_GET("application/config/version"));
	d["renderer"] = RenderingServer::get_singleton() ? RenderingServer::get_singleton()->get_current_rendering_method() : String();
	d["groups"] = Array();
	d["shaders"] = Dictionary();
	d["surfaces"] = Array();
	return d;
}

void PSOTrace::_merge_into(Dictionary &r_dst, const Dictionary &p_src) {
	Array groups = r_dst["groups"];
	Array src_groups = p_src.get("groups", Array());
	for (const Variant &g : src_groups) {
		if (!groups.has(g)) {
			groups.push_back(g);
		}
	}
	Dictionary shaders = r_dst["shaders"];
	Dictionary src_shaders = p_src.get("shaders", Dictionary());
	for (const Variant &key : src_shaders.keys()) {
		shaders[key] = src_shaders[key];
	}
	Array surfaces = r_dst["surfaces"];
	HashSet<String> known;
	for (const Variant &s : surfaces) {
		Array a = s;
		known.insert(String(a[0]) + "|" + itos(int64_t(a[1])) + "|" + itos(int64_t(a[2])));
	}
	Array src_surfaces = p_src.get("surfaces", Array());
	for (const Variant &s : src_surfaces) {
		Array a = s;
		if (a.size() != 3) {
			continue;
		}
		String key = String(a[0]) + "|" + itos(int64_t(a[1])) + "|" + itos(int64_t(a[2]));
		if (!known.has(key)) {
			known.insert(key);
			surfaces.push_back(a);
		}
	}
}

Error PSOTrace::load_file(const String &p_path, Dictionary &r_data) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ, &err);
	if (f.is_null()) {
		return err;
	}
	Variant parsed = JSON::parse_string(f->get_as_text());
	if (parsed.get_type() != Variant::DICTIONARY) {
		return ERR_FILE_CORRUPT;
	}
	Dictionary d = parsed;
	if (!d.has("surfaces") || !d.has("shaders") || int(d.get("format", 0)) != TRACE_FORMAT) {
		return ERR_FILE_UNRECOGNIZED;
	}
	r_data = d;
	return OK;
}

bool PSOTrace::is_recording_supported() const {
#ifdef DEBUG_ENABLED
	return true;
#else
	return false;
#endif
}

void PSOTrace::start_recording() {
#ifdef DEBUG_ENABLED
	PSOTraceRecorder::get_singleton()->set_recording(true);
#else
	WARN_PRINT_ONCE("PSOTrace: recording is only available in editor and debug builds. This build has no recorder.");
#endif
}

void PSOTrace::stop_recording() {
#ifdef DEBUG_ENABLED
	PSOTraceRecorder::get_singleton()->set_recording(false);
#endif
}

bool PSOTrace::is_recording() const {
#ifdef DEBUG_ENABLED
	return PSOTraceRecorder::is_recording();
#else
	return false;
#endif
}

void PSOTrace::clear() {
#ifdef DEBUG_ENABLED
	PSOTraceRecorder::get_singleton()->clear();
#endif
}

int PSOTrace::get_recorded_surface_count() const {
#ifdef DEBUG_ENABLED
	return PSOTraceRecorder::get_singleton()->get_surfaces().size();
#else
	return 0;
#endif
}

Error PSOTrace::save(const String &p_path, bool p_merge_existing) {
#ifdef DEBUG_ENABLED
	Dictionary data = _make_empty();
	Dictionary shaders = data["shaders"];
	Array surfaces = data["surfaces"];
	for (const PSOTraceRecorder::Surface &s : PSOTraceRecorder::get_singleton()->get_surfaces()) {
		String hash = String::num_uint64(s.code_hash, 16);
		shaders[hash] = s.code;
		Array entry;
		entry.push_back(hash);
		entry.push_back((int64_t)s.format);
		entry.push_back((int64_t)s.primitive);
		surfaces.push_back(entry);
	}
	Array groups = data["groups"];
	for (const String &g : PSOTraceRecorder::get_singleton()->get_groups()) {
		groups.push_back(g);
	}

	if (p_merge_existing && FileAccess::exists(p_path)) {
		Dictionary existing;
		if (load_file(p_path, existing) == OK) {
			_merge_into(data, existing);
		}
	}

	Error err;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("PSOTrace: can't write '%s'.", p_path));
	f->store_string(JSON::stringify(data, "", true));
	return OK;
#else
	ERR_FAIL_V_MSG(ERR_UNAVAILABLE, "PSOTrace: recording is only available in editor and debug builds.");
#endif
}

Error PSOTrace::merge_files(const PackedStringArray &p_paths, const String &p_output_path) {
	Dictionary result = _make_empty();
	int merged = 0;
	for (const String &path : p_paths) {
		Dictionary d;
		if (load_file(path, d) != OK) {
			WARN_PRINT(vformat("PSOTrace: skipping '%s', not a readable trace file.", path));
			continue;
		}
		_merge_into(result, d);
		merged++;
	}
	ERR_FAIL_COND_V_MSG(merged == 0, ERR_FILE_NOT_FOUND, "PSOTrace: none of the files could be read.");
	Error err;
	Ref<FileAccess> f = FileAccess::open(p_output_path, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("PSOTrace: can't write '%s'.", p_output_path));
	f->store_string(JSON::stringify(result, "", true));
	return OK;
}

Dictionary PSOTrace::get_info(const String &p_path) const {
	Dictionary info;
	Dictionary d;
	if (load_file(p_path, d) != OK) {
		return info;
	}
	info["surface_count"] = Array(d["surfaces"]).size();
	info["shader_count"] = Dictionary(d["shaders"]).size();
	info["groups"] = d.get("groups", Array());
	info["godot_version"] = d.get("godot_version", "");
	info["game_version"] = d.get("game_version", "");
	info["renderer"] = d.get("renderer", "");
	return info;
}

void PSOTrace::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_recording_supported"), &PSOTrace::is_recording_supported);
	ClassDB::bind_method(D_METHOD("start_recording"), &PSOTrace::start_recording);
	ClassDB::bind_method(D_METHOD("stop_recording"), &PSOTrace::stop_recording);
	ClassDB::bind_method(D_METHOD("is_recording"), &PSOTrace::is_recording);
	ClassDB::bind_method(D_METHOD("clear"), &PSOTrace::clear);
	ClassDB::bind_method(D_METHOD("get_recorded_surface_count"), &PSOTrace::get_recorded_surface_count);
	ClassDB::bind_method(D_METHOD("save", "path", "merge_existing"), &PSOTrace::save, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("merge_files", "paths", "output_path"), &PSOTrace::merge_files);
	ClassDB::bind_method(D_METHOD("get_info", "path"), &PSOTrace::get_info);
}

PSOTrace::PSOTrace() {
	singleton = this;
}

PSOTrace::~PSOTrace() {
	singleton = nullptr;
}
