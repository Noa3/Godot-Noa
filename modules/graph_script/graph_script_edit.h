/**************************************************************************/
/*  graph_script_edit.h                                                   */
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

// A change to the source text. Lines and columns start at 0, the end is exclusive,
// columns count characters (the same as TextEdit).
struct GraphScriptChange {
	int start_line = 0;
	int start_column = 0;
	int end_line = 0;
	int end_column = 0;
	String text; // Replaces the range. Empty text deletes it, an empty range inserts.
};

// Plans and checks edits made in the graph.
//
// The graph never writes the file by itself. Every edit is turned into one text change
// (`plan_*`). Before it is applied, `check_change` makes sure the result is safe:
//   - the script had no errors before, and has none after (parser), and the type analysis
//     did not get worse,
//   - only the planned range changed, and every function and member outside it is
//     identical,
//   - the set of functions is the same.
// If any check fails, the edit is rejected and nothing is touched. The editor applies the
// accepted change to the open script text, so the script editor's undo and redo work and
// unsaved text is never overwritten.
class GraphScriptEdit {
public:
	static String apply_change(const String &p_source, const GraphScriptChange &p_change);

	// Replace the text of a range (1-based, as stored in the graph nodes).
	static bool plan_replace(const String &p_source, const GraphScriptRange &p_range, const String &p_text, GraphScriptChange &r_change, String &r_error);
	// Remove a statement. With p_as_pass the statement is replaced by `pass` instead, which
	// keeps a block that would otherwise become empty valid.
	static bool plan_delete(const String &p_source, const GraphScriptNode &p_node, bool p_as_pass, GraphScriptChange &r_change, String &r_error);
	// Add statement lines. The snippet uses tabs for nesting; they are converted to the
	// indentation the script uses.
	static bool plan_insert_after(const String &p_source, const GraphScriptNode &p_node, const String &p_snippet, GraphScriptChange &r_change, String &r_error);
	static bool plan_insert_before(const String &p_source, const GraphScriptNode &p_node, const String &p_snippet, GraphScriptChange &r_change, String &r_error);
	// Plans and checks the removal of a statement. If a plain removal is not valid (the
	// block would be empty), the statement is replaced by `pass`.
	static bool delete_statement(const String &p_source, const GraphScriptNode &p_node, GraphScriptChange &r_change, String &r_new_source, String &r_error);
	// Feed the output of one node into an input of another: the expression of the input is
	// replaced by the source's variable name or expression text.
	static bool plan_connect(const String &p_source, const GraphScriptFunction &p_function, int p_from_node, int p_from_port, int p_to_node, int p_to_port, GraphScriptChange &r_change, String &r_error);

	// The text that stands for an output when it is used elsewhere: the variable's name or the
	// expression of a value node. Fails for the result of a statement (store it in a variable).
	static bool get_value_text(const String &p_source, const GraphScriptFunction &p_function, int p_node, int p_port, String &r_text, String &r_error);
	// Insert statements where an execution output leads. "Next" and "Done" mean right after
	// the statement (and its block), the function's "Start" means in front of its first
	// statement, and a branch output (True, False, Loop Body) means in front of the first
	// statement of that branch. A branch that only holds `pass` gets the new statements
	// instead of the `pass`. The False output of an `if` or `elif` that has no `else` creates
	// one: the new statements go into a new `else:` block behind the `if`; a snippet that
	// starts with `elif ` is added as an `elif` branch instead. The False output of an `if`
	// that continues with an `elif` is refused, the statements belong inside one of the
	// branches there.
	static bool plan_insert_at_output(const String &p_source, const GraphScriptFunction &p_function, int p_node, int p_port, const String &p_snippet, GraphScriptChange &r_change, String &r_error);

	// Insert statements that use the output of p_from_node (`print(x)` for a variable x):
	// right after the statement that makes the value, or at the start of the function for
	// parameters. The snippet is built by the caller with the text from get_value_text.
	static bool plan_insert_for_value(const String &p_source, const GraphScriptFunction &p_function, int p_from_node, const String &p_snippet, GraphScriptChange &r_change, String &r_error);

	// The type the type analysis finds for the initializer of `var x := expression` that starts at
	// p_expression. Empty when it is not known or not a plain type name (a Variant, a script
	// that is only known by its path).
	static String get_expression_type(const String &p_source, const GraphScriptRange &p_expression);

	// For the debugger: the function that holds p_line (1-based) and, inside it, the innermost
	// statement or entry node that holds it (a value node never; -1 when there is none).
	static int find_function_at_line(const GraphScriptResult &p_result, int p_line);
	static int find_statement_at_line(const GraphScriptFunction &p_function, int p_line);

	// Puts p_expression into the input p_port of p_node, in place of what is there now (a
	// literal, a variable, any expression). The expression is wrapped in parentheses when it
	// would change meaning inside a larger expression.
	static bool plan_set_input(const String &p_source, const GraphScriptFunction &p_function, int p_node, int p_port, const String &p_expression, GraphScriptChange &r_change, String &r_error);

	// Take a value away from an input: the expression is replaced by a value that is valid
	// for the input's type (`null`, `0`, `false`, ...).
	static bool plan_disconnect(const String &p_source, const GraphScriptFunction &p_function, int p_to_node, int p_to_port, GraphScriptChange &r_change, String &r_error);
	// Move a value from one input to another: the new input gets the value, the old one a
	// default. One change, so one undo step.
	static bool plan_reconnect(const String &p_source, const GraphScriptFunction &p_function, int p_from_node, int p_from_port, int p_old_to_node, int p_old_to_port, int p_new_to_node, int p_new_to_port, GraphScriptChange &r_change, String &r_error);
	// Change the order of statements: p_move_node (with everything inside it) is moved to
	// the place that follows the execution output p_anchor_port of p_anchor_node. A
	// "Next"/"Done" output means right after the anchor statement (and its block), any
	// other output (True, False, Loop Body, the start of a function) means the first place
	// in that block. The lines are re-indented for the new place. The result is checked
	// like every other edit; a block that would become empty gets `pass`.
	static bool move_statement(const String &p_source, const GraphScriptFunction &p_function, int p_move_node, int p_anchor_node, int p_anchor_port, GraphScriptChange &r_change, String &r_new_source, String &r_error);

	// Applies the change to the text and runs all safety checks. r_new_source is only
	// valid when this returns true. An edit may not add or remove functions or members,
	// except the one the caller announces with p_addition and p_added_name (see
	// plan_add_function and plan_add_variable); everything else must stay as it was.
	enum Addition {
		ADDITION_NONE,
		ADDITION_FUNCTION,
		ADDITION_MEMBER,
	};
	static bool check_change(const String &p_source, const GraphScriptChange &p_change, String &r_new_source, String &r_error, Addition p_addition = ADDITION_NONE, const String &p_added_name = String(), int p_allowed_new_errors = 0);

	// Creating new script members from the graph. Each is one text change that is checked with
	// check_change(..., ADDITION_FUNCTION / ADDITION_MEMBER, name).
	//
	// A new function goes to the end of the script. p_parameters is the text between the
	// brackets (`delta: float, name := ""`, may be empty), p_return_type an optional type;
	// with a return type the body returns a typed default value, otherwise it is `pass`.
	static bool plan_add_function(const String &p_source, const String &p_name, const String &p_parameters, const String &p_return_type, GraphScriptChange &r_change, String &r_error);
	// A new variable goes after the last variable at the top of the script (or after
	// `extends`). p_type and p_value are optional; p_exported adds `@export`.
	static bool plan_add_variable(const String &p_source, const String &p_name, const String &p_type, const String &p_value, bool p_exported, GraphScriptChange &r_change, String &r_error);
	// A new signal goes after the last signal (else after `extends`), a new constant after the
	// last constant (else after the last signal or enum). Both are checked with ADDITION_MEMBER.
	static bool plan_add_signal(const String &p_source, const String &p_name, const String &p_parameters, GraphScriptChange &r_change, String &r_error);
	static bool plan_add_constant(const String &p_source, const String &p_name, const String &p_type, const String &p_value, GraphScriptChange &r_change, String &r_error);
	// A new parameter at the end of the parameter list of an existing function. A parameter
	// without a default value breaks the calls of the function in this script: they are not
	// changed, r_broken_calls says how many there are and r_call_lines (1-based) where. Pass
	// r_broken_calls to check_change as p_allowed_new_errors so the type check accepts exactly
	// these errors and no others. Calls from other scripts cannot be found.
	static bool plan_add_parameter(const String &p_source, const GraphScriptFunction &p_function, const String &p_name, const String &p_type, const String &p_default, GraphScriptChange &r_change, int &r_broken_calls, Vector<int> &r_call_lines, String &r_error);

	static String get_indent_unit(const String &p_source);
	static String wrap_if_needed(const String &p_expression);
};
