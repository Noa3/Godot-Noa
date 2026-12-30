/**************************************************************************/
/*  unity_meta_settings.h                                                 */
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

#include "core/math/vector2i.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/variant/variant.h"

// Uses the settings in a Unity project's ".meta" files (importer settings next to each asset) as the starting point
// for Godot's own import settings. The ".meta" files themselves are never touched.
class UnityMetaSettings {
public:
	// Installed as EditorFileSystem::first_import_hook: runs only when a file is imported for the first time,
	// so values that were changed by hand in the editor are never overwritten.
	static void apply_first_import(const String &p_file, const String &p_importer, HashMap<StringName, Variant> &r_params);

	// Pure mapping functions (also used by the tests). Return a note for every setting without a Godot counterpart.
	// The largest size Unity makes the texture for the desktop build: the Standalone override when it is switched on, else the default.
	// Pixel size of the source image of a texture (Unity's sprite rects are in these pixels); (0, 0) when it cannot be read.
	static Vector2i source_image_size(const String &p_path);
	static int64_t effective_max_texture_size(const Dictionary &p_importer);
	static void map_texture(const Dictionary &p_importer, HashMap<StringName, Variant> &r_params, Vector<String> &r_notes);
	static void map_audio(const Dictionary &p_importer, const String &p_godot_importer, HashMap<StringName, Variant> &r_params, Vector<String> &r_notes);
	static void map_model(const Dictionary &p_importer, HashMap<StringName, Variant> &r_params, Vector<String> &r_notes);
};
