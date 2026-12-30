/**************************************************************************/
/*  godot_noa_slim_template.cpp                                           */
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

#include "godot_noa_slim_template.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "core/templates/safe_refcount.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/export/godot_noa_slim_manifest.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_build_profile.h"
#include "editor/settings/editor_settings.h"

#define SOURCE_PATH_SETTING "export/godot_noa/engine_source_path"

bool GodotNoaSlimTemplate::is_enabled(const Ref<EditorExportPreset> &p_preset) {
	return p_preset.is_valid() && p_preset->has(OPTION_NAME) && bool(p_preset->get(OPTION_NAME));
}

static String _get_source_path() {
	String path;
	if (EditorSettings::get_singleton() && EditorSettings::get_singleton()->has_setting(SOURCE_PATH_SETTING)) {
		path = EditorSettings::get_singleton()->get(SOURCE_PATH_SETTING);
	}
	if (path.is_empty()) {
		path = OS::get_singleton()->get_environment("GODOT_NOA_SOURCE");
	}
	return path.strip_edges();
}

static Error _run(const String &p_exe, const List<String> &p_args, String &r_output, int &r_code) {
	return OS::get_singleton()->execute(p_exe, p_args, &r_output, &r_code, true);
}

// Finds a working SCons invocation. Fills r_exe and r_prefix_args.
static bool _find_scons(String &r_exe, List<String> &r_prefix_args) {
	String out;
	int code = -1;
	List<String> args;
	args.push_back("--version");
	if (_run("scons", args, out, code) == OK && code == 0) {
		r_exe = "scons";
		return true;
	}
	const char *pythons[] = { "python3", "python", "py", nullptr };
	for (int i = 0; pythons[i]; i++) {
		List<String> pargs;
		pargs.push_back("-m");
		pargs.push_back("SCons");
		pargs.push_back("--version");
		if (_run(pythons[i], pargs, out, code) == OK && code == 0) {
			r_exe = pythons[i];
			r_prefix_args.push_back("-m");
			r_prefix_args.push_back("SCons");
			return true;
		}
	}
	return false;
}

GodotNoaSlimTemplate::WebTemplateSize GodotNoaSlimTemplate::get_web_template_size(const Ref<EditorExportPreset> &p_preset) {
	if (p_preset.is_null() || !p_preset->has(WEB_OPTION_NAME)) {
		return WEB_SIZE_FULL;
	}
	return (WebTemplateSize)CLAMP(int(p_preset->get(WEB_OPTION_NAME)), 0, 2);
}

String GodotNoaSlimTemplate::check_requirements(bool p_web) {
	const String source = _get_source_path();
	if (source.is_empty()) {
		return TTR("Slim export needs the GodotN source code. Set the editor setting \"Export > Godot Noa > Engine Source Path\" (or the environment variable GODOT_NOA_SOURCE) to a clone of the GodotN repository that matches this editor's version.");
	}
	if (!FileAccess::exists(source.path_join("SConstruct"))) {
		return vformat(TTR("Slim export: \"%s\" is not a Godot source folder (SConstruct not found)."), source);
	}
	String exe;
	List<String> prefix;
	if (!_find_scons(exe, prefix)) {
		return TTR("Slim export needs Python and SCons. Install them (pip install scons) and make sure they are on the PATH.");
	}
	if (p_web) {
		// The web template is built with Emscripten, not with the C++ compiler of the PC. SCons finds emcc on the PATH.
		String emcc_out;
		int emcc_code = -1;
		List<String> emcc_args;
		emcc_args.push_back("--version");
		if (_run("emcc", emcc_args, emcc_out, emcc_code) != OK || emcc_code != 0) {
			return TTR("Slim web export needs Emscripten (emcc) on the PATH. Install it with emsdk and start the editor from a shell where emsdk_env was sourced.");
		}
		return String();
	}
#ifndef WINDOWS_ENABLED
	// MSVC is found by SCons itself on Windows; elsewhere check for a C++ compiler.
	String out;
	int code = -1;
	List<String> args;
	args.push_back("--version");
	bool has_compiler = false;
	for (const char *cc : { "g++", "clang++", "c++" }) {
		if (_run(cc, args, out, code) == OK && code == 0) {
			has_compiler = true;
			break;
		}
	}
	if (!has_compiler) {
		return TTR("Slim export needs a C++ compiler (g++ or clang++) on the PATH.");
	}
#endif
	return String();
}

static String _scons_platform(const String &p_os_name) {
	if (p_os_name == "Windows") {
		return "windows";
	} else if (p_os_name == "Linux") {
		return "linuxbsd";
	} else if (p_os_name == "macOS") {
		return "macos";
	}
	return p_os_name.to_lower();
}

// Runs the build without blocking the editor UI: output is read on helper threads, the main thread
// updates a progress dialog (with cancel button) and polls the process.
struct _BuildPipes {
	Ref<FileAccess> pipe;
	Mutex *mutex = nullptr;
	String *log = nullptr;
	String *last_line = nullptr;
	int *compiled = nullptr;
	SafeFlag *stop = nullptr;
	Thread thread;
};

static void _read_pipe(void *p_ud) {
	_BuildPipes *bp = static_cast<_BuildPipes *>(p_ud);
	// Pipe reads do not reliably report EOF once the process is gone, so the main thread raises `stop`.
	while (bp->pipe.is_valid() && !bp->pipe->eof_reached()) {
		const String line = bp->pipe->get_line();
		if (line.is_empty()) {
			if (bp->stop->is_set()) {
				break;
			}
			OS::get_singleton()->delay_usec(20000);
			continue;
		}
		MutexLock lock(*bp->mutex);
		*bp->log += line + "\n";
		if (bp->log->length() > 20000) {
			*bp->log = bp->log->substr(bp->log->length() - 10000);
		}
		*bp->last_line = line;
		if (line.begins_with("Compiling ")) {
			(*bp->compiled)++;
		}
	}
}

static bool _run_build(const String &p_exe, const List<String> &p_args, String &r_log, int &r_code, String &r_error) {
	Dictionary d = OS::get_singleton()->execute_with_pipe(p_exe, p_args, false);
	if (d.is_empty() || !d.has("pid")) {
		r_error = TTR("Slim export: could not start SCons.");
		return false;
	}
	const int64_t pid = d["pid"];

	Mutex mutex;
	String last_line;
	int compiled = 0;
	SafeFlag stop;
	_BuildPipes out_pipe, err_pipe;
	out_pipe.pipe = d["stdio"];
	err_pipe.pipe = d["stderr"];
	for (_BuildPipes *bp : { &out_pipe, &err_pipe }) {
		bp->mutex = &mutex;
		bp->log = &r_log;
		bp->last_line = &last_line;
		bp->compiled = &compiled;
		bp->stop = &stop;
		bp->thread.start(_read_pipe, bp);
	}

	// A normal full engine build compiles roughly this many files; only used to scale the progress bar.
	constexpr int ESTIMATED_FILES = 2500;
	const String task = "godot_noa_slim_template";
	EditorNode::progress_add_task(task, TTR("Building slim export template"), ESTIMATED_FILES, true);

	bool canceled = false;
	while (OS::get_singleton()->is_process_running(pid)) {
		String state;
		int step;
		{
			MutexLock lock(mutex);
			state = last_line.left(120);
			step = MIN(compiled, ESTIMATED_FILES - 1);
		}
		if (EditorNode::progress_task_step(task, state.is_empty() ? TTR("Starting build...") : state, step, true)) {
			canceled = true;
			OS::get_singleton()->kill(pid);
			break;
		}
		OS::get_singleton()->delay_usec(100000);
	}
	EditorNode::progress_end_task(task);

	OS::get_singleton()->delay_usec(100000); // Let the readers drain what is left.
	stop.set();
	out_pipe.thread.wait_to_finish();
	err_pipe.thread.wait_to_finish();

	if (canceled) {
		r_error = TTR("Slim export: the template build was canceled.");
		return false;
	}
	r_code = OS::get_singleton()->get_process_exit_code(pid);
	return true;
}

// Scans the project and returns the cached slim template for the preset. Builds it when it is missing and p_build is set;
// otherwise *r_missing is set and an empty string returned.
static String _get_template_impl(const Ref<EditorExportPreset> &p_preset, bool p_debug, bool p_build, String &r_error, bool *r_missing) {
	const bool web = p_preset->get_platform()->get_os_name() == "Web";
	const String req = GodotNoaSlimTemplate::check_requirements(web);
	if (!req.is_empty()) {
		r_error = req;
		return String();
	}
	const String source = _get_source_path();

	const String platform = web ? String("web") : _scons_platform(p_preset->get_platform()->get_os_name());
	String arch = p_preset->has("binary_format/architecture") ? String(p_preset->get("binary_format/architecture")) : String("auto");
	if (arch.is_empty()) {
		arch = "auto";
	}
	const bool web_threads = web && p_preset->has("variant/thread_support") && bool(p_preset->get("variant/thread_support"));
	const bool web_extensions = web && p_preset->has("variant/extensions_support") && bool(p_preset->get("variant/extensions_support"));
	if (web) {
		arch = "wasm32";
	}
	const String target = p_debug ? "template_debug" : "template_release";

	// 1. Detect the build profile from the project.
	const String cache_root = EditorPaths::get_singleton()->get_cache_dir().path_join("godot_noa_slim");
	DirAccess::make_dir_recursive_absolute(cache_root);
	const String profile_path = cache_root.path_join("profile_tmp.json");
	if (EditorBuildProfileManager::get_singleton()->detect_and_save(profile_path) != OK) {
		r_error = TTR("Slim export: could not scan the project for used engine classes.");
		return String();
	}

	// Modules that the developer wants to keep in any case (the scan cannot see everything).
	String keep_modules = p_preset->has(GodotNoaSlimTemplate::KEEP_MODULES_OPTION_NAME) ? String(p_preset->get(GodotNoaSlimTemplate::KEEP_MODULES_OPTION_NAME)).strip_edges() : String();
	const bool server_flavor = p_preset->is_dedicated_server();
	if (server_flavor) {
		// A dedicated server starts its runtime (stop signals, console) without a script naming it.
		keep_modules += String(keep_modules.is_empty() ? "" : ",") + "server_runtime";
		Ref<JSON> profile_json;
		profile_json.instantiate();
		if (profile_json->parse(FileAccess::get_file_as_string(profile_path)) == OK && profile_json->get_data().get_type() == Variant::DICTIONARY) {
			Dictionary profile_data = profile_json->get_data();
			// No window, no graphics, no sound card: a server draws nothing. Same list as `build_slim_template.py --server`.
			Dictionary options = profile_data.get("disabled_build_options", Dictionary());
			static const char *server_options[] = { "x11", "wayland", "pulseaudio", "alsa", "accesskit", "sdl", "vulkan", "d3d12", "metal", "opengl3", "rendering_device", "forward_plus_renderer", "forward_mobile_renderer", "raytracing", nullptr };
			for (int i = 0; server_options[i]; i++) {
				options[server_options[i]] = false;
			}
			profile_data["disabled_build_options"] = options;
			// The placeholders that the server export puts into the pack in place of textures, materials, meshes, sounds and
			// fonts. The project scan cannot see them (the project has the originals).
			static const char *keep_classes[] = { "AudioStreamWAV", "FontFile", "PlaceholderCubemap", "PlaceholderCubemapArray", "PlaceholderMaterial", "PlaceholderMesh", "PlaceholderTexture2D", "PlaceholderTexture2DArray", "PlaceholderTexture3D", nullptr };
			Array disabled = profile_data.get("disabled_classes", Array());
			Array used = profile_data.get("used_classes", Array());
			const bool has_used = profile_data.has("used_classes");
			for (int i = 0; keep_classes[i]; i++) {
				disabled.erase(String(keep_classes[i]));
				if (has_used && !used.has(String(keep_classes[i]))) {
					used.push_back(String(keep_classes[i]));
				}
			}
			profile_data["disabled_classes"] = disabled;
			if (has_used) {
				used.sort();
				profile_data["used_classes"] = used;
			}
			Ref<FileAccess> pf = FileAccess::open(profile_path, FileAccess::WRITE);
			if (pf.is_valid()) {
				pf->store_string(JSON::stringify(profile_data, "\t"));
			}
		}
	}
	if (!keep_modules.is_empty()) {
		Ref<JSON> profile_json;
		profile_json.instantiate();
		if (profile_json->parse(FileAccess::get_file_as_string(profile_path)) == OK && profile_json->get_data().get_type() == Variant::DICTIONARY) {
			Dictionary profile_data = profile_json->get_data();
			String merged = String(profile_data.get("keep_modules", ""));
			merged += String(merged.is_empty() ? "" : ",") + keep_modules;
			profile_data["keep_modules"] = merged;
			Ref<FileAccess> pf = FileAccess::open(profile_path, FileAccess::WRITE);
			if (pf.is_valid()) {
				pf->store_string(JSON::stringify(profile_data, "\t"));
			}
		}
	}

	// 2. Cache key: profile + platform + arch + target + engine version.
	// The child SCons process inherits the editor environment and core/SCsub compiles an encryption key from it
	// into the template. Mix a hash of that key into the cache key (only when one is set, so existing caches stay
	// valid) so a template built with another key is not reused. Never use the key itself.
	const String env_key = OS::get_singleton()->has_environment("SCRIPT_AES256_ENCRYPTION_KEY") ? OS::get_singleton()->get_environment("SCRIPT_AES256_ENCRYPTION_KEY") : OS::get_singleton()->get_environment("GODOT_SCRIPT_ENCRYPTION_KEY");
	const String env_key_hash = env_key.is_empty() ? String() : env_key.sha256_text();
	const String profile_text = FileAccess::get_file_as_string(profile_path);
	if (web) {
		// C# code cannot be scanned; a slim template would fail on classes that only the C# code uses.
		Ref<JSON> scan_json;
		scan_json.instantiate();
		if (scan_json->parse(profile_text) == OK && scan_json->get_data().get_type() == Variant::DICTIONARY && !bool(Dictionary(scan_json->get_data()).get("scan_complete", true))) {
			r_error = TTR("The project has C# code, which the scan cannot read, so no slim template can be made for it.");
			return String();
		}
	}
	const String key = (profile_text + platform + arch + target + (web ? String(web_threads ? "t" : "n") + String(web_extensions ? "d" : "s") : String()) + String(GODOT_VERSION_FULL_CONFIG) + String(GODOT_VERSION_HASH) + env_key_hash).md5_text().substr(0, 16);
	const String out_dir = cache_root.path_join(key);
	const String cached_marker = out_dir.path_join("template_path.txt");
	if (FileAccess::exists(cached_marker)) {
		const String cached = FileAccess::get_file_as_string(cached_marker).strip_edges();
		// A web template without its manifest cannot be checked at export, so it is not used.
		if (FileAccess::exists(cached) && (!web || !GodotNoaSlimManifest::read(cached).is_empty())) {
			print_line(vformat("GodotN: using cached slim template %s", cached));
			return cached;
		}
	}
	if (!p_build) {
		if (r_missing) {
			*r_missing = true;
		}
		return String();
	}
	DirAccess::make_dir_recursive_absolute(out_dir);
	const String profile_final = out_dir.path_join("profile.json");
	{
		Ref<FileAccess> f = FileAccess::open(profile_final, FileAccess::WRITE);
		if (f.is_null()) {
			r_error = vformat(TTR("Slim export: cannot write \"%s\"."), profile_final);
			return String();
		}
		f->store_string(profile_text);
	}

	// 3. Build with SCons.
	String exe;
	List<String> args;
	_find_scons(exe, args);
	args.push_back("-C");
	args.push_back(source);
	args.push_back("platform=" + platform);
	args.push_back("target=" + target);
	args.push_back("arch=" + arch);
	args.push_back("build_profile=" + profile_final);
	args.push_back("optimize=size");
	args.push_back("debug_symbols=no");
	if (web) {
		args.push_back(String("threads=") + (web_threads ? "yes" : "no"));
		args.push_back(String("dlink_enabled=") + (web_extensions ? "yes" : "no"));
		args.push_back("lto=none"); // Measured: thin is bigger, full is 2 % smaller raw and equal gzipped, and links for minutes more.
	}
	args.push_back("-j" + itos(MAX(1, OS::get_singleton()->get_processor_count())));

	print_line("GodotN: building slim export template. This can take a long time on the first export...");
	String output;
	int code = -1;
	if (!_run_build(exe, args, output, code, r_error)) {
		return String();
	}
	if (code != 0) {
		const String tail = output.length() > 1500 ? output.substr(output.length() - 1500) : output;
		r_error = vformat(TTR("Slim export: the template build failed (exit code %d).\n%s"), code, tail);
		return String();
	}

	// 4. Locate the produced binary: newest bin/godot.<platform>.<target>.* file.
	const String bin_dir = source.path_join("bin");
	Ref<DirAccess> da = DirAccess::open(bin_dir);
	String best;
	uint64_t best_time = 0;
	if (da.is_valid()) {
		const String prefix = "godot." + platform + "." + target;
		for (const String &f : da->get_files()) {
			if (web) {
				// godot.web.template_release.wasm32[.nothreads][.dlink].zip
				if (!f.begins_with(prefix) || !f.ends_with(".zip") || f.contains(".nothreads") == web_threads || f.contains(".dlink") != web_extensions) {
					continue;
				}
			} else if (!f.begins_with(prefix) || f.ends_with(".pdb") || f.ends_with(".lib") || f.ends_with(".exp") || f.ends_with(".a") || f.contains("console")) {
				continue;
			}
			const uint64_t t = FileAccess::get_modified_time(bin_dir.path_join(f));
			if (t >= best_time) {
				best_time = t;
				best = f;
			}
		}
	}
	if (best.is_empty()) {
		r_error = vformat(TTR("Slim export: the build finished, but no template was found in \"%s\"."), bin_dir);
		return String();
	}
	const String final_path = out_dir.path_join(best);
	if (DirAccess::copy_absolute(bin_dir.path_join(best), final_path) != OK) {
		r_error = vformat(TTR("Slim export: could not copy the template to \"%s\"."), final_path);
		return String();
	}
	if (web) {
		// The manifest says what the template leaves out; the export checks it against the project (godot_noa_slim_manifest.h).
		Dictionary left_out_modules;
		Ref<JSON> left_out_json;
		left_out_json.instantiate();
		if (left_out_json->parse(FileAccess::get_file_as_string(source.path_join("bin").path_join("godotn_left_out_modules.json"))) == OK && left_out_json->get_data().get_type() == Variant::DICTIONARY) {
			left_out_modules = left_out_json->get_data();
		}
		Dictionary profile_data;
		Ref<JSON> profile_json;
		profile_json.instantiate();
		if (profile_json->parse(profile_text) == OK && profile_json->get_data().get_type() == Variant::DICTIONARY) {
			profile_data = profile_json->get_data();
		}
		if (GodotNoaSlimManifest::write(final_path, GodotNoaSlimManifest::make(profile_data, left_out_modules, web_threads, web_extensions, p_debug)) != OK) {
			DirAccess::remove_absolute(final_path);
			r_error = vformat(TTR("Slim export: could not write the manifest into \"%s\"."), final_path);
			return String();
		}
	}
	{
		Ref<FileAccess> f = FileAccess::open(cached_marker, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(final_path);
		}
	}
	return final_path;
}

String GodotNoaSlimTemplate::get_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, String &r_error) {
	return _get_template_impl(p_preset, p_debug, true, r_error, nullptr);
}

String GodotNoaSlimTemplate::get_web_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, bool p_csharp, bool p_webgpu, String &r_error, String &r_hint) {
	const WebTemplateSize mode = get_web_template_size(p_preset);
	if (mode == WEB_SIZE_FULL) {
		return String();
	}
	const bool slim = mode == WEB_SIZE_SLIM;
	if (p_webgpu) {
		// Slim templates are built for the WebGL renderer. A WebGPU project needs the WebGPU template (its own driver and
		// shader translator), and a cached WebGL slim template must never be used for it.
		(slim ? r_error : r_hint) = slim ? TTR("Template Size Slim is not supported for WebGPU projects yet. Use Auto or Full, which export with the full WebGPU template.") : TTR("Template Size is Auto: using the full WebGPU template (slim templates are not supported for WebGPU yet).");
		return String();
	}
	if (p_csharp) {
		// The C# template (Mono) has no slim variant.
		(slim ? r_error : r_hint) = TTR("C# projects export with the full template; there is no slim one for them.");
		return String();
	}
	const String req = check_requirements(true);
	if (!req.is_empty()) {
		if (slim) {
			r_error = req;
		} else {
			r_hint = TTR("Template Size is Auto: using the full template. A slim one needs the GodotN source (Export > Godot Noa > Engine Source Path), Python with SCons and Emscripten; see docs/godot-noa/SLIM_EXPORT.md.");
		}
		return String();
	}
	String error;
	bool missing = false;
	const String path = _get_template_impl(p_preset, p_debug, slim, error, &missing);
	if (!error.is_empty()) {
		if (slim) {
			r_error = error;
		} else {
			r_hint = vformat(TTR("Template Size is Auto: using the full template (%s)"), error);
		}
		return String();
	}
	if (path.is_empty() && missing) {
		// Auto never starts a build: that takes many minutes and needs the user's click.
		r_hint = TTR("Template Size is Auto: using the full template. A slim template for this project is not built yet; set Template Size to Slim to build it with this export (several minutes, the result is kept for the next exports).");
	}
	return path;
}
