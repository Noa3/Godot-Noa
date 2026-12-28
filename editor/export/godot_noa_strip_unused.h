/**************************************************************************/
/*  godot_noa_strip_unused.h                                              */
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
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "editor/export/editor_export_plugin.h"

// Godot-Noa: leave scripts and files out of an export that nothing in the project can reach.
//
// Starting from what is always needed (project settings, GDExtensions, addons, files the preset includes, patterns the
// developer lists) the analysis follows every reference it can find: paths, uids, global class names, relative file
// names, name fragments, and strings that are only the start of a path or a folder (the rest is built while the game
// runs). Whatever is not reached can be left out. Project files are never changed, only the exported output.
class GodotNoaStripUnused {
public:
	struct Input {
		// All .gd files of the project ("res://...").
		Vector<String> scripts;
		// All other files of the project that the exporter knows about.
		Vector<String> files;
		// All folders, as "res://dir/" (with the trailing slash).
		HashSet<String> dirs;
		// Global class name -> script path.
		HashMap<String, String> class_to_path;
		// Paths that are always needed and are read for references (project.godot, addons, GDExtensions, ...).
		Vector<String> root_paths;
		// Wildcard patterns ("res://addons/mods/*") for files that must stay.
		Vector<String> keep_patterns;
		// Whether unreached scripts / other files are candidates for leaving out. What is not a candidate is a root.
		bool strip_scripts = true;
		bool strip_files = false;
		// How a file could be read.
		enum ReadKind {
			READ_OK,
			READ_RAW, // Unknown binary format: only the readable strings in it were scanned.
			READ_UNANALYZED, // Too large or unreadable: nothing could be scanned.
		};
		// Returns everything in a file that can name another file: its text, the dependencies the resource loader
		// reports (for any format), its import settings, or the readable strings of an unknown binary file.
		String (*read_text)(const String &p_path, ReadKind &r_kind) = nullptr;
		// Turns "uid://..." into a path (empty if unknown).
		String (*resolve_uid)(const String &p_uid) = nullptr;
	};

	struct Result {
		HashSet<String> kept;
		HashSet<String> stripped_scripts;
		HashSet<String> stripped_files;
		// Scripts that load things with a path that is not a plain string, with what was done about it.
		Vector<String> dynamic_load_notes;
		Vector<String> variable_load_scripts; // Scripts that load a path stored in a variable; the paths written as text were kept.
		// Scripts that name the bare project root "res://" and so might scan the whole project.
		Vector<String> root_scan_notes;
		// Kept files that were scanned only for readable strings (unknown binary format), and kept files that could not
		// be read at all. Leaving things out is only a guess while the second list is not empty.
		Vector<String> raw_scanned;
		Vector<String> unanalyzed;
		// True when a script loads with a computed path or names the whole project root, so what it loads cannot be followed.
		// Leaving out files is then only a guess.
		bool unknown_targets = false;
	};

	static Result analyze(const Input &p_input);

	// What the export uses to read files, shared with the project checker: everything in a file that can name another
	// file (see Input::read_text), and "uid://..." to a path (empty if unknown).
	static String read_file_text(const String &p_path, Input::ReadKind &r_kind);
	static String resolve_uid_path(const String &p_uid);

private:
	struct Scan {
		HashSet<String> paths; // Every "res://..." string.
		HashSet<String> uids;
		HashSet<String> classes; // Global class names used.
		HashSet<String> strings; // Other string literals that can be a (relative) file name or path.
		bool dynamic_load = false;
		bool variable_load = false; // load(x) with x a variable that is not a function parameter (its value is written somewhere as text).
		bool lists_files = false; // The code lists folders or reads paths from outside, so a path in a variable may not be written anywhere.
	};

	static void _scan_text(const String &p_text, const HashMap<String, String> &p_classes, Scan &r_scan);
};

class GodotNoaStripUnusedPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaStripUnusedPlugin, EditorExportPlugin);

public:
	enum FilesMode {
		FILES_OFF,
		FILES_REPORT_ONLY,
		FILES_LEAVE_OUT,
	};

	static constexpr const char *OPTION_SCRIPTS = "godot_noa/strip_unused_scripts";
	static constexpr const char *OPTION_FILES = "godot_noa/strip_unused_files";
	static constexpr const char *OPTION_FORCE = "godot_noa/strip_unused_files_force";
	static constexpr const char *OPTION_KEEP = "godot_noa/keep_files";

private:
	bool leave_out_scripts = false;
	bool leave_out_files = false;
	HashSet<String> stripped;

protected:
	// Export plugins run sorted by name. This one has to come before "GDScript", which converts a script and saves the
	// result right away, so that a script that is left out is skipped first.
	String get_name() const override { return "AA_GodotNoaStripUnused"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
	void _export_end() override;
};
