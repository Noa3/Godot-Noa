/**************************************************************************/
/*  gdscript_precompiled_export.h                                         */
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

#include "core/error/error_list.h"
#include "core/string/ustring.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"

/**
 * Makes the precompiled data (`*.gdpc`, see `GDScriptPrecompiled`) for an export and keeps a cache of it.
 *
 * Only the exported copy gets the data; the scripts of the project are never touched. The cache lives in
 * `res://.godot/precompiled_scripts/`, which is project cache like the imported files and can be deleted any time.
 *
 * An entry is valid for one script, one engine version and one state of the whole project: the key contains a digest of
 * all `.gd` files, because a script can depend on others in ways that are not tracked after compiling (folded
 * constants, the layout of members of a base class). If any script changes, all entries are made again. That is slower
 * than following single dependencies but never wrong.
 */
class GDScriptPrecompiledExport {
public:
	static constexpr const char *CACHE_DIR = "res://.godot/precompiled_scripts";

	struct Stats {
		int cached = 0; // Taken from the cache.
		int built = 0; // Compiled for this export.
		int skipped = 0; // Not possible, the script is exported as usual.
		Vector<String> skipped_messages;
	};

	// All `.gd` files below `p_dir` (not hidden folders, not folders with `.gdignore`).
	static void collect_scripts(const String &p_dir, Vector<String> &r_paths);

	// Digest of the path and the content of every `.gd` file below `res://` (not hidden folders, not folders with `.gdignore`).
	static String project_digest();

	// Name of the cache file for a script. Entries of other versions of the same script share the part before `_`.
	static String cache_file_name(const String &p_script_path, const String &p_project_digest, uint32_t p_source_hash);

	// Gets the data for the script at `p_script_path`. `p_source_hash` is what the game computes when it loads the exported
	// script (see `GDScriptPrecompiled::hash_source`). `r_from_cache` tells where it came from. On failure `r_reason` says why.
	static Error get_data(const String &p_script_path, const String &p_project_digest, uint32_t p_source_hash, Vector<uint8_t> &r_data, bool &r_from_cache, String &r_reason, const String &p_cache_dir = CACHE_DIR);

	// Removes cache entries of older versions of the scripts that were used (`p_used` holds cache file names).
	static void remove_outdated(const HashSet<String> &p_used, const String &p_cache_dir = CACHE_DIR);
};
