/**************************************************************************/
/*  yaml_scalar.cpp                                                       */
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

#include "yaml_scalar.h"

#include <stdlib.h>

namespace YAMLImpl {

namespace {

inline bool is_digit_char(char32_t p_c) {
	return p_c >= '0' && p_c <= '9';
}

inline int digit_value(char32_t p_c) {
	if (p_c >= '0' && p_c <= '9') {
		return p_c - '0';
	}
	if (p_c >= 'a' && p_c <= 'f') {
		return p_c - 'a' + 10;
	}
	if (p_c >= 'A' && p_c <= 'F') {
		return p_c - 'A' + 10;
	}
	return 99;
}

// Reads digits of the given base from p_from to the end. Returns false if there is none or a bad one.
bool read_digits(const String &p_text, int p_from, int p_base, int64_t &r_value, bool &r_overflow, bool p_negative) {
	if (p_from >= p_text.length()) {
		return false;
	}
	uint64_t magnitude = 0;
	r_overflow = false;
	const uint64_t limit = p_negative ? (uint64_t)INT64_MAX + 1 : (uint64_t)INT64_MAX;
	for (int i = p_from; i < p_text.length(); i++) {
		const int d = digit_value(p_text[i]);
		if (d >= p_base) {
			return false;
		}
		if (!r_overflow) {
			if (magnitude > (limit - d) / p_base) {
				r_overflow = true;
			} else {
				magnitude = magnitude * p_base + d;
			}
		}
	}
	if (r_overflow) {
		r_value = 0;
	} else if (p_negative) {
		r_value = magnitude == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)magnitude;
	} else {
		r_value = (int64_t)magnitude;
	}
	return true;
}

// [-+]?[0-9]+ , 0o[0-7]+ , 0x[0-9a-fA-F]+
bool match_int(const String &p_text, int64_t &r_value, bool &r_overflow) {
	const int n = p_text.length();
	if (n == 0) {
		return false;
	}
	if (n > 2 && p_text[0] == '0' && p_text[1] == 'o') {
		return read_digits(p_text, 2, 8, r_value, r_overflow, false);
	}
	if (n > 2 && p_text[0] == '0' && p_text[1] == 'x') {
		return read_digits(p_text, 2, 16, r_value, r_overflow, false);
	}
	int i = 0;
	bool negative = false;
	if (p_text[0] == '-' || p_text[0] == '+') {
		negative = p_text[0] == '-';
		i = 1;
	}
	if (i >= n) {
		return false;
	}
	for (int k = i; k < n; k++) {
		if (!is_digit_char(p_text[k])) {
			return false;
		}
	}
	return read_digits(p_text, i, 10, r_value, r_overflow, negative);
}

// The text has been checked to be a number, so it only holds ASCII characters. The C library rounds exactly,
// which keeps every double written by the emitter the same value when it is read back.
double to_double(const String &p_text) {
	char buffer[512];
	const int n = p_text.length();
	if (n >= (int)sizeof(buffer)) {
		return p_text.to_float();
	}
	for (int i = 0; i < n; i++) {
		buffer[i] = (char)p_text[i];
	}
	buffer[n] = 0;
	return strtod(buffer, nullptr);
}

// [-+]?(\.[0-9]+|[0-9]+(\.[0-9]*)?)([eE][-+]?[0-9]+)?
bool match_float_core(const String &p_text, double &r_value) {
	const int n = p_text.length();
	int i = 0;
	if (i < n && (p_text[i] == '-' || p_text[i] == '+')) {
		i++;
	}
	const int int_start = i;
	while (i < n && is_digit_char(p_text[i])) {
		i++;
	}
	const int int_digits = i - int_start;
	int frac_digits = 0;
	if (i < n && p_text[i] == '.') {
		i++;
		const int frac_start = i;
		while (i < n && is_digit_char(p_text[i])) {
			i++;
		}
		frac_digits = i - frac_start;
	}
	if (int_digits == 0 && frac_digits == 0) {
		return false;
	}
	if (i < n && (p_text[i] == 'e' || p_text[i] == 'E')) {
		i++;
		if (i < n && (p_text[i] == '-' || p_text[i] == '+')) {
			i++;
		}
		const int exp_start = i;
		while (i < n && is_digit_char(p_text[i])) {
			i++;
		}
		if (i == exp_start) {
			return false;
		}
	}
	if (i != n) {
		return false;
	}
	r_value = to_double(p_text);
	return true;
}

bool match_special_float(const String &p_text, double &r_value) {
	int i = 0;
	bool negative = false;
	const int n = p_text.length();
	if (n > 0 && (p_text[0] == '-' || p_text[0] == '+')) {
		negative = p_text[0] == '-';
		i = 1;
	}
	if (n - i == 4 && p_text[i] == '.') {
		const String word = p_text.substr(i + 1);
		if (word == "inf" || word == "Inf" || word == "INF") {
			r_value = negative ? -Math::INF : Math::INF;
			return true;
		}
	}
	if (n == 4 && p_text[0] == '.') {
		const String word = p_text.substr(1);
		if (word == "nan" || word == "NaN" || word == "NAN") {
			r_value = Math::NaN;
			return true;
		}
	}
	return false;
}

} // namespace

bool read_null(const String &p_text) {
	return p_text.is_empty() || p_text == "~" || p_text == "null" || p_text == "Null" || p_text == "NULL";
}

bool read_bool(const String &p_text, bool &r_value) {
	if (p_text == "true" || p_text == "True" || p_text == "TRUE") {
		r_value = true;
		return true;
	}
	if (p_text == "false" || p_text == "False" || p_text == "FALSE") {
		r_value = false;
		return true;
	}
	return false;
}

bool read_int(const String &p_text, int64_t &r_value, bool &r_overflow) {
	r_overflow = false;
	return match_int(p_text, r_value, r_overflow);
}

bool read_float(const String &p_text, double &r_value) {
	return match_special_float(p_text, r_value) || match_float_core(p_text, r_value);
}

ScalarValue classify_core(const String &p_text) {
	ScalarValue v;
	if (read_null(p_text)) {
		v.kind = SCALAR_NULL;
		return v;
	}
	if (read_bool(p_text, v.bool_value)) {
		v.kind = SCALAR_BOOL;
		return v;
	}
	bool overflow;
	if (read_int(p_text, v.int_value, overflow)) {
		v.kind = SCALAR_INT;
		v.overflow = overflow;
		return v;
	}
	if (read_float(p_text, v.float_value)) {
		v.kind = SCALAR_FLOAT;
		return v;
	}
	return v;
}

ScalarValue classify_json(const String &p_text) {
	ScalarValue v;
	if (p_text == "null") {
		v.kind = SCALAR_NULL;
		return v;
	}
	if (p_text == "true" || p_text == "false") {
		v.kind = SCALAR_BOOL;
		v.bool_value = p_text == "true";
		return v;
	}
	// -?(0|[1-9][0-9]*)(\.[0-9]*)?([eE][-+]?[0-9]+)?
	const int n = p_text.length();
	int i = 0;
	if (i < n && p_text[i] == '-') {
		i++;
	}
	if (i >= n || !is_digit_char(p_text[i])) {
		return v;
	}
	const int int_start = i;
	if (p_text[i] == '0') {
		i++;
	} else {
		while (i < n && is_digit_char(p_text[i])) {
			i++;
		}
	}
	const int int_end = i;
	bool is_float = false;
	if (i < n && p_text[i] == '.') {
		is_float = true;
		i++;
		while (i < n && is_digit_char(p_text[i])) {
			i++;
		}
	}
	if (i < n && (p_text[i] == 'e' || p_text[i] == 'E')) {
		is_float = true;
		i++;
		if (i < n && (p_text[i] == '-' || p_text[i] == '+')) {
			i++;
		}
		const int exp_start = i;
		while (i < n && is_digit_char(p_text[i])) {
			i++;
		}
		if (i == exp_start) {
			return v;
		}
	}
	if (i != n) {
		return v;
	}
	(void)int_start;
	(void)int_end;
	if (is_float) {
		v.kind = SCALAR_FLOAT;
		v.float_value = to_double(p_text);
	} else {
		bool overflow;
		read_int(p_text, v.int_value, overflow);
		v.kind = SCALAR_INT;
		v.overflow = overflow;
	}
	return v;
}

bool string_needs_quotes_as_scalar(const String &p_text) {
	if (classify_core(p_text).kind != SCALAR_STRING) {
		return true;
	}
	// YAML 1.1 words and dates are strings for us but other readers turn them into other types.
	static const char *words[] = { "y", "Y", "n", "N", "yes", "Yes", "YES", "no", "No", "NO", "on", "On", "ON", "off", "Off", "OFF", nullptr };
	for (int i = 0; words[i]; i++) {
		if (p_text == words[i]) {
			return true;
		}
	}
	const int n = p_text.length();
	// 2026-12-19 and 2026-12-19T10:00:00Z
	if (n >= 10 && is_digit_char(p_text[0]) && is_digit_char(p_text[1]) && is_digit_char(p_text[2]) && is_digit_char(p_text[3]) && p_text[4] == '-' && is_digit_char(p_text[5]) && is_digit_char(p_text[6]) && p_text[7] == '-' && is_digit_char(p_text[8]) && is_digit_char(p_text[9])) {
		return true;
	}
	// Numbers with underscores (1_000) and sexagesimal 1:30
	bool digits_and_marks = n > 0;
	bool has_digit = false;
	for (int i = 0; i < n; i++) {
		const char32_t c = p_text[i];
		if (is_digit_char(c)) {
			has_digit = true;
		} else if (c != '_' && c != ':' && c != '.' && c != '-' && c != '+') {
			digits_and_marks = false;
			break;
		}
	}
	return digits_and_marks && has_digit && (is_digit_char(p_text[0]) || ((p_text[0] == '-' || p_text[0] == '+') && n > 1));
}

} // namespace YAMLImpl
