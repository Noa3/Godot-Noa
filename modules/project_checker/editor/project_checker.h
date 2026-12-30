/**************************************************************************/
/*  project_checker.h                                                     */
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

#ifdef TOOLS_ENABLED

#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"

class ConfigFile;

// Godot-Noa: looks through a whole project for things that cost size or speed, or that are broken, and explains each one.
//
// Nothing here changes a file on its own. A finding may carry a fix (a single import setting), which the caller applies
// when the person asks for it, and which can be undone because the old file text is handed back.
// The checks read the project files directly (not the editor's file system), so the same code runs in the editor window
// and from the command line, and a test can point it at a temporary folder.
class ProjectChecker {
public:
	enum Severity {
		SEVERITY_INFO,
		SEVERITY_WARNING,
		SEVERITY_ERROR,
	};

	// One change of an import setting: [params] <key> = <value> in <source>.import, followed by a reimport of <source>.
	struct Fix {
		String label;
		String source_path; // "res://tex.png"
		String key; // "mipmaps/generate"
		Variant value;
		bool is_valid() const { return !label.is_empty(); }
	};

	struct Finding {
		String check; // See get_check_ids().
		Severity severity = SEVERITY_INFO;
		String category;
		String path;
		int line = -1; // 1-based, or -1.
		String title;
		String explanation;
		int64_t saves_bytes = 0; // Rough size (memory or file) that would be saved, 0 if unknown.
		Fix fix;
	};

	typedef void (*ProgressFunc)(const String &p_step, int p_index, int p_count, void *p_userdata);

	struct Options {
		// Where "res://" is found on disk. Tests point this at a temporary folder.
		String root = "res://";
		// Textures with a side longer than this are reported.
		int max_texture_size = 4096;
		// Uncompressed WAV files at least this large are reported.
		int64_t large_wav_bytes = 2 * 1024 * 1024;
		// MP3 and Ogg files longer than this many seconds that are imported "In Memory" get a note.
		double long_audio_seconds = 60.0;
		// Identical files smaller than this are not worth reporting.
		int64_t min_duplicate_bytes = 4096;
		// Console readiness checks (ids start with "console_"). Off by default: most projects are not meant for consoles.
		bool console_checks = false;
		// 3D textures that would be worth streaming must add up to at least this much graphics memory to be reported.
		int64_t streaming_hint_min_bytes = 64 * 1024 * 1024;
		// The "convert to streamed" tool exists in this editor (it is a separate part, so the hint is only given when it is).
		bool offer_streaming_convert = false;
		// A check that finds more than this many things reports the first ones and then a count.
		int max_per_check = 200;
		HashSet<String> disabled_checks;
		// "check_id|res://path" entries the person chose to ignore.
		HashSet<String> ignored;
		ProgressFunc progress = nullptr;
		void *progress_userdata = nullptr;
	};

	struct Context; // Defined in the .cpp files, shared by the checks.

	static void register_settings();
	static Options options_from_project_settings();
	static void ignore_finding(const Finding &p_finding);

	static Vector<String> get_check_ids();
	static String get_check_description(const String &p_check);

	// Runs every enabled check.
	static Vector<Finding> run(const Options &p_options);

	// Applies a fix: writes the import file and returns its previous text so that the fix can be undone with
	// restore_file(). The caller reimports the source file afterwards (the editor does, a test does not).
	static Error apply_fix(const Fix &p_fix, const String &p_root, String &r_previous_text);
	static Error restore_file(const String &p_path, const String &p_root, const String &p_text);

	static const char *severity_name(Severity p_severity);
	static String to_text(const Vector<Finding> &p_findings);
	static String to_json(const Vector<Finding> &p_findings);
	static int count_at_least(const Vector<Finding> &p_findings, Severity p_severity);

	// Helpers the checks share (public so that tests can reach them).
	static bool read_image_size(const String &p_disk_path, int &r_width, int &r_height);
	static int64_t estimate_gpu_bytes(int p_width, int p_height, int p_compress_mode, bool p_mipmaps);
	// Length of an MP3 or Ogg Vorbis file in seconds, read from a few header bytes (no decoding), or -1 if unknown.
	// An MP3 without a Xing header is taken as constant bitrate, so for variable bitrate it is only a rough value.
	static double estimate_audio_seconds(const String &p_disk_path);

	// Setting names.
	static constexpr const char *SETTING_MAX_TEXTURE_SIZE = "godot_noa/project_checker/max_texture_size";
	static constexpr const char *SETTING_DISABLED = "godot_noa/project_checker/disabled_checks";
	static constexpr const char *SETTING_IGNORED = "godot_noa/project_checker/ignored_findings";
	static constexpr const char *SETTING_CONSOLE = "godot_noa/project_checker/console_checks";

private:
	static void _check_textures(Context &p_ctx);
	static void _check_audio(Context &p_ctx);
	static void _check_duplicates(Context &p_ctx);
	static void _check_scripts(Context &p_ctx);
	static void _check_references(Context &p_ctx);
	static void _check_settings(Context &p_ctx);
	static void _check_unused(Context &p_ctx);
	static void _check_console(Context &p_ctx);
	static void _check_large_world(Context &p_ctx);
	static void _check_renderer_features(Context &p_ctx);
	static void _check_class_names(Context &p_ctx);
};

#endif // TOOLS_ENABLED
