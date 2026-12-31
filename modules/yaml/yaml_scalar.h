/**************************************************************************/
/*  yaml_scalar.h                                                         */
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

#include "core/string/ustring.h"
#include "core/variant/variant.h"

namespace YAMLImpl {

// How a plain (unquoted) scalar reads in the YAML 1.2 core schema.
enum ScalarKind {
	SCALAR_NULL,
	SCALAR_BOOL,
	SCALAR_INT,
	SCALAR_FLOAT,
	SCALAR_STRING,
};

// Result of classify_core(): the kind and the value for the non-string kinds.
struct ScalarValue {
	ScalarKind kind = SCALAR_STRING;
	bool bool_value = false;
	int64_t int_value = 0;
	double float_value = 0;
	bool overflow = false; // an integer that doesn't fit into 64 bits
};

// Core schema: null, bool, int (decimal, 0o, 0x), float (.inf, .nan too), else string.
ScalarValue classify_core(const String &p_text);
// JSON schema: only null, true/false and JSON numbers are valid; anything else is SCALAR_STRING (invalid).
ScalarValue classify_json(const String &p_text);

// Exact readers used for explicit tags such as !!int.
bool read_int(const String &p_text, int64_t &r_value, bool &r_overflow);
bool read_float(const String &p_text, double &r_value);
bool read_bool(const String &p_text, bool &r_value);
bool read_null(const String &p_text);

// Would the writer have to quote this text so that it reads back as a string (also covers yes/no, dates...)?
bool string_needs_quotes_as_scalar(const String &p_text);

} // namespace YAMLImpl
