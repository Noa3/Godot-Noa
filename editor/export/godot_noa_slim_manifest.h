/**************************************************************************/
/*  godot_noa_slim_manifest.h                                             */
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

#include "core/string/ustring.h"
#include "core/variant/dictionary.h"

// A slim export template is built for one project: engine classes, build options and engine parts that the project did not
// use are left out. A page that needs one of them fails in the browser (for example "Identifier JSON not declared"),
// long after the export. Every slim web template therefore carries a manifest file that names what it leaves out, and the
// export compares it with the project and stops with the names when they do not fit.
// The manifest is written by tools/godot-noa/build_slim_template.py and by GodotNoaSlimTemplate (the editor); stock
// templates have none, and nothing is checked for them.
class GodotNoaSlimManifest {
public:
	static constexpr const char *FILE_NAME = "godotn_template.json";
	static constexpr int FORMAT = 1;

	// Returns the manifest of the template zip, or an empty dictionary when the zip has none (a stock template).
	static Dictionary read(const String &p_zip_path);

	// Adds (or leaves out when it is already there) the manifest to the template zip.
	static Error write(const String &p_zip_path, const Dictionary &p_manifest);

	// Builds the manifest for a template made from a build profile (the JSON data of the profile file).
	// p_left_out_modules maps the modules that SCons left out to their classes (bin/godotn_left_out_modules.json).
	static Dictionary make(const Dictionary &p_profile, const Dictionary &p_left_out_modules, bool p_threads, bool p_extensions, bool p_debug);

	// Compares the template with the project (scans it). Returns an empty string when they fit, otherwise the reason with
	// the names of everything the project uses and the template lacks.
	static String check_project(const Dictionary &p_manifest, bool p_threads, bool p_extensions, bool p_webgpu);

	// The engine version a template must have been built from, as "major.minor.status".
	static String get_engine_version();
};
