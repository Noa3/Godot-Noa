/**************************************************************************/
/*  steam_export.h                                                        */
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

// Steam export profile: after a desktop export, writes the SteamCMD build script for the app (and a short
// readme) into a "steam_build" folder next to the export folder, with the right content folder. Needs only
// the app ID from the project settings (godot_noa/steam/*). No login data is ever stored or written: the
// developer logs in to SteamCMD themselves.
class SteamExport : public Object {
	GDCLASS(SteamExport, Object);

protected:
	static void _bind_methods();

public:
	static const char *SETTING_ENABLED;
	static const char *SETTING_APP_ID;
	static const char *SETTING_DEPOT_ID;

	static void register_settings();
	static bool is_valid_id(const String &p_id);
	static bool is_safe_folder_name(const String &p_name);
	static String make_app_build_script(const String &p_app_id, const String &p_depot_id, const String &p_content_folder);
	static String make_readme(const String &p_app_id);
	// p_export_file is the executable the export wrote. Returns {error, message}.
	static Dictionary write_files(const String &p_export_file, bool p_debug);
};

#endif // TOOLS_ENABLED
