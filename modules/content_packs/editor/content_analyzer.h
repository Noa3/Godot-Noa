/**************************************************************************/
/*  content_analyzer.h                                                    */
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

#include "../content_groups.h"

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

// Godot-Noa: decides which file goes into which pack, before anything is written.
//
// Files named in a group belong to that group. What such a file needs (scenes, materials, textures, scripts it names) is
// pulled into the same pack when nothing else in the project needs it; when two packs need it, both get a copy (and the
// report says so); when the main game needs it, it stays in the main pack. Anything unclear stays in the main pack.
class ContentAnalyzer {
public:
	struct Options {
		// Whether the platform can ship a pack file next to the game (Windows, Linux). Local packs are bundled otherwise.
		bool local_supported = true;
		String platform_name;
		// Scripts and native code in a pack. Off by default: Google Play and the App Store do not allow downloaded code (see docs).
		bool allow_code = false;
	};

	struct PackInfo {
		String name;
		int delivery = 0; // 1 local, 2 remote.
		HashSet<String> files;
		int64_t bytes = 0; // Size of the source files, only a guide: the pack holds imported data.
		HashSet<String> requires_groups;
	};

	struct Duplicate {
		String path;
		Vector<String> packs;
		int64_t size = 0;
	};

	struct Result {
		Vector<ContentGroups::Item> items;
		HashMap<String, int> delivery; // Group -> delivery after the platform was taken into account.
		Vector<PackInfo> packs;
		HashMap<String, Vector<String>> owners; // File -> packs that hold it (the file is left out of the main pack).
		Vector<Duplicate> duplicates;
		int64_t duplicate_bytes = 0;
		Vector<String> errors;
		Vector<String> warnings;

		bool has_packs() const { return !packs.is_empty(); }
	};

	static Result analyze(const Ref<ContentGroups> &p_groups, const Options &p_options);
	static String make_report(const Result &p_result);
	static bool is_code_file(const String &p_path);
};
