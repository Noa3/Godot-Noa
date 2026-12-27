/**************************************************************************/
/*  godot_noa_streaming_convert.h                                         */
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

#include "core/io/config_file.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"

// Godot-Noa: moves 3D textures of an existing project to the "Texture2D Streamed" importer, so texture streaming
// can work on them, and moves them back byte for byte. The decision which texture qualifies is a plain function
// (`qualify`) so it can be tested without an editor. See docs/godot-noa/TEXTURE_STREAMING.md.
//
// Safety rules:
// - Only `.import` files are edited. Sources are never touched.
// - The original text of every `.import` file goes into a backup file first (written atomically), then each
//   `.import` file is replaced atomically. A run that stops in between leaves valid `.import` files only, and the
//   backup that lets "revert" and "convert again" finish or undo it.
// - Reverting writes the stored bytes back, so the files are identical to the originals.
class GodotNoaStreamingConvert {
public:
	static constexpr const char *SETTING_MIN_SIZE = "rendering/textures/streaming/auto_import/min_size";
	static constexpr const char *SETTING_EXCLUDE = "rendering/textures/streaming/auto_import/exclude";
	static constexpr const char *SETTING_MODE = "rendering/textures/streaming/auto_import/mode";
	static constexpr const char *BACKUP_PATH = "res://.noa/texture_streaming_backup.cfg";
	// Textures the person took back (revert). The automatic modes leave them alone.
	static constexpr const char *SKIP_PATH = "res://.noa/texture_streaming_skip.cfg";

	enum AutoMode {
		AUTO_OFF, // Default: only the Project > Tools command.
		AUTO_SUGGEST, // When the project opens, say how many textures could stream.
		AUTO_CONVERT, // When the project opens, convert the ones that qualify (can be reverted).
	};
	static AutoMode get_auto_mode();

	enum Reason {
		REASON_OK,
		REASON_NOT_TEXTURE, // Another importer (SVG, atlas, keep, ...).
		REASON_ALREADY_STREAMED,
		REASON_EXCLUDED, // Matches the exclude list.
		REASON_UNKNOWN_SIZE, // Imported file missing or unreadable.
		REASON_TOO_SMALL,
		REASON_NOT_VRAM_COMPRESSED, // Lossless, lossy, uncompressed or Basis Universal.
		REASON_NO_MIPMAPS,
		REASON_UNSUPPORTED_OPTION, // The streamed importer cannot do what the import settings ask for.
		REASON_ALPHA_BORDER, // "Fix Alpha Border" matters for this texture and the streamed importer lacks it.
		REASON_USED_OUTSIDE_3D, // Used by a 2D node, UI, atlas, theme, canvas shader, ...
		REASON_USED_BY_SCRIPT, // Its path appears in a script, so the use is not known.
		REASON_NO_3D_USE, // No 3D material uses it (that could be found).
	};

	// What the scan of the project found out about one texture.
	struct Usage {
		bool used_in_3d = false; // A 3D material (or 3D node) in a text scene or resource uses it.
		bool used_outside_3d = false;
		bool used_by_script = false;
		String outside_detail; // Type name of the first non-3D user, for the message.
	};

	struct Settings {
		int min_size = 512; // The longer side must be at least this many pixels.
		Vector<String> exclude; // Glob patterns (String::match), tested against the source path.

		static Settings from_project_settings();
	};

	struct Input {
		String source_path; // For example res://tex/wall.png.
		Ref<ConfigFile> import; // The parsed `.import` file.
		int width = 0; // 0 when unknown.
		int height = 0;
		bool has_alpha = false; // Only needs to be right when fix_alpha_border is on.
		Usage usage;
	};

	struct Decision {
		Reason reason = REASON_OK;
		String detail; // Option name, user type name, ...

		bool is_ok() const { return reason == REASON_OK; }
		// A soft reason may be overridden by the person in the dialog: it only means "we found no evidence".
		bool is_overridable() const { return reason == REASON_NO_3D_USE || reason == REASON_USED_BY_SCRIPT; }
	};

	static Decision qualify(const Input &p_input, const Settings &p_settings);
	static String get_reason_text(const Decision &p_decision);

	// The options of the streamed importer that replace the options of the texture importer; `r_unsupported` gets
	// the name of the first option that could not be carried over (empty when all are fine).
	static bool can_carry_over_options(const Ref<ConfigFile> &p_import, String &r_unsupported);
	static String make_streamed_import_text(const Ref<ConfigFile> &p_import);

	// Candidates of a project.
	struct Entry {
		String source_path;
		int width = 0;
		int height = 0;
		Decision decision;
		int64_t imported_bytes = 0; // Size of the imported file, for the list.
	};

	// Reads the width and height out of an imported texture ("GST2" header); false when it is not one.
	static bool read_texture_size(const String &p_imported_path, int &r_width, int &r_height);

	// Finds the usage of the given textures in the text scenes, resources and scripts under `p_root`.
	// `p_is_canceled` is polled between files and may be empty.
	static void scan_usage(const String &p_root, const HashSet<String> &p_textures, HashMap<String, Usage> &r_usage, const Callable &p_is_canceled = Callable());

	// Everything below `p_root` (usually "res://"): all textures of the texture importer with their decision.
	// `p_progress(step, steps, text)` and `p_is_canceled()` are optional. Safe to run on a worker thread.
	static Vector<Entry> scan_project(const String &p_root, const Settings &p_settings, const Callable &p_progress = Callable(), const Callable &p_is_canceled = Callable());

	// Convert: writes the backup, then the new `.import` files. `r_converted` gets the paths of the sources.
	// `p_skip_path` (optional) is the list of reverted textures; converting a texture takes it off that list.
	static Error convert(const Vector<String> &p_sources, const String &p_backup_path, Vector<String> *r_converted = nullptr, const Callable &p_progress = Callable(), const String &p_skip_path = String());
	// Revert: writes the original bytes back and removes the backup. `r_restored` gets the sources;
	// `r_edited` counts files that were changed after the conversion (their changes are lost).
	// `p_skip_path` (optional) gets the restored sources added, so the automatic modes do not convert them again.
	static Error revert(const String &p_backup_path, Vector<String> *r_restored = nullptr, int *r_edited = nullptr, const Callable &p_progress = Callable(), const String &p_skip_path = String());
	static HashSet<String> load_skip_list(const String &p_skip_path);
	// Sources that are in the backup (converted and not reverted).
	static Vector<String> get_backed_up_sources(const String &p_backup_path);

	static Error write_file_atomic(const String &p_path, const Vector<uint8_t> &p_data);
};
