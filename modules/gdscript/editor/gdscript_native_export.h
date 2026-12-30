/**************************************************************************/
/*  gdscript_native_export.h                                              */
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

#include "../gdscript_native.h"

#include "core/templates/hash_set.h"

/**
 * Makes the library with the native functions (`@native`) for an export and keeps a cache of it.
 *
 * Only the exported copy gets the library; the scripts of the project are never touched. The cache lives in
 * `res://.godot/native_scripts/`. An entry belongs to one C source, one compiler and one target, so it can never be
 * used for something else; it can be deleted at any time.
 *
 * Nothing here is needed for a game to run: without a library every function runs in the VM with the same result.
 */
class GDScriptNativeExport {
public:
	static constexpr const char *CACHE_DIR = "res://.godot/native_scripts";
	static constexpr const char *OPTION_ENABLED = "gdscript/native_functions";
	static constexpr const char *OPTION_COMPILER = "gdscript/native_compiler";

	struct Target {
		String zig; // Name of the target for zig, like "x86_64-linux-gnu". Also the cache name.
		String extension; // "so" or "dll".
		bool windows = false;
	};

	struct Compiler {
		String path;
		bool is_zig = false;
		String id; // Name and version, part of the cache key.
	};

	// Finds out what the export is for. False with a reason for platforms that have no native functions (they run in the VM).
	static bool get_target(const HashSet<String> &p_features, Target &r_target, String &r_reason);

	// Looks for a C compiler for `p_target`: the one named in the export options, then the zig package, then zig on the
	// PATH, then the compiler of this computer if the target is this computer. False with a reason (and a hint) if there is none.
	static bool find_compiler(const String &p_configured, const Target &p_target, Compiler &r_compiler, String &r_reason);

	// Translates the `@native` functions of one script. Does nothing for scripts without the marker.
	static void translate_file(const String &p_path, uint32_t p_hash, int p_symbol_start, Vector<GDScriptNative::LibraryFunction> &r_functions, Vector<GDScriptNative::Issue> &r_issues);

	// Makes (or takes from the cache) the library. `r_path` is a path in the file system.
	static Error build_library(const Vector<GDScriptNative::LibraryFunction> &p_functions, const Target &p_target, const Compiler &p_compiler, String &r_path, bool &r_from_cache, String &r_log, const String &p_cache_dir = CACHE_DIR);

	// Removes libraries of other keys.
	static void remove_outdated(const String &p_keep_dir, const String &p_cache_dir = CACHE_DIR);

	// Is the text worth parsing: it contains the marker.
	static bool has_marker(const String &p_source);
};
