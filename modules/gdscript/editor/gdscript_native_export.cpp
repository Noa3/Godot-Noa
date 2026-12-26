/**************************************************************************/
/*  gdscript_native_export.cpp                                            */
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

#include "gdscript_native_export.h"

#include "../gdscript_analyzer.h"
#include "../gdscript_native_runtime.h"
#include "../gdscript_parser.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/file_system/editor_paths.h"

static String _native_hex(const unsigned char *p_hash, int p_length) {
	static const char *digits = "0123456789abcdef";
	String result;
	for (int i = 0; i < p_length; i++) {
		result += String::chr(digits[p_hash[i] >> 4]);
		result += String::chr(digits[p_hash[i] & 15]);
	}
	return result;
}

bool GDScriptNativeExport::has_marker(const String &p_source) {
	return p_source.contains("@native");
}

bool GDScriptNativeExport::get_target(const HashSet<String> &p_features, Target &r_target, String &r_reason) {
	String arch;
	if (p_features.has("x86_64")) {
		arch = "x86_64";
	} else if (p_features.has("arm64")) {
		arch = "aarch64";
	} else {
		r_reason = "the processor type of the target is not supported (supported: x86_64 and arm64)";
		return false;
	}
	if (p_features.has("windows")) {
		r_target.zig = arch + "-windows-gnu";
		r_target.extension = "dll";
		r_target.windows = true;
		return true;
	}
	if (p_features.has("linux")) {
		r_target.zig = arch + "-linux-gnu";
		r_target.extension = "so";
		r_target.windows = false;
		return true;
	}
	r_reason = "this platform cannot load native code next to the game (supported: Windows and Linux)";
	return false;
}

static bool _native_run(const String &p_program, const Vector<String> &p_args, String &r_output, int &r_code) {
	List<String> args;
	for (const String &a : p_args) {
		args.push_back(a);
	}
	r_code = -1;
	const Error err = OS::get_singleton()->execute(p_program, args, &r_output, &r_code, true);
	return err == OK;
}

static String _native_first_line(const String &p_text) {
	return p_text.strip_edges().get_slice("\n", 0).strip_edges();
}

static bool _native_host_matches(const GDScriptNativeExport::Target &p_target) {
	const bool windows = OS::get_singleton()->get_name() == "Windows";
	const bool linux_host = OS::get_singleton()->has_feature("linux");
	const String arch = Engine::get_singleton()->get_architecture_name() == "arm64" ? "aarch64" : "x86_64";
	return p_target.zig.begins_with(arch + "-") && ((p_target.windows && windows) || (!p_target.windows && linux_host));
}

bool GDScriptNativeExport::find_compiler(const String &p_configured, const Target &p_target, Compiler &r_compiler, String &r_reason) {
	const String zig_name = OS::get_singleton()->get_name() == "Windows" ? "zig.exe" : "zig";
	Vector<String> candidates;
	if (!p_configured.is_empty()) {
		candidates.push_back(p_configured);
	} else {
		// The package "zig" of the package manager (tools are kept once per editor, not per project).
		const String tools = EditorPaths::get_singleton() ? EditorPaths::get_singleton()->get_data_dir().path_join("tools").path_join("zig") : String();
		Ref<DirAccess> da = tools.is_empty() ? Ref<DirAccess>() : DirAccess::open(tools);
		if (da.is_valid()) {
			Vector<String> versions;
			da->list_dir_begin();
			String name = da->get_next();
			while (!name.is_empty()) {
				if (da->current_is_dir() && !name.begins_with(".")) {
					versions.push_back(name);
				}
				name = da->get_next();
			}
			da->list_dir_end();
			versions.sort_custom<NaturalNoCaseComparator>();
			for (int i = versions.size() - 1; i >= 0; i--) {
				candidates.push_back(tools.path_join(versions[i]).path_join(zig_name));
			}
		}
		candidates.push_back("zig");
	}

	for (const String &candidate : candidates) {
		String output;
		int code = 0;
		if (!_native_run(candidate, Vector<String>({ "version" }), output, code) || code != 0) {
			continue;
		}
		r_compiler.path = candidate;
		r_compiler.is_zig = true;
		r_compiler.id = "zig " + _native_first_line(output);
		return true;
	}

	if (p_configured.is_empty() && _native_host_matches(p_target)) {
		for (const String &candidate : Vector<String>({ "cc", "gcc", "clang" })) {
			String output;
			int code = 0;
			if (!_native_run(candidate, Vector<String>({ "--version" }), output, code) || code != 0) {
				continue;
			}
			r_compiler.path = candidate;
			r_compiler.is_zig = false;
			r_compiler.id = candidate + " " + _native_first_line(output);
			return true;
		}
	}

	if (!p_configured.is_empty()) {
		r_reason = vformat("the compiler \"%s\" from the export option cannot be started", p_configured);
	} else {
		r_reason = "no C compiler was found";
	}
	return false;
}

void GDScriptNativeExport::translate_file(const String &p_path, uint32_t p_hash, int p_symbol_start, Vector<GDScriptNative::LibraryFunction> &r_functions, Vector<GDScriptNative::Issue> &r_issues) {
	const Vector<uint8_t> file = FileAccess::get_file_as_bytes(p_path);
	if (file.is_empty()) {
		return;
	}
	const String source = String::utf8(reinterpret_cast<const char *>(file.ptr()), file.size());
	if (!has_marker(source)) {
		return;
	}
	GDScriptParser parser;
	if (parser.parse(source, p_path, false) != OK) {
		return;
	}
	GDScriptAnalyzer analyzer(&parser);
	if (analyzer.analyze() != OK) {
		return;
	}
	GDScriptNative::translate_script(&parser, p_path, p_hash, p_symbol_start, r_functions, r_issues);
}

Error GDScriptNativeExport::build_library(const Vector<GDScriptNative::LibraryFunction> &p_functions, const Target &p_target, const Compiler &p_compiler, String &r_path, bool &r_from_cache, String &r_log, const String &p_cache_dir) {
	r_from_cache = false;
	const String source = GDScriptNative::make_library_source(p_functions);
	const Vector<String> flags = { "-O2", "-shared", "-s", "-ffp-contract=off", "-fno-math-errno" };

	String key_text = source + "|" + p_compiler.id + "|" + p_target.zig + "|" + String(" ").join(flags) + "|abi" + itos(GDScriptNativeRuntime::ABI);
	unsigned char hash[32];
	const CharString key = key_text.utf8();
	CryptoCore::sha256((const uint8_t *)key.get_data(), key.length(), hash);
	const String dir = p_cache_dir.path_join(p_target.zig + "_" + _native_hex(hash, 12));
	const String library = dir.path_join("gdscript_native." + p_target.extension);

	if (FileAccess::exists(library)) {
		r_from_cache = true;
		r_path = ProjectSettings::get_singleton()->globalize_path(library);
		return OK;
	}

	const Error dir_err = DirAccess::make_dir_recursive_absolute(dir);
	if (dir_err != OK) {
		r_log = "cannot write the cache folder " + dir;
		return dir_err;
	}
	const String c_file = dir.path_join("gdscript_native.c");
	{
		Ref<FileAccess> f = FileAccess::open(c_file, FileAccess::WRITE);
		if (f.is_null()) {
			r_log = "cannot write " + c_file;
			return ERR_FILE_CANT_WRITE;
		}
		f->store_string(source);
	}

	Vector<String> args;
	if (p_compiler.is_zig) {
		args.push_back("cc");
		args.push_back("-target");
		args.push_back(p_target.zig);
	}
	args.append_array(flags);
	if (!p_target.windows) {
		args.push_back("-fPIC");
	}
	args.push_back("-o");
	args.push_back(ProjectSettings::get_singleton()->globalize_path(library));
	args.push_back(ProjectSettings::get_singleton()->globalize_path(c_file));
	if (!p_target.windows) {
		args.push_back("-lm");
	}

	// zig keeps its own cache; make sure it has a place it may write to.
	if (p_compiler.is_zig && EditorPaths::get_singleton() && OS::get_singleton()->get_environment("ZIG_GLOBAL_CACHE_DIR").is_empty()) {
		const String zig_cache = EditorPaths::get_singleton()->get_cache_dir().path_join("zig");
		DirAccess::make_dir_recursive_absolute(zig_cache);
		OS::get_singleton()->set_environment("ZIG_GLOBAL_CACHE_DIR", zig_cache);
	}

	int code = 0;
	if (!_native_run(p_compiler.path, args, r_log, code) || code != 0 || !FileAccess::exists(library)) {
		if (r_log.is_empty()) {
			r_log = "the compiler could not be started";
		}
		DirAccess::remove_absolute(library);
		return ERR_COMPILATION_FAILED;
	}
	r_path = ProjectSettings::get_singleton()->globalize_path(library);
	return OK;
}

void GDScriptNativeExport::remove_outdated(const String &p_keep_dir, const String &p_cache_dir) {
	Ref<DirAccess> da = DirAccess::open(p_cache_dir);
	if (da.is_null()) {
		return;
	}
	const String keep_name = p_keep_dir.get_file();
	const String keep_target = keep_name.get_slice("_", 0);
	Vector<String> to_remove;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (da->current_is_dir() && name != keep_name && name.get_slice("_", 0) == keep_target) {
			to_remove.push_back(p_cache_dir.path_join(name));
		}
		name = da->get_next();
	}
	da->list_dir_end();
	for (const String &dir : to_remove) {
		Ref<DirAccess> sub = DirAccess::open(dir);
		if (sub.is_valid()) {
			sub->erase_contents_recursive();
		}
		DirAccess::remove_absolute(dir);
	}
}
