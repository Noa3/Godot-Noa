/**************************************************************************/
/*  dotcsv_value.cpp                                                      */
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

#include "dotcsv_value.h"

#include "core/variant/variant_parser.h"

namespace DotCSVValue {

namespace {

bool _in_list(const Vector<String> &p_list, const String &p_text) {
	for (const String &s : p_list) {
		if (s == p_text) {
			return true;
		}
	}
	return false;
}

inline bool _is_blank_char(char32_t c) {
	return c == ' ' || c == '\t';
}

inline bool _digit(char32_t c) {
	return c >= '0' && c <= '9';
}

inline bool _hex_digit(char32_t c) {
	return _digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Is the text an integer or a decimal number? Sets r_is_int when it has no point and no exponent.
bool _scan_number(const String &p_text, bool &r_is_int) {
	const int n = p_text.length();
	int i = 0;
	if (i < n && (p_text[i] == '+' || p_text[i] == '-')) {
		i++;
	}
	int int_digits = 0;
	while (i < n && _digit(p_text[i])) {
		i++;
		int_digits++;
	}
	bool plain = true;
	int frac_digits = 0;
	if (i < n && p_text[i] == '.') {
		plain = false;
		i++;
		while (i < n && _digit(p_text[i])) {
			i++;
			frac_digits++;
		}
	}
	if (int_digits == 0 && frac_digits == 0) {
		return false;
	}
	if (i < n && (p_text[i] == 'e' || p_text[i] == 'E')) {
		plain = false;
		i++;
		if (i < n && (p_text[i] == '+' || p_text[i] == '-')) {
			i++;
		}
		int exp_digits = 0;
		while (i < n && _digit(p_text[i])) {
			i++;
			exp_digits++;
		}
		if (exp_digits == 0) {
			return false;
		}
	}
	r_is_int = plain;
	return i == n;
}

// The int of a digit text, or false when it does not fit into 64 bits.
bool _parse_int(const String &p_text, int64_t &r_value) {
	int i = 0;
	bool negative = false;
	if (p_text[0] == '+' || p_text[0] == '-') {
		negative = p_text[0] == '-';
		i = 1;
	}
	uint64_t value = 0;
	const uint64_t limit = negative ? uint64_t(INT64_MAX) + 1 : uint64_t(INT64_MAX);
	for (; i < p_text.length(); i++) {
		const uint64_t digit = p_text[i] - '0';
		if (value > (limit - digit) / 10) {
			return false;
		}
		value = value * 10 + digit;
	}
	r_value = negative ? int64_t(0 - value) : int64_t(value);
	return true;
}

bool _constructor_type_allowed(const String &p_name) {
	static const char *names[] = { "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", "Vector4i", "Rect2", "Rect2i", "AABB", "Plane", "Quaternion", "Basis", "Transform2D", "Transform3D", "Projection", "Color", "NodePath", "PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array", "PackedStringArray", "PackedVector2Array", "PackedVector3Array", "PackedVector4Array", "PackedColorArray", nullptr };
	for (int i = 0; names[i]; i++) {
		if (p_name == names[i]) {
			return true;
		}
	}
	return false;
}

bool _parse_variant_text(const String &p_text, Variant &r_value) {
	if (p_text.contains("Object(")) {
		return false; // text from a file must never create objects
	}
	VariantParser::StreamString stream;
	stream.s = p_text;
	String errors;
	int line = 0;
	Variant value;
	if (VariantParser::parse(&stream, value, errors, line) != OK) {
		return false;
	}
	r_value = value;
	return true;
}

} // namespace

Variant parse(const String &p_text, const DotCSVValueOptions &p_options) {
	// The words that were asked for, and always true, false, null and nil.
	if (_in_list(p_options.null_values, p_text)) {
		return Variant();
	}
	if (_in_list(p_options.true_values, p_text)) {
		return true;
	}
	if (_in_list(p_options.false_values, p_text)) {
		return false;
	}
	if (p_text == "true" || p_text == "True" || p_text == "TRUE") {
		return true;
	}
	if (p_text == "false" || p_text == "False" || p_text == "FALSE") {
		return false;
	}
	if (p_text == "null" || p_text == "nil") {
		return Variant();
	}

	const String t = p_text.strip_edges();
	if (t.is_empty()) {
		return p_text;
	}
	bool is_int = false;
	if (_scan_number(t, is_int)) {
		int64_t integer = 0;
		if (is_int && _parse_int(t, integer)) {
			return integer;
		}
		return t.to_float();
	}
	if (t == "nan") {
		return Math::NaN;
	}
	if (t == "inf") {
		return Math::INF;
	}
	if (t == "-inf") {
		return -Math::INF;
	}
	if (t[0] == '#') {
		const int digits = t.length() - 1;
		if (digits == 3 || digits == 4 || digits == 6 || digits == 8) {
			bool all_hex = true;
			for (int i = 1; i < t.length(); i++) {
				if (!_hex_digit(t[i])) {
					all_hex = false;
					break;
				}
			}
			if (all_hex) {
				return Color::html(t);
			}
		}
		return p_text;
	}
	Variant value;
	if (t[0] == '[' || t[0] == '{') {
		if (_parse_variant_text(t, value) && (value.get_type() == Variant::ARRAY || value.get_type() == Variant::DICTIONARY)) {
			return value;
		}
		return p_text;
	}
	if (t.length() > 3 && t[0] == '&' && t[1] == '"' && t[t.length() - 1] == '"') {
		if (_parse_variant_text(t, value) && value.get_type() == Variant::STRING_NAME) {
			return value;
		}
		return p_text;
	}
	if (t[t.length() - 1] == ')') {
		int i = 0;
		while (i < t.length() && ((t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= 'a' && t[i] <= 'z') || _digit(t[i]))) {
			i++;
		}
		if (i > 0 && _constructor_type_allowed(t.substr(0, i))) {
			int j = i;
			while (j < t.length() && _is_blank_char(t[j])) {
				j++;
			}
			if (j < t.length() && t[j] == '(' && _parse_variant_text(t, value) && value.get_type() != Variant::NIL) {
				return value;
			}
		}
	}
	return p_text;
}

String stringify(const Variant &p_value, bool p_color_as_hex, bool p_hex_include_alpha) {
	switch (p_value.get_type()) {
		case Variant::NIL:
			return String();
		case Variant::BOOL:
			return bool(p_value) ? "true" : "false";
		case Variant::INT:
			return String::num_int64(p_value);
		case Variant::STRING:
			return p_value;
		case Variant::FLOAT: {
			const double d = p_value;
			if (Math::is_nan(d)) {
				return "nan";
			}
			if (Math::is_inf(d)) {
				return d > 0 ? "inf" : "-inf"; // the words the importer reads back
			}
			break;
		}
		case Variant::COLOR:
			if (p_color_as_hex) {
				return "#" + Color(p_value).to_html(p_hex_include_alpha);
			}
			break;
		default:
			break;
	}
	String out;
	VariantWriter::write_to_string(p_value, out, false);
	// One record must stay on one line of the file.
	if (p_value.get_type() == Variant::DICTIONARY || p_value.get_type() == Variant::ARRAY) {
		out = out.replace("\r", "").replace("\n", " ");
	}
	return out;
}

String quote_field(const String &p_field, char32_t p_delimiter) {
	bool needs = false;
	for (int i = 0; i < p_field.length(); i++) {
		const char32_t c = p_field[i];
		if (c == p_delimiter || c == '"' || c == '\n' || c == '\r') {
			needs = true;
			break;
		}
	}
	if (!needs) {
		return p_field;
	}
	return "\"" + p_field.replace("\"", "\"\"") + "\"";
}

String join_line(const Vector<String> &p_fields, char32_t p_delimiter) {
	String line;
	for (int i = 0; i < p_fields.size(); i++) {
		if (i > 0) {
			line += char32_t(p_delimiter);
		}
		line += quote_field(p_fields[i], p_delimiter);
	}
	line += "\r\n";
	return line;
}

String key_text(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::STRING_NAME:
			return "S:" + String(p_value); // a StringName is the same key as the String
		case Variant::STRING:
			return "S:" + String(p_value);
		default: {
			String out;
			VariantWriter::write_to_string(p_value, out, false);
			return itos(int(p_value.get_type())) + ":" + out;
		}
	}
}

bool lenient_bool(const Variant &p_value, bool &r_result) {
	switch (p_value.get_type()) {
		case Variant::BOOL:
			r_result = p_value;
			return true;
		case Variant::INT:
			r_result = int64_t(p_value) != 0;
			return true;
		case Variant::STRING:
		case Variant::STRING_NAME: {
			const String s = String(p_value).strip_edges().to_lower();
			if (s == "true" || s == "yes" || s == "on") {
				r_result = true;
				return true;
			}
			if (s == "false" || s == "no" || s == "off") {
				r_result = false;
				return true;
			}
			bool is_int = false;
			if (_scan_number(s, is_int) && is_int) {
				int64_t v = 0;
				if (_parse_int(s, v)) {
					r_result = v != 0;
					return true;
				}
			}
			return false;
		}
		default:
			return false;
	}
}

Error read_all_rows(DotCSVParser &p_parser, Vector<PackedStringArray> &r_rows, String &r_message) {
	r_rows.clear();
	PackedStringArray row;
	while (true) {
		const Error err = p_parser.read_row(row);
		if (err == ERR_FILE_EOF) {
			return OK;
		}
		if (err != OK) {
			r_message = p_parser.get_message();
			r_rows.clear();
			return err;
		}
		r_rows.push_back(row);
	}
}

Array convert_rows(const Vector<PackedStringArray> &p_rows, bool p_headers, bool p_unify, const DotCSVValueOptions &p_options) {
	Array out;
	if (p_rows.is_empty()) {
		return out;
	}
	const int first = p_headers ? 1 : 0;
	const int count = p_rows.size() - first;
	if (count <= 0) {
		return out;
	}

	// Values per row, then one pass per column to make the columns agree.
	Vector<Vector<Variant>> values;
	values.resize(count);
	int columns = 0;
	for (int r = 0; r < count; r++) {
		const PackedStringArray &row = p_rows[r + first];
		Vector<Variant> converted;
		converted.resize(row.size());
		for (int c = 0; c < row.size(); c++) {
			converted.write[c] = parse(row[c], p_options);
		}
		columns = MAX(columns, int(row.size()));
		values.write[r] = converted;
	}
	if (p_unify) {
		for (int c = 0; c < columns; c++) {
			bool seen = false;
			Variant::Type type = Variant::NIL;
			bool mixed = false;
			bool numbers_only = true; // all values are int or float
			bool has_float = false;
			for (int r = 0; r < count; r++) {
				if (c >= values[r].size() || values[r][c].get_type() == Variant::NIL) {
					continue;
				}
				const Variant::Type t = values[r][c].get_type();
				if (!seen) {
					type = t;
					seen = true;
				} else if (t != type) {
					mixed = true;
				}
				if (t == Variant::FLOAT) {
					has_float = true;
				} else if (t != Variant::INT) {
					numbers_only = false;
				}
			}
			if (!mixed) {
				continue;
			}
			for (int r = 0; r < count; r++) {
				if (c >= values[r].size() || values[r][c].get_type() == Variant::NIL) {
					continue;
				}
				if (numbers_only && has_float) {
					values.write[r].write[c] = double(values[r][c]);
				} else {
					values.write[r].write[c] = p_rows[r + first][c];
				}
			}
		}
	}

	const PackedStringArray names = p_headers ? p_rows[0] : PackedStringArray();
	for (int r = 0; r < count; r++) {
		if (p_headers) {
			Dictionary row;
			for (int c = 0; c < values[r].size() && c < names.size(); c++) {
				row[names[c]] = values[r][c];
			}
			out.push_back(row);
		} else {
			Array row;
			for (int c = 0; c < values[r].size(); c++) {
				row.push_back(values[r][c]);
			}
			out.push_back(row);
		}
	}
	return out;
}

PackedStringArray row_to_strings(const Variant &p_row, bool p_color_as_hex, bool p_hex_include_alpha) {
	PackedStringArray out;
	switch (p_row.get_type()) {
		case Variant::PACKED_STRING_ARRAY:
			return p_row;
		case Variant::ARRAY: {
			for (const Variant &v : Array(p_row)) {
				out.push_back(stringify(v, p_color_as_hex, p_hex_include_alpha));
			}
		} break;
		case Variant::DICTIONARY: {
			const Dictionary d = p_row;
			for (const Variant &key : d.keys()) {
				out.push_back(stringify(d[key], p_color_as_hex, p_hex_include_alpha));
			}
		} break;
		case Variant::NIL:
			break;
		default:
			out.push_back(stringify(p_row, p_color_as_hex, p_hex_include_alpha));
			break;
	}
	return out;
}

} // namespace DotCSVValue
