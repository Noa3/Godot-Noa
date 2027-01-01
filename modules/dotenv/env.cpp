/**************************************************************************/
/*  env.cpp                                                               */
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

#include "env.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/string/regex.h"

ENV *ENV::singleton = nullptr;

namespace {

// Files above this size are refused, a ".env" file is never that large.
constexpr int64_t MAX_FILE_BYTES = 16 * 1024 * 1024;

bool _is_blank(char32_t p_char) {
	return p_char == ' ' || p_char == '\t';
}

bool _is_line_end(char32_t p_char) {
	return p_char == '\n' || p_char == '\r';
}

bool _is_key_char(char32_t p_char) {
	return (p_char >= 'a' && p_char <= 'z') || (p_char >= 'A' && p_char <= 'Z') || (p_char >= '0' && p_char <= '9') || p_char == '_' || p_char == '.' || p_char == '-';
}

bool _is_valid_key(const String &p_key) {
	if (p_key.is_empty()) {
		return false;
	}
	for (int i = 0; i < p_key.length(); i++) {
		if (!_is_key_char(p_key[i])) {
			return false;
		}
	}
	return true;
}

bool _is_identifier_start(char32_t p_char) {
	return (p_char >= 'a' && p_char <= 'z') || (p_char >= 'A' && p_char <= 'Z') || p_char == '_';
}

bool _is_identifier_char(char32_t p_char) {
	return _is_identifier_start(p_char) || (p_char >= '0' && p_char <= '9');
}

String _quote_if_needed(const String &p_value) {
	bool quote = false;
	if (!p_value.is_empty() && (_is_blank(p_value[0]) || _is_blank(p_value[p_value.length() - 1]))) {
		quote = true;
	}
	for (int i = 0; i < p_value.length() && !quote; i++) {
		const char32_t c = p_value[i];
		quote = _is_blank(c) || _is_line_end(c) || c == '#' || c == '"' || c == '\'' || c == '`' || c == '\\';
	}
	if (!quote) {
		return p_value;
	}
	String out = "\"";
	for (int i = 0; i < p_value.length(); i++) {
		const char32_t c = p_value[i];
		switch (c) {
			case '\\':
				out += "\\\\";
				break;
			case '"':
				out += "\\\"";
				break;
			case '\n':
				out += "\\n";
				break;
			case '\r':
				out += "\\r";
				break;
			case '\t':
				out += "\\t";
				break;
			default:
				out += c;
				break;
		}
	}
	return out + "\"";
}

Vector<String> _lower_terms(const TypedArray<String> &p_terms) {
	Vector<String> out;
	for (int i = 0; i < p_terms.size(); i++) {
		out.push_back(String(p_terms[i]).strip_edges().to_lower());
	}
	return out;
}

// Reads "1, 2, 3", "(1, 2, 3)" or "[1,2,3]" into exactly p_count numbers.
bool _parse_numbers(const String &p_text, int p_count, double *r_values) {
	String text = p_text.strip_edges();
	if (text.length() >= 2 && ((text.begins_with("(") && text.ends_with(")")) || (text.begins_with("[") && text.ends_with("]")))) {
		text = text.substr(1, text.length() - 2);
	}
	const Vector<String> parts = text.split(",", true);
	if (parts.size() != p_count) {
		return false;
	}
	for (int i = 0; i < p_count; i++) {
		const String part = parts[i].strip_edges();
		if (!part.is_valid_float()) {
			return false;
		}
		r_values[i] = part.to_float();
	}
	return true;
}

} //namespace

void ENV::_debug_print(const String &p_message) const {
	if (debug) {
		print_line("[ENV] " + p_message);
	}
}

Dictionary ENV::parse_text(const String &p_text) {
	Dictionary result;
	const int length = p_text.length();
	const char32_t *text = p_text.get_data();
	int i = 0;
	if (length > 0 && text[0] == 0xFEFF) {
		i = 1; // byte order mark
	}
	while (i < length) {
		while (i < length && _is_blank(text[i])) {
			i++;
		}
		if (i >= length) {
			break;
		}
		const int line_start = i;
		auto skip_line = [&](int p_from) {
			int j = p_from;
			while (j < length && !_is_line_end(text[j])) {
				j++;
			}
			return j;
		};
		if (_is_line_end(text[i])) {
			i++;
			continue;
		}
		if (text[i] == '#') {
			i = skip_line(i);
			continue;
		}
		// optional "export " prefix
		if (i + 7 <= length && String(p_text.substr(i, 6)) == "export" && _is_blank(text[i + 6])) {
			i += 7;
			while (i < length && _is_blank(text[i])) {
				i++;
			}
		}
		const int key_start = i;
		while (i < length && text[i] != '=' && !_is_line_end(text[i])) {
			i++;
		}
		if (i >= length || text[i] != '=') {
			i = skip_line(line_start); // no assignment on this line
			continue;
		}
		const String key = p_text.substr(key_start, i - key_start).strip_edges();
		i++; // past '='
		const int after_equals = i;
		if (!_is_valid_key(key)) {
			i = skip_line(line_start);
			continue;
		}
		while (i < length && _is_blank(text[i])) {
			i++;
		}
		String value;
		if (i < length && (text[i] == '"' || text[i] == '\'' || text[i] == '`')) {
			const char32_t quote = text[i];
			i++;
			bool closed = false;
			while (i < length) {
				const char32_t c = text[i];
				if (c == quote) {
					closed = true;
					i++;
					break;
				}
				if (quote == '"' && c == '\\' && i + 1 < length) {
					const char32_t next = text[i + 1];
					switch (next) {
						case 'n':
							value += '\n';
							break;
						case 'r':
							value += '\r';
							break;
						case 't':
							value += '\t';
							break;
						case '"':
						case '\\':
						case '$':
							value += next;
							break;
						default:
							value += c;
							value += next;
							break;
					}
					i += 2;
					continue;
				}
				value += c;
				i++;
			}
			if (!closed) {
				// An unterminated quote drops this assignment and goes on with the next line.
				i = skip_line(line_start);
				continue;
			}
			i = skip_line(i); // a comment or junk after the closing quote
		} else {
			const int value_start = i;
			const bool spaced = value_start > after_equals;
			i = skip_line(i);
			String raw = p_text.substr(value_start, i - value_start);
			for (int j = 0; j < raw.length(); j++) {
				if (raw[j] == '#' && ((j == 0 && spaced) || (j > 0 && _is_blank(raw[j - 1])))) {
					raw = raw.substr(0, j);
					break;
				}
			}
			value = raw.strip_edges();
		}
		result[key] = value;
	}
	return result;
}

String ENV::serialize(const Dictionary &p_values) {
	String out;
	const Array keys = p_values.keys();
	for (int i = 0; i < keys.size(); i++) {
		out += String(keys[i]) + "=" + _quote_if_needed(String(p_values[keys[i]])) + "\n";
	}
	return out;
}

bool ENV::_lookup(const String &p_key, Variant &r_value) const {
	if (p_key.is_empty()) {
		return false;
	}
	Callable custom;
	bool os_first = false;
	{
		MutexLock lock(mutex);
		custom = resolver;
		os_first = prioritize_os;
	}
	if (custom.is_valid()) {
		Variant arg = p_key;
		const Variant *args[1] = { &arg };
		Variant result;
		Callable::CallError error;
		custom.callp(args, 1, result, error);
		if (error.error == Callable::CallError::CALL_OK && result.get_type() != Variant::NIL) {
			r_value = result;
			return true;
		}
	}
	auto from_cache = [&]() {
		MutexLock lock(mutex);
		if (cache.has(p_key)) {
			r_value = cache[p_key];
			return true;
		}
		return false;
	};
	auto from_os = [&]() {
		OS *os = OS::get_singleton();
		if (os && os->has_environment(p_key)) {
			r_value = os->get_environment(p_key);
			return true;
		}
		return false;
	};
	return os_first ? (from_os() || from_cache()) : (from_cache() || from_os());
}

Dictionary ENV::_read_file(const String &p_file, bool &r_ok) const {
	r_ok = false;
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::READ, &err);
	if (err != OK || file.is_null()) {
		_debug_print(vformat("cannot open '%s'", p_file));
		return Dictionary();
	}
	if (file->get_length() > MAX_FILE_BYTES) {
		_debug_print(vformat("'%s' is too large", p_file));
		return Dictionary();
	}
	r_ok = true;
	return parse_text(file->get_as_text());
}

Dictionary ENV::_apply(const Dictionary &p_values, bool p_override, Vector<Pair<String, String>> &r_updates) {
	Dictionary applied;
	MutexLock lock(mutex);
	const Array keys = p_values.keys();
	for (int i = 0; i < keys.size(); i++) {
		const String key = keys[i];
		if (key.is_empty() || (!p_override && cache.has(key))) {
			continue;
		}
		cache[key] = p_values[keys[i]];
		applied[key] = p_values[keys[i]];
		r_updates.push_back(Pair<String, String>(key, String(p_values[keys[i]])));
	}
	return applied;
}

void ENV::_emit_updates(const Vector<Pair<String, String>> &p_updates) {
	for (const Pair<String, String> &update : p_updates) {
		emit_signal(SNAME("updated"), update.first, update.second);
	}
}

Dictionary ENV::config(const String &p_file, bool p_override) {
	return load_env_file(p_file, p_override);
}

Dictionary ENV::load_env_file(const String &p_file, bool p_override) {
	bool ok = false;
	const Dictionary parsed = _read_file(p_file, ok);
	if (!ok) {
		return Dictionary();
	}
	Vector<Pair<String, String>> updates;
	_apply(parsed, p_override, updates);
	{
		MutexLock lock(mutex);
		if (!loaded_files.has(p_file)) {
			loaded_files.push_back(p_file);
		}
	}
	_emit_updates(updates);
	emit_signal(SNAME("file_loaded"), p_file, parsed);
	return parsed;
}

void ENV::auto_config(const String &p_dir, const String &p_mode) {
	Vector<String> names;
	names.push_back(".env");
	names.push_back(".env.local");
	if (!p_mode.is_empty()) {
		names.push_back(".env." + p_mode);
		names.push_back(".env." + p_mode + ".local");
	}
	for (const String &name : names) {
		const String path = p_dir.is_empty() ? name : p_dir.path_join(name);
		if (FileAccess::exists(path)) {
			load_env_file(path, true);
		}
	}
}

Dictionary ENV::refresh(bool p_override) {
	Vector<String> files;
	{
		MutexLock lock(mutex);
		files = loaded_files;
	}
	Vector<Pair<String, String>> updates;
	for (const String &file : files) {
		bool ok = false;
		const Dictionary parsed = _read_file(file, ok);
		if (ok) {
			_apply(parsed, p_override, updates);
		}
	}
	_emit_updates(updates);
	const Dictionary snapshot = get_all_env();
	emit_signal(SNAME("refreshed"), snapshot);
	return snapshot;
}

Dictionary ENV::get_envs_from_file(const String &p_file) {
	bool ok = false;
	return _read_file(p_file, ok);
}

Dictionary ENV::parse(const String &p_data) {
	return parse_text(p_data);
}

Dictionary ENV::parse_buffer(const PackedByteArray &p_data) {
	if (p_data.is_empty()) {
		return Dictionary();
	}
	String text;
	text.append_utf8((const char *)p_data.ptr(), p_data.size());
	return parse_text(text);
}

Dictionary ENV::populate(const Dictionary &p_env, bool p_override) {
	Vector<Pair<String, String>> updates;
	const Dictionary applied = _apply(p_env, p_override, updates);
	_emit_updates(updates);
	return applied;
}

TypedArray<String> ENV::get_env_files() const {
	MutexLock lock(mutex);
	TypedArray<String> out;
	for (const String &file : loaded_files) {
		out.push_back(file);
	}
	return out;
}

bool ENV::has_env_file(const String &p_file) const {
	MutexLock lock(mutex);
	return loaded_files.has(p_file);
}

Variant ENV::get_env(const String &p_key, const Variant &p_default) const {
	Variant value;
	return _lookup(p_key, value) ? value : p_default;
}

bool ENV::has_env(const String &p_key) const {
	Variant value;
	return _lookup(p_key, value);
}

void ENV::set_env(const String &p_key, const Variant &p_value) {
	ERR_FAIL_COND_MSG(p_key.is_empty(), "ENV: the key must not be empty.");
	{
		MutexLock lock(mutex);
		cache[p_key] = p_value;
	}
	emit_signal(SNAME("updated"), p_key, String(p_value));
}

void ENV::remove_env(const String &p_key) {
	MutexLock lock(mutex);
	cache.erase(p_key);
}

void ENV::clear() {
	{
		MutexLock lock(mutex);
		cache.clear();
		loaded_files.clear();
	}
	emit_signal(SNAME("cleared"));
}

Dictionary ENV::get_all_env() const {
	MutexLock lock(mutex);
	return cache.duplicate();
}

Dictionary ENV::get_env_group(const String &p_prefix) const {
	Dictionary out;
	MutexLock lock(mutex);
	const Array keys = cache.keys();
	for (int i = 0; i < keys.size(); i++) {
		if (String(keys[i]).begins_with(p_prefix)) {
			out[keys[i]] = cache[keys[i]];
		}
	}
	return out;
}

Dictionary ENV::get_envs_matching(const String &p_pattern) const {
	Dictionary out;
	Ref<RegEx> regex;
	regex.instantiate();
	if (regex->compile(p_pattern) != OK) {
		ERR_PRINT(vformat("ENV: invalid pattern '%s'.", p_pattern));
		return out;
	}
	MutexLock lock(mutex);
	const Array keys = cache.keys();
	for (int i = 0; i < keys.size(); i++) {
		if (regex->search(String(keys[i])).is_valid()) {
			out[keys[i]] = cache[keys[i]];
		}
	}
	return out;
}

TypedArray<String> ENV::get_missing_envs(const TypedArray<String> &p_keys) const {
	TypedArray<String> missing;
	for (int i = 0; i < p_keys.size(); i++) {
		if (!has_env(p_keys[i])) {
			missing.push_back(p_keys[i]);
		}
	}
	return missing;
}

bool ENV::require_envs(const TypedArray<String> &p_keys) const {
	const TypedArray<String> missing = get_missing_envs(p_keys);
	if (!missing.is_empty()) {
		_debug_print(vformat("missing %d required variable(s)", missing.size()));
	}
	return missing.is_empty();
}

bool ENV::get_env_bool(const String &p_key, bool p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::BOOL) {
		return value;
	}
	const String text = String(value).strip_edges().to_lower();
	MutexLock lock(mutex);
	if (true_terms.has(text)) {
		return true;
	}
	if (false_terms.has(text)) {
		return false;
	}
	return p_default;
}

int64_t ENV::get_env_int(const String &p_key, int64_t p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::INT) {
		return value;
	}
	if (value.get_type() == Variant::FLOAT) {
		const double number = value;
		return (Math::is_finite(number) && number == Math::floor(number)) ? (int64_t)number : p_default;
	}
	if (value.get_type() == Variant::BOOL) {
		return bool(value) ? 1 : 0;
	}
	const String text = String(value).strip_edges();
	return text.is_valid_int() ? text.to_int() : p_default;
}

double ENV::get_env_float(const String &p_key, double p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::INT || value.get_type() == Variant::FLOAT) {
		return value;
	}
	const String text = String(value).strip_edges();
	return text.is_valid_float() ? text.to_float() : p_default;
}

TypedArray<String> ENV::get_env_array(const String &p_key, const TypedArray<String> &p_default, const String &p_delimiter) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	TypedArray<String> out;
	if (value.get_type() == Variant::ARRAY || value.get_type() == Variant::PACKED_STRING_ARRAY) {
		const Array source = value;
		for (int i = 0; i < source.size(); i++) {
			out.push_back(String(source[i]));
		}
		return out;
	}
	const String text = String(value);
	if (p_delimiter.is_empty()) {
		if (!text.strip_edges().is_empty()) {
			out.push_back(text.strip_edges());
		}
		return out;
	}
	const Vector<String> parts = text.split(p_delimiter, false);
	for (const String &part : parts) {
		const String item = part.strip_edges();
		if (!item.is_empty()) {
			out.push_back(item);
		}
	}
	return out;
}

Dictionary ENV::get_env_dict(const String &p_key, const Dictionary &p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::DICTIONARY) {
		return value;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(String(value)) == OK && json->get_data().get_type() == Variant::DICTIONARY) {
		return json->get_data();
	}
	return p_default;
}

Color ENV::get_env_color(const String &p_key, const Color &p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::COLOR) {
		return value;
	}
	const String text = String(value).strip_edges();
	if (text.is_empty()) {
		return p_default;
	}
	if (text.contains(",")) {
		double numbers[4] = { 0, 0, 0, 1 };
		if (_parse_numbers(text, 3, numbers) || _parse_numbers(text, 4, numbers)) {
			return Color(numbers[0], numbers[1], numbers[2], numbers[3]);
		}
		return p_default;
	}
	if (Color::html_is_valid(text)) {
		return Color::html(text);
	}
	return Color::named(text, p_default);
}

Vector2 ENV::get_env_vector2(const String &p_key, const Vector2 &p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::VECTOR2) {
		return value;
	}
	double n[2];
	return _parse_numbers(String(value), 2, n) ? Vector2(n[0], n[1]) : p_default;
}

Vector3 ENV::get_env_vector3(const String &p_key, const Vector3 &p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::VECTOR3) {
		return value;
	}
	double n[3];
	return _parse_numbers(String(value), 3, n) ? Vector3(n[0], n[1], n[2]) : p_default;
}

Vector4 ENV::get_env_vector4(const String &p_key, const Vector4 &p_default) const {
	Variant value;
	if (!_lookup(p_key, value)) {
		return p_default;
	}
	if (value.get_type() == Variant::VECTOR4) {
		return value;
	}
	double n[4];
	return _parse_numbers(String(value), 4, n) ? Vector4(n[0], n[1], n[2], n[3]) : p_default;
}

void ENV::set_bool_whitelist(const TypedArray<String> &p_true_terms, const TypedArray<String> &p_false_terms) {
	MutexLock lock(mutex);
	true_terms = _lower_terms(p_true_terms);
	false_terms = _lower_terms(p_false_terms);
}

void ENV::set_prioritize_os_env(bool p_prioritize) {
	MutexLock lock(mutex);
	prioritize_os = p_prioritize;
}

bool ENV::get_prioritize_os_env() const {
	MutexLock lock(mutex);
	return prioritize_os;
}

void ENV::set_resolver(const Callable &p_callable) {
	MutexLock lock(mutex);
	resolver = p_callable;
}

void ENV::set_debug(bool p_debug) {
	debug = p_debug;
}

bool ENV::get_debug() const {
	return debug;
}

String ENV::expand_string(const String &p_text) const {
	const int length = p_text.length();
	const char32_t *text = p_text.get_data();
	String out;
	int i = 0;
	while (i < length) {
		const char32_t c = text[i];
		if (c == '\\' && i + 1 < length && text[i + 1] == '$') {
			out += '$';
			i += 2;
			continue;
		}
		if (c == '$' && i + 1 < length) {
			if (text[i + 1] == '{') {
				int close = i + 2;
				while (close < length && text[close] != '}') {
					close++;
				}
				if (close < length) {
					const String inner = p_text.substr(i + 2, close - i - 2);
					const int split = inner.find(":-");
					const String name = (split >= 0 ? inner.left(split) : inner).strip_edges();
					Variant value;
					const bool found = _lookup(name, value) && !(split >= 0 && String(value).is_empty());
					if (found) {
						out += String(value);
					} else if (split >= 0) {
						out += inner.substr(split + 2);
					}
					i = close + 1;
					continue;
				}
			} else if (_is_identifier_start(text[i + 1])) {
				int end = i + 1;
				while (end < length && _is_identifier_char(text[end])) {
					end++;
				}
				Variant value;
				if (_lookup(p_text.substr(i + 1, end - i - 1), value)) {
					out += String(value);
				}
				i = end;
				continue;
			}
		}
		out += c;
		i++;
	}
	return out;
}

void ENV::save(const String &p_file) const {
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::WRITE, &err);
	ERR_FAIL_COND_MSG(err != OK || file.is_null(), vformat("ENV: cannot write '%s'.", p_file));
	file->store_string(serialize(get_all_env()));
}

void ENV::export_json(const String &p_file) const {
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::WRITE, &err);
	ERR_FAIL_COND_MSG(err != OK || file.is_null(), vformat("ENV: cannot write '%s'.", p_file));
	Dictionary strings;
	const Dictionary all = get_all_env();
	const Array keys = all.keys();
	for (int i = 0; i < keys.size(); i++) {
		strings[keys[i]] = String(all[keys[i]]);
	}
	file->store_string(JSON::stringify(strings, "\t"));
}

void ENV::generate_example(const String &p_file) const {
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::WRITE, &err);
	ERR_FAIL_COND_MSG(err != OK || file.is_null(), vformat("ENV: cannot write '%s'.", p_file));
	const Array keys = get_all_env().keys();
	String out;
	for (int i = 0; i < keys.size(); i++) {
		out += String(keys[i]) + "=\n";
	}
	file->store_string(out);
}

void ENV::push_to_os_env() const {
	OS *os = OS::get_singleton();
	ERR_FAIL_NULL(os);
	const Dictionary all = get_all_env();
	const Array keys = all.keys();
	for (int i = 0; i < keys.size(); i++) {
		os->set_environment(String(keys[i]), String(all[keys[i]]));
	}
}

void ENV::bind_env(Object *p_node, const Dictionary &p_property_map) const {
	ERR_FAIL_NULL_MSG(p_node, "ENV: bind_env needs an object.");
	const Array keys = p_property_map.keys();
	for (int i = 0; i < keys.size(); i++) {
		const String key = keys[i];
		const Variant target = p_property_map[keys[i]];
		if (target.get_type() != Variant::STRING && target.get_type() != Variant::STRING_NAME) {
			continue;
		}
		const String property = target;
		if (!has_env(key)) {
			continue;
		}
		bool valid = false;
		const Variant current = p_node->get(property, &valid);
		if (!valid) {
			_debug_print(vformat("'%s' has no property '%s'", p_node->get_class(), property));
			continue;
		}
		Variant value;
		switch (current.get_type()) {
			case Variant::BOOL:
				value = get_env_bool(key, current);
				break;
			case Variant::INT:
				value = get_env_int(key, current);
				break;
			case Variant::FLOAT:
				value = get_env_float(key, current);
				break;
			case Variant::STRING:
			case Variant::STRING_NAME:
				value = String(get_env(key));
				break;
			case Variant::COLOR:
				value = get_env_color(key, current);
				break;
			case Variant::VECTOR2:
				value = get_env_vector2(key, current);
				break;
			case Variant::VECTOR3:
				value = get_env_vector3(key, current);
				break;
			case Variant::VECTOR4:
				value = get_env_vector4(key, current);
				break;
			case Variant::DICTIONARY:
				value = get_env_dict(key, current);
				break;
			case Variant::ARRAY:
				value = get_env_array(key, TypedArray<String>(), ",");
				break;
			default:
				value = get_env(key);
				break;
		}
		p_node->set(property, value);
	}
}

void ENV::_bind_methods() {
	ClassDB::bind_method(D_METHOD("config", "file", "override"), &ENV::config, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("load_env_file", "file", "override"), &ENV::load_env_file, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("auto_config", "dir", "mode"), &ENV::auto_config, DEFVAL("res://"), DEFVAL(""));
	ClassDB::bind_method(D_METHOD("refresh", "override"), &ENV::refresh, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("get_envs_from_file", "file"), &ENV::get_envs_from_file);
	ClassDB::bind_method(D_METHOD("parse", "data"), &ENV::parse);
	ClassDB::bind_method(D_METHOD("parse_buffer", "data"), &ENV::parse_buffer);
	ClassDB::bind_method(D_METHOD("populate", "env", "override"), &ENV::populate, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("get_env_files"), &ENV::get_env_files);
	ClassDB::bind_method(D_METHOD("has_env_file", "file"), &ENV::has_env_file);

	ClassDB::bind_method(D_METHOD("get_env", "key", "default"), &ENV::get_env, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("has_env", "key"), &ENV::has_env);
	ClassDB::bind_method(D_METHOD("set_env", "key", "value"), &ENV::set_env);
	ClassDB::bind_method(D_METHOD("remove_env", "key"), &ENV::remove_env);
	ClassDB::bind_method(D_METHOD("clear"), &ENV::clear);
	ClassDB::bind_method(D_METHOD("get_all_env"), &ENV::get_all_env);
	ClassDB::bind_method(D_METHOD("get_env_group", "prefix"), &ENV::get_env_group);
	ClassDB::bind_method(D_METHOD("get_envs_matching", "pattern"), &ENV::get_envs_matching);
	ClassDB::bind_method(D_METHOD("get_missing_envs", "keys"), &ENV::get_missing_envs);
	ClassDB::bind_method(D_METHOD("require_envs", "keys"), &ENV::require_envs);

	ClassDB::bind_method(D_METHOD("get_env_bool", "key", "default"), &ENV::get_env_bool, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("get_env_int", "key", "default"), &ENV::get_env_int, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_env_float", "key", "default"), &ENV::get_env_float, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("get_env_array", "key", "default", "delimiter"), &ENV::get_env_array, DEFVAL(TypedArray<String>()), DEFVAL(","));
	ClassDB::bind_method(D_METHOD("get_env_dict", "key", "default"), &ENV::get_env_dict, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("get_env_color", "key", "default"), &ENV::get_env_color, DEFVAL(Color(0, 0, 0, 1)));
	ClassDB::bind_method(D_METHOD("get_env_vector2", "key", "default"), &ENV::get_env_vector2, DEFVAL(Vector2()));
	ClassDB::bind_method(D_METHOD("get_env_vector3", "key", "default"), &ENV::get_env_vector3, DEFVAL(Vector3()));
	ClassDB::bind_method(D_METHOD("get_env_vector4", "key", "default"), &ENV::get_env_vector4, DEFVAL(Vector4()));

	ClassDB::bind_method(D_METHOD("set_bool_whitelist", "true_terms", "false_terms"), &ENV::set_bool_whitelist);
	ClassDB::bind_method(D_METHOD("set_prioritize_os_env", "prioritize"), &ENV::set_prioritize_os_env);
	ClassDB::bind_method(D_METHOD("get_prioritize_os_env"), &ENV::get_prioritize_os_env);
	ClassDB::bind_method(D_METHOD("set_resolver", "callable"), &ENV::set_resolver);
	ClassDB::bind_method(D_METHOD("set_debug", "debug"), &ENV::set_debug);
	ClassDB::bind_method(D_METHOD("get_debug"), &ENV::get_debug);

	ClassDB::bind_method(D_METHOD("expand_string", "text"), &ENV::expand_string);
	ClassDB::bind_method(D_METHOD("save", "file"), &ENV::save);
	ClassDB::bind_method(D_METHOD("export_json", "file"), &ENV::export_json);
	ClassDB::bind_method(D_METHOD("generate_example", "file"), &ENV::generate_example);
	ClassDB::bind_method(D_METHOD("push_to_os_env"), &ENV::push_to_os_env);
	ClassDB::bind_method(D_METHOD("bind_env", "node", "property_map"), &ENV::bind_env);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "debug"), "set_debug", "get_debug");

	ADD_SIGNAL(MethodInfo("cleared"));
	ADD_SIGNAL(MethodInfo("file_loaded", PropertyInfo(Variant::STRING, "file"), PropertyInfo(Variant::DICTIONARY, "env")));
	ADD_SIGNAL(MethodInfo("refreshed", PropertyInfo(Variant::DICTIONARY, "env")));
	ADD_SIGNAL(MethodInfo("updated", PropertyInfo(Variant::STRING, "key"), PropertyInfo(Variant::STRING, "value")));
}

ENV::ENV() {
	singleton = this;
	true_terms.push_back("true");
	true_terms.push_back("1");
	true_terms.push_back("yes");
	true_terms.push_back("on");
	false_terms.push_back("false");
	false_terms.push_back("0");
	false_terms.push_back("no");
	false_terms.push_back("off");
}

ENV::~ENV() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
