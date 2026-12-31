/**************************************************************************/
/*  dotcsv_parser.h                                                       */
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

#include "dotcsv.h"

// Settings that decide which records of the text become rows.
struct DotCSVParseOptions {
	bool trim_fields = false;
	bool skip_empty_rows = false;
	Vector<String> comment_prefixes;
	int row_length_mode = DotCSVOptions::ROW_LENGTH_STRICT;

	static DotCSVParseOptions from_dictionary(const Dictionary &p_options);
};

// Settings that decide which text becomes which value.
struct DotCSVValueOptions {
	Vector<String> null_values;
	Vector<String> true_values;
	Vector<String> false_values;

	DotCSVValueOptions();
	static DotCSVValueOptions from_dictionary(const Dictionary &p_options);
};

// Splits delimiter-separated text into rows of strings, either from a string or from a file in blocks.
class DotCSVParser {
	// Input.
	String text;
	const char32_t *text_ptr = nullptr;
	int64_t text_len = 0;
	int64_t text_pos = 0;
	Ref<FileAccess> file;
	Vector<uint8_t> block;
	int64_t block_pos = 0;
	int64_t block_len = 0;
	bool file_done = false;
	bool at_start = true;
	int lookahead = -2; // -2: none read yet, -1: end of input
	uint64_t consumed_bytes = 0;

	char32_t delimiter = ',';
	DotCSVParseOptions options;
	int expected_fields = -1;
	int line = 1;
	String message;

	int _read_raw();
	int _peek();
	int _get();
	Error _read_record(Vector<String> &r_fields, Vector<bool> &r_quoted);

public:
	// A delimiter is exactly one character that is neither a quote nor a line break.
	static bool parse_delimiter(const String &p_delimiter, char32_t &r_delimiter, String &r_message);

	Error set_delimiter(const String &p_delimiter);
	void set_options(const DotCSVParseOptions &p_options) { options = p_options; }
	void set_string(const String &p_text);
	void set_file(const Ref<FileAccess> &p_file);

	// OK with a row, ERR_FILE_EOF at the end, ERR_PARSE_ERROR with get_message() otherwise.
	Error read_row(PackedStringArray &r_row);
	String get_message() const { return message; }
	int get_line() const { return line; }
	uint64_t get_position() const { return consumed_bytes; }
};
