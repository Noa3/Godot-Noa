/**************************************************************************/
/*  yaml_emitter.cpp                                                      */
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

#include "yaml_emitter.h"

#include "yaml_scalar.h"

#include "core/crypto/crypto_core.h"
#include "core/io/resource.h"
#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/math/rect2i.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"
#include "core/math/vector4.h"
#include "core/math/vector4i.h"
#include "core/string/node_path.h"
#include "core/templates/local_vector.h"

#include <stdio.h>
#include <stdlib.h>

namespace YAMLImpl {

namespace {

constexpr int MAX_EMIT_DEPTH = 512;
constexpr int MAX_IMPLICIT_KEY = 1000;

String format_double(double p_value, bool p_single) {
	if (Math::is_nan(p_value)) {
		return ".nan";
	}
	if (Math::is_inf(p_value)) {
		return p_value > 0 ? ".inf" : "-.inf";
	}
	char buffer[48];
	for (int precision = 1; precision <= 17; precision++) {
		snprintf(buffer, sizeof(buffer), "%.*g", precision, p_value);
		const double back = strtod(buffer, nullptr);
		if (p_single ? ((float)back == (float)p_value) : (back == p_value)) {
			break;
		}
	}
	String text = buffer;
	if (!text.contains_char('.') && !text.contains_char('e') && !text.contains_char('E')) {
		text += ".0";
	}
	return text;
}

String format_real(double p_value) {
#ifdef REAL_T_IS_DOUBLE
	return format_double(p_value, false);
#else
	return format_double(p_value, true);
#endif
}

String format_float32(float p_value) {
	return format_double(p_value, true);
}

bool must_escape(char32_t p_c) {
	if (p_c < 0x20 || p_c == 0x7F) {
		return true;
	}
	if (p_c >= 0x80 && p_c <= 0x9F) {
		return true;
	}
	return p_c == 0x2028 || p_c == 0x2029 || p_c == 0xFEFF || p_c == 0xFFFE || p_c == 0xFFFF || (p_c >= 0xD800 && p_c <= 0xDFFF);
}

String quote(const String &p_text) {
	String out = "\"";
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		switch (c) {
			case '"':
				out += "\\\"";
				break;
			case '\\':
				out += "\\\\";
				break;
			case '\n':
				out += "\\n";
				break;
			case '\t':
				out += "\\t";
				break;
			case '\r':
				out += "\\r";
				break;
			case 7:
				out += "\\a";
				break;
			case 8:
				out += "\\b";
				break;
			case 11:
				out += "\\v";
				break;
			case 12:
				out += "\\f";
				break;
			case 27:
				out += "\\e";
				break;
			default:
				if (must_escape(c)) {
					if (c <= 0xFF) {
						out += vformat("\\x%02X", (int)c);
					} else {
						out += vformat("\\u%04X", (int)c);
					}
				} else {
					out += c;
				}
				break;
		}
	}
	out += '"';
	return out;
}

bool is_indicator_start(char32_t p_c) {
	switch (p_c) {
		case ',':
		case '[':
		case ']':
		case '{':
		case '}':
		case '#':
		case '&':
		case '*':
		case '!':
		case '|':
		case '>':
		case '\'':
		case '"':
		case '%':
		case '@':
		case '`':
			return true;
		default:
			return false;
	}
}

// Can this text be written without quotes and still read back as the same string?
bool is_plain_safe(const String &p_text, bool p_in_flow) {
	const int n = p_text.length();
	if (n == 0) {
		return false;
	}
	const char32_t first = p_text[0];
	if (first == ' ' || p_text[n - 1] == ' ' || is_indicator_start(first)) {
		return false;
	}
	// Text that starts like a list item, a key or a value marker is quoted even when it would read back as text.
	if (first == '-' || first == '?' || first == ':' || p_text == "=") {
		return false;
	}
	if (p_text.begins_with("---") || p_text.begins_with("...") || p_text == "<<") {
		return false;
	}
	for (int i = 0; i < n; i++) {
		const char32_t c = p_text[i];
		if (must_escape(c) || c == '\t') {
			return false;
		}
		if (c == ':' && (p_in_flow || i == n - 1 || p_text[i + 1] == ' ')) {
			return false;
		}
		if (c == '#' && i > 0 && p_text[i - 1] == ' ') {
			return false;
		}
		// Flow indicators are quoted everywhere, so the text stays safe if it is moved into [ ] or { }.
		if (c == ',' || c == '[' || c == ']' || c == '{' || c == '}') {
			return false;
		}
	}
	return !string_needs_quotes_as_scalar(p_text);
}

struct KeyLess {
	static int rank(const Variant &p_value) {
		switch (p_value.get_type()) {
			case Variant::NIL:
				return 0;
			case Variant::BOOL:
				return 1;
			case Variant::INT:
			case Variant::FLOAT:
				return 2;
			case Variant::STRING:
			case Variant::STRING_NAME:
				return 3;
			default:
				return 4 + (int)p_value.get_type();
		}
	}
	bool operator()(const Variant &p_a, const Variant &p_b) const {
		const int ra = rank(p_a);
		const int rb = rank(p_b);
		if (ra != rb) {
			return ra < rb;
		}
		switch (ra) {
			case 1:
				return (int)(bool)p_a < (int)(bool)p_b;
			case 2:
				return (double)p_a < (double)p_b;
			case 3:
				return String(p_a) < String(p_b);
			default:
				return String(p_a) < String(p_b);
		}
	}
};

enum Context {
	CONTEXT_ROOT,
	CONTEXT_KEY,
	CONTEXT_ITEM,
};

class Emitter {
	const EmitOptions &options;
	String out;
	String error;
	const int step;

public:
	Emitter(const EmitOptions &p_options) :
			options(p_options), step(CLAMP(p_options.indent, 1, 9)) {}

	const String &get_error() const { return error; }
	String &text() { return out; }

	bool fail(const String &p_message) {
		if (error.is_empty()) {
			error = p_message;
		}
		return false;
	}

	static Variant normalize(const Variant &p_value) {
		switch (p_value.get_type()) {
			case Variant::PACKED_INT32_ARRAY: {
				Array a;
				for (const int32_t v : PackedInt32Array(p_value)) {
					a.push_back(v);
				}
				return a;
			}
			case Variant::PACKED_INT64_ARRAY: {
				Array a;
				for (const int64_t v : PackedInt64Array(p_value)) {
					a.push_back(v);
				}
				return a;
			}
			case Variant::PACKED_FLOAT32_ARRAY: {
				Array a;
				for (const float v : PackedFloat32Array(p_value)) {
					a.push_back((double)v);
				}
				return a;
			}
			case Variant::PACKED_FLOAT64_ARRAY: {
				Array a;
				for (const double v : PackedFloat64Array(p_value)) {
					a.push_back(v);
				}
				return a;
			}
			case Variant::PACKED_STRING_ARRAY: {
				Array a;
				for (const String &v : PackedStringArray(p_value)) {
					a.push_back(v);
				}
				return a;
			}
			default:
				return p_value;
		}
	}

	static bool is_collection(const Variant &p_value) {
		return p_value.get_type() == Variant::ARRAY || p_value.get_type() == Variant::DICTIONARY;
	}

	static bool is_empty_collection(const Variant &p_value) {
		if (p_value.get_type() == Variant::ARRAY) {
			return Array(p_value).is_empty();
		}
		return p_value.get_type() == Variant::DICTIONARY && Dictionary(p_value).is_empty();
	}

	String string_text(const String &p_text, bool p_in_flow) const {
		if (options.quote_always || !is_plain_safe(p_text, p_in_flow)) {
			return quote(p_text);
		}
		return p_text;
	}

	// The value as one line of text, when it is a scalar or a Godot type. Collections are handled by the callers.
	bool scalar_text(const Variant &p_value, bool p_in_flow, String &r_text) {
		switch (p_value.get_type()) {
			case Variant::NIL:
				r_text = "null";
				return true;
			case Variant::BOOL:
				r_text = (bool)p_value ? "true" : "false";
				return true;
			case Variant::INT:
				r_text = itos((int64_t)p_value);
				return true;
			case Variant::FLOAT:
				r_text = format_double((double)p_value, false);
				return true;
			case Variant::STRING:
				r_text = string_text(p_value, p_in_flow);
				return true;
			case Variant::STRING_NAME:
				r_text = "!StringName " + string_text(String(p_value), p_in_flow);
				return true;
			case Variant::NODE_PATH:
				r_text = "!NodePath " + quote(String(p_value));
				return true;
			case Variant::VECTOR2: {
				const Vector2 v = p_value;
				r_text = vformat("!Vector2 [%s, %s]", format_real(v.x), format_real(v.y));
				return true;
			}
			case Variant::VECTOR2I: {
				const Vector2i v = p_value;
				r_text = vformat("!Vector2i [%d, %d]", v.x, v.y);
				return true;
			}
			case Variant::VECTOR3: {
				const Vector3 v = p_value;
				r_text = vformat("!Vector3 [%s, %s, %s]", format_real(v.x), format_real(v.y), format_real(v.z));
				return true;
			}
			case Variant::VECTOR3I: {
				const Vector3i v = p_value;
				r_text = vformat("!Vector3i [%d, %d, %d]", v.x, v.y, v.z);
				return true;
			}
			case Variant::VECTOR4: {
				const Vector4 v = p_value;
				r_text = vformat("!Vector4 [%s, %s, %s, %s]", format_real(v.x), format_real(v.y), format_real(v.z), format_real(v.w));
				return true;
			}
			case Variant::VECTOR4I: {
				const Vector4i v = p_value;
				r_text = vformat("!Vector4i [%d, %d, %d, %d]", v.x, v.y, v.z, v.w);
				return true;
			}
			case Variant::RECT2: {
				const Rect2 v = p_value;
				r_text = vformat("!Rect2 [%s, %s, %s, %s]", format_real(v.position.x), format_real(v.position.y), format_real(v.size.x), format_real(v.size.y));
				return true;
			}
			case Variant::RECT2I: {
				const Rect2i v = p_value;
				r_text = vformat("!Rect2i [%d, %d, %d, %d]", v.position.x, v.position.y, v.size.x, v.size.y);
				return true;
			}
			case Variant::COLOR: {
				const Color c = p_value;
				r_text = vformat("!Color [%s, %s, %s, %s]", format_float32(c.r), format_float32(c.g), format_float32(c.b), format_float32(c.a));
				return true;
			}
			case Variant::PACKED_BYTE_ARRAY: {
				const PackedByteArray bytes = p_value;
				r_text = "!!binary " + quote(bytes.is_empty() ? String() : CryptoCore::b64_encode_str(bytes.ptr(), bytes.size()));
				return true;
			}
			case Variant::OBJECT: {
				Object *object = p_value;
				if (!object) {
					r_text = "null";
					return true;
				}
				Resource *resource = Object::cast_to<Resource>(object);
				if (resource && !resource->is_built_in() && resource->get_path().begins_with("res://")) {
					r_text = "!Res " + quote(resource->get_path());
					return true;
				}
				if (resource) {
					return fail("can't write a Resource that isn't saved to its own file in the project (save it first, or write its values instead)");
				}
				return fail(vformat("can't write an object of type %s as YAML", object->get_class()));
			}
			default:
				return fail(vformat("can't write a value of type %s as YAML", Variant::get_type_name(p_value.get_type())));
		}
	}

	bool flow_text(const Variant &p_raw, int p_depth, String &r_text) {
		if (p_depth > MAX_EMIT_DEPTH) {
			return fail("the data is nested too deeply to write (or contains itself)");
		}
		const Variant value = normalize(p_raw);
		if (value.get_type() == Variant::ARRAY) {
			const Array array = value;
			r_text = "[";
			for (int i = 0; i < array.size(); i++) {
				String item;
				if (!flow_text(array[i], p_depth + 1, item)) {
					return false;
				}
				if (i > 0) {
					r_text += ", ";
				}
				r_text += item;
			}
			r_text += "]";
			return true;
		}
		if (value.get_type() == Variant::DICTIONARY) {
			const Dictionary dictionary = value;
			const LocalVector<Variant> keys = ordered_keys(dictionary);
			r_text = "{";
			for (uint32_t i = 0; i < keys.size(); i++) {
				String key;
				String item;
				if (!flow_text(keys[i], p_depth + 1, key) || !flow_text(dictionary[keys[i]], p_depth + 1, item)) {
					return false;
				}
				if (i > 0) {
					r_text += ", ";
				}
				r_text += key + ": " + item;
			}
			r_text += "}";
			return true;
		}
		String text;
		if (!scalar_text(value, true, text)) {
			return false;
		}
		r_text = text;
		return true;
	}

	LocalVector<Variant> ordered_keys(const Dictionary &p_dictionary) const {
		LocalVector<Variant> keys;
		const Array raw = p_dictionary.keys();
		keys.reserve(raw.size());
		for (int i = 0; i < raw.size(); i++) {
			keys.push_back(raw[i]);
		}
		if (options.sort_keys) {
			keys.sort_custom<KeyLess>();
		}
		return keys;
	}

	// Literal block scalar for a multi-line string; returns false when it has to be quoted instead.
	bool literal_block(const String &p_text, String &r_header, Vector<String> &r_lines) const {
		if (options.quote_always || !p_text.contains_char('\n')) {
			return false;
		}
		bool has_content = false;
		const Vector<String> parts = p_text.split("\n", true);
		for (int i = 0; i < p_text.length(); i++) {
			if (must_escape(p_text[i]) && p_text[i] != '\n') {
				return false;
			}
		}
		int trailing = 0;
		for (int i = p_text.length() - 1; i >= 0 && p_text[i] == '\n'; i--) {
			trailing++;
		}
		const int line_count = parts.size() - (trailing > 0 ? 1 : 0);
		for (int i = 0; i < line_count; i++) {
			const String &line = parts[i];
			bool only_blanks = !line.is_empty();
			for (int k = 0; k < line.length(); k++) {
				if (line[k] != ' ' && line[k] != '\t') {
					only_blanks = false;
					has_content = true;
					break;
				}
			}
			if (only_blanks) {
				return false;
			}
		}
		if (!has_content) {
			return false;
		}
		bool starts_with_space = false;
		for (int i = 0; i < line_count; i++) {
			if (!parts[i].is_empty()) {
				starts_with_space = parts[i][0] == ' ';
				break;
			}
		}
		r_header = "|";
		if (starts_with_space) {
			r_header += itos(step);
		}
		if (trailing == 0) {
			r_header += "-";
		} else if (trailing > 1) {
			r_header += "+";
		}
		r_lines.clear();
		for (int i = 0; i < line_count; i++) {
			r_lines.push_back(parts[i]);
		}
		return true;
	}

	bool want_flow(int p_level) const {
		return options.flow_level >= 0 && p_level >= options.flow_level;
	}

	// Writes what follows "key:" or "-" (or the whole document) and ends the line.
	// p_parent: column of the parent mapping or list (-1 at the root), p_column: where the text would start.
	bool node(const Variant &p_raw, int p_parent, int p_level, Context p_context, int p_column) {
		if (p_level > MAX_EMIT_DEPTH) {
			return fail("the data is nested too deeply to write (or contains itself)");
		}
		const Variant value = normalize(p_raw);
		const String sep = p_context == CONTEXT_ROOT ? String() : String(" ");
		if (is_collection(value)) {
			if (is_empty_collection(value)) {
				out += sep + (value.get_type() == Variant::ARRAY ? "[]" : "{}") + "\n";
				return true;
			}
			if (want_flow(p_level)) {
				String text;
				if (!flow_text(value, p_level, text)) {
					return false;
				}
				if (p_column + (int)sep.length() + text.length() <= options.line_width) {
					out += sep + text + "\n";
					return true;
				}
			}
			const bool is_array = value.get_type() == Variant::ARRAY;
			switch (p_context) {
				case CONTEXT_ROOT:
					return is_array ? sequence(value, 0, p_level, false) : mapping(value, 0, p_level, false);
				case CONTEXT_KEY:
					out += "\n";
					return is_array ? sequence(value, p_parent + step, p_level, false) : mapping(value, p_parent + step, p_level, false);
				default:
					out += " ";
					return is_array ? sequence(value, p_parent + 2, p_level, true) : mapping(value, p_parent + 2, p_level, true);
			}
		}
		if (value.get_type() == Variant::STRING) {
			String header;
			Vector<String> lines;
			if (literal_block(value, header, lines)) {
				out += sep + header + "\n";
				const String indent = String(" ").repeat(MAX(p_parent, 0) + step);
				for (const String &line : lines) {
					if (line.is_empty()) {
						out += "\n";
					} else {
						out += indent + line + "\n";
					}
				}
				return true;
			}
		}
		String text;
		if (!scalar_text(value, false, text)) {
			return false;
		}
		out += sep + text + "\n";
		return true;
	}

	bool key_text(const Variant &p_key, String &r_text) {
		if (is_collection(normalize(p_key))) {
			return flow_text(p_key, 0, r_text);
		}
		return scalar_text(normalize(p_key), false, r_text);
	}

	bool mapping(const Dictionary &p_dictionary, int p_column, int p_level, bool p_compact) {
		const LocalVector<Variant> keys = ordered_keys(p_dictionary);
		const String indent = String(" ").repeat(p_column);
		for (uint32_t i = 0; i < keys.size(); i++) {
			if (!(p_compact && i == 0)) {
				out += indent;
			}
			String key;
			if (!key_text(keys[i], key)) {
				return false;
			}
			int column;
			if (key.length() > MAX_IMPLICIT_KEY) {
				out += "? " + key + "\n" + indent + ":";
				column = p_column + 1;
			} else {
				out += key + ":";
				column = p_column + key.length() + 1;
			}
			if (!node(p_dictionary[keys[i]], p_column, p_level + 1, CONTEXT_KEY, column)) {
				return false;
			}
		}
		return true;
	}

	bool sequence(const Array &p_array, int p_column, int p_level, bool p_compact) {
		const String indent = String(" ").repeat(p_column);
		for (int i = 0; i < p_array.size(); i++) {
			if (!(p_compact && i == 0)) {
				out += indent;
			}
			out += "-";
			if (!node(p_array[i], p_column, p_level + 1, CONTEXT_ITEM, p_column + 1)) {
				return false;
			}
		}
		return true;
	}
};

} // namespace

bool EmitOptions::from_dictionary(const Dictionary &p_options, String &r_error) {
	if (p_options.has("indent")) {
		const Variant v = p_options["indent"];
		if (v.get_type() != Variant::INT || (int64_t)v < 1 || (int64_t)v > 9) {
			r_error = "the option 'indent' must be an integer from 1 to 9";
			return false;
		}
		indent = v;
	}
	if (p_options.has("flow_level")) {
		const Variant v = p_options["flow_level"];
		if (v.get_type() != Variant::INT || (int64_t)v < -1) {
			r_error = "the option 'flow_level' must be an integer of at least -1";
			return false;
		}
		flow_level = (int)MIN((int64_t)v, (int64_t)100000);
	}
	if (p_options.has("sort_keys")) {
		const Variant v = p_options["sort_keys"];
		if (v.get_type() != Variant::BOOL) {
			r_error = "the option 'sort_keys' must be true or false";
			return false;
		}
		sort_keys = v;
	}
	if (p_options.has("quote_strings")) {
		const Variant v = p_options["quote_strings"];
		const String mode = v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v) : String();
		if (mode == "always") {
			quote_always = true;
		} else if (mode == "auto") {
			quote_always = false;
		} else {
			r_error = "the option 'quote_strings' must be \"auto\" or \"always\"";
			return false;
		}
	}
	if (p_options.has("line_width")) {
		const Variant v = p_options["line_width"];
		if (v.get_type() != Variant::INT || (int64_t)v < 0) {
			r_error = "the option 'line_width' must be an integer of at least 0";
			return false;
		}
		line_width = (int)MIN((int64_t)v, (int64_t)1000000);
	}
	return true;
}

bool emit(const Variant &p_value, const EmitOptions &p_options, String &r_text, String &r_error) {
	Emitter emitter(p_options);
	if (!emitter.node(p_value, -1, 0, CONTEXT_ROOT, 0)) {
		r_error = emitter.get_error();
		return false;
	}
	r_text = emitter.text();
	return true;
}

bool emit_documents(const Array &p_documents, const EmitOptions &p_options, String &r_text, String &r_error) {
	Emitter emitter(p_options);
	for (int i = 0; i < p_documents.size(); i++) {
		emitter.text() += "---\n";
		if (!emitter.node(p_documents[i], -1, 0, CONTEXT_ROOT, 0)) {
			r_error = emitter.get_error();
			return false;
		}
	}
	r_text = emitter.text();
	return true;
}

} // namespace YAMLImpl
