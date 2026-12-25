/**************************************************************************/
/*  graph_script_reader.h                                                 */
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

#include "graph_script_model.h"

#include "core/error/error_list.h"

// Reads GDScript source into a graph (one graph per function).
//
// This is read-only: the script is parsed with Godot's own GDScript parser and
// the source is never modified. The editing stage will use the source ranges
// stored in each node to change only the text of a node that was changed.
class GraphScriptReader {
public:
	// Parses the source and fills r_result. Returns ERR_PARSE_ERROR when the parser found
	// errors; the result still holds everything that could be read.
	// With p_fold_simple, simple expressions that only read things (literals, members,
	// constants, `a.b.c`, `Vector2(1, 2)`) are not turned into nodes: they stay as text in
	// the input port (GraphScriptPort::inline_text) of the node that uses them.
	static Error read(const String &p_source, const String &p_path, GraphScriptResult &r_result, bool p_fold_simple = false);

	// Places the nodes of one function graph. The execution flow runs left to right in one
	// row per branch and is kept free: value nodes sit below the statement that uses them,
	// to its left, so no flow wire runs behind a value.
	static void auto_layout(GraphScriptFunction &r_function);

	// Exact source text of a range (used for literals and code blocks).
	static String get_range_text(const Vector<String> &p_lines, const GraphScriptRange &p_range);
};
