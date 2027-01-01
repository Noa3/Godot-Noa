/**************************************************************************/
/*  json_file.cpp                                                         */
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

#include "json_file.h"

#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

namespace {
const char32_t BYTE_ORDER_MARK = 0xFEFF;

String _without_bom(const String &p_text) {
	if (!p_text.is_empty() && p_text[0] == BYTE_ORDER_MARK) {
		return p_text.substr(1);
	}
	return p_text;
}

// Writes JSON text. Whole numbers are written without a fraction ("1" and not "1.0"),
// which keeps files and diffs tidy since JSON itself has one number type.
void _write_value(const Variant &p_value, const String &p_indent, bool p_sort_keys, int p_depth, String &r_out) {
	const bool pretty = !p_indent.is_empty();
	switch (p_value.get_type()) {
		case Variant::INT:
		case Variant::FLOAT: {
			const double number = p_value;
			if (Math::is_finite(number) && number == Math::floor(number) && Math::abs(number) < 1e15) {
				r_out += String::num_int64((int64_t)number);
			} else {
				r_out += JSON::stringify(p_value, "", false, true);
			}
		} break;
		case Variant::DICTIONARY: {
			if (p_depth > 512) {
				r_out += "null";
				return;
			}
			const Dictionary dict = p_value;
			Array keys = dict.keys();
			if (p_sort_keys) {
				keys.sort();
			}
			if (keys.is_empty()) {
				r_out += "{}";
				return;
			}
			r_out += "{";
			for (int i = 0; i < keys.size(); i++) {
				if (i > 0) {
					r_out += ",";
				}
				if (pretty) {
					r_out += "\n" + p_indent.repeat(p_depth + 1);
				}
				r_out += JSON::stringify(String(keys[i]), "", false, true);
				r_out += pretty ? ": " : ":";
				_write_value(dict[keys[i]], p_indent, p_sort_keys, p_depth + 1, r_out);
			}
			if (pretty) {
				r_out += "\n" + p_indent.repeat(p_depth);
			}
			r_out += "}";
		} break;
		case Variant::ARRAY: {
			if (p_depth > 512) {
				r_out += "null";
				return;
			}
			const Array array = p_value;
			if (array.is_empty()) {
				r_out += "[]";
				return;
			}
			r_out += "[";
			for (int i = 0; i < array.size(); i++) {
				if (i > 0) {
					r_out += ",";
				}
				if (pretty) {
					r_out += "\n" + p_indent.repeat(p_depth + 1);
				}
				_write_value(array[i], p_indent, p_sort_keys, p_depth + 1, r_out);
			}
			if (pretty) {
				r_out += "\n" + p_indent.repeat(p_depth);
			}
			r_out += "]";
		} break;
		default: {
			r_out += JSON::stringify(p_value, "", p_sort_keys, true);
		} break;
	}
}

String _to_text(const Variant &p_value, const String &p_indent, bool p_sort_keys) {
	String out;
	_write_value(p_value, p_indent, p_sort_keys, 0, out);
	return out;
}

bool _is_blank(const String &p_line) {
	for (int i = 0; i < p_line.length(); i++) {
		const char32_t c = p_line[i];
		if (c != ' ' && c != '\t' && c != '\r') {
			return false;
		}
	}
	return true;
}

// Splits a dot path. "" is the root and gives no parts.
Vector<String> _split_path(const String &p_path) {
	if (p_path.is_empty()) {
		return Vector<String>();
	}
	return p_path.split(".", true);
}

bool _array_index(const String &p_part, int &r_index) {
	if (p_part.is_empty() || !p_part.is_valid_int()) {
		return false;
	}
	const int64_t value = p_part.to_int();
	if (value < 0 || value > INT32_MAX) {
		return false;
	}
	r_index = (int)value;
	return true;
}
} //namespace

// Replaces // and /* */ comments by spaces (new lines stay, so line numbers do not change). Text in strings is kept.
String JSONFile::strip_comments(const String &p_jsonc) {
	const int length = p_jsonc.length();
	String out;
	out.resize_uninitialized(length + 1);
	char32_t *w = out.ptrw();
	bool in_string = false;
	int i = 0;
	while (i < length) {
		const char32_t c = p_jsonc[i];
		if (in_string) {
			w[i] = c;
			if (c == '\\' && i + 1 < length) {
				w[i + 1] = p_jsonc[i + 1];
				i += 2;
				continue;
			}
			if (c == '"') {
				in_string = false;
			}
			i++;
			continue;
		}
		if (c == '"') {
			in_string = true;
			w[i++] = c;
			continue;
		}
		if (c == '/' && i + 1 < length && p_jsonc[i + 1] == '/') {
			while (i < length && p_jsonc[i] != '\n') {
				w[i++] = ' ';
			}
			continue;
		}
		if (c == '/' && i + 1 < length && p_jsonc[i + 1] == '*') {
			w[i++] = ' ';
			w[i++] = ' ';
			while (i < length && !(p_jsonc[i] == '*' && i + 1 < length && p_jsonc[i + 1] == '/')) {
				w[i] = p_jsonc[i] == '\n' ? U'\n' : U' ';
				i++;
			}
			if (i < length) {
				w[i++] = ' ';
				w[i++] = ' ';
			}
			continue;
		}
		w[i++] = c;
	}
	w[length] = 0;
	return out;
}

Error JSONFile::_parse(const String &p_text, bool p_allow_comments, bool p_jsonl, Variant &r_data, int &r_error_line, String &r_error_message) {
	r_error_line = 0;
	r_error_message = String();
	String text = _without_bom(p_text);
	if (p_allow_comments) {
		text = strip_comments(text);
	}
	if (!p_jsonl) {
		Ref<JSON> json;
		json.instantiate();
		const Error err = json->parse(text, true);
		if (err != OK) {
			r_error_line = json->get_error_line() + 1; // core counts from 0, we report from 1
			r_error_message = json->get_error_message();
			return ERR_PARSE_ERROR;
		}
		r_data = json->get_data();
		return OK;
	}
	Array records;
	const Vector<String> lines = text.split("\n", true);
	for (int i = 0; i < lines.size(); i++) {
		if (_is_blank(lines[i])) {
			continue;
		}
		Ref<JSON> json;
		json.instantiate();
		if (json->parse(lines[i]) != OK) {
			r_error_line = i + 1;
			r_error_message = json->get_error_message();
			return ERR_PARSE_ERROR;
		}
		records.push_back(json->get_data());
	}
	r_data = records;
	return OK;
}

Error JSONFile::parse_into(const String &p_text, bool p_allow_comments, bool p_jsonl, Variant &r_data, int &r_error_line, String &r_error_message) {
	return _parse(p_text, p_allow_comments, p_jsonl, r_data, r_error_line, r_error_message);
}

String JSONFile::write_text(const Variant &p_data, bool p_jsonl, const String &p_indent, bool p_sort_keys) {
	if (!p_jsonl) {
		return _to_text(p_data, p_indent, p_sort_keys);
	}
	String out;
	if (p_data.get_type() == Variant::ARRAY) {
		const Array records = p_data;
		for (int i = 0; i < records.size(); i++) {
			out += _to_text(records[i], "", p_sort_keys) + "\n";
		}
	} else {
		out = _to_text(p_data, "", p_sort_keys) + "\n";
	}
	return out;
}

Dictionary JSONFile::validate_text(const String &p_text, bool p_allow_comments, bool p_is_jsonl) {
	Variant parsed;
	int line = 0;
	String message;
	const Error err = _parse(p_text, p_allow_comments, p_is_jsonl, parsed, line, message);
	Dictionary result;
	result["valid"] = err == OK;
	result["error_line"] = line;
	result["error_message"] = message;
	return result;
}

String JSONFile::format_text(const String &p_text, const String &p_indent, bool p_sort_keys, bool p_allow_comments) {
	Variant parsed;
	int line = 0;
	String message;
	if (_parse(p_text, p_allow_comments, false, parsed, line, message) != OK) {
		return String();
	}
	return _to_text(parsed, p_indent, p_sort_keys);
}

String JSONFile::minify_text(const String &p_text, bool p_allow_comments) {
	return format_text(p_text, "", false, p_allow_comments);
}

Error JSONFile::parse_text(const String &p_text, bool p_allow_comments, bool p_is_jsonl) {
	raw_text = p_text;
	Variant parsed;
	const Error err = _parse(p_text, p_allow_comments, p_is_jsonl, parsed, last_error_line, last_error_message);
	if (err == OK) {
		data = parsed;
	}
	return err;
}

Error JSONFile::load_file(const String &p_path) {
	Error err = OK;
	const String text = FileAccess::get_file_as_string(p_path, &err);
	if (err != OK) {
		last_error_message = vformat("Cannot read '%s'.", p_path);
		last_error_line = 0;
		return err;
	}
	const String extension = p_path.get_extension().to_lower();
	return parse_text(text, extension == "jsonc", extension == "jsonl");
}

Error JSONFile::save_file(const String &p_path, const String &p_indent, bool p_sort_keys) const {
	const String text = write_text(data, p_path.get_extension().to_lower() == "jsonl", p_indent, p_sort_keys);
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (err != OK || file.is_null()) {
		return err != OK ? err : ERR_CANT_CREATE;
	}
	file->store_string(text);
	return file->get_error();
}

bool JSONFile::has_path(const String &p_dot_path) const {
	Variant current = data;
	for (const String &part : _split_path(p_dot_path)) {
		if (current.get_type() == Variant::DICTIONARY) {
			const Dictionary dict = current;
			if (!dict.has(part)) {
				return false;
			}
			current = dict[part];
		} else if (current.get_type() == Variant::ARRAY) {
			const Array array = current;
			int index = 0;
			if (!_array_index(part, index) || index >= array.size()) {
				return false;
			}
			current = array[index];
		} else {
			return false;
		}
	}
	return true;
}

Variant JSONFile::get_value_at_path(const String &p_dot_path, const Variant &p_default) const {
	Variant current = data;
	for (const String &part : _split_path(p_dot_path)) {
		if (current.get_type() == Variant::DICTIONARY) {
			const Dictionary dict = current;
			if (!dict.has(part)) {
				return p_default;
			}
			current = dict[part];
		} else if (current.get_type() == Variant::ARRAY) {
			const Array array = current;
			int index = 0;
			if (!_array_index(part, index) || index >= array.size()) {
				return p_default;
			}
			current = array[index];
		} else {
			return p_default;
		}
	}
	return current;
}

bool JSONFile::set_value_at_path(const String &p_dot_path, const Variant &p_value) {
	const Vector<String> parts = _split_path(p_dot_path);
	if (parts.is_empty()) {
		data = p_value;
		return true;
	}
	if (data.get_type() == Variant::NIL) {
		data = Dictionary();
	}
	Variant current = data;
	for (int i = 0; i < parts.size(); i++) {
		const String &part = parts[i];
		const bool last = i == parts.size() - 1;
		if (current.get_type() == Variant::DICTIONARY) {
			Dictionary dict = current;
			if (last) {
				dict[part] = p_value;
				return true;
			}
			if (!dict.has(part)) {
				dict[part] = Dictionary();
			} else if (dict[part].get_type() != Variant::DICTIONARY && dict[part].get_type() != Variant::ARRAY) {
				return false; // never overwrite a plain value to make room
			}
			current = dict[part];
		} else if (current.get_type() == Variant::ARRAY) {
			Array array = current;
			int index = 0;
			if (!_array_index(part, index) || index > array.size()) {
				return false;
			}
			if (last) {
				if (index == array.size()) {
					array.push_back(p_value);
				} else {
					array[index] = p_value;
				}
				return true;
			}
			if (index == array.size()) {
				array.push_back(Dictionary());
			} else if (array[index].get_type() != Variant::DICTIONARY && array[index].get_type() != Variant::ARRAY) {
				return false;
			}
			current = array[index];
		} else {
			return false;
		}
	}
	return false;
}

void JSONFile::_bind_methods() {
	ClassDB::bind_static_method("JSONFile", D_METHOD("strip_comments", "jsonc"), &JSONFile::strip_comments);
	ClassDB::bind_static_method("JSONFile", D_METHOD("validate_text", "text", "allow_comments", "is_jsonl"), &JSONFile::validate_text, DEFVAL(false), DEFVAL(false));
	ClassDB::bind_static_method("JSONFile", D_METHOD("format_text", "text", "indent", "sort_keys", "allow_comments"), &JSONFile::format_text, DEFVAL("\t"), DEFVAL(false), DEFVAL(false));
	ClassDB::bind_static_method("JSONFile", D_METHOD("minify_text", "text", "allow_comments"), &JSONFile::minify_text, DEFVAL(false));

	ClassDB::bind_method(D_METHOD("parse_text", "text", "allow_comments", "is_jsonl"), &JSONFile::parse_text, DEFVAL(false), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("load_file", "path"), &JSONFile::load_file);
	ClassDB::bind_method(D_METHOD("save_file", "path", "indent", "sort_keys"), &JSONFile::save_file, DEFVAL("\t"), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("set_data", "data"), &JSONFile::set_data);
	ClassDB::bind_method(D_METHOD("get_data"), &JSONFile::get_data);
	ClassDB::bind_method(D_METHOD("get_raw_text"), &JSONFile::get_raw_text);
	ClassDB::bind_method(D_METHOD("get_error_message"), &JSONFile::get_error_message);
	ClassDB::bind_method(D_METHOD("get_error_line"), &JSONFile::get_error_line);
	ClassDB::bind_method(D_METHOD("has_path", "dot_path"), &JSONFile::has_path);
	ClassDB::bind_method(D_METHOD("get_value_at_path", "dot_path", "default_value"), &JSONFile::get_value_at_path, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("set_value_at_path", "dot_path", "value"), &JSONFile::set_value_at_path);

	ADD_PROPERTY(PropertyInfo(Variant::NIL, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), "set_data", "get_data");
}

// ---------------------------------------------------------------------------------------------------------------

namespace {

enum class TextKind {
	NONE,
	JSONC,
	JSONL,
};

TextKind _kind_of(const String &p_path) {
	const String extension = p_path.get_extension().to_lower();
	if (extension == "jsonc") {
		return TextKind::JSONC;
	}
	if (extension == "jsonl") {
		return TextKind::JSONL;
	}
	return TextKind::NONE;
}

} // namespace

Ref<Resource> ResourceFormatLoaderJSONExtended::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error status = OK;
	Ref<Resource> result;
	do {
		Ref<FileAccess> source = FileAccess::open(p_path, FileAccess::READ, &status);
		if (status != OK || source.is_null()) {
			status = status != OK ? status : ERR_FILE_CANT_OPEN;
			break;
		}
		const String text = source->get_as_text();
		Variant data;
		int bad_line = 0;
		String reason;
		const bool lines = _kind_of(p_path) == TextKind::JSONL;
		if (JSONFile::parse_into(text, !lines, lines, data, bad_line, reason) != OK) {
			ERR_PRINT(vformat("Cannot parse '%s' (line %d): %s", p_path, bad_line, reason));
			status = ERR_PARSE_ERROR;
			break;
		}
		Ref<JSON> resource;
		resource.instantiate();
		resource->set_data(data);
		result = resource;
	} while (false);
	if (r_error) {
		*r_error = status;
	}
	return result;
}

void ResourceFormatLoaderJSONExtended::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("jsonc");
	p_extensions->push_back("jsonl");
}

bool ResourceFormatLoaderJSONExtended::handles_type(const String &p_type) const {
	return p_type == "JSON";
}

String ResourceFormatLoaderJSONExtended::get_resource_type(const String &p_path) const {
	return _kind_of(p_path) == TextKind::NONE ? String() : String("JSON");
}

void ResourceFormatLoaderJSONExtended::get_classes_used(const String &p_path, HashSet<StringName> *r_classes) {
	if (_kind_of(p_path) != TextKind::NONE) {
		r_classes->insert("JSONFile");
	}
}

Error ResourceFormatSaverJSONExtended::save(const Ref<Resource> &p_resource, const String &p_path, uint32_t p_flags) {
	const Ref<JSON> json = p_resource;
	ERR_FAIL_COND_V(json.is_null(), ERR_INVALID_PARAMETER);
	const bool lines = _kind_of(p_path) == TextKind::JSONL;
	// Keep the text the resource was read from, unless it has to be turned into lines.
	const String original = json->get_parsed_text();
	const String output = (!lines && !original.is_empty()) ? original : JSONFile::write_text(json->get_data(), lines, "\t", false);

	Error status = OK;
	const Ref<FileAccess> target = FileAccess::open(p_path, FileAccess::WRITE, &status);
	if (status != OK || target.is_null()) {
		ERR_PRINT(vformat("Cannot save '%s'.", p_path));
		return status != OK ? status : ERR_CANT_CREATE;
	}
	target->store_string(output);
	return target->get_error();
}

void ResourceFormatSaverJSONExtended::get_recognized_extensions(const Ref<Resource> &p_resource, List<String> *p_extensions) const {
	if (!recognize(p_resource)) {
		return;
	}
	p_extensions->push_back("jsonc");
	p_extensions->push_back("jsonl");
}

bool ResourceFormatSaverJSONExtended::recognize(const Ref<Resource> &p_resource) const {
	return p_resource.is_valid() && p_resource->get_class() == "JSON";
}
