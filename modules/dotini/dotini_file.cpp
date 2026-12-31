/**************************************************************************/
/*  dotini_file.cpp                                                       */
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

#include "dotini_file.h"

#include "core/core_bind.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/variant/variant_parser.h"

Ref<DotIniFile> DotIniFile::global_fallback;

namespace {

// Larger files are refused instead of read.
constexpr int64_t MAX_FILE_BYTES = 64 * 1024 * 1024;
constexpr int MAX_INCLUDE_DEPTH = 8;
constexpr int MAX_INTERPOLATION_DEPTH = 16;

enum LoadMode {
	MODE_PLAIN,
	MODE_KEY,
	MODE_PASS,
};

bool _is_space(char32_t p_char) {
	return p_char == ' ' || p_char == '\t';
}

String _leading_space(const String &p_text) {
	int i = 0;
	while (i < p_text.length() && _is_space(p_text[i])) {
		i++;
	}
	return p_text.substr(0, i);
}

String _trailing_space(const String &p_text) {
	int i = p_text.length();
	while (i > 0 && _is_space(p_text[i - 1])) {
		i--;
	}
	return p_text.substr(i);
}

// Position where an inline comment starts, or -1. Quotes and brackets protect
// their content, and a "#" only starts a comment after a space ("#ff0000" is a value).
int _inline_comment_start(const String &p_text) {
	bool in_quote = false;
	int depth = 0;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (in_quote) {
			if (c == '\\') {
				i++;
			} else if (c == '"') {
				in_quote = false;
			}
			continue;
		}
		if (c == '"') {
			in_quote = true;
		} else if (c == '[' || c == '(' || c == '{') {
			depth++;
		} else if ((c == ']' || c == ')' || c == '}') && depth > 0) {
			depth--;
		} else if (depth == 0 && c == ';' && (i == 0 || _is_space(p_text[i - 1]))) {
			return i;
		} else if (depth == 0 && c == '#' && i > 0 && _is_space(p_text[i - 1])) {
			return i;
		}
	}
	return -1;
}

// Text values may name objects ("Object(...)"); we never create objects from a file.
bool _mentions_object(const String &p_text) {
	return p_text.contains("Object(") || p_text.contains("Resource(") || p_text.contains("Script(");
}

Variant _parse_value(const String &p_text) {
	const int comment = _inline_comment_start(p_text);
	const String text = (comment >= 0 ? p_text.left(comment) : p_text).strip_edges();
	if (text.is_empty()) {
		return String();
	}
	if (_mentions_object(text)) {
		return text;
	}
	VariantParser::StreamString stream;
	stream.s = text;
	String error;
	int line = 0;
	Variant value;
	if (VariantParser::parse(&stream, value, error, line) != OK) {
		return text;
	}
	if (stream.saved != 0 && !_is_space(stream.saved) && stream.saved != '\n' && stream.saved != '\r') {
		return text;
	}
	while (true) {
		const char32_t c = stream.get_char();
		if (c == 0) {
			break;
		}
		if (c > ' ') {
			return text; // something follows the value: it is plain text
		}
	}
	return value;
}

String _value_to_text(const Variant &p_value) {
	String text;
	VariantWriter::write_to_string(p_value, text);
	return text;
}

bool _looks_like_base64(const String &p_text) {
	if (p_text.is_empty() || p_text.length() % 4 != 0) {
		return false;
	}
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || (c == '=' && i >= p_text.length() - 2);
		if (!ok) {
			return false;
		}
	}
	return true;
}

bool _is_unsafe_include(const String &p_path) {
	if (p_path.is_empty()) {
		return true;
	}
	if (p_path.is_absolute_path() && !p_path.begins_with("res://") && !p_path.begins_with("user://")) {
		return true;
	}
	return p_path.contains("..") || p_path.contains(":\\");
}

} //namespace

String DotIniFile::_constraint_id(const String &p_section, const String &p_key) {
	return p_section + "\n" + p_key;
}

int DotIniFile::_find_section(const String &p_name) const {
	for (int i = 0; i < sections.size(); i++) {
		if (sections[i].name == p_name) {
			return i;
		}
	}
	return -1;
}

int DotIniFile::_find_key(const Section &p_section, const String &p_key) const {
	for (int i = p_section.entries.size() - 1; i >= 0; i--) {
		if (p_section.entries[i].kind == Entry::KEY && p_section.entries[i].key == p_key) {
			return i;
		}
	}
	return -1;
}

int DotIniFile::_ensure_section(const String &p_name) {
	const int found = _find_section(p_name);
	if (found >= 0) {
		return found;
	}
	Section section;
	section.name = p_name;
	section.blank_before = sections.is_empty() || p_name.is_empty() ? 0 : 1;
	sections.push_back(section);
	return sections.size() - 1;
}

bool DotIniFile::_check_constraint(const String &p_section, const String &p_key, Variant &r_value) const {
	const HashMap<String, int>::ConstIterator it = constraints.find(_constraint_id(p_section, p_key));
	if (!it) {
		return true;
	}
	const Variant::Type type = (Variant::Type)it->value;
	if (r_value.get_type() == type) {
		return true;
	}
	if (type == Variant::FLOAT && r_value.get_type() == Variant::INT) {
		r_value = double(r_value);
		return true;
	}
	return false;
}

void DotIniFile::_parse_text(const String &p_text, Vector<Section> &r_sections, Vector<String> &r_footer) const {
	Vector<String> comments;
	int blanks = 0;
	Section *current = nullptr;
	String text = p_text;
	if (text.begins_with(String::chr(0xFEFF))) {
		text = text.substr(1);
	}
	const Vector<String> lines = text.split("\n", true);
	const int count = (!lines.is_empty() && lines[lines.size() - 1].is_empty()) ? lines.size() - 1 : lines.size();
	for (int n = 0; n < count; n++) {
		String line = lines[n];
		if (line.ends_with("\r")) {
			line = line.left(line.length() - 1);
		}
		const String stripped = line.strip_edges();
		if (stripped.is_empty()) {
			blanks++;
			continue;
		}
		if (stripped[0] == ';' || stripped[0] == '#') {
			comments.push_back(stripped);
			continue;
		}
		if (stripped[0] == '[' && stripped[stripped.length() - 1] == ']') {
			Section section;
			section.name = stripped.substr(1, stripped.length() - 2).strip_edges();
			section.comments = comments;
			section.blank_before = blanks;
			r_sections.push_back(section);
			current = &r_sections.write[r_sections.size() - 1];
			comments.clear();
			blanks = 0;
			continue;
		}
		if (!current) {
			Section implicit;
			implicit.blank_before = 0;
			r_sections.push_back(implicit);
			current = &r_sections.write[r_sections.size() - 1];
		}
		Entry entry;
		entry.comments = comments;
		entry.blank_before = blanks;
		comments.clear();
		blanks = 0;
		const int equals = line.find_char('=');
		const String left = equals > 0 ? line.left(equals) : String();
		if (stripped.begins_with("@include") && stripped.length() > 8 && _is_space(stripped[8])) {
			entry.kind = Entry::INCLUDE;
			entry.text = stripped.substr(9).strip_edges().trim_prefix("\"").trim_suffix("\"");
		} else if (equals <= 0 || left.strip_edges().is_empty()) {
			entry.kind = Entry::STRAY;
			entry.text = line;
		} else {
			entry.kind = Entry::KEY;
			entry.key = left.strip_edges();
			entry.pre_key = _leading_space(left);
			entry.post_key = _trailing_space(left);
			const String right = line.substr(equals + 1);
			entry.pre_val = _leading_space(right);
			entry.post_val = _trailing_space(right);
			entry.text = right.strip_edges();
		}
		current->entries.push_back(entry);
	}
	for (int i = 0; i < blanks; i++) {
		r_footer.push_back(String());
	}
	// comments at the end belong to the end of the file
	for (const String &comment : comments) {
		r_footer.push_back(comment);
	}
	if (!comments.is_empty() && blanks > 0) {
		// keep the order: blanks came before the comments
		Vector<String> ordered;
		for (int i = 0; i < blanks; i++) {
			ordered.push_back(String());
		}
		for (const String &comment : comments) {
			ordered.push_back(comment);
		}
		r_footer = ordered;
	}
}

void DotIniFile::_merge_sections(Vector<Section> &p_from, bool p_overwrite) {
	for (const Section &source : p_from) {
		const int target_index = _ensure_section(source.name);
		if (sections[target_index].comments.is_empty() && !source.comments.is_empty()) {
			sections.write[target_index].comments = source.comments;
		}
		for (const Entry &entry : source.entries) {
			Section &target = sections.write[target_index];
			if (entry.kind != Entry::KEY) {
				target.entries.push_back(entry);
				continue;
			}
			const int existing = _find_key(target, entry.key);
			if (existing < 0) {
				target.entries.push_back(entry);
			} else if (p_overwrite) {
				Entry &old = target.entries.write[existing];
				old.text = entry.text;
				old.value = entry.value;
				old.value_valid = entry.value_valid;
				if (old.comments.is_empty()) {
					old.comments = entry.comments;
				}
			}
		}
	}
}

Error DotIniFile::_load_includes(const String &p_base_dir, int p_depth) {
	includes.clear();
	if (p_depth >= MAX_INCLUDE_DEPTH) {
		return OK;
	}
	for (const Section &section : sections) {
		for (const Entry &entry : section.entries) {
			if (entry.kind != Entry::INCLUDE) {
				continue;
			}
			if (_is_unsafe_include(entry.text)) {
				WARN_PRINT(vformat("DotIniFile: ignoring include '%s' (only relative paths, res:// and user:// are allowed).", entry.text));
				continue;
			}
			const String include_path = entry.text.is_absolute_path() ? entry.text : p_base_dir.path_join(entry.text);
			Ref<DotIniFile> child;
			child.instantiate();
			if (child->_load_path(include_path, false, Vector<uint8_t>(), String(), MODE_PLAIN, p_depth + 1) == OK) {
				includes.push_back(child);
			}
		}
	}
	return OK;
}

Error DotIniFile::_load_text(const String &p_text, bool p_append, const String &p_base_dir, int p_depth) {
	Vector<Section> parsed;
	Vector<String> parsed_footer;
	_parse_text(p_text, parsed, parsed_footer);
	if (p_append) {
		_merge_sections(parsed, true);
	} else {
		sections = parsed;
		footer = parsed_footer;
	}
	_load_includes(p_base_dir, p_depth);
	return OK;
}

Error DotIniFile::_load_path(const String &p_path, bool p_append, const Vector<uint8_t> &p_key, const String &p_pass, int p_mode, int p_depth) {
	Error err = OK;
	Ref<FileAccess> file;
	switch (p_mode) {
		case MODE_KEY:
			file = FileAccess::open_encrypted(p_path, FileAccess::READ, p_key);
			err = file.is_null() ? ERR_FILE_CANT_OPEN : OK;
			break;
		case MODE_PASS:
			file = FileAccess::open_encrypted_pass(p_path, FileAccess::READ, p_pass);
			err = file.is_null() ? ERR_FILE_CANT_OPEN : OK;
			break;
		default:
			file = FileAccess::open(p_path, FileAccess::READ, &err);
			break;
	}
	if (err != OK || file.is_null()) {
		return err != OK ? err : ERR_FILE_CANT_OPEN;
	}
	if (file->get_length() > MAX_FILE_BYTES) {
		return ERR_FILE_CORRUPT;
	}
	const String text = file->get_as_text();
	file.unref();
	path = p_path;
	loaded_modified_time = p_mode == MODE_PLAIN ? FileAccess::get_modified_time(p_path) : 0;
	return _load_text(text, p_append, p_path.get_base_dir(), p_depth);
}

Error DotIniFile::_write_path(const String &p_path, const Vector<uint8_t> &p_key, const String &p_pass, int p_mode) const {
	Error err = OK;
	Ref<FileAccess> file;
	switch (p_mode) {
		case MODE_KEY:
			file = FileAccess::open_encrypted(p_path, FileAccess::WRITE, p_key);
			err = file.is_null() ? ERR_FILE_CANT_WRITE : OK;
			break;
		case MODE_PASS:
			file = FileAccess::open_encrypted_pass(p_path, FileAccess::WRITE, p_pass);
			err = file.is_null() ? ERR_FILE_CANT_WRITE : OK;
			break;
		default:
			file = FileAccess::open(p_path, FileAccess::WRITE, &err);
			break;
	}
	if (err != OK || file.is_null()) {
		return err != OK ? err : ERR_FILE_CANT_WRITE;
	}
	file->store_string(save_to_string());
	return file->get_error();
}

Error DotIniFile::load(const String &p_path, bool p_append) {
	return _load_path(p_path, p_append, Vector<uint8_t>(), String(), MODE_PLAIN, 0);
}

Error DotIniFile::load_encrypted(const String &p_path, const Vector<uint8_t> &p_key, bool p_append) {
	return _load_path(p_path, p_append, p_key, String(), MODE_KEY, 0);
}

Error DotIniFile::load_encrypted_pass(const String &p_path, const String &p_pass, bool p_append) {
	return _load_path(p_path, p_append, Vector<uint8_t>(), p_pass, MODE_PASS, 0);
}

Error DotIniFile::load_from_string(const String &p_string, bool p_append) {
	// Includes are only followed for files, never for text that came from somewhere else.
	Vector<Section> parsed;
	Vector<String> parsed_footer;
	_parse_text(p_string, parsed, parsed_footer);
	if (p_append) {
		_merge_sections(parsed, true);
	} else {
		sections = parsed;
		footer = parsed_footer;
		includes.clear();
	}
	return OK;
}

Error DotIniFile::load_from_buffer(const Vector<uint8_t> &p_buffer, bool p_append) {
	String text;
	if (!p_buffer.is_empty() && text.append_utf8((const char *)p_buffer.ptr(), p_buffer.size()) != OK) {
		return ERR_PARSE_ERROR;
	}
	return load_from_string(text, p_append);
}

Error DotIniFile::load_from_base64(const String &p_base64, bool p_append) {
	const String trimmed = p_base64.strip_edges();
	if (trimmed.is_empty()) {
		return load_from_string(String(), p_append);
	}
	if (!_looks_like_base64(trimmed)) {
		return ERR_PARSE_ERROR;
	}
	const Vector<uint8_t> bytes = CoreBind::Marshalls::get_singleton()->base64_to_raw(trimmed);
	if (bytes.is_empty()) {
		return ERR_PARSE_ERROR;
	}
	return load_from_buffer(bytes, p_append);
}

Error DotIniFile::save(const String &p_path) {
	const String target = p_path.is_empty() ? path : p_path;
	ERR_FAIL_COND_V_MSG(target.is_empty(), ERR_FILE_BAD_PATH, "DotIniFile: no path to save to.");
	const Error err = _write_path(target, Vector<uint8_t>(), String(), MODE_PLAIN);
	if (err == OK) {
		path = target;
		loaded_modified_time = FileAccess::get_modified_time(target);
	}
	return err;
}

Error DotIniFile::save_all() {
	Error result = save();
	for (const Ref<DotIniFile> &child : includes) {
		const Error err = child->save_all();
		if (err != OK && result == OK) {
			result = err;
		}
	}
	return result;
}

Error DotIniFile::save_encrypted(const String &p_path, const Vector<uint8_t> &p_key) {
	return _write_path(p_path, p_key, String(), MODE_KEY);
}

Error DotIniFile::save_encrypted_pass(const String &p_path, const String &p_pass) {
	return _write_path(p_path, Vector<uint8_t>(), p_pass, MODE_PASS);
}

String DotIniFile::save_to_string() const {
	String out;
	auto add_blanks = [&](int p_count) {
		for (int i = 0; i < p_count; i++) {
			out += "\n";
		}
	};
	for (const Section &section : sections) {
		add_blanks(section.blank_before);
		for (const String &comment : section.comments) {
			out += comment + "\n";
		}
		if (!section.name.is_empty() || section.entries.is_empty()) {
			out += "[" + section.name + "]\n";
		}
		for (const Entry &entry : section.entries) {
			add_blanks(entry.blank_before);
			for (const String &comment : entry.comments) {
				out += comment + "\n";
			}
			switch (entry.kind) {
				case Entry::KEY:
					out += entry.pre_key + entry.key + entry.post_key + "=" + entry.pre_val + entry.text + entry.post_val + "\n";
					break;
				case Entry::INCLUDE:
					out += "@include " + entry.text + "\n";
					break;
				case Entry::STRAY:
					out += entry.text + "\n";
					break;
			}
		}
	}
	for (const String &line : footer) {
		out += line + "\n";
	}
	return out;
}

Vector<uint8_t> DotIniFile::save_to_buffer() const {
	const CharString utf8 = save_to_string().utf8();
	Vector<uint8_t> bytes;
	bytes.resize(utf8.length());
	if (utf8.length() > 0) {
		memcpy(bytes.ptrw(), utf8.get_data(), utf8.length());
	}
	return bytes;
}

String DotIniFile::save_to_base64() const {
	return CoreBind::Marshalls::get_singleton()->raw_to_base64(save_to_buffer());
}

bool DotIniFile::check_for_updates() {
	if (path.is_empty() || !FileAccess::exists(path)) {
		return false;
	}
	const uint64_t modified = FileAccess::get_modified_time(path);
	if (modified == loaded_modified_time) {
		return false;
	}
	if (_load_path(path, false, Vector<uint8_t>(), String(), MODE_PLAIN, 0) != OK) {
		return false;
	}
	emit_signal(SNAME("file_reloaded"));
	return true;
}

bool DotIniFile::_can_modify() const {
	ERR_FAIL_COND_V_MSG(read_only, false, "DotIniFile: the file is read-only.");
	return true;
}

void DotIniFile::_changed() {
	if (autosave && !path.is_empty()) {
		const Error err = save();
		if (err != OK) {
			ERR_PRINT(vformat("DotIniFile: autosave to '%s' failed.", path));
		}
	}
}

DotIniFile::Entry *DotIniFile::_set_entry(const String &p_section, const String &p_key, const Variant &p_value) {
	const int section_index = _ensure_section(p_section);
	Section &section = sections.write[section_index];
	const int existing = _find_key(section, p_key);
	if (existing >= 0) {
		Entry &entry = section.entries.write[existing];
		String suffix;
		const int comment = _inline_comment_start(entry.text);
		if (comment >= 0) {
			int start = comment;
			while (start > 0 && _is_space(entry.text[start - 1])) {
				start--;
			}
			suffix = entry.text.substr(start);
		}
		entry.text = _value_to_text(p_value) + suffix;
		entry.value = p_value;
		entry.value_valid = true;
		return &entry;
	}
	Entry entry;
	entry.key = p_key;
	entry.pre_key = pad_pre_key;
	entry.post_key = pad_post_key;
	entry.pre_val = pad_pre_val;
	entry.post_val = pad_post_val;
	entry.text = _value_to_text(p_value);
	entry.value = p_value;
	entry.value_valid = true;
	section.entries.push_back(entry);
	return &section.entries.write[section.entries.size() - 1];
}

bool DotIniFile::_lookup(const String &p_section, const String &p_key, Variant &r_value, String *r_text, int p_depth) const {
	const int section_index = _find_section(p_section);
	if (section_index >= 0) {
		const Section &section = sections[section_index];
		const int index = _find_key(section, p_key);
		if (index >= 0) {
			Entry &entry = const_cast<Entry &>(section.entries[index]);
			if (!entry.value_valid) {
				entry.value = _parse_value(entry.text);
				entry.value_valid = true;
			}
			r_value = entry.value;
			if (r_text) {
				*r_text = entry.text;
			}
			return true;
		}
	}
	if (p_depth < MAX_INCLUDE_DEPTH) {
		for (const Ref<DotIniFile> &child : includes) {
			if (child->_lookup(p_section, p_key, r_value, r_text, p_depth + 1)) {
				return true;
			}
		}
		if (p_depth == 0 && global_fallback.is_valid() && global_fallback.ptr() != this) {
			return global_fallback->_lookup(p_section, p_key, r_value, r_text, p_depth + 1);
		}
	}
	return false;
}

// Replaces "%(key)s" by the value of that key in the same section (empty when
// it does not exist) and "${name}" by the macro of that name (kept as written
// when there is no such macro).
String DotIniFile::_interpolate(const String &p_section, const String &p_text, int p_depth) const {
	if (p_depth > MAX_INTERPOLATION_DEPTH || (!p_text.contains("%(") && !p_text.contains("${"))) {
		return p_depth > MAX_INTERPOLATION_DEPTH ? String() : p_text;
	}
	String out;
	int i = 0;
	const int length = p_text.length();
	while (i < length) {
		if (p_text[i] == '%' && i + 1 < length && p_text[i + 1] == '(') {
			const int close = p_text.find_char(')', i + 2);
			if (close > 0 && close + 1 < length && p_text[close + 1] == 's') {
				const String name = p_text.substr(i + 2, close - i - 2);
				Variant value;
				if (_lookup(p_section, name, value)) {
					out += _interpolate(p_section, String(value), p_depth + 1);
				}
				i = close + 2;
				continue;
			}
		} else if (p_text[i] == '$' && i + 1 < length && p_text[i + 1] == '{') {
			const int close = p_text.find_char('}', i + 2);
			if (close > 0) {
				const String name = p_text.substr(i + 2, close - i - 2);
				const HashMap<String, String>::ConstIterator it = macros.find(name);
				out += it ? _interpolate(p_section, it->value, p_depth + 1) : p_text.substr(i, close - i + 1);
				i = close + 1;
				continue;
			}
		}
		out += p_text[i];
		i++;
	}
	return out;
}

Variant DotIniFile::_interpolate_variant(const String &p_section, const Variant &p_value, bool p_interpolate) const {
	if (p_interpolate && p_value.get_type() == Variant::STRING) {
		return _interpolate(p_section, p_value, 0);
	}
	return p_value;
}

Ref<DotIniFile> DotIniFile::get_global_fallback() {
	return global_fallback;
}

void DotIniFile::set_global_fallback(const Ref<DotIniFile> &p_fallback) {
	global_fallback = p_fallback;
}

void DotIniFile::set_value(const String &p_section, const String &p_key, const Variant &p_value) {
	if (!_can_modify()) {
		return;
	}
	ERR_FAIL_COND_MSG(p_key.is_empty(), "DotIniFile: the key must not be empty.");
	if (p_value.get_type() == Variant::NIL) {
		erase_section_key(p_section, p_key); // like ConfigFile, a null value removes the key
		return;
	}
	ERR_FAIL_COND_MSG(p_value.get_type() == Variant::OBJECT, "DotIniFile: objects cannot be stored.");
	Variant value = p_value;
	if (!_check_constraint(p_section, p_key, value)) {
		ERR_PRINT(vformat("DotIniFile: '%s/%s' only accepts %s.", p_section, p_key, Variant::get_type_name((Variant::Type)constraints[_constraint_id(p_section, p_key)])));
		return;
	}
	_set_entry(p_section, p_key, value);
	emit_signal(SNAME("value_changed"), p_section, p_key, value);
	_changed();
}

void DotIniFile::set_value_b64(const String &p_section, const String &p_key, const String &p_utf8_string) {
	set_value(p_section, p_key, CoreBind::Marshalls::get_singleton()->utf8_to_base64(p_utf8_string));
}

void DotIniFile::append_value(const String &p_section, const String &p_key, const Variant &p_value) {
	if (!_can_modify()) {
		return;
	}
	Variant current;
	Array result;
	if (_lookup(p_section, p_key, current)) {
		if (current.get_type() == Variant::ARRAY) {
			result = Array(current).duplicate();
		} else {
			result.push_back(current);
		}
	}
	result.push_back(p_value);
	set_value(p_section, p_key, result);
}

Variant DotIniFile::ensure_value(const String &p_section, const String &p_key, const Variant &p_default) {
	Variant current;
	if (_lookup(p_section, p_key, current)) {
		return current;
	}
	set_value(p_section, p_key, p_default);
	return p_default;
}

Variant DotIniFile::get_value(const String &p_section, const String &p_key, const Variant &p_default, bool p_interpolate) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return p_default;
	}
	return _interpolate_variant(p_section, value, p_interpolate);
}

Array DotIniFile::get_value_array(const String &p_section, const String &p_key, bool p_interpolate) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return Array();
	}
	Array out;
	if (value.get_type() == Variant::ARRAY) {
		const Array source = value;
		for (int i = 0; i < source.size(); i++) {
			out.push_back(_interpolate_variant(p_section, source[i], p_interpolate));
		}
	} else if (value.get_type() >= Variant::PACKED_BYTE_ARRAY && value.get_type() <= Variant::PACKED_VECTOR4_ARRAY) {
		const Array source = Array(value);
		out.append_array(source);
	} else {
		out.push_back(_interpolate_variant(p_section, value, p_interpolate));
	}
	return out;
}

String DotIniFile::get_value_b64(const String &p_section, const String &p_key, const String &p_default) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return p_default;
	}
	const String encoded = String(value).strip_edges();
	if (!_looks_like_base64(encoded)) {
		return p_default;
	}
	const Vector<uint8_t> bytes = CoreBind::Marshalls::get_singleton()->base64_to_raw(encoded);
	if (bytes.is_empty()) {
		return p_default;
	}
	String text;
	return text.append_utf8((const char *)bytes.ptr(), bytes.size()) == OK ? text : p_default;
}

bool DotIniFile::get_value_bool(const String &p_section, const String &p_key, bool p_default, bool p_interpolate) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return p_default;
	}
	value = _interpolate_variant(p_section, value, p_interpolate);
	switch (value.get_type()) {
		case Variant::BOOL:
			return value;
		case Variant::INT:
		case Variant::FLOAT:
			return double(value) != 0.0;
		default:
			break;
	}
	const String text = String(value).strip_edges().to_lower();
	if (text == "true" || text == "1" || text == "yes" || text == "on") {
		return true;
	}
	if (text == "false" || text == "0" || text == "no" || text == "off") {
		return false;
	}
	return p_default;
}

double DotIniFile::get_value_float(const String &p_section, const String &p_key, double p_default, bool p_interpolate) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return p_default;
	}
	value = _interpolate_variant(p_section, value, p_interpolate);
	switch (value.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
			return value;
		case Variant::BOOL:
			return bool(value) ? 1.0 : 0.0;
		default:
			break;
	}
	const String text = String(value).strip_edges();
	return text.is_valid_float() ? text.to_float() : p_default;
}

int64_t DotIniFile::get_value_int(const String &p_section, const String &p_key, int64_t p_default, bool p_interpolate) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return p_default;
	}
	value = _interpolate_variant(p_section, value, p_interpolate);
	switch (value.get_type()) {
		case Variant::INT:
			return value;
		case Variant::FLOAT: {
			const double number = value;
			return Math::is_finite(number) ? (int64_t)number : p_default;
		}
		case Variant::BOOL:
			return bool(value) ? 1 : 0;
		default:
			break;
	}
	const String text = String(value).strip_edges();
	if (text.is_valid_int()) {
		return text.to_int();
	}
	return text.is_valid_float() ? (int64_t)text.to_float() : p_default;
}

String DotIniFile::get_value_raw(const String &p_section, const String &p_key, const String &p_default) const {
	Variant value;
	String text;
	return _lookup(p_section, p_key, value, &text) ? text : p_default;
}

String DotIniFile::get_value_string(const String &p_section, const String &p_key, const String &p_default, bool p_interpolate) const {
	Variant value;
	if (!_lookup(p_section, p_key, value)) {
		return p_default;
	}
	return String(_interpolate_variant(p_section, value, p_interpolate));
}

bool DotIniFile::has_section(const String &p_section) const {
	return _find_section(p_section) >= 0;
}

bool DotIniFile::has_section_key(const String &p_section, const String &p_key) const {
	Variant value;
	return _lookup(p_section, p_key, value);
}

Vector<String> DotIniFile::get_sections() const {
	Vector<String> names;
	for (const Section &section : sections) {
		if (!section.name.is_empty() && !names.has(section.name)) {
			names.push_back(section.name);
		}
	}
	return names;
}

Vector<String> DotIniFile::get_section_keys(const String &p_section) const {
	Vector<String> keys;
	for (const Section &section : sections) {
		if (section.name != p_section) {
			continue;
		}
		for (const Entry &entry : section.entries) {
			if (entry.kind == Entry::KEY && !keys.has(entry.key)) {
				keys.push_back(entry.key);
			}
		}
	}
	return keys;
}

Vector<String> DotIniFile::get_keys_matching(const String &p_section, const String &p_pattern) const {
	Vector<String> keys;
	for (const String &key : get_section_keys(p_section)) {
		if (key.match(p_pattern)) {
			keys.push_back(key);
		}
	}
	return keys;
}

Dictionary DotIniFile::get_section_as_dict(const String &p_section) const {
	Dictionary dict;
	for (const String &key : get_section_keys(p_section)) {
		Variant value;
		if (_lookup(p_section, key, value)) {
			dict[key] = value;
		}
	}
	return dict;
}

void DotIniFile::clear() {
	if (!_can_modify()) {
		return;
	}
	sections.clear();
	footer.clear();
	macros.clear();
	constraints.clear();
	includes.clear();
	_changed();
}

void DotIniFile::clear_section(const String &p_section) {
	if (!_can_modify()) {
		return;
	}
	const int index = _find_section(p_section);
	if (index < 0) {
		return;
	}
	Vector<Entry> kept;
	for (const Entry &entry : sections[index].entries) {
		if (entry.kind != Entry::KEY) {
			kept.push_back(entry);
		}
	}
	sections.write[index].entries = kept;
	_changed();
}

void DotIniFile::erase_section(const String &p_section) {
	if (!_can_modify()) {
		return;
	}
	const int index = _find_section(p_section);
	if (index < 0) {
		return;
	}
	sections.remove_at(index);
	emit_signal(SNAME("section_erased"), p_section);
	_changed();
}

void DotIniFile::erase_section_key(const String &p_section, const String &p_key) {
	if (!_can_modify()) {
		return;
	}
	const int index = _find_section(p_section);
	if (index < 0) {
		return;
	}
	Section &section = sections.write[index];
	for (int i = section.entries.size() - 1; i >= 0; i--) {
		if (section.entries[i].kind == Entry::KEY && section.entries[i].key == p_key) {
			section.entries.remove_at(i);
		}
	}
	_changed();
}

void DotIniFile::rename_key(const String &p_section, const String &p_old_key, const String &p_new_key) {
	if (!_can_modify()) {
		return;
	}
	ERR_FAIL_COND_MSG(p_new_key.is_empty(), "DotIniFile: the new key must not be empty.");
	const int index = _find_section(p_section);
	if (index < 0 || p_old_key == p_new_key) {
		return;
	}
	Section &section = sections.write[index];
	ERR_FAIL_COND_MSG(_find_key(section, p_new_key) >= 0, vformat("DotIniFile: '%s/%s' already exists.", p_section, p_new_key));
	for (int i = 0; i < section.entries.size(); i++) {
		if (section.entries[i].kind == Entry::KEY && section.entries[i].key == p_old_key) {
			section.entries.write[i].key = p_new_key;
		}
	}
	HashMap<String, int>::Iterator constraint = constraints.find(_constraint_id(p_section, p_old_key));
	if (constraint) {
		const int type = constraint->value;
		constraints.erase(_constraint_id(p_section, p_old_key));
		constraints[_constraint_id(p_section, p_new_key)] = type;
	}
	_changed();
}

void DotIniFile::rename_section(const String &p_old_section, const String &p_new_section) {
	if (!_can_modify()) {
		return;
	}
	ERR_FAIL_COND_MSG(p_new_section.is_empty(), "DotIniFile: the new section name must not be empty.");
	const int index = _find_section(p_old_section);
	if (index < 0 || p_old_section == p_new_section) {
		return;
	}
	ERR_FAIL_COND_MSG(_find_section(p_new_section) >= 0, vformat("DotIniFile: section '%s' already exists.", p_new_section));
	sections.write[index].name = p_new_section;
	Vector<Pair<String, int>> moved;
	for (const KeyValue<String, int> &kv : constraints) {
		if (kv.key.begins_with(p_old_section + "\n")) {
			moved.push_back(Pair<String, int>(kv.key, kv.value));
		}
	}
	for (const Pair<String, int> &item : moved) {
		constraints.erase(item.first);
		constraints[p_new_section + item.first.substr(p_old_section.length())] = item.second;
	}
	_changed();
}

void DotIniFile::sort_section_keys(const String &p_section, bool p_ascending) {
	if (!_can_modify()) {
		return;
	}
	const int index = _find_section(p_section);
	if (index < 0) {
		return;
	}
	Section &section = sections.write[index];
	Vector<int> slots;
	Vector<Entry> keys;
	for (int i = 0; i < section.entries.size(); i++) {
		if (section.entries[i].kind == Entry::KEY) {
			slots.push_back(i);
			keys.push_back(section.entries[i]);
		}
	}
	struct KeyOrder {
		bool ascending;
		bool operator()(const Entry &p_a, const Entry &p_b) const {
			return ascending ? p_a.key < p_b.key : p_b.key < p_a.key;
		}
	};
	// stable insertion sort: the number of keys in one section is small
	for (int i = 1; i < keys.size(); i++) {
		Entry current = keys[i];
		int j = i - 1;
		while (j >= 0 && KeyOrder{ p_ascending }(current, keys[j])) {
			keys.write[j + 1] = keys[j];
			j--;
		}
		keys.write[j + 1] = current;
	}
	for (int i = 0; i < slots.size(); i++) {
		section.entries.write[slots[i]] = keys[i];
	}
	_changed();
}

void DotIniFile::set_section_comment(const String &p_section, const String &p_comment) {
	if (!_can_modify()) {
		return;
	}
	const int index = _ensure_section(p_section);
	Vector<String> lines;
	if (!p_comment.is_empty()) {
		for (const String &line : p_comment.split("\n", true)) {
			lines.push_back(";" + line);
		}
	}
	sections.write[index].comments = lines;
	_changed();
}

String DotIniFile::get_section_comment(const String &p_section) const {
	const int index = _find_section(p_section);
	if (index < 0) {
		return String();
	}
	String out;
	for (const String &line : sections[index].comments) {
		out += (out.is_empty() ? "" : "\n") + line.substr(1);
	}
	return out;
}

void DotIniFile::set_key_comment(const String &p_section, const String &p_key, const String &p_comment) {
	if (!_can_modify()) {
		return;
	}
	const int index = _find_section(p_section);
	ERR_FAIL_COND_MSG(index < 0 || _find_key(sections[index], p_key) < 0, vformat("DotIniFile: '%s/%s' does not exist.", p_section, p_key));
	Vector<String> lines;
	if (!p_comment.is_empty()) {
		for (const String &line : p_comment.split("\n", true)) {
			lines.push_back(";" + line);
		}
	}
	Section &section = sections.write[index];
	section.entries.write[_find_key(section, p_key)].comments = lines;
	_changed();
}

String DotIniFile::get_key_comment(const String &p_section, const String &p_key) const {
	const int index = _find_section(p_section);
	if (index < 0) {
		return String();
	}
	const int key_index = _find_key(sections[index], p_key);
	if (key_index < 0) {
		return String();
	}
	String out;
	for (const String &line : sections[index].entries[key_index].comments) {
		out += (out.is_empty() ? "" : "\n") + line.substr(1);
	}
	return out;
}

void DotIniFile::add_macro(const String &p_name, const String &p_value) {
	macros[p_name] = p_value;
}

String DotIniFile::get_macro(const String &p_name) const {
	const HashMap<String, String>::ConstIterator it = macros.find(p_name);
	return it ? it->value : String();
}

void DotIniFile::add_type_constraint(const String &p_section, const String &p_key, Variant::Type p_type) {
	constraints[_constraint_id(p_section, p_key)] = (int)p_type;
}

void DotIniFile::remove_type_constraint(const String &p_section, const String &p_key) {
	constraints.erase(_constraint_id(p_section, p_key));
}

void DotIniFile::set_autosave(bool p_enabled) {
	autosave = p_enabled;
}

bool DotIniFile::is_autosave_enabled() const {
	return autosave;
}

void DotIniFile::set_read_only(bool p_read_only) {
	read_only = p_read_only;
}

bool DotIniFile::is_read_only() const {
	return read_only;
}

void DotIniFile::set_default_padding(const String &p_pre_key, const String &p_post_key, const String &p_pre_val, const String &p_post_val) {
	pad_pre_key = p_pre_key;
	pad_post_key = p_post_key;
	pad_pre_val = p_pre_val;
	pad_post_val = p_post_val;
}

Ref<DotIniFile> DotIniFile::clone() const {
	Ref<DotIniFile> copy;
	copy.instantiate();
	copy->sections = sections;
	copy->footer = footer;
	copy->macros = macros;
	copy->constraints = constraints;
	copy->path = path;
	copy->loaded_modified_time = loaded_modified_time;
	copy->autosave = autosave;
	copy->read_only = read_only;
	copy->pad_pre_key = pad_pre_key;
	copy->pad_post_key = pad_post_key;
	copy->pad_pre_val = pad_pre_val;
	copy->pad_post_val = pad_post_val;
	for (const Ref<DotIniFile> &child : includes) {
		copy->includes.push_back(child->clone());
	}
	return copy;
}

void DotIniFile::merge_with(const Ref<DotIniFile> &p_other, bool p_overwrite) {
	if (!_can_modify()) {
		return;
	}
	ERR_FAIL_COND(p_other.is_null());
	if (p_other.ptr() == this) {
		return;
	}
	Vector<Section> copy = p_other->sections;
	_merge_sections(copy, p_overwrite);
	for (const KeyValue<String, String> &macro : p_other->macros) {
		if (p_overwrite || !macros.has(macro.key)) {
			macros[macro.key] = macro.value;
		}
	}
	_changed();
}

TypedArray<DotIniFile> DotIniFile::get_included_files() const {
	TypedArray<DotIniFile> out;
	for (const Ref<DotIniFile> &child : includes) {
		out.push_back(child);
	}
	return out;
}

Dictionary DotIniFile::to_dictionary() const {
	Dictionary out;
	for (const String &name : get_sections()) {
		out[name] = get_section_as_dict(name);
	}
	return out;
}

void DotIniFile::from_dictionary(const Dictionary &p_dict) {
	if (!_can_modify()) {
		return;
	}
	const Array names = p_dict.keys();
	for (int i = 0; i < names.size(); i++) {
		if (p_dict[names[i]].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary section = p_dict[names[i]];
		const Array keys = section.keys();
		for (int j = 0; j < keys.size(); j++) {
			set_value(String(names[i]), String(keys[j]), section[keys[j]]);
		}
	}
}

Ref<ConfigFile> DotIniFile::to_config_file() const {
	Ref<ConfigFile> config;
	config.instantiate();
	for (const String &name : get_sections()) {
		for (const String &key : get_section_keys(name)) {
			Variant value;
			if (_lookup(name, key, value)) {
				config->set_value(name, key, value);
			}
		}
	}
	return config;
}

void DotIniFile::from_config_file(const Ref<ConfigFile> &p_config) {
	ERR_FAIL_COND(p_config.is_null());
	for (const String &name : p_config->get_sections()) {
		for (const String &key : p_config->get_section_keys(name)) {
			set_value(name, key, p_config->get_value(name, key));
		}
	}
}

void DotIniFile::_bind_methods() {
	ClassDB::bind_static_method("DotIniFile", D_METHOD("get_global_fallback"), &DotIniFile::get_global_fallback);
	ClassDB::bind_static_method("DotIniFile", D_METHOD("set_global_fallback", "fallback"), &DotIniFile::set_global_fallback);

	ClassDB::bind_method(D_METHOD("load", "path", "append"), &DotIniFile::load, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("load_encrypted", "path", "key", "append"), &DotIniFile::load_encrypted, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("load_encrypted_pass", "path", "pass", "append"), &DotIniFile::load_encrypted_pass, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("load_from_string", "string", "append"), &DotIniFile::load_from_string, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("load_from_buffer", "buffer", "append"), &DotIniFile::load_from_buffer, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("load_from_base64", "base64", "append"), &DotIniFile::load_from_base64, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("save", "path"), &DotIniFile::save, DEFVAL(""));
	ClassDB::bind_method(D_METHOD("save_all"), &DotIniFile::save_all);
	ClassDB::bind_method(D_METHOD("save_encrypted", "path", "key"), &DotIniFile::save_encrypted);
	ClassDB::bind_method(D_METHOD("save_encrypted_pass", "path", "pass"), &DotIniFile::save_encrypted_pass);
	ClassDB::bind_method(D_METHOD("save_to_string"), &DotIniFile::save_to_string);
	ClassDB::bind_method(D_METHOD("save_to_buffer"), &DotIniFile::save_to_buffer);
	ClassDB::bind_method(D_METHOD("save_to_base64"), &DotIniFile::save_to_base64);
	ClassDB::bind_method(D_METHOD("check_for_updates"), &DotIniFile::check_for_updates);

	ClassDB::bind_method(D_METHOD("set_value", "section", "key", "value"), &DotIniFile::set_value);
	ClassDB::bind_method(D_METHOD("set_value_b64", "section", "key", "utf8_string"), &DotIniFile::set_value_b64);
	ClassDB::bind_method(D_METHOD("append_value", "section", "key", "value"), &DotIniFile::append_value);
	ClassDB::bind_method(D_METHOD("ensure_value", "section", "key", "default_value"), &DotIniFile::ensure_value);
	ClassDB::bind_method(D_METHOD("get_value", "section", "key", "default", "interpolate"), &DotIniFile::get_value, DEFVAL(Variant()), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_value_array", "section", "key", "interpolate"), &DotIniFile::get_value_array, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_value_b64", "section", "key", "default"), &DotIniFile::get_value_b64, DEFVAL(""));
	ClassDB::bind_method(D_METHOD("get_value_bool", "section", "key", "default", "interpolate"), &DotIniFile::get_value_bool, DEFVAL(false), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_value_float", "section", "key", "default", "interpolate"), &DotIniFile::get_value_float, DEFVAL(0.0), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_value_int", "section", "key", "default", "interpolate"), &DotIniFile::get_value_int, DEFVAL(0), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_value_raw", "section", "key", "default"), &DotIniFile::get_value_raw, DEFVAL(""));
	ClassDB::bind_method(D_METHOD("get_value_string", "section", "key", "default", "interpolate"), &DotIniFile::get_value_string, DEFVAL(""), DEFVAL(true));

	ClassDB::bind_method(D_METHOD("has_section", "section"), &DotIniFile::has_section);
	ClassDB::bind_method(D_METHOD("has_section_key", "section", "key"), &DotIniFile::has_section_key);
	ClassDB::bind_method(D_METHOD("get_sections"), &DotIniFile::get_sections);
	ClassDB::bind_method(D_METHOD("get_section_keys", "section"), &DotIniFile::get_section_keys);
	ClassDB::bind_method(D_METHOD("get_keys_matching", "section", "match_pattern"), &DotIniFile::get_keys_matching);
	ClassDB::bind_method(D_METHOD("get_section_as_dict", "section"), &DotIniFile::get_section_as_dict);
	ClassDB::bind_method(D_METHOD("clear"), &DotIniFile::clear);
	ClassDB::bind_method(D_METHOD("clear_section", "section"), &DotIniFile::clear_section);
	ClassDB::bind_method(D_METHOD("erase_section", "section"), &DotIniFile::erase_section);
	ClassDB::bind_method(D_METHOD("erase_section_key", "section", "key"), &DotIniFile::erase_section_key);
	ClassDB::bind_method(D_METHOD("rename_key", "section", "old_key", "new_key"), &DotIniFile::rename_key);
	ClassDB::bind_method(D_METHOD("rename_section", "old_section", "new_section"), &DotIniFile::rename_section);
	ClassDB::bind_method(D_METHOD("sort_section_keys", "section", "ascending"), &DotIniFile::sort_section_keys, DEFVAL(true));

	ClassDB::bind_method(D_METHOD("set_section_comment", "section", "comment"), &DotIniFile::set_section_comment);
	ClassDB::bind_method(D_METHOD("get_section_comment", "section"), &DotIniFile::get_section_comment);
	ClassDB::bind_method(D_METHOD("set_key_comment", "section", "key", "comment"), &DotIniFile::set_key_comment);
	ClassDB::bind_method(D_METHOD("get_key_comment", "section", "key"), &DotIniFile::get_key_comment);

	ClassDB::bind_method(D_METHOD("add_macro", "name", "value"), &DotIniFile::add_macro);
	ClassDB::bind_method(D_METHOD("get_macro", "name"), &DotIniFile::get_macro);
	ClassDB::bind_method(D_METHOD("add_type_constraint", "section", "key", "type"), &DotIniFile::add_type_constraint);
	ClassDB::bind_method(D_METHOD("remove_type_constraint", "section", "key"), &DotIniFile::remove_type_constraint);

	ClassDB::bind_method(D_METHOD("set_autosave", "enabled"), &DotIniFile::set_autosave);
	ClassDB::bind_method(D_METHOD("is_autosave_enabled"), &DotIniFile::is_autosave_enabled);
	ClassDB::bind_method(D_METHOD("set_read_only", "read_only"), &DotIniFile::set_read_only);
	ClassDB::bind_method(D_METHOD("is_read_only"), &DotIniFile::is_read_only);
	ClassDB::bind_method(D_METHOD("set_default_padding", "pre_key", "post_key", "pre_val", "post_val"), &DotIniFile::set_default_padding);

	ClassDB::bind_method(D_METHOD("clone"), &DotIniFile::clone);
	ClassDB::bind_method(D_METHOD("merge_with", "other", "overwrite"), &DotIniFile::merge_with, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_included_files"), &DotIniFile::get_included_files);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &DotIniFile::to_dictionary);
	ClassDB::bind_method(D_METHOD("from_dictionary", "dict"), &DotIniFile::from_dictionary);
	ClassDB::bind_method(D_METHOD("to_config_file"), &DotIniFile::to_config_file);
	ClassDB::bind_method(D_METHOD("from_config_file", "config"), &DotIniFile::from_config_file);

	ADD_SIGNAL(MethodInfo("file_reloaded"));
	ADD_SIGNAL(MethodInfo("section_erased", PropertyInfo(Variant::STRING, "section")));
	ADD_SIGNAL(MethodInfo("value_changed", PropertyInfo(Variant::STRING, "section"), PropertyInfo(Variant::STRING, "key"), PropertyInfo(Variant::NIL, "new_value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
}
