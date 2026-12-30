/**************************************************************************/
/*  graph_script_model.h                                                  */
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

#include "core/math/vector2.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"

// Plain data describing how a GDScript file looks as a graph.
//
// The `.gd` file stays the single source of truth. A graph is a second view of
// it: every node remembers the exact source range it was read from, so a later
// editing stage can change just that range and leave the rest of the file
// (comments, spacing, order) untouched. Code the reader does not understand
// becomes a code block node that keeps the original text, so nothing is lost.

struct GraphScriptRange {
	// Lines and columns start at 1, like the GDScript parser. The end is exclusive.
	int start_line = -1;
	int start_column = -1;
	int end_line = -1;
	int end_column = -1;

	bool is_valid() const { return start_line > 0 && end_line >= start_line; }
};

struct GraphScriptPort {
	String name;
	String type; // Declared or obvious type, empty when unknown.
	bool exec = false; // Execution flow port (white), otherwise a data port.
	bool is_variable = false; // Output that is a named variable (parameter, local, loop variable).
	GraphScriptRange range; // Input: the source text of the expression that feeds this port.
	// Input: a simple expression (literal, member, constant, `a.b.c`, `Vector2(1, 2)`) that is
	// shown as text inside the node instead of as nodes and wires. Empty when not folded.
	String inline_text;
	// Input of `var x := expression` / `const X := expression`: the input takes whatever type the
	// expression has. type holds it when it is plain from the code (a literal, `Vector3(...)`);
	// when it is empty the type analysis can tell (GraphScriptEdit::get_expression_type).
	bool type_is_inferred = false;
};

struct GraphScriptNode {
	enum Kind {
		KIND_ENTRY, // Start of a function.
		KIND_STATEMENT, // Runs in order (has execution ports).
		KIND_VALUE, // Computes a value, no execution ports.
	};

	int id = -1;
	Kind kind = KIND_STATEMENT;
	String category; // "Flow", "Variable", "Call", "Math", "Literal", "Code", ...
	String title;
	String detail; // Extra text, used for code blocks and tooltips.
	bool is_code_block = false; // Original source text that has no matching node yet.
	Vector<GraphScriptPort> inputs;
	Vector<GraphScriptPort> outputs;
	GraphScriptRange range;
	Vector2 position; // Filled by the automatic layout.
};

struct GraphScriptEdge {
	int from_node = -1;
	int from_port = -1;
	int to_node = -1;
	int to_port = -1;
	bool exec = false;
};

struct GraphScriptFunction {
	String name; // Inner class functions are prefixed: "Inner.func".
	String signature;
	GraphScriptRange range;
	Vector<GraphScriptNode> nodes;
	Vector<GraphScriptEdge> edges;

	int find_node(int p_id) const;
};

// A script member that is not a function (variable, signal, constant, enum, inner class).
struct GraphScriptMember {
	String kind;
	String name;
	String text; // First source line of the declaration.
	GraphScriptRange range;
};

struct GraphScriptResult {
	String extends_class;
	Vector<GraphScriptFunction> functions;
	Vector<GraphScriptMember> members;
	Vector<String> errors; // Parser messages, "line:column: text".
};
