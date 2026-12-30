/**************************************************************************/
/*  unity_asset.h                                                         */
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

#include "core/io/resource.h"
#include "core/variant/dictionary.h"

// Reads Unity ".asset" files (ScriptableObjects, tiles, settings, ...) one file at a time.
// Files are read, converted and released one by one, so the memory use does not depend on the project size;
// an interrupted import continues with the files that have no ".import" result yet.
class UnityAsset {
public:
	// Files above this size (text YAML only) are not parsed: lighting data and similar bulk data.
	static constexpr int64_t MAX_TEXT_SIZE = 16 * 1024 * 1024;

	// Returns a dictionary {type, class_id, script, name, fields} for the main object of the file.
	// "script" is the res:// path of the C# script for ScriptableObjects (empty otherwise), object references
	// in "fields" are {__ref: "asset", path, id} like the ones in scene script fields.
	// The error is ERR_UNAVAILABLE for binary files, ERR_OUT_OF_MEMORY above MAX_TEXT_SIZE.
	static Error read(const String &p_path, Dictionary &r_asset);

	// The same for an asset given by its guid (UnityProject::get_path); the generic reader for other converters.
	static Error read_guid(const String &p_guid, Dictionary &r_asset);

	// For a reference to a sprite of a multiple-sprite texture: {name, rect: [x, y, w, h] (Unity's origin, bottom-left),
	// pivot: [x, y], ppu}. Empty when the texture is a single sprite or the entry is not found.
	static Dictionary sprite_data(const String &p_texture_path, int64_t p_file_id);

	// Turns {fileID, guid} references inside a value into {__ref: asset|none} dictionaries.
	static Variant resolve_references(const Variant &p_value);

	// Saves a Resource carrying the data as meta "unity_asset"; this is what ScriptableObjects load as at runtime.
	static Ref<Resource> make_resource(const Dictionary &p_asset);
};
