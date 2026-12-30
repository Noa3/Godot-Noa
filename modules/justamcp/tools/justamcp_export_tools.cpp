/**************************************************************************/
/*  justamcp_export_tools.cpp                                             */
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

#include "justamcp_export_tools.h"

#include "../justamcp_play_clock.h"
#include "../justamcp_server.h"
#include "../justamcp_tool_context.h"
#include "justamcp_gap_fill.h"
#include "justamcp_render_snapshot.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "editor/export/editor_export.h"
#include "editor/export/godot_noa_build_inspector_dialog.h"

#ifdef TOOLS_ENABLED
#include "editor/settings/editor_settings.h"
#endif

#include "../justamcp_mcp_tool_macros.h"

#if defined(UNIX_ENABLED)
#include <stdlib.h>
#endif

#if defined(WINDOWS_ENABLED)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

void JustAMCPExportTools::_bind_methods() {}

JustAMCPExportTools::JustAMCPExportTools() {}

JustAMCPExportTools::~JustAMCPExportTools() {}

Dictionary JustAMCPExportTools::_execute_blocking_tool_sync(const String &p_tool_name, const Dictionary &p_args) {
	if (p_tool_name == "list_android_devices") {
		return _list_android_devices(p_args);
	}
	if (p_tool_name == "deploy_to_android") {
		return _deploy_to_android(p_args);
	}
	if (p_tool_name == "export_project") {
		return _export_project(p_args);
	}
	if (p_tool_name == "export_smoke") {
		return _export_smoke(p_args);
	}
	if (p_tool_name == "run_engine_tests") {
		return _run_engine_tests(p_args);
	}
	if (p_tool_name == "render_snapshot") {
		return justamcp_render_snapshot(p_args);
	}
	Dictionary err;
	err["ok"] = false;
	err["error"] = "Unknown blocking export tool: " + p_tool_name;
	return err;
}

struct JustAMCPExportBlockingJob {
	JustAMCPExportTools *tools = nullptr;
	String tool_name;
	Dictionary args;
	Variant request_id;
};

static void _justamcp_export_blocking_worker(void *p_userdata) {
	JustAMCPExportBlockingJob *job = static_cast<JustAMCPExportBlockingJob *>(p_userdata);
	Dictionary result;
	if (job && job->tools) {
		result = job->tools->_execute_blocking_tool_sync(job->tool_name, job->args);
	} else {
		result["ok"] = false;
		result["error"] = "Export blocking job missing tools instance";
	}
	const Variant request_id = job ? job->request_id : Variant();
	if (job) {
		memdelete(job);
	}
	JustAMCPServer *server = JustAMCPServer::get_singleton();
	if (server && request_id.get_type() != Variant::NIL) {
		server->call_deferred(SNAME("_deferred_complete_tool_dict"), request_id, result);
	}
}

bool JustAMCPExportTools::_try_schedule_blocking_tool(const String &p_tool_name, const Dictionary &p_args, Dictionary &r_pending) const {
	if (!Thread::is_main_thread()) {
		return false;
	}
	const Variant request_id = justamcp_get_active_tool_request_id();
	if (request_id.get_type() == Variant::NIL) {
		return false;
	}
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	if (!pool) {
		return false;
	}
	JustAMCPExportBlockingJob *job = memnew(JustAMCPExportBlockingJob);
	job->tools = const_cast<JustAMCPExportTools *>(this);
	job->tool_name = p_tool_name;
	job->args = p_args;
	job->request_id = request_id;
	pool->add_native_task(&_justamcp_export_blocking_worker, job, true, "JustAMCPExportADB");
	r_pending["ok"] = true;
	r_pending["_justamcp_async_pending"] = true;
	return true;
}

Dictionary JustAMCPExportTools::execute_tool(const String &p_tool_name, const Dictionary &p_args) {
	if (p_tool_name == "list_export_presets") {
		return _list_export_presets(p_args);
	} else if (p_tool_name == "get_export_info") {
		return _get_export_info(p_args);
	} else if (p_tool_name == "inspect_build") {
		return _inspect_build(p_args);
	} else if (p_tool_name == "list_android_devices" || p_tool_name == "deploy_to_android" || p_tool_name == "export_project" || p_tool_name == "export_release" || p_tool_name == "export_debug" || p_tool_name == "export_custom" || p_tool_name == "export_report" || p_tool_name == "export_smoke" || p_tool_name == "run_engine_tests" || p_tool_name == "render_snapshot") {
		Dictionary export_args = p_args.duplicate();
		String tool_name = p_tool_name;
		if (p_tool_name == "export_release") {
			export_args["debug"] = false;
			tool_name = "export_project";
		} else if (p_tool_name == "export_debug") {
			export_args["debug"] = true;
			tool_name = "export_project";
		} else if (p_tool_name == "export_custom") {
			tool_name = "export_project";
		} else if (p_tool_name == "export_report") {
			// Compact answer: output sizes plus the size report. pack_only: true measures without export templates.
			export_args["report"] = true;
			tool_name = "export_project";
		}
		Dictionary pending;
		if (_try_schedule_blocking_tool(tool_name, export_args, pending)) {
			return pending;
		}
		if (Thread::is_main_thread()) {
			Dictionary err;
			err["ok"] = false;
			err["error"] = "Export/ADB tools require async WorkerThreadPool scheduling on the main thread";
			err["_justamcp_async_required"] = true;
			return err;
		}
		return _execute_blocking_tool_sync(tool_name, export_args);
	} else if (p_tool_name == "export_patch_pck") {
		return justamcp_export_patch_pck(p_args);
	} else if (p_tool_name == "get_android_preset_info") {
		return _get_android_preset_info(p_args);
	}

	return MCP_ERROR(-32601, "Method not found: " + p_tool_name);
}

String JustAMCPExportTools::_resolve_adb_path() const {
#ifdef TOOLS_ENABLED
	if (EditorSettings::get_singleton() && EditorSettings::get_singleton()->has_setting("export/android/adb")) {
		String configured = EditorSettings::get_singleton()->get_setting("export/android/adb");
		if (!configured.is_empty() && FileAccess::exists(configured)) {
			return configured;
		}
	}
#endif
	return "adb";
}

Dictionary JustAMCPExportTools::_run_blocking(const String &p_command, const List<String> &p_args) const {
	Dictionary ret;
	if (Thread::is_main_thread()) {
		ret["ok"] = false;
		ret["error_code"] = FAILED;
		ret["exit_code"] = -1;
		ret["stdout"] = "";
		ret["error"] = "OS::execute refused on main thread";
		return ret;
	}
	String output;
	int exit_code = 0;
	Error err = OS::get_singleton()->execute(p_command, p_args, &output, &exit_code, true);
	ret["ok"] = err == OK;
	ret["error_code"] = err;
	ret["exit_code"] = exit_code;
	ret["stdout"] = output;
	return ret;
}

Dictionary JustAMCPExportTools::_find_android_preset(const String &p_preset_name, int p_preset_index) const {
	Dictionary preset;
	String presets_path = "res://export_presets.cfg";
	if (!FileAccess::exists(presets_path)) {
		return preset;
	}

	Ref<ConfigFile> cfg;
	cfg.instantiate();
	if (cfg->load(presets_path) != OK) {
		return preset;
	}

	int idx = 0;
	while (cfg->has_section("preset." + itos(idx))) {
		String section = "preset." + itos(idx);
		String platform = cfg->get_value(section, "platform", "");
		String name = cfg->get_value(section, "name", "");
		bool matches = false;
		if (!p_preset_name.is_empty()) {
			matches = name == p_preset_name;
		} else if (p_preset_index >= 0) {
			matches = idx == p_preset_index;
		} else {
			matches = platform == "Android";
		}

		if (matches) {
			preset["index"] = idx;
			preset["name"] = name;
			preset["platform"] = platform;
			preset["runnable"] = cfg->get_value(section, "runnable", false);
			preset["export_path"] = cfg->get_value(section, "export_path", "");
			String options_section = "preset." + itos(idx) + ".options";
			String package_name;
			if (cfg->has_section(options_section)) {
				package_name = cfg->get_value(options_section, "package/unique_name", "");
			}
			preset["package_name"] = package_name;
			return preset;
		}
		idx++;
	}
	return preset;
}

Dictionary JustAMCPExportTools::_list_export_presets(const Dictionary &p_params) {
	String presets_path = "res://export_presets.cfg";
	if (!FileAccess::exists(presets_path)) {
		Dictionary res;
		res["presets"] = Array();
		res["count"] = 0;
		res["message"] = "No export_presets.cfg found";
		return MCP_SUCCESS(res);
	}

	Ref<ConfigFile> cfg;
	cfg.instantiate();
	Error err = cfg->load(presets_path);
	if (err != OK) {
		return MCP_INTERNAL("Failed to read export_presets.cfg");
	}

	Array presets;
	int idx = 0;
	while (cfg->has_section("preset." + itos(idx))) {
		String section = "preset." + itos(idx);
		Dictionary preset;
		preset["index"] = idx;
		preset["name"] = cfg->get_value(section, "name", "");
		preset["platform"] = cfg->get_value(section, "platform", "");
		preset["runnable"] = cfg->get_value(section, "runnable", false);
		preset["export_path"] = cfg->get_value(section, "export_path", "");
		presets.push_back(preset);
		idx++;
	}

	Dictionary res;
	res["presets"] = presets;
	res["count"] = presets.size();
	return MCP_SUCCESS(res);
}

// Runs the engine's own unit tests (doctest) with this editor binary in a child process. Needs a binary built with
// tests=yes; otherwise reports that tests are not available. Runs on a worker thread like the export.
Dictionary JustAMCPExportTools::_run_engine_tests(const Dictionary &p_params) {
	List<String> args;
	args.push_back("--headless");
	args.push_back("--test");
	const String test_case = String(p_params.get("test_case", p_params.get("filter", "")));
	const String test_suite = String(p_params.get("test_suite", ""));
	// Only simple filter characters: the value is passed on the command line of the child process.
	auto safe = [](const String &p_value) {
		for (int i = 0; i < p_value.length(); i++) {
			const char32_t c = p_value[i];
			if (!(is_ascii_alphanumeric_char(c) || c == '*' || c == '?' || c == '_' || c == ' ' || c == ',' || c == '-' || c == '.')) {
				return false;
			}
		}
		return true;
	};
	if (!safe(test_case) || !safe(test_suite)) {
		return MCP_INVALID_PARAMS("test_case/test_suite may only contain letters, digits, * ? _ - . , and spaces.");
	}
	if (!test_case.is_empty()) {
		args.push_back("--test-case=" + test_case);
	}
	if (!test_suite.is_empty()) {
		args.push_back("--test-suite=" + test_suite);
	}
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	Dictionary run = _run_blocking(OS::get_singleton()->get_executable_path(), args);
	const String output = String(run.get("stdout", ""));
	Dictionary res;
	res["ok"] = true;
	res["exit_code"] = int(run.get("exit_code", -1));
	res["duration_ms"] = int64_t(OS::get_singleton()->get_ticks_msec() - start);
	if (!output.contains("[doctest]")) {
		res["tests_available"] = false;
		res["note"] = "This binary printed no test summary. Build it with tests=yes (and dev_build=yes) to run the engine tests.";
		res["output_tail"] = output.substr(MAX(0, output.length() - 1500));
		return res;
	}
	res["tests_available"] = true;
	// "[doctest] test cases: 2303 | 2303 passed | 0 failed | 0 skipped"
	Array failed_cases;
	String last_case;
	for (const String &raw : output.split("\n")) {
		const String line = raw.strip_edges();
		if (line.begins_with("[doctest] test cases:")) {
			const Vector<String> parts = line.substr(String("[doctest] test cases:").length()).split("|");
			if (parts.size() >= 4) {
				res["test_cases"] = parts[0].strip_edges().to_int();
				res["passed"] = parts[1].strip_edges().to_int();
				res["failed"] = parts[2].strip_edges().to_int();
				res["skipped"] = parts[3].strip_edges().to_int();
			}
		} else if (line.begins_with("[doctest] assertions:")) {
			const Vector<String> parts = line.substr(String("[doctest] assertions:").length()).split("|");
			if (parts.size() >= 3) {
				res["assertions"] = parts[0].strip_edges().to_int();
				res["assertions_failed"] = parts[2].strip_edges().to_int();
			}
		} else if (line.begins_with("TEST CASE:")) {
			last_case = line.substr(10).strip_edges();
		} else if (line.begins_with("ERROR:") && !last_case.is_empty() && !failed_cases.has(last_case)) {
			failed_cases.push_back(last_case);
		}
	}
	res["failed_cases"] = failed_cases;
	res["passed_all"] = int(res.get("failed", 1)) == 0 && int(run.get("exit_code", -1)) == 0;
	if (!bool(res["passed_all"])) {
		res["output_tail"] = output.substr(MAX(0, output.length() - 3000));
	}
	return res;
}

Dictionary JustAMCPExportTools::_export_project(const Dictionary &p_params) {
	if (justamcp_is_cancel_requested()) {
		Dictionary err;
		err["ok"] = false;
		err["error"] = "cancelled";
		return err;
	}
	justamcp_report_progress(0, 2, "Preparing export");
	int preset_index = p_params.has("preset_index") ? int(p_params["preset_index"]) : -1;
	String preset_name = p_params.has("preset_name") ? String(p_params["preset_name"]) : "";
	// "preset" or "name" may carry the preset name (or its index as a number), like in the other export tools.
	for (const char *alias : { "preset", "name" }) {
		if (preset_name.is_empty() && preset_index < 0 && p_params.has(alias)) {
			const Variant v = p_params[alias];
			if (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT) {
				preset_index = int(v);
			} else {
				preset_name = String(v);
			}
		}
	}
	const String output_override = String(p_params.get("output_path", p_params.get("path", "")));
	bool debug = p_params.has("debug") ? bool(p_params["debug"]) : true;

	String presets_path = "res://export_presets.cfg";
	if (!FileAccess::exists(presets_path)) {
		return MCP_ERROR(-32000, "No export_presets.cfg found. Configure exports in Project > Export first.");
	}

	Ref<ConfigFile> cfg;
	cfg.instantiate();
	Error err = cfg->load(presets_path);
	if (err != OK) {
		return MCP_INTERNAL("Failed to read export_presets.cfg");
	}

	String target_section = "";
	String target_name = "";
	String target_path = "";

	if (!preset_name.is_empty()) {
		int idx = 0;
		while (cfg->has_section("preset." + itos(idx))) {
			String section = "preset." + itos(idx);
			if (String(cfg->get_value(section, "name", "")) == preset_name) {
				target_section = section;
				target_name = preset_name;
				target_path = cfg->get_value(section, "export_path", "");
				break;
			}
			idx++;
		}
	} else if (preset_index >= 0) {
		String section = "preset." + itos(preset_index);
		if (cfg->has_section(section)) {
			target_section = section;
			target_name = cfg->get_value(section, "name", "");
			target_path = cfg->get_value(section, "export_path", "");
		}
	}

	if (target_section.is_empty()) {
		String names;
		for (int i = 0; cfg->has_section("preset." + itos(i)); i++) {
			names += (i ? ", " : "") + String(cfg->get_value("preset." + itos(i), "name", ""));
		}
		return MCP_ERROR(-32000, "Export preset not found (give preset_name, or preset_index). Available presets: " + (names.is_empty() ? String("none") : names));
	}
	if (!output_override.is_empty()) {
		target_path = output_override;
	}

	if (target_path.is_empty()) {
		return MCP_ERROR(-32000, "Export path not configured for preset '" + target_name + "'");
	}

	String godot_path = OS::get_singleton()->get_executable_path();
	String project_path = ProjectSettings::get_singleton()->globalize_path("res://");
	String export_path = target_path;
	if (target_path.begins_with("res://")) {
		export_path = ProjectSettings::get_singleton()->globalize_path(target_path);
	}

	// pack_only exports just the .pck/.zip (no export templates needed): enough to measure what is in the game.
	const bool pack_only = bool(p_params.get("pack_only", false));
	if (pack_only && !export_path.ends_with(".pck") && !export_path.ends_with(".zip")) {
		export_path = export_path.get_basename() + ".pck";
	}
	DirAccess::make_dir_recursive_absolute(export_path.get_base_dir());
	String flag = pack_only ? "--export-pack" : (debug ? "--export-debug" : "--export-release");
	List<String> args;
	args.push_back("--headless");
	args.push_back("--path");
	args.push_back(project_path);
	args.push_back(flag);
	args.push_back(target_name);
	args.push_back(export_path);
	justamcp_report_progress(1, 2, "Running export");
	Dictionary run = _run_blocking(godot_path, args);
	const int exit_code = int(run.get("exit_code", -1));
	String output = String(run.get("stdout", ""));
	{
		// Drop the color codes of the child process output.
		String plain;
		for (int i = 0; i < output.length(); i++) {
			if (output[i] == 0x1b && i + 1 < output.length() && output[i + 1] == '[') {
				i += 2;
				while (i < output.length() && ((output[i] >= '0' && output[i] <= '9') || output[i] == ';')) {
					i++;
				}
				continue;
			}
			plain += output[i];
		}
		output = plain;
	}
	if (!bool(run.get("ok", false)) || exit_code != 0) {
		Dictionary data;
		data["preset"] = target_name;
		data["export_path"] = export_path;
		data["exit_code"] = exit_code;
		data["stdout"] = output.substr(MAX(0, output.length() - 4000));
		return MCP_ERROR_DATA(-32000, vformat("Export failed (exit code %d). Last output: %s", exit_code, output.substr(MAX(0, output.length() - 600)).strip_edges()), data);
	}

	Dictionary res;
	res["preset"] = target_name;
	res["export_path"] = export_path;
	res["debug"] = debug;
	res["exit_code"] = exit_code;
	if (!bool(p_params.get("report", false))) {
		res["stdout"] = output.substr(MAX(0, output.length() - 4000));
	}
	// Files the export produced: the target, and a .pck/.zip next to it with the same name.
	Array outputs;
	const String base = export_path.get_basename();
	for (const String &candidate : { export_path, base + ".pck", base + ".zip" }) {
		if (FileAccess::exists(candidate)) {
			Ref<FileAccess> f = FileAccess::open(candidate, FileAccess::READ);
			if (f.is_valid()) {
				bool known = false;
				for (int i = 0; i < outputs.size(); i++) {
					known = known || String(Dictionary(outputs[i])["path"]) == candidate;
				}
				if (!known) {
					Dictionary o;
					o["path"] = candidate;
					o["size_bytes"] = (int64_t)f->get_length();
					outputs.push_back(o);
				}
			}
		}
	}
	res["outputs"] = outputs;
	// The editor logs "Export Size: N files, X in the pack. The biggest files:" with the biggest files and
	// the size per file type (see the export log). Return it as data.
	{
		Dictionary size_report;
		Array biggest;
		Array by_type;
		const Vector<String> lines = output.split("\n");
		bool in_block = false;
		bool in_types = false;
		for (int i = 0; i < lines.size(); i++) {
			const String line = lines[i].strip_edges(false, true);
			if (line.begins_with("Export Size:")) {
				in_block = true;
				size_report["summary"] = line.substr(12).strip_edges();
				continue;
			}
			if (!in_block) {
				continue;
			}
			if (!line.begins_with("  ") && !line.begins_with("Size by")) {
				break;
			}
			if (line.begins_with("Size by")) {
				in_types = true;
				continue;
			}
			const String item = line.strip_edges();
			if (!in_types) {
				// "858 B (26.2%)  path  [compressed from ...]"
				const int close = item.find("%)");
				const int open = item.rfind("(", close);
				if (close > 0 && open > 0) {
					Dictionary d;
					d["size"] = item.substr(0, open).strip_edges();
					d["percent"] = item.substr(open + 1, close - open - 1).to_float();
					d["path"] = item.substr(close + 2).strip_edges();
					biggest.push_back(d);
				}
			} else {
				// ".scn: 858 B (26.2%, 1 files)"
				const int colon = item.find(":");
				const int open = item.find("(");
				if (colon > 0 && open > colon) {
					Dictionary d;
					d["type"] = item.substr(0, colon);
					d["size"] = item.substr(colon + 1, open - colon - 1).strip_edges();
					const Vector<String> parts = item.substr(open + 1).split(",");
					d["percent"] = parts.size() > 0 ? parts[0].to_float() : 0.0;
					d["files"] = parts.size() > 1 ? parts[1].strip_edges().to_int() : 0;
					by_type.push_back(d);
				}
			}
		}
		if (!size_report.is_empty()) {
			size_report["biggest_files"] = biggest;
			size_report["size_by_type"] = by_type;
			res["size_report"] = size_report;
		}
	}
	justamcp_report_progress(2, 2, "Export finished");
	return MCP_SUCCESS(res);
}

static String _canonicalize_export_smoke_path(const String &p_path) {
	const String normalized = justamcp_normalize_export_smoke_path(p_path);
	if (normalized.is_empty()) {
		return String();
	}
#if defined(WINDOWS_ENABLED)
	const String windows_path = normalized.replace("/", "\\");
	HANDLE handle = ::CreateFileW((LPCWSTR)windows_path.utf16().get_data(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
	if (handle == INVALID_HANDLE_VALUE) {
		return String();
	}
	const DWORD expected_size = ::GetFinalPathNameByHandleW(handle, nullptr, 0, VOLUME_NAME_DOS | FILE_NAME_NORMALIZED);
	if (expected_size == 0) {
		::CloseHandle(handle);
		return String();
	}
	Char16String buffer;
	buffer.resize_uninitialized((int)expected_size);
	const DWORD wrote = ::GetFinalPathNameByHandleW(handle, (LPWSTR)buffer.ptrw(), expected_size, VOLUME_NAME_DOS | FILE_NAME_NORMALIZED);
	::CloseHandle(handle);
	if (wrote == 0 || wrote >= expected_size) {
		return String();
	}
	String result;
	if (result.append_utf16(buffer.ptr()) != OK || result.is_empty()) {
		return String();
	}
	if (result.begins_with("\\\\?\\UNC\\")) {
		result = "//" + result.trim_prefix("\\\\?\\UNC\\");
	} else {
		result = result.trim_prefix("\\\\?\\");
	}
	return justamcp_normalize_export_smoke_path(result.replace("\\", "/"));
#elif defined(UNIX_ENABLED)
	char *resolved = ::realpath(normalized.utf8().get_data(), nullptr);
	if (!resolved) {
		return String();
	}
	String result;
	const Error parse_ok = result.append_utf8(resolved);
	::free(resolved);
	if (parse_ok != OK) {
		return String();
	}
	return justamcp_normalize_export_smoke_path(result);
#else
	return normalized;
#endif
}

static String _absolute_export_smoke_path(String p_path) {
	p_path = p_path.strip_edges();
	if (p_path.is_empty() || !ProjectSettings::get_singleton()) {
		return p_path;
	}
	if (p_path.begins_with("res://") || p_path.begins_with("user://")) {
		return ProjectSettings::get_singleton()->globalize_path(p_path);
	}
	if (!p_path.is_absolute_path()) {
		return ProjectSettings::get_singleton()->globalize_path("res://").path_join(p_path);
	}
	return p_path;
}

static Vector<String> _export_smoke_directories() {
	Vector<String> directories;
	if (!FileAccess::exists("res://export_presets.cfg") || !ProjectSettings::get_singleton()) {
		return directories;
	}
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	if (cfg->load("res://export_presets.cfg") != OK) {
		return directories;
	}
	int idx = 0;
	while (cfg->has_section("preset." + itos(idx))) {
		String export_path = cfg->get_value("preset." + itos(idx), "export_path", "");
		idx++;
		export_path = _absolute_export_smoke_path(export_path);
		if (export_path.is_empty()) {
			continue;
		}
		const String directory = _canonicalize_export_smoke_path(justamcp_normalize_export_smoke_path(export_path).get_base_dir());
		if (!directory.is_empty()) {
			directories.push_back(directory);
		}
	}
	return directories;
}

static void _append_available_pipe(const Ref<FileAccess> &p_pipe, String &r_output) {
	if (p_pipe.is_null() || !p_pipe->is_open()) {
		return;
	}
	while (true) {
		const uint64_t available = p_pipe->get_length();
		if (available == 0) {
			break;
		}
		const int chunk = int(MIN(available, (uint64_t)4096));
		if (chunk <= 0) {
			break;
		}
		Vector<uint8_t> buf;
		buf.resize(chunk);
		const uint64_t got = p_pipe->get_buffer(buf.ptrw(), chunk);
		if (got == 0 || got > (uint64_t)chunk) {
			break;
		}
		r_output += String::utf8((const char *)buf.ptr(), (int)got);
		if (r_output.length() > 16384) {
			r_output = r_output.substr(r_output.length() - 8192);
		}
	}
}

static void _reap_smoke_process(ProcessID p_pid) {
	if (!OS::get_singleton() || p_pid == 0) {
		return;
	}
#ifdef WINDOWS_ENABLED
	List<String> kill_args;
	kill_args.push_back("/F");
	kill_args.push_back("/T");
	kill_args.push_back("/PID");
	kill_args.push_back(itos(p_pid));
	String kill_output;
	int kill_exit = 0;
	OS::get_singleton()->execute("taskkill", kill_args, &kill_output, &kill_exit, true);
#endif
	OS::get_singleton()->kill(p_pid);
	const uint64_t wait_started = OS::get_singleton()->get_ticks_msec();
	while (OS::get_singleton()->is_process_running(p_pid)) {
		if (OS::get_singleton()->get_ticks_msec() - wait_started > 2000) {
			OS::get_singleton()->kill(p_pid);
			break;
		}
		OS::get_singleton()->delay_usec(20000);
	}
}

Dictionary JustAMCPExportTools::_export_smoke(const Dictionary &p_params) {
	if (Thread::is_main_thread()) {
		Dictionary err;
		err["ok"] = false;
		err["error"] = "OS::execute refused on main thread";
		return err;
	}
	String path = _absolute_export_smoke_path(p_params.get("path", ""));
	if (path.is_empty()) {
		return MCP_INVALID_PARAMS("Missing param: path");
	}
	if (!FileAccess::exists(path)) {
		return MCP_NOT_FOUND("Export artifact '" + path + "'");
	}
	const String canonical = _canonicalize_export_smoke_path(path);
	const Vector<String> directories = _export_smoke_directories();
	if (canonical.is_empty() || !justamcp_export_smoke_path_allowed(canonical, directories)) {
		return MCP_INVALID_PARAMS("Export smoke path is outside the configured export output directories.");
	}
#ifdef WINDOWS_ENABLED
	if (canonical.contains("\"") || canonical.contains("\n") || canonical.contains("\r")) {
		return MCP_INVALID_PARAMS("Export path contains characters that cannot be passed without a command line shell.");
	}
#endif
	String executable;
	Vector<String> launch_args;
	if (!justamcp_export_smoke_direct_argv(canonical, executable, launch_args)) {
		return MCP_INVALID_PARAMS("Missing param: path");
	}
	List<String> args;
	for (int i = 0; i < launch_args.size(); i++) {
		args.push_back(launch_args[i]);
	}
	const int timeout_ms = justamcp_export_smoke_timeout_ms(p_params);
	const Dictionary launched = OS::get_singleton()->execute_with_pipe(executable, args);
	const ProcessID pid = launched.get("pid", (int64_t)0);
	if (pid == 0) {
		return MCP_INTERNAL("Failed to launch export artifact: " + canonical);
	}
	Ref<FileAccess> stdout_pipe = launched.get("stdio", Variant());
	Ref<FileAccess> stderr_pipe = launched.get("stderr", Variant());
	String output;
	const uint64_t started = OS::get_singleton()->get_ticks_msec();
	bool timed_out = false;
	bool stop_requested = false;
	while (OS::get_singleton()->is_process_running(pid)) {
		_append_available_pipe(stdout_pipe, output);
		_append_available_pipe(stderr_pipe, output);
		const int elapsed = int(OS::get_singleton()->get_ticks_msec() - started);
		if (justamcp_is_cancel_requested() || elapsed >= timeout_ms) {
			timed_out = elapsed >= timeout_ms;
			stop_requested = justamcp_is_cancel_requested();
			_reap_smoke_process(pid);
			break;
		}
		OS::get_singleton()->delay_usec(50000);
	}
	_append_available_pipe(stdout_pipe, output);
	_append_available_pipe(stderr_pipe, output);
	int exit_code = -1;
	if (!timed_out && !stop_requested) {
		exit_code = OS::get_singleton()->get_process_exit_code(pid);
	}
	Dictionary res;
	res["path"] = canonical;
	res["exit_code"] = exit_code;
	res["timed_out"] = timed_out;
	res["timeout_ms"] = timeout_ms;
	res["stdout"] = output.substr(MAX(0, output.length() - 4000));
	return MCP_SUCCESS(res);
}

Dictionary JustAMCPExportTools::_get_export_info(const Dictionary &p_params) {
	Dictionary info;
	info["has_export_presets"] = FileAccess::exists("res://export_presets.cfg");
	info["godot_executable"] = OS::get_singleton()->get_executable_path();
	info["project_path"] = ProjectSettings::get_singleton()->globalize_path("res://");

	String templates_path = OS::get_singleton()->get_data_path().path_join("export_templates");
	info["templates_dir"] = templates_path;
	info["templates_installed"] = DirAccess::dir_exists_absolute(templates_path);

	return MCP_SUCCESS(info);
}

// Godot-Noa: where the size of a finished build is (the Build Size Inspector, as data). Read-only.
Dictionary JustAMCPExportTools::_inspect_build(const Dictionary &p_params) {
	String path = p_params.get("path", "");
	const String preset_name = p_params.get("preset_name", "");
	Ref<EditorExportPreset> preset;
	if (!preset_name.is_empty()) {
		for (int i = 0; i < EditorExport::get_singleton()->get_export_preset_count(); i++) {
			Ref<EditorExportPreset> candidate = EditorExport::get_singleton()->get_export_preset(i);
			if (candidate.is_valid() && candidate->get_name() == preset_name) {
				preset = candidate;
				break;
			}
		}
		if (preset.is_null()) {
			return MCP_INVALID_PARAMS(vformat("No export preset named \"%s\".", preset_name));
		}
		if (path.is_empty()) {
			path = preset->get_export_path();
		}
	}
	if (path.is_empty()) {
		return MCP_INVALID_PARAMS("Give path (a .pck, .zip, .apk, a program or the .html of a web export) or preset_name (its export path is read).");
	}
	if (path.begins_with("res://") || path.begins_with("user://")) {
		path = ProjectSettings::get_singleton()->globalize_path(path);
	}
	if (path.is_relative_path()) {
		path = ProjectSettings::get_singleton()->globalize_path("res://").path_join(path);
	}
	if (!FileAccess::exists(path)) {
		return MCP_INVALID_PARAMS(vformat("%s does not exist. Export first (export_project or export_report).", path));
	}
	const int top = CLAMP(int(p_params.get("top", 30)), 1, 500);

	GodotNoaBuildInspector::Build build;
	Vector<uint8_t> key;
	const String hex = OS::get_singleton()->get_environment("GODOT_SCRIPT_ENCRYPTION_KEY");
	if (hex.length() == 64 && hex.is_valid_hex_number(false)) {
		key.resize(32);
		for (int i = 0; i < 32; i++) {
			key.write[i] = hex.substr(i * 2, 2).hex_to_int();
		}
	}
	const Error err = GodotNoaBuildInspectorPlugin::run_report(path, GodotNoaBuildInspector::preset_options(preset), key, build);
	if (err != OK) {
		Dictionary data;
		Array warnings;
		for (const String &w : build.warnings) {
			warnings.push_back(w);
		}
		data["warnings"] = warnings;
		return MCP_ERROR_DATA(-32000, vformat("Can't read %s as a build.", path), data);
	}
	return MCP_SUCCESS(GodotNoaBuildInspector::to_dictionary(build, top));
}

Dictionary JustAMCPExportTools::_list_android_devices(const Dictionary &p_params) {
	String adb = _resolve_adb_path();
	List<String> args;
	args.push_back("devices");
	args.push_back("-l");
	Dictionary run = _run_blocking(adb, args);
	if (!bool(run.get("ok", false)) || int(run.get("exit_code", 0)) != 0) {
		Dictionary data;
		data["adb_path"] = adb;
		data["output"] = run.get("stdout", "");
		return MCP_ERROR_DATA(-32000, "adb failed. Install Android platform-tools or configure export/android/adb.", data);
	}

	Array devices;
	Vector<String> lines = String(run.get("stdout", "")).split("\n");
	for (int i = 0; i < lines.size(); i++) {
		String line = lines[i].strip_edges();
		if (line.is_empty() || line.begins_with("List of devices") || line.begins_with("* daemon")) {
			continue;
		}
		Vector<String> parts = line.split(" ", false);
		if (parts.size() < 2) {
			continue;
		}
		Dictionary device;
		device["serial"] = parts[0];
		device["state"] = parts[1];
		for (int j = 2; j < parts.size(); j++) {
			int sep = parts[j].find(":");
			if (sep > 0) {
				device[parts[j].substr(0, sep)] = parts[j].substr(sep + 1);
			}
		}
		devices.push_back(device);
	}

	Dictionary res;
	res["devices"] = devices;
	res["count"] = devices.size();
	res["adb_path"] = adb;
	return MCP_SUCCESS(res);
}

Dictionary JustAMCPExportTools::_get_android_preset_info(const Dictionary &p_params) {
	Dictionary preset = _find_android_preset(p_params.get("preset_name", ""), p_params.get("preset_index", -1));
	if (preset.is_empty()) {
		return MCP_NOT_FOUND("Android export preset");
	}
	if (String(preset.get("platform", "")) != "Android") {
		return MCP_ERROR(-32000, "Selected export preset is not an Android preset.");
	}
	return MCP_SUCCESS(preset);
}

Dictionary JustAMCPExportTools::_deploy_to_android(const Dictionary &p_params) {
	Dictionary preset = _find_android_preset(p_params.get("preset_name", ""), p_params.get("preset_index", -1));
	if (preset.is_empty() || String(preset.get("platform", "")) != "Android") {
		return MCP_NOT_FOUND("Android export preset");
	}

	String export_path = preset.get("export_path", "");
	if (export_path.is_empty()) {
		return MCP_ERROR(-32000, "Android preset export_path is not configured.");
	}
	String apk_path = export_path.begins_with("res://") ? ProjectSettings::get_singleton()->globalize_path(export_path) : export_path;
	bool debug = p_params.get("debug", true);
	bool skip_export = p_params.get("skip_export", false);
	bool launch = p_params.get("launch", true);
	String device_serial = p_params.get("device_serial", "");
	Array steps;

	if (!skip_export) {
		List<String> export_args;
		export_args.push_back("--headless");
		export_args.push_back("--path");
		export_args.push_back(ProjectSettings::get_singleton()->globalize_path("res://"));
		export_args.push_back(debug ? "--export-debug" : "--export-release");
		export_args.push_back(preset.get("name", ""));
		export_args.push_back(apk_path);
		Dictionary export_run = _run_blocking(OS::get_singleton()->get_executable_path(), export_args);
		Dictionary step;
		step["step"] = "export";
		step["exit_code"] = export_run.get("exit_code", -1);
		step["stdout"] = export_run.get("stdout", "");
		steps.push_back(step);
		if (!bool(export_run.get("ok", false)) || int(export_run.get("exit_code", 0)) != 0) {
			Dictionary data;
			data["steps"] = steps;
			return MCP_ERROR_DATA(-32000, "Blazium Android export failed.", data);
		}
	}

	if (!FileAccess::exists(apk_path)) {
		Dictionary data;
		data["apk_path"] = apk_path;
		data["steps"] = steps;
		return MCP_ERROR_DATA(-32000, "APK not found after export.", data);
	}

	String adb = _resolve_adb_path();
	List<String> install_args;
	if (!device_serial.is_empty()) {
		install_args.push_back("-s");
		install_args.push_back(device_serial);
	}
	install_args.push_back("install");
	install_args.push_back("-r");
	install_args.push_back(apk_path);
	Dictionary install_run = _run_blocking(adb, install_args);
	Dictionary install_step;
	install_step["step"] = "install";
	install_step["exit_code"] = install_run.get("exit_code", -1);
	install_step["stdout"] = install_run.get("stdout", "");
	steps.push_back(install_step);
	if (!bool(install_run.get("ok", false)) || int(install_run.get("exit_code", 0)) != 0) {
		Dictionary data;
		data["steps"] = steps;
		return MCP_ERROR_DATA(-32000, "adb install failed.", data);
	}

	String package_name = preset.get("package_name", "");
	if (launch && !package_name.is_empty()) {
		List<String> launch_args;
		if (!device_serial.is_empty()) {
			launch_args.push_back("-s");
			launch_args.push_back(device_serial);
		}
		launch_args.push_back("shell");
		launch_args.push_back("monkey");
		launch_args.push_back("-p");
		launch_args.push_back(package_name);
		launch_args.push_back("-c");
		launch_args.push_back("android.intent.category.LAUNCHER");
		launch_args.push_back("1");
		Dictionary launch_run = _run_blocking(adb, launch_args);
		Dictionary launch_step;
		launch_step["step"] = "launch";
		launch_step["exit_code"] = launch_run.get("exit_code", -1);
		launch_step["stdout"] = launch_run.get("stdout", "");
		steps.push_back(launch_step);
	}

	Dictionary res;
	res["preset"] = preset.get("name", "");
	res["apk_path"] = apk_path;
	res["device"] = device_serial;
	res["package_name"] = package_name;
	res["steps"] = steps;
	return MCP_SUCCESS(res);
}
