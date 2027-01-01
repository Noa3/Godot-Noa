/**************************************************************************/
/*  dotcsv_parser.cpp                                                     */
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

#include "dotcsv_parser.h"

namespace {

inline bool _is_blank(int p_c) {
	return p_c == ' ' || p_c == '\t';
}

inline uint32_t _utf8_length(char32_t p_c) {
	return p_c < 0x80 ? 1 : (p_c < 0x800 ? 2 : (p_c < 0x10000 ? 3 : 4));
}

bool _to_bool(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::NIL:
			return false;
		case Variant::BOOL:
			return p_value;
		case Variant::INT:
			return int64_t(p_value) != 0;
		case Variant::FLOAT:
			return double(p_value) != 0.0;
		case Variant::STRING:
		case Variant::STRING_NAME: {
			const String s = String(p_value).strip_edges().to_lower();
			return !(s.is_empty() || s == "false" || s == "0" || s == "no" || s == "off");
		}
		default:
			return true;
	}
}

Vector<String> _to_string_list(const Variant &p_value) {
	Vector<String> out;
	if (p_value.get_type() == Variant::PACKED_STRING_ARRAY) {
		for (const String &s : PackedStringArray(p_value)) {
			out.push_back(s);
		}
	} else if (p_value.get_type() == Variant::ARRAY) {
		for (const Variant &v : Array(p_value)) {
			out.push_back(String(v));
		}
	} else if (p_value.get_type() == Variant::STRING || p_value.get_type() == Variant::STRING_NAME) {
		out.push_back(String(p_value));
	}
	return out;
}

} // namespace

DotCSVParseOptions DotCSVParseOptions::from_dictionary(const Dictionary &p_options) {
	DotCSVParseOptions result;
	if (p_options.has("trim_fields")) {
		result.trim_fields = _to_bool(p_options["trim_fields"]);
	}
	if (p_options.has("skip_empty_rows")) {
		result.skip_empty_rows = _to_bool(p_options["skip_empty_rows"]);
	}
	if (p_options.has("comment_prefixes")) {
		for (const String &prefix : _to_string_list(p_options["comment_prefixes"])) {
			if (!prefix.is_empty()) { // an empty prefix would match everything
				result.comment_prefixes.push_back(prefix);
			}
		}
	}
	if (p_options.has("row_length_mode")) {
		const Variant &mode = p_options["row_length_mode"];
		if (mode.get_type() == Variant::INT || mode.get_type() == Variant::FLOAT) {
			result.row_length_mode = CLAMP(int(double(mode)), int(DotCSVOptions::ROW_LENGTH_STRICT), int(DotCSVOptions::ROW_LENGTH_JAGGED));
		}
	}
	return result;
}

DotCSVValueOptions::DotCSVValueOptions() {
	null_values.push_back(String());
}

DotCSVValueOptions DotCSVValueOptions::from_dictionary(const Dictionary &p_options) {
	DotCSVValueOptions result;
	// A list that is given replaces the default one; the words true/false/null (see the importer) always work.
	if (p_options.has("null_values")) {
		result.null_values = _to_string_list(p_options["null_values"]);
	}
	if (p_options.has("true_values")) {
		result.true_values = _to_string_list(p_options["true_values"]);
	}
	if (p_options.has("false_values")) {
		result.false_values = _to_string_list(p_options["false_values"]);
	}
	return result;
}

bool DotCSVParser::parse_delimiter(const String &p_delimiter, char32_t &r_delimiter, String &r_message) {
	if (p_delimiter.length() != 1) {
		r_message = vformat("'%s' is not a valid delimiter. A delimiter must be exactly one character.", p_delimiter);
		return false;
	}
	const char32_t c = p_delimiter[0];
	if (c == '"' || c == '\n' || c == '\r') {
		r_message = "A delimiter must not be a quote or a line break.";
		return false;
	}
	r_delimiter = c;
	return true;
}

Error DotCSVParser::set_delimiter(const String &p_delimiter) {
	return parse_delimiter(p_delimiter, delimiter, message) ? OK : ERR_INVALID_PARAMETER;
}

void DotCSVParser::set_string(const String &p_text) {
	text = p_text;
	text_ptr = text.ptr();
	text_len = text.length();
	text_pos = 0;
	file.unref();
	lookahead = -2;
	at_start = true;
	consumed_bytes = 0;
	line = 1;
	expected_fields = -1;
}

void DotCSVParser::set_file(const Ref<FileAccess> &p_file) {
	text = String();
	text_ptr = nullptr;
	text_len = 0;
	text_pos = 0;
	file = p_file;
	block.resize(65536 + 4);
	block_pos = 0;
	block_len = 0;
	file_done = false;
	lookahead = -2;
	at_start = true;
	consumed_bytes = 0;
	line = 1;
	expected_fields = -1;
}

// One decoded character of the input, or -1 at its end.
int DotCSVParser::_read_raw() {
	if (file.is_null()) {
		return text_pos < text_len ? int(text_ptr[text_pos++]) : -1;
	}
	// Keep at least four bytes available so that a character is never cut by the end of the block.
	if (!file_done && block_len - block_pos < 4) {
		const int64_t keep = block_len - block_pos;
		if (keep > 0 && block_pos > 0) {
			memmove(block.ptrw(), block.ptr() + block_pos, keep);
		}
		block_pos = 0;
		block_len = keep;
		const int64_t got = file->get_buffer(block.ptrw() + block_len, 65536);
		block_len += got;
		if (got < 65536) {
			file_done = true;
		}
	}
	if (block_pos >= block_len) {
		return -1;
	}
	const uint8_t *p = block.ptr() + block_pos;
	const int64_t left = block_len - block_pos;
	const uint8_t b = p[0];
	int length = 1;
	uint32_t c = b;
	if (b >= 0xF0 && b < 0xF8) {
		length = 4;
		c = b & 0x07;
	} else if (b >= 0xE0) {
		length = 3;
		c = b & 0x0F;
	} else if (b >= 0xC0) {
		length = 2;
		c = b & 0x1F;
	} else if (b >= 0x80) {
		block_pos++; // a stray continuation byte
		return 0xFFFD;
	}
	if (length > left) {
		block_pos = block_len;
		return 0xFFFD; // the file ends inside a character
	}
	for (int i = 1; i < length; i++) {
		if ((p[i] & 0xC0) != 0x80) {
			block_pos += i;
			return 0xFFFD;
		}
		c = (c << 6) | (p[i] & 0x3F);
	}
	block_pos += length;
	return int(c);
}

int DotCSVParser::_peek() {
	if (lookahead == -2) {
		lookahead = _read_raw();
		if (at_start) {
			at_start = false;
			if (lookahead == 0xFEFF) { // a byte order mark is not data
				consumed_bytes += 3;
				lookahead = _read_raw();
			}
		}
	}
	return lookahead;
}

int DotCSVParser::_get() {
	const int c = _peek();
	if (c >= 0) {
		consumed_bytes += _utf8_length(char32_t(c));
	}
	lookahead = -2;
	return c;
}

Error DotCSVParser::_read_record(Vector<String> &r_fields, Vector<bool> &r_quoted) {
	r_fields.clear();
	r_quoted.clear();
	if (_peek() < 0) {
		return ERR_FILE_EOF;
	}
	while (true) {
		String field;
		bool quoted = false;
		String lead;
		while (_is_blank(_peek()) && _peek() != int(delimiter)) {
			lead += char32_t(_get());
		}
		if (_peek() == '"') {
			quoted = true;
			_get();
			while (true) {
				const int c = _get();
				if (c < 0) {
					message = vformat("A quoted field is not closed (line %d).", line);
					return ERR_PARSE_ERROR;
				}
				if (c == '"') {
					if (_peek() == '"') {
						_get();
						field += char32_t('"');
						continue;
					}
					break;
				}
				field += char32_t(c);
			}
			// Blanks between the closing quote and the delimiter are not data; other text is appended.
			while (_is_blank(_peek()) && _peek() != int(delimiter)) {
				_get();
			}
			while (true) {
				const int c = _peek();
				if (c < 0 || c == int(delimiter) || c == '\n' || c == '\r') {
					break;
				}
				field += char32_t(_get());
			}
		} else {
			field = lead;
			while (true) {
				const int c = _peek();
				if (c < 0 || c == int(delimiter) || c == '\n' || c == '\r') {
					break;
				}
				field += char32_t(_get());
			}
		}
		r_fields.push_back(field);
		r_quoted.push_back(quoted);

		const int c = _peek();
		if (c == int(delimiter)) {
			_get();
			continue; // another field follows, even if it is empty
		}
		if (c == '\r') {
			_get();
			if (_peek() == '\n') {
				_get();
			}
			line++;
		} else if (c == '\n') {
			_get();
			line++;
		}
		return OK;
	}
}

Error DotCSVParser::read_row(PackedStringArray &r_row) {
	r_row.clear();
	Vector<String> fields;
	Vector<bool> quoted;
	while (true) {
		const int start_line = line;
		Error err = _read_record(fields, quoted);
		if (err != OK) {
			return err;
		}
		if (options.trim_fields) {
			for (int i = 0; i < fields.size(); i++) {
				if (!quoted[i]) {
					fields.write[i] = fields[i].strip_edges();
				}
			}
		}
		if (options.skip_empty_rows) {
			bool all_empty = true;
			for (const String &f : fields) {
				if (!f.is_empty()) {
					all_empty = false;
					break;
				}
			}
			if (all_empty) {
				continue;
			}
		}
		bool comment = false;
		for (const String &prefix : options.comment_prefixes) {
			if (fields[0].begins_with(prefix)) {
				comment = true;
				break;
			}
		}
		if (comment) {
			continue;
		}

		if (expected_fields < 0) {
			expected_fields = fields.size();
		} else if (fields.size() != expected_fields && options.row_length_mode != DotCSVOptions::ROW_LENGTH_JAGGED) {
			const bool longer = fields.size() > expected_fields;
			if (options.row_length_mode == DotCSVOptions::ROW_LENGTH_STRICT || (longer && options.row_length_mode == DotCSVOptions::ROW_LENGTH_PAD_SHORT)) {
				message = vformat("Line %d has %d fields, the rows before have %d.", start_line, fields.size(), expected_fields);
				return ERR_PARSE_ERROR;
			}
			if (longer) {
				fields.resize(expected_fields);
			} else {
				while (fields.size() < expected_fields) {
					fields.push_back(String());
				}
			}
		}
		r_row.resize(fields.size());
		for (int i = 0; i < fields.size(); i++) {
			r_row.write[i] = fields[i];
		}
		return OK;
	}
}
