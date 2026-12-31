/**************************************************************************/
/*  godot_noa_build_inspector.h                                           */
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

#include "core/io/file_access.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "editor/export/editor_export_preset.h"

// Godot-Noa: looks into a finished build (.pck, .zip, .apk, or an executable with an embedded pack) and tells where its
// size is: every file with the size it takes in the build, what it was before compression, the source file in the
// project, what refers to it, and, for the big ones, which existing option would help. It only reads. Nothing is
// changed, and no hint is applied. See docs/godot-noa/BUILD_INSPECTOR.md.
//
// The reading code needs no editor state, so tests and the command line use it the same way as the window. The project
// information (source files, what uses a file) comes from the project folder and, when given, from the editor's file system.
class GodotNoaBuildInspector {
public:
	enum Kind {
		KIND_UNKNOWN,
		KIND_PCK, // A pack file.
		KIND_EXECUTABLE, // A program with a pack inside or appended.
		KIND_ZIP, // A zip export.
		KIND_APK, // An Android package (a zip with the engine in lib/ and the game in assets/).
	};

	enum Category {
		CATEGORY_TEXTURE,
		CATEGORY_MESH,
		CATEGORY_SCENE, // Scenes and resources.
		CATEGORY_AUDIO,
		CATEGORY_VIDEO,
		CATEGORY_FONT,
		CATEGORY_SCRIPT,
		CATEGORY_SHADER,
		CATEGORY_DATA, // Text, JSON, translations, anything else the game reads.
		CATEGORY_IMPORT_INFO, // .import and .remap files.
		CATEGORY_NATIVE, // Engine, libraries and platform files outside the game's pack.
		CATEGORY_MAX,
	};

	struct Hint {
		String id; // "texture_scale", "compress_files", ...
		String text;
		String option; // The export option or import setting that helps, as the Export or Import dock shows it.
		int64_t saves = 0; // Bytes, a rough value, 0 when unknown.
	};

	struct Entry {
		String path; // "res://..." for game files, the archive name for everything else.
		String container; // Name of the pack inside the archive it was read from, or empty.
		Category category = CATEGORY_DATA;
		int64_t stored = 0; // Bytes the file takes in the build.
		int64_t unpacked = 0; // Bytes after unpacking (the same as stored if it is not compressed).
		bool compressed = false;
		bool encrypted = false;
		bool engine = false; // Part of the program and not of the game's data.
		String md5; // Hex, from the pack's index (of the unpacked file). Empty for zip entries.
		String source; // Source file in the project ("res://hero.png"), empty if unknown.
		int64_t source_size = -1; // Size of that file in the project, -1 if unknown.
		String import_type; // "CompressedTexture2D", from the .import file.
		String info; // One line about the content, for example "2048 x 2048, BC7, 12 mipmaps".
		int64_t estimate_with_compression = -1; // What it would take with Compress Files (Fast), -1 if not estimated.
		int duplicate_group = -1; // Index into Build::duplicates.
		int container_index = -1; // Internal: which opened file or pack the bytes are in, and where (-1: not readable).
		int64_t offset = -1;
		Vector<String> used_by;
		int used_by_count = 0;
		Vector<Hint> hints;
	};

	struct DuplicateGroup {
		String md5;
		int64_t size = 0; // Stored size of one copy.
		Vector<String> paths;
		int64_t wasted() const { return size * (paths.size() - 1); }
	};

	struct Build {
		String path;
		Kind kind = KIND_UNKNOWN;
		int64_t file_size = 0;
		int64_t engine_size = 0; // Everything that is not game data: the program, libraries, platform files.
		int64_t pack_size = 0; // The size of the opened file alone (the pack or the archive).
		int64_t separate_program_size = 0; // Program and platform files next to the opened file (Options::program_files), counted in file_size.
		Vector<String> separate_program_files;
		int pack_version = 0; // 0 if there is no pack.
		bool pack_directory_encrypted = false;
		bool project_info = false; // The project was available to find sources and users.
		Vector<Entry> entries;
		Vector<DuplicateGroup> duplicates;
		Vector<String> warnings; // What could not be read, and why.
		int game_file_count() const;
		int64_t game_stored() const;
		int64_t game_unpacked() const;
		String size_summary() const; // "<pack> + <program> = <total>" where the program is a separate file, else the total.
	};

	struct Options {
		// Where "res://" is found on disk. The sources, import settings and file sizes come from there.
		String project_root = "res://";
		bool use_project = true;
		// Key of an encrypted pack (32 bytes), empty if there is none.
		Vector<uint8_t> key;
		// Compress the biggest files that are stored plain, to say what Compress Files would save.
		bool estimate_compression = true;
		int estimate_count = 12;
		// Files smaller than this get no hints (the biggest ones are always looked at).
		int64_t hint_min_bytes = 256 * 1024;
		// Known state of the export options (key "godot_noa/compress_files" and so on) when the build was made by a
		// preset, so that a hint is not given for what is switched on already. Empty if unknown.
		Dictionary preset_options;
		// Files that refer to a file: "res://hero.png" -> scenes and resources. Filled by collect_references().
		HashMap<String, Vector<String>> references;
		// Files that belong to the build and hold the engine: the program next to a .pck, the .wasm and .js of a web export.
		Vector<String> program_files;
	};

	// Reads the build. Returns an error only if nothing can be shown; smaller problems are in Build::warnings.
	static Error inspect(const String &p_path, const Options &p_options, Build &r_build);

	// Finds what to read for the path an export wrote to: the pack next to a program, with the program, wasm and script
	// files as p_program_files; or the file itself (an .apk, .zip, .pck, or a program with the pack inside).
	static String resolve_export(const String &p_export_path, Vector<String> &r_program_files);
	// The state of the export options the hints care about, from a preset.
	static Dictionary preset_options(const Ref<EditorExportPreset> &p_preset);

	// Who refers to which file, from the editor's file system (empty if the editor has no file system). The same
	// information is in the project files, but the editor has already read it.
	static void collect_references(HashMap<String, Vector<String>> &r_references);

	static String category_name(Category p_category);
	static String kind_name(Kind p_kind);

	// A text for the export log, a console or the "copy" button.
	static String to_text(const Build &p_build, int p_top = 15);
	static Dictionary to_dictionary(const Build &p_build, int p_top = 50, int p_used_by_limit = 10);
	static String to_json(const Build &p_build, int p_top = 50);

	// Summed sizes for the window and the report. The first key is the group name.
	struct Group {
		String name;
		int64_t stored = 0;
		int64_t unpacked = 0;
		int files = 0;
	};
	static Vector<Group> group_by_category(const Build &p_build);
	// Folders down to p_depth levels (res://a/b/ for 2), game files only.
	static Vector<Group> group_by_folder(const Build &p_build, int p_depth = 2);
	// Indexes of the entries, biggest stored size first.
	static Vector<int> sorted_by_size(const Build &p_build);
	// One line per hint kind: the same hint on many files, summed.
	struct HintSummary {
		String id;
		String text;
		String option;
		int64_t saves = 0;
		int files = 0;
	};
	static Vector<HintSummary> summarize_hints(const Build &p_build);

	static Category category_for_path(const String &p_path);
};
