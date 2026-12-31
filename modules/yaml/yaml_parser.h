/**************************************************************************/
/*  yaml_parser.h                                                         */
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

// YAML 1.2 reader. It never throws and never crashes on bad input: every failure comes back
// with a 1-based line and column. Two steps: yaml_syntax.cpp splits the text into documents and
// nodes, yaml_build.cpp turns the nodes into Variants (schema, tags, anchors, merge keys).
namespace YAMLImpl {

enum Schema {
	SCHEMA_CORE,
	SCHEMA_JSON,
	SCHEMA_FAILSAFE,
};

enum UnknownTags {
	UNKNOWN_TAGS_WRAP,
	UNKNOWN_TAGS_IGNORE,
	UNKNOWN_TAGS_ERROR,
};

// The deepest nesting a caller may ask for; deeper requests are lowered to this value.
constexpr int MAX_DEPTH_LIMIT = 2000;

struct ParseOptions {
	Schema schema = SCHEMA_CORE;
	// The defaults are plain YAML 1.2. The "game profile" turns on merge_keys and godot_tags
	// and turns off allow_duplicate_keys.
	bool allow_duplicate_keys = true;
	bool merge_keys = false;
	bool godot_tags = false;
	UnknownTags unknown_tags = UNKNOWN_TAGS_IGNORE;
	int max_depth = 512;
	int64_t max_alias_expansion = 100000;
	String source_path;

	// Returns false and sets r_error when an option has a wrong type or value. Unknown keys are ignored.
	bool from_dictionary(const Dictionary &p_options, String &r_error);
	Dictionary to_dictionary() const;
};

struct ParseOutput {
	bool ok = true;
	Array documents;
	String error_message;
	int error_line = 0; // 1-based, 0 when unknown
	int error_column = 0; // 1-based, 0 when unknown
};

// Parses every document in p_text.
void parse(const String &p_text, const ParseOptions &p_options, ParseOutput &r_output);

// "path:line:column: message"; the path and the position are left out when unknown.
String format_error(const String &p_source_path, int p_line, int p_column, const String &p_message);

} // namespace YAMLImpl
