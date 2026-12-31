/**************************************************************************/
/*  dotcsv_value.h                                                        */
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

#include "dotcsv_parser.h"

// Text to values and values to text.
namespace DotCSVValue {

// The value a field means: null, bool, int, float, Color, a vector or other value type, an array or a dictionary;
// otherwise the text itself.
Variant parse(const String &p_text, const DotCSVValueOptions &p_options);
// The text of a value as it is written to a file.
String stringify(const Variant &p_value, bool p_color_as_hex = false, bool p_hex_include_alpha = false);
// A field with quotes around it when the delimiter, a quote or a line break is inside.
String quote_field(const String &p_field, char32_t p_delimiter);
// A whole line with its line break.
String join_line(const Vector<String> &p_fields, char32_t p_delimiter);
// Rows of strings to rows of values (arrays) or, with headers, dictionaries keyed by the first row.
// With p_unify, each column that mixes types goes back to text and int/float mixes become floats.
Array convert_rows(const Vector<PackedStringArray> &p_rows, bool p_headers, bool p_unify, const DotCSVValueOptions &p_options);

// A text that is equal for equal values of the same type (the type is part of it); used as a hash key.
String key_text(const Variant &p_value);
// Does the value mean true / false when it is a bool or a number or one of the usual words?
bool lenient_bool(const Variant &p_value, bool &r_result);

// Text of the parser and importer errors.
Error read_all_rows(DotCSVParser &p_parser, Vector<PackedStringArray> &r_rows, String &r_message);

// All fields of one output row as strings.
PackedStringArray row_to_strings(const Variant &p_row, bool p_color_as_hex, bool p_hex_include_alpha);

} // namespace DotCSVValue
