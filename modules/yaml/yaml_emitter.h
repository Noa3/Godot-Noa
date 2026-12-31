/**************************************************************************/
/*  yaml_emitter.h                                                        */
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
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

namespace YAMLImpl {

struct EmitOptions {
	int indent = 2;
	int flow_level = -1; // Collections nested this deep (0 = top level) or deeper are written inline. -1: never.
	bool sort_keys = false;
	bool quote_always = false;
	int line_width = 80; // An inline collection longer than this is written in block style instead.

	// Returns false and sets r_error for a wrong type or value. Unknown keys are ignored.
	bool from_dictionary(const Dictionary &p_options, String &r_error);
};

// Writes one value as a YAML document (without a "---" line). Returns false and sets r_error on failure.
bool emit(const Variant &p_value, const EmitOptions &p_options, String &r_text, String &r_error);

// Writes several documents, each after a "---" line.
bool emit_documents(const Array &p_documents, const EmitOptions &p_options, String &r_text, String &r_error);

} // namespace YAMLImpl
