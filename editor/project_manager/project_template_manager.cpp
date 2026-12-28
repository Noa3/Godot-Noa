/**************************************************************************/
/*  project_template_manager.cpp                                          */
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

#include "project_template_manager.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "core/variant/variant_utility.h"
#include "core/version.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "scene/main/http_request.h"

static const char *DEFAULT_BASE_URL = "https://raw.githubusercontent.com/Noa3/Godot-Noa/master/templates";

// Files that a template may contain. Anything else in an index is refused.
static bool _is_allowed_extension(const String &p_ext) {
	static const char *allowed[] = { "tscn", "tres", "gd", "gdshader", "png", "svg", "jpg", "webp", "md", "txt", "json", "cfg", "import", nullptr };
	for (int i = 0; allowed[i]; i++) {
		if (p_ext == allowed[i]) {
			return true;
		}
	}
	return false;
}

String ProjectTemplateManager::_get_engine_version() const {
	return itos(GODOT_VERSION_MAJOR) + "." + itos(GODOT_VERSION_MINOR);
}

String ProjectTemplateManager::_get_base_url() const {
	String url = DEFAULT_BASE_URL;
	if (EditorSettings::get_singleton() && EditorSettings::get_singleton()->has_setting("project_manager/template_source_url")) {
		const String custom = String(EDITOR_GET("project_manager/template_source_url")).strip_edges();
		if (!custom.is_empty()) {
			url = custom;
		}
	}
	while (url.ends_with("/")) {
		url = url.left(-1);
	}
	return url;
}

String ProjectTemplateManager::_get_cache_dir() const {
	return EditorPaths::get_singleton()->get_cache_dir().path_join("project_templates").path_join(_get_engine_version());
}

String ProjectTemplateManager::_get_template_cache_dir(const String &p_id) const {
	return _get_cache_dir().path_join(p_id);
}

bool ProjectTemplateManager::_is_valid_id(const String &p_id) {
	if (p_id.is_empty() || p_id.length() > 64) {
		return false;
	}
	for (int i = 0; i < p_id.length(); i++) {
		const char32_t c = p_id[i];
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
			return false;
		}
	}
	return true;
}

bool ProjectTemplateManager::_is_safe_path(const String &p_path) {
	if (p_path.is_empty() || p_path.length() > 200 || p_path.begins_with("/") || p_path.ends_with("/")) {
		return false;
	}
	for (int i = 0; i < p_path.length(); i++) {
		const char32_t c = p_path[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/')) {
			return false;
		}
	}
	const Vector<String> parts = p_path.split("/");
	for (const String &part : parts) {
		// No empty parts, no "." or "..", no hidden files.
		if (part.is_empty() || part.begins_with(".")) {
			return false;
		}
	}
	if (p_path == "project.godot" || p_path == "template.json") {
		return false;
	}
	return _is_allowed_extension(p_path.get_extension().to_lower());
}

bool ProjectTemplateManager::_is_online_allowed() const {
	return force_online || (EditorSettings::get_singleton() && int(EDITOR_GET("network/connection/network_mode")) == EditorSettings::NETWORK_ONLINE);
}

bool ProjectTemplateManager::_parse_index(const Variant &p_data, Vector<Template> &r_templates, String &r_error) const {
	if (p_data.get_type() != Variant::DICTIONARY) {
		r_error = TTR("The template list has an unexpected format.");
		return false;
	}
	const Dictionary root = p_data;
	if (int(root.get("format", 0)) != 1) {
		r_error = TTR("The template list has an unsupported format version.");
		return false;
	}
	if (String(root.get("engine", "")) != _get_engine_version()) {
		r_error = vformat(TTR("The template list is made for Godot %s."), String(root.get("engine", "?")));
		return false;
	}
	if (root.get("templates", Variant()).get_type() != Variant::ARRAY) {
		r_error = TTR("The template list has an unexpected format.");
		return false;
	}

	const Array list = root["templates"];
	for (int i = 0; i < list.size(); i++) {
		if (list[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary d = list[i];
		Template t;
		t.id = String(d.get("id", ""));
		if (!_is_valid_id(t.id)) {
			continue;
		}
		t.name = String(d.get("name", t.id));
		t.description = String(d.get("description", ""));
		t.renderer = String(d.get("renderer", ""));

		if (d.get("settings", Variant()).get_type() == Variant::DICTIONARY) {
			const Dictionary settings = d["settings"];
			for (const Variant &key : settings.keys()) {
				const String name = key;
				// Settings are written in the text form of project.godot, for example "3" or "\"res://main.tscn\"".
				if (!name.contains_char('/') || name.begins_with("/") || name.contains("..")) {
					continue;
				}
				t.settings[name] = VariantUtilityFunctions::str_to_var(String(settings[key]));
			}
		}

		bool files_ok = d.get("files", Variant()).get_type() == Variant::ARRAY;
		if (files_ok) {
			const Array files = d["files"];
			for (int j = 0; j < files.size() && files_ok; j++) {
				const Dictionary fd = files[j];
				FileEntry e;
				e.path = String(fd.get("path", ""));
				e.size = int64_t(fd.get("size", 0));
				e.sha256 = String(fd.get("sha256", "")).to_lower();
				if (!_is_safe_path(e.path) || e.sha256.length() != 64 || e.size < 0 || e.size > 32 * 1024 * 1024) {
					files_ok = false;
					break;
				}
				t.files.push_back(e);
			}
		}
		if (!files_ok || t.files.is_empty()) {
			continue;
		}

		if (d.get("preview", Variant()).get_type() == Variant::DICTIONARY) {
			const Dictionary pd = d["preview"];
			t.preview.path = "preview.png";
			t.preview.size = int64_t(pd.get("size", 0));
			t.preview.sha256 = String(pd.get("sha256", "")).to_lower();
			t.has_preview = t.preview.sha256.length() == 64 && t.preview.size > 0 && t.preview.size <= 8 * 1024 * 1024;
		}
		r_templates.push_back(t);
	}
	return true;
}

bool ProjectTemplateManager::_load_cached_index() {
	const String path = _get_cache_dir().path_join("index.json");
	if (!FileAccess::exists(path)) {
		return false;
	}
	const Variant index_data = JSON::parse_string(FileAccess::get_file_as_string(path));
	Vector<Template> parsed;
	String error;
	if (!_parse_index(index_data, parsed, error)) {
		return false;
	}
	templates = parsed;
	has_index = true;
	return true;
}

bool ProjectTemplateManager::_is_file_valid(const String &p_path, const FileEntry &p_entry) const {
	if (!FileAccess::exists(p_path)) {
		return false;
	}
	return FileAccess::get_sha256(p_path).to_lower() == p_entry.sha256;
}

const ProjectTemplateManager::Template *ProjectTemplateManager::find_template(const String &p_id) const {
	for (const Template &t : templates) {
		if (t.id == p_id) {
			return &t;
		}
	}
	return nullptr;
}

String ProjectTemplateManager::get_preview_path(const String &p_id) const {
	const Template *t = find_template(p_id);
	if (!t || !t->has_preview) {
		return String();
	}
	const String path = _get_template_cache_dir(p_id).path_join("preview.png");
	return FileAccess::exists(path) ? path : String();
}

bool ProjectTemplateManager::is_cached(const String &p_id) const {
	const Template *t = find_template(p_id);
	if (!t) {
		return false;
	}
	const String dir = _get_template_cache_dir(p_id).path_join("files");
	for (const FileEntry &e : t->files) {
		if (!_is_file_valid(dir.path_join(e.path), e)) {
			return false;
		}
	}
	return true;
}

void ProjectTemplateManager::refresh(bool p_force) {
	if (index_requested && !p_force) {
		return;
	}
	index_requested = true;

	// Show the cached list at once. The network result replaces it.
	if (!has_index) {
		_load_cached_index();
	}

	if (!_is_online_allowed()) {
		offline = true;
		index_error = TTR("The editor is in offline mode (Editor Settings > Network).");
		emit_signal(SNAME("templates_changed"));
		return;
	}

	Job job;
	job.kind = JOB_INDEX;
	job.url = _get_base_url().path_join(_get_engine_version()).path_join("index.json");
	job.destination = _get_cache_dir().path_join("index.json");
	_enqueue(job);
}

void ProjectTemplateManager::prepare(const String &p_id) {
	ERR_FAIL_COND(is_preparing());
	const Template *t = find_template(p_id);
	ERR_FAIL_NULL(t);

	prepare_id = p_id;
	prepare_error = String();
	prepare_total = 0;
	prepare_done = 0;

	const String dir = _get_template_cache_dir(p_id).path_join("files");
	Vector<Job> todo;
	for (const FileEntry &e : t->files) {
		if (_is_file_valid(dir.path_join(e.path), e)) {
			continue;
		}
		Job job;
		job.kind = JOB_FILE;
		job.template_id = p_id;
		job.url = _get_base_url().path_join(_get_engine_version()).path_join(p_id).path_join(e.path);
		job.destination = dir.path_join(e.path);
		job.entry = e;
		todo.push_back(job);
	}

	if (todo.is_empty()) {
		_finish_prepare(String());
		return;
	}
	if (!_is_online_allowed()) {
		_fail_prepare(TTR("The template is not downloaded yet and the editor is in offline mode. Change the network mode in the Editor Settings or pick the empty project."));
		return;
	}

	prepare_total = todo.size();
	for (const Job &job : todo) {
		_enqueue(job);
	}
}

void ProjectTemplateManager::_enqueue(const Job &p_job) {
	jobs.push_back(p_job);
	if (!job_running) {
		_run_next_job();
	}
}

void ProjectTemplateManager::_run_next_job() {
	if (jobs.is_empty()) {
		job_running = false;
		return;
	}
	job_running = true;
	current_job = jobs.front()->get();
	jobs.pop_front();

	const Error err = http->request(current_job.url);
	if (err != OK) {
		// Same handling as a failed transfer.
		callable_mp(this, &ProjectTemplateManager::_http_request_completed).call_deferred((int)HTTPRequest::RESULT_CANT_CONNECT, 0, PackedStringArray(), PackedByteArray());
	}
}

void ProjectTemplateManager::_http_request_completed(int p_result, int p_response_code, const PackedStringArray &p_headers, const PackedByteArray &p_body) {
	const Job job = current_job;
	String error;
	if (p_result != HTTPRequest::RESULT_SUCCESS) {
		error = vformat(TTR("Could not reach GitHub (error %d). Check your internet connection."), p_result);
	} else if (p_response_code != 200) {
		error = vformat(TTR("The server answered with HTTP %d for %s."), p_response_code, job.url);
	}

	if (error.is_empty()) {
		switch (job.kind) {
			case JOB_INDEX: {
				Variant index_data = JSON::parse_string(String::utf8((const char *)p_body.ptr(), p_body.size()));
				Vector<Template> parsed;
				if (_parse_index(index_data, parsed, error)) {
					templates = parsed;
					has_index = true;
					offline = false;
					index_error = String();
					DirAccess::make_dir_recursive_absolute(job.destination.get_base_dir());
					Ref<FileAccess> f = FileAccess::open(job.destination, FileAccess::WRITE);
					if (f.is_valid()) {
						f->store_buffer(p_body.ptr(), p_body.size());
					}
					emit_signal(SNAME("templates_changed"));
					// Previews are small and fetched in the background.
					for (const Template &t : templates) {
						if (!t.has_preview) {
							continue;
						}
						const String preview_path = _get_template_cache_dir(t.id).path_join("preview.png");
						if (_is_file_valid(preview_path, t.preview)) {
							continue;
						}
						Job pj;
						pj.kind = JOB_PREVIEW;
						pj.template_id = t.id;
						pj.url = _get_base_url().path_join(_get_engine_version()).path_join(t.id).path_join("preview.png");
						pj.destination = preview_path;
						pj.entry = t.preview;
						jobs.push_back(pj);
					}
				}
			} break;
			case JOB_PREVIEW:
			case JOB_FILE: {
				if (p_body.size() != job.entry.size) {
					error = vformat(TTR("The downloaded file %s has the wrong size."), job.entry.path);
					break;
				}
				DirAccess::make_dir_recursive_absolute(job.destination.get_base_dir());
				const String tmp = job.destination + ".part";
				{
					Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::WRITE);
					if (f.is_null()) {
						error = vformat(TTR("Could not write %s to the editor cache."), job.destination);
						break;
					}
					f->store_buffer(p_body.ptr(), p_body.size());
				}
				if (FileAccess::get_sha256(tmp).to_lower() != job.entry.sha256) {
					DirAccess::remove_absolute(tmp);
					error = vformat(TTR("The checksum of %s does not match. The file was not used."), job.entry.path);
					break;
				}
				if (FileAccess::exists(job.destination)) {
					DirAccess::remove_absolute(job.destination);
				}
				if (DirAccess::rename_absolute(tmp, job.destination) != OK) {
					error = vformat(TTR("Could not write %s to the editor cache."), job.destination);
					break;
				}
				if (job.kind == JOB_FILE) {
					prepare_done++;
					emit_signal(SNAME("prepare_progress"), prepare_done, prepare_total);
				} else {
					emit_signal(SNAME("preview_ready"), job.template_id);
				}
			} break;
		}
	}

	if (!error.is_empty()) {
		switch (job.kind) {
			case JOB_INDEX: {
				offline = true;
				index_error = error;
				if (!has_index) {
					_load_cached_index();
				}
				emit_signal(SNAME("templates_changed"));
			} break;
			case JOB_PREVIEW: {
				// A missing preview picture is not worth a message.
			} break;
			case JOB_FILE: {
				// Drop the remaining files of this template.
				List<Job>::Element *e = jobs.front();
				while (e) {
					List<Job>::Element *next = e->next();
					if (e->get().kind == JOB_FILE) {
						jobs.erase(e);
					}
					e = next;
				}
				_fail_prepare(error);
			} break;
		}
	}

	if (job.kind == JOB_FILE && error.is_empty() && prepare_done >= prepare_total && is_preparing()) {
		_finish_prepare(String());
	}

	job_running = false;
	_run_next_job();
}

void ProjectTemplateManager::_finish_prepare(const String &p_error) {
	const String id = prepare_id;
	prepare_id = String();
	emit_signal(SNAME("prepare_finished"), id, p_error);
}

void ProjectTemplateManager::_fail_prepare(const String &p_error) {
	_finish_prepare(p_error);
}

Error ProjectTemplateManager::install(const String &p_id, const String &p_project_path, String &r_error) const {
	const Template *t = find_template(p_id);
	if (!t) {
		r_error = TTR("This template is not in the template list.");
		return ERR_DOES_NOT_EXIST;
	}
	const String dir = _get_template_cache_dir(p_id).path_join("files");
	for (const FileEntry &e : t->files) {
		const String src = dir.path_join(e.path);
		if (!_is_file_valid(src, e)) {
			r_error = vformat(TTR("The cached file %s is missing or changed. Pick the template again to download it."), e.path);
			return ERR_FILE_CORRUPT;
		}
		const String dst = p_project_path.path_join(e.path);
		if (FileAccess::exists(dst)) {
			continue;
		}
		Error err = DirAccess::make_dir_recursive_absolute(dst.get_base_dir());
		if (err != OK) {
			r_error = vformat(TTR("Could not create the folder for %s."), e.path);
			return err;
		}
		err = DirAccess::copy_absolute(src, dst);
		if (err != OK) {
			r_error = vformat(TTR("Could not copy %s into the project."), e.path);
			return err;
		}
	}
	return OK;
}

void ProjectTemplateManager::_bind_methods() {
	ADD_SIGNAL(MethodInfo("templates_changed"));
	ADD_SIGNAL(MethodInfo("preview_ready", PropertyInfo(Variant::STRING, "id")));
	ADD_SIGNAL(MethodInfo("prepare_progress", PropertyInfo(Variant::INT, "done"), PropertyInfo(Variant::INT, "total")));
	ADD_SIGNAL(MethodInfo("prepare_finished", PropertyInfo(Variant::STRING, "id"), PropertyInfo(Variant::STRING, "error")));
}

ProjectTemplateManager::ProjectTemplateManager() {
	http = memnew(HTTPRequest);
	http->set_timeout(20.0);
	http->set_body_size_limit(32 * 1024 * 1024);
	if (EditorSettings::get_singleton()) {
		http->set_https_proxy(EDITOR_GET("network/http_proxy/host"), EDITOR_GET("network/http_proxy/port"));
	}
	add_child(http);
	http->connect("request_completed", callable_mp(this, &ProjectTemplateManager::_http_request_completed));
}
