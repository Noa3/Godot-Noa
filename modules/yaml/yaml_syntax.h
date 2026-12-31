/**************************************************************************/
/*  yaml_syntax.h                                                         */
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
#include "core/templates/local_vector.h"

namespace YAMLImpl {

// One node of a parsed YAML document, before any value is built from it.
struct SyntaxNode {
	enum Kind : uint8_t {
		SCALAR,
		SEQUENCE,
		MAPPING,
		ALIAS,
	};
	enum Style : uint8_t {
		STYLE_PLAIN,
		STYLE_SINGLE_QUOTED,
		STYLE_DOUBLE_QUOTED,
		STYLE_LITERAL,
		STYLE_FOLDED,
		STYLE_BLOCK, // block sequence or mapping
		STYLE_FLOW, // [ ] or { }
	};

	Kind kind = SCALAR;
	Style style = STYLE_PLAIN;
	int line = 0; // 1-based position of the node itself (after its properties)
	int column = 0;
	String text; // scalar text, or the name of an alias
	String tag; // resolved tag ("!" for the non-specific tag), empty when there is none
	int tag_line = 0;
	int tag_column = 0;
	String anchor;
	bool has_anchor = false;
	// Sequence: the items. Mapping: key, value, key, value, ...
	LocalVector<int> children;
};

// All nodes of a stream and the root node of each document.
struct SyntaxStream {
	LocalVector<SyntaxNode> nodes;
	LocalVector<int> roots;
};

struct SyntaxError {
	String message;
	int line = 0;
	int column = 0;
};

// Splits the text into documents and nodes. Never recurses deeper than p_max_depth levels of nesting.
bool parse_syntax(const String &p_text, int p_max_depth, SyntaxStream &r_stream, SyntaxError &r_error);

} // namespace YAMLImpl
