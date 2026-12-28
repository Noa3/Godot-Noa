/**************************************************************************/
/*  project_share.h                                                       */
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

// Tools > Share Project...: packs the project into a clean ZIP for a team mate or a backup.
//
// Left out: .godot (caches, imported files, export credentials), .git and other version control folders,
// signing keys and certificates (*.keystore, *.jks, *.p12, *.pfx, *.pem, *.key, *.p8, *.mobileprovision), .env files and
// export_credentials.cfg. In export_presets.cfg the values of keys that hold a secret (password, encryption key, token, ...)
// are emptied. packages.json is always in: the other person opens the project and is asked once to load the packages.
// With "include packages" the folders of the packages the package manager installed are packed too (the other person
// can start offline), except packages whose license does not allow passing them on ("no_redistribute", for example DLSS).
//
// plan() returns {"files": Array of project-relative paths, "bytes", "secrets_skipped": Array, "packages_skipped": Array,
// "packages_included": Array}; nothing is written. share() writes the ZIP: {"error", "message"} plus the same fields.
class ProjectShare : public Object {
	GDCLASS(ProjectShare, Object);

protected:
	static void _bind_methods();

public:
	static bool is_secret_file(const String &p_file_name);
	static bool is_skipped_folder(const String &p_folder_name);
	// A line of export_presets.cfg with the value of a secret key removed; other lines come back unchanged.
	static String clean_preset_line(const String &p_line);
	static Dictionary plan(bool p_include_packages);
	static Dictionary share(const String &p_zip_path, bool p_include_packages);
};

#endif // TOOLS_ENABLED
