/**************************************************************************/
/*  project_template_manager.h                                            */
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

#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"
#include "scene/main/node.h"

class HTTPRequest;

// Project templates (sample scenes with fitting project settings) are not part of the editor.
// They live in the Godot-Noa repository and are downloaded when the developer picks one for a new project.
//
// The repository folder `templates/<engine version>/` has an `index.json` that lists the templates and, for every
// file, its size and SHA-256. Downloaded files are checked against the index and kept in the editor cache, so a
// template is downloaded once. If the index cannot be reached, the cached copy of the index is used.
class ProjectTemplateManager : public Node {
	GDCLASS(ProjectTemplateManager, Node);

public:
	struct FileEntry {
		String path;
		int64_t size = 0;
		String sha256;
	};

	struct Template {
		String id;
		String name;
		String description;
		String renderer;
		HashMap<String, Variant> settings;
		Vector<FileEntry> files;
		FileEntry preview;
		bool has_preview = false;
	};

private:
	enum JobKind {
		JOB_INDEX,
		JOB_PREVIEW,
		JOB_FILE,
	};

	struct Job {
		JobKind kind = JOB_FILE;
		String template_id;
		String url;
		String destination;
		FileEntry entry;
	};

	HTTPRequest *http = nullptr;
	Vector<Template> templates;
	bool offline = false;
	String index_error;
	bool has_index = false;
	bool index_requested = false;
	bool force_online = false;

	List<Job> jobs;
	bool job_running = false;
	Job current_job;

	// Download of one template.
	String prepare_id;
	int prepare_total = 0;
	int prepare_done = 0;
	String prepare_error;

	String _get_engine_version() const;
	String _get_base_url() const;
	String _get_cache_dir() const;
	String _get_template_cache_dir(const String &p_id) const;
	static bool _is_safe_path(const String &p_path);
	static bool _is_valid_id(const String &p_id);
	bool _parse_index(const Variant &p_data, Vector<Template> &r_templates, String &r_error) const;
	bool _load_cached_index();
	bool _is_file_valid(const String &p_path, const FileEntry &p_entry) const;
	bool _is_online_allowed() const;

	void _enqueue(const Job &p_job);
	void _run_next_job();
	void _finish_prepare(const String &p_error);
	void _fail_prepare(const String &p_error);
	void _http_request_completed(int p_result, int p_response_code, const PackedStringArray &p_headers, const PackedByteArray &p_body);

protected:
	static void _bind_methods();

public:
	// Starts loading the template list. Does nothing if it was loaded before, unless `p_force` is set.
	void refresh(bool p_force = false);

	// Ignores the network mode of the editor. Used by the command line test (`--test-templates`), where the user
	// asks for the download explicitly.
	void set_force_online(bool p_force) { force_online = p_force; }

	bool is_offline() const { return offline; }
	// Why the list could not be loaded from GitHub (empty if it could).
	String get_index_error() const { return index_error; }
	bool has_templates() const { return has_index; }
	const Vector<Template> &get_templates() const { return templates; }
	const Template *find_template(const String &p_id) const;
	String get_preview_path(const String &p_id) const;

	// True when all files of the template are in the cache and match their checksums.
	bool is_cached(const String &p_id) const;
	// Downloads the missing files. Emits `prepare_progress` and then `prepare_finished`.
	void prepare(const String &p_id);
	bool is_preparing() const { return !prepare_id.is_empty(); }

	// Copies the cached files into the new project. Existing files are never overwritten.
	Error install(const String &p_id, const String &p_project_path, String &r_error) const;

	ProjectTemplateManager();
};
