/**************************************************************************/
/*  godot_noa_script_strip.h                                              */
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

// Godot-Noa: leave scripts out of an export that nothing in the project can reach.
//
// A GDScript file is kept when it is referenced by path, by uid or by its global class name from anything that is
// exported (scenes, resources, project settings, import settings) or from another kept script. Strings that only
// name a folder or the start of a path ("res://levels/level_") keep every script below it, because the rest of the
// path is built while the game runs. The project files are never changed, only the exported output.
class GodotNoaScriptStrip {
public:
	struct Input {
		// All .gd files of the project ("res://...").
		Vector<String> scripts;
		// path -> source text, for every file in `scripts`.
		HashMap<String, String> script_sources;
		// Text of everything else that is exported and can name a script (scenes, resources, project.godot, .import files).
		Vector<String> root_texts;
		// Paths reported directly by the resource loader for binary resources.
		Vector<String> root_paths;
		// Global class name -> script path.
		HashMap<String, String> class_to_path;
		// All other existing files and folders of the project, to tell a path from the start of a path.
		HashSet<String> existing_paths;
		// Wildcard patterns ("res://addons/mods/*") for scripts that must stay.
		Vector<String> keep_patterns;
		// Turns "uid://..." into a path (empty if unknown).
		String (*resolve_uid)(const String &p_uid) = nullptr;
	};

	struct Result {
		HashSet<String> kept;
		HashSet<String> stripped;
		// Scripts that load things with a path that is not a plain string, with what was done about it.
		Vector<String> dynamic_load_notes;
		// Scripts that name the bare project root "res://" and so might scan the whole project.
		Vector<String> root_scan_notes;
	};

	static Result analyze(const Input &p_input);

private:
	struct Scan {
		HashSet<String> paths; // Every "res://..." string.
		HashSet<String> uids;
		HashSet<String> classes; // Global class names used.
		HashSet<String> gd_names; // "something.gd" file names, for relative paths.
		bool dynamic_load = false;
		bool names_project_root = false;
	};

	static void _scan_text(const String &p_text, const HashMap<String, String> &p_classes, Scan &r_scan);
};

class GodotNoaScriptStripPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaScriptStripPlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_ENABLED = "godot_noa/strip_unused_scripts";
	static constexpr const char *OPTION_KEEP = "godot_noa/keep_scripts";

private:
	bool active = false;
	HashSet<String> stripped;

protected:
	// Export plugins run sorted by name. This one has to come before "GDScript", which converts a script and saves the
	// result right away, so that a script that is left out is skipped first.
	String get_name() const override { return "AA_GodotNoaScriptStrip"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
	void _export_end() override;
};
