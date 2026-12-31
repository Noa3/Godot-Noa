/**************************************************************************/
/*  unity_yaml.h                                                          */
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

#include "core/error/error_list.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// Reader for the YAML subset that Unity uses for its text serialization
// (.unity, .prefab, .mat, .asset, .meta and friends).
// This is an independent implementation based on the publicly documented file layout.
class UnityYAML {
public:
	struct Document {
		int class_id = 0; // From "!u!<class_id>".
		int64_t file_id = 0; // From "&<file_id>".
		bool stripped = false;
		String type_name; // Top level key, e.g. "GameObject".
		Dictionary data; // Value of the top level key.
		int unparsed_lines = 0; // Lines at the end that no block took (the parser lost the structure there).
	};

	// Parses a (possibly multi-document) Unity YAML text.
	static Error parse_documents(const String &p_text, Vector<Document> &r_docs);
	static Error parse_file(const String &p_path, Vector<Document> &r_docs);

	// Parses a single-document YAML text (used for ".meta" files) and returns its top level map.
	static Dictionary parse_map(const String &p_text);
	static Dictionary parse_map_file(const String &p_path);

	// Parses one inline value, e.g. "{x: 1, y: 2}".
	static Variant parse_inline(const String &p_text);

	// Helpers for reading the loosely typed trees.
	static Vector3 to_vector3(const Variant &p_value, const Vector3 &p_default = Vector3());
	static Vector2 to_vector2(const Variant &p_value, const Vector2 &p_default = Vector2());
	static Quaternion to_quaternion(const Variant &p_value);
	static Color to_color(const Variant &p_value, const Color &p_default = Color(1, 1, 1, 1));
	static double to_float(const Variant &p_value, double p_default = 0.0);
	static int64_t to_int(const Variant &p_value, int64_t p_default = 0);
};
