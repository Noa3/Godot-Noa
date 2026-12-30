/**************************************************************************/
/*  itch_export.h                                                         */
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

#include "core/object/object.h"
#include "core/variant/dictionary.h"

// itch.io export profile: finds itch.io's upload program (butler), checks a finished export and builds the
// butler command line that publishes it. The developer's itch.io login is never handled here: butler keeps it in
// its own file (butler login) or reads the BUTLER_API_KEY environment variable, and the editor neither reads nor
// stores nor logs it. Settings hold only public data (the page "user/game", the channel names, a version text).
class ItchExport : public Object {
	GDCLASS(ItchExport, Object);

protected:
	static void _bind_methods();

public:
	static const char *SETTING_TARGET;
	static const char *SETTING_VERSION;
	static const char *TOOL_ID;

	static void register_settings();

	// "user/game" as it appears in the page address (https://user.itch.io/game): lower case letters, digits, - and _.
	static bool is_valid_target(const String &p_target);
	// A channel name for butler: lower case letters, digits, - and _ (platform words in it tell itch.io the platform).
	static bool is_valid_channel(const String &p_channel);
	// An optional version text: printable, no line breaks, does not start with "-" (it is one argument of butler).
	static bool is_valid_version(const String &p_version);
	static String get_page_url(const String &p_target);

	// p_os is the export platform's OS name ("Windows", "Linux", "macOS", "Web", "Android"); empty if itch.io cannot
	// take that platform. The channel can be changed in the project settings (godot_noa/itch/channel_<platform>).
	static String get_channel(const String &p_os);

	// What would be uploaded for the export p_export_file of platform p_os: {error, message, source (a folder, or
	// the .zip for macOS), files, bytes}. Refuses debug exports, a folder with project.godot, a Web export without
	// index.html and Android app bundles (itch.io needs an APK).
	static Dictionary check_export(const String &p_export_file, const String &p_os, bool p_debug);
	// Arguments for butler (no shell is involved). p_source is a folder or a .zip.
	static PackedStringArray make_push_args(const String &p_source, const String &p_target, const String &p_channel, const String &p_version, bool p_dry_run);

	// butler: the editor setting export/godot_noa/butler_path, then the tool installed from the extension catalog,
	// then "butler" from the PATH. Returns the path that answered "--version", or an empty string.
	static String find_butler();
	static String get_butler_version(const String &p_butler);
	// True if butler has a login (its own file exists, or BUTLER_API_KEY is set). Only the existence is checked,
	// the contents are never read.
	static bool has_butler_login();

	// The exports the editor wrote last, one per platform: {os, path, debug, time}. Kept in the project's .godot
	// folder (not part of the project files, not exported).
	static void record_export(const String &p_os, const String &p_export_file, bool p_debug);
	static Array get_recorded_exports();
	static void set_record_file(const String &p_path);

	// Removes the value of BUTLER_API_KEY from text that is shown or logged (it should never be in butler's output).
	static String redact(const String &p_text);
};

#endif // TOOLS_ENABLED
