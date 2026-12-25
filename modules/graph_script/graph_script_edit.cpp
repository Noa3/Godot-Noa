/**************************************************************************/
/*  graph_script_edit.cpp                                                 */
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

#include "graph_script_edit.h"

#include "graph_script_reader.h"

#include "modules/gdscript/gdscript_analyzer.h"
#include "modules/gdscript/gdscript_parser.h"

namespace {

Vector<String> split_lines(const String &p_source) {
	return p_source.split("\n", true);
}

// Offset of a line/column position inside the text.
int offset_of(const Vector<String> &p_lines, int p_line, int p_column) {
	int offset = 0;
	for (int i = 0; i < p_line && i < p_lines.size(); i++) {
		offset += p_lines[i].length() + 1;
	}
	return offset + p_column;
}

String leading_whitespace(const String &p_line) {
	int i = 0;
	while (i < p_line.length() && (p_line[i] == ' ' || p_line[i] == '\t')) {
		i++;
	}
	return p_line.substr(0, i);
}

bool is_blank(const String &p_text) {
	return p_text.strip_edges().is_empty();
}

bool is_identifier_char(char32_t c, bool p_first) {
	return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (!p_first && c >= '0' && c <= '9');
}

bool is_identifier_chain(const String &p_text) {
	if (p_text.is_empty()) {
		return false;
	}
	bool first = true;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (c == '.' && !first && i + 1 < p_text.length()) {
			first = true;
			continue;
		}
		if (!is_identifier_char(c, first)) {
			return false;
		}
		first = false;
	}
	return !first;
}

bool is_number(const String &p_text) {
	if (p_text.is_empty()) {
		return false;
	}
	int i = p_text[0] == '-' ? 1 : 0;
	if (i >= p_text.length()) {
		return false;
	}
	for (; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (!((c >= '0' && c <= '9') || c == '.' || c == '_')) {
			return false;
		}
	}
	return true;
}

int count_parse_errors(const String &p_source, String *r_first_error) {
	GDScriptParser parser;
	parser.parse(p_source, "res://graph_script_check.gd", false);
	if (r_first_error && !parser.get_errors().is_empty()) {
		const GDScriptParser::ParserError &e = parser.get_errors().front()->get();
		*r_first_error = vformat("line %d: %s", e.start_line, e.message);
	}
	return parser.get_errors().size();
}

// Errors found by the type analysis (unknown names and similar). The script may already
// have some, so only getting worse counts as a failure.
int count_analyzer_errors(const String &p_source) {
	GDScriptParser parser;
	if (parser.parse(p_source, "res://graph_script_check.gd", false) != OK) {
		return INT32_MAX;
	}
	GDScriptAnalyzer analyzer(&parser);
	analyzer.analyze();
	return parser.get_errors().size();
}

bool trailing_is_free(const String &p_line, int p_from_column) {
	const String rest = p_line.substr(CLAMP(p_from_column, 0, p_line.length())).strip_edges();
	return rest.is_empty() || rest.begins_with("#");
}

bool leading_is_free(const String &p_line, int p_to_column) {
	return is_blank(p_line.substr(0, CLAMP(p_to_column, 0, p_line.length())));
}

} // namespace

String GraphScriptEdit::apply_change(const String &p_source, const GraphScriptChange &p_change) {
	const Vector<String> lines = split_lines(p_source);
	const int from = offset_of(lines, p_change.start_line, p_change.start_column);
	const int to = offset_of(lines, p_change.end_line, p_change.end_column);
	return p_source.substr(0, from) + p_change.text + p_source.substr(to);
}

String GraphScriptEdit::get_indent_unit(const String &p_source) {
	const Vector<String> lines = split_lines(p_source);
	for (const String &line : lines) {
		if (line.is_empty() || line[0] == '#' || is_blank(line)) {
			continue;
		}
		const String ws = leading_whitespace(line);
		if (ws.is_empty()) {
			continue;
		}
		return ws[0] == '\t' ? String("\t") : ws;
	}
	return "\t";
}

String GraphScriptEdit::wrap_if_needed(const String &p_expression) {
	const String text = p_expression.strip_edges();
	if (is_identifier_chain(text) || is_number(text)) {
		return text;
	}
	if (text.length() >= 2 && text[0] == '"' && text[text.length() - 1] == '"' && text.count("\"") == 2) {
		return text;
	}
	// A plain call such as `foo(a, b)` or `a.b(c)`.
	const int open = text.find_char('(');
	if (open > 0 && text[text.length() - 1] == ')' && is_identifier_chain(text.substr(0, open))) {
		int depth = 0;
		bool single = true;
		for (int i = open; i < text.length(); i++) {
			if (text[i] == '(') {
				depth++;
			} else if (text[i] == ')') {
				depth--;
				if (depth == 0 && i != text.length() - 1) {
					single = false;
					break;
				}
			}
		}
		if (single) {
			return text;
		}
	}
	return "(" + text + ")";
}

bool GraphScriptEdit::plan_replace(const String &p_source, const GraphScriptRange &p_range, const String &p_text, GraphScriptChange &r_change, String &r_error) {
	if (!p_range.is_valid()) {
		r_error = "This node has no place in the source text.";
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	if (p_range.end_line > lines.size()) {
		r_error = "The graph is out of date.";
		return false;
	}
	r_change = GraphScriptChange();
	r_change.start_line = p_range.start_line - 1;
	r_change.start_column = p_range.start_column - 1;
	r_change.end_line = p_range.end_line - 1;
	r_change.end_column = p_range.end_column - 1;
	r_change.text = p_text;
	return true;
}

bool GraphScriptEdit::plan_delete(const String &p_source, const GraphScriptNode &p_node, bool p_as_pass, GraphScriptChange &r_change, String &r_error) {
	if (p_node.kind != GraphScriptNode::KIND_STATEMENT || !p_node.range.is_valid()) {
		r_error = "Only statements can be deleted.";
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	const GraphScriptRange &r = p_node.range;
	if (r.end_line > lines.size()) {
		r_error = "The graph is out of date.";
		return false;
	}
	if (!leading_is_free(lines[r.start_line - 1], r.start_column - 1) || !trailing_is_free(lines[r.end_line - 1], r.end_column - 1)) {
		r_error = "This statement shares its line with other code. Edit it in the code.";
		return false;
	}

	r_change = GraphScriptChange();
	const bool has_next_line = r.end_line < lines.size();
	if (p_as_pass) {
		const String pass_line = leading_whitespace(lines[r.start_line - 1]) + "pass";
		r_change.start_line = r.start_line - 1;
		r_change.start_column = 0;
		if (has_next_line) {
			r_change.end_line = r.end_line;
			r_change.end_column = 0;
			r_change.text = pass_line + "\n";
		} else {
			r_change.end_line = r.end_line - 1;
			r_change.end_column = lines[r.end_line - 1].length();
			r_change.text = pass_line;
		}
		return true;
	}
	if (has_next_line) {
		r_change.start_line = r.start_line - 1;
		r_change.start_column = 0;
		r_change.end_line = r.end_line;
		r_change.end_column = 0;
	} else if (r.start_line > 1) {
		// Last line of the file: remove the line break in front of it instead.
		r_change.start_line = r.start_line - 2;
		r_change.start_column = lines[r.start_line - 2].length();
		r_change.end_line = r.end_line - 1;
		r_change.end_column = lines[r.end_line - 1].length();
	} else {
		r_change.start_line = 0;
		r_change.start_column = 0;
		r_change.end_line = r.end_line - 1;
		r_change.end_column = lines[r.end_line - 1].length();
	}
	return true;
}

static String build_block(const String &p_source, const String &p_base_indent, const String &p_snippet) {
	const String unit = GraphScriptEdit::get_indent_unit(p_source);
	Vector<String> out_lines;
	for (const String &line : p_snippet.replace("\r\n", "\n").split("\n", true)) {
		if (is_blank(line)) {
			out_lines.push_back(String());
			continue;
		}
		int tabs = 0;
		while (tabs < line.length() && line[tabs] == '\t') {
			tabs++;
		}
		String indent = p_base_indent;
		for (int i = 0; i < tabs; i++) {
			indent += unit;
		}
		out_lines.push_back(indent + line.substr(tabs));
	}
	String result;
	for (int i = 0; i < out_lines.size(); i++) {
		result += (i > 0 ? "\n" : "") + out_lines[i];
	}
	return result;
}

bool GraphScriptEdit::plan_insert_after(const String &p_source, const GraphScriptNode &p_node, const String &p_snippet, GraphScriptChange &r_change, String &r_error) {
	if (p_node.kind != GraphScriptNode::KIND_STATEMENT || !p_node.range.is_valid()) {
		r_error = "New statements can only be added after another statement.";
		return false;
	}
	if (is_blank(p_snippet)) {
		r_error = "There is nothing to add.";
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	const GraphScriptRange &r = p_node.range;
	if (r.end_line > lines.size()) {
		r_error = "The graph is out of date.";
		return false;
	}
	if (!leading_is_free(lines[r.start_line - 1], r.start_column - 1) || !trailing_is_free(lines[r.end_line - 1], r.end_column - 1)) {
		r_error = "This statement shares its line with other code. Edit it in the code.";
		return false;
	}
	const String block = build_block(p_source, leading_whitespace(lines[r.start_line - 1]), p_snippet);

	r_change = GraphScriptChange();
	if (r.end_line < lines.size()) {
		r_change.start_line = r_change.end_line = r.end_line;
		r_change.start_column = r_change.end_column = 0;
		r_change.text = block + "\n";
	} else {
		r_change.start_line = r_change.end_line = r.end_line - 1;
		r_change.start_column = r_change.end_column = lines[r.end_line - 1].length();
		r_change.text = "\n" + block;
	}
	return true;
}

bool GraphScriptEdit::plan_insert_before(const String &p_source, const GraphScriptNode &p_node, const String &p_snippet, GraphScriptChange &r_change, String &r_error) {
	if (p_node.kind != GraphScriptNode::KIND_STATEMENT || !p_node.range.is_valid()) {
		r_error = "New statements can only be added before another statement.";
		return false;
	}
	if (is_blank(p_snippet)) {
		r_error = "There is nothing to add.";
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	const GraphScriptRange &r = p_node.range;
	if (r.start_line > lines.size() || !leading_is_free(lines[r.start_line - 1], r.start_column - 1)) {
		r_error = "This statement shares its line with other code. Edit it in the code.";
		return false;
	}
	r_change = GraphScriptChange();
	r_change.start_line = r_change.end_line = r.start_line - 1;
	r_change.start_column = r_change.end_column = 0;
	r_change.text = build_block(p_source, leading_whitespace(lines[r.start_line - 1]), p_snippet) + "\n";
	return true;
}

bool GraphScriptEdit::delete_statement(const String &p_source, const GraphScriptNode &p_node, GraphScriptChange &r_change, String &r_new_source, String &r_error) {
	if (!plan_delete(p_source, p_node, false, r_change, r_error)) {
		return false;
	}
	String plain_error;
	if (check_change(p_source, r_change, r_new_source, plain_error)) {
		return true;
	}
	// Most likely the only statement of a block: keep the block valid with `pass`.
	String pass_error;
	if (plan_delete(p_source, p_node, true, r_change, pass_error) && check_change(p_source, r_change, r_new_source, pass_error)) {
		return true;
	}
	r_error = plain_error;
	return false;
}

bool GraphScriptEdit::plan_connect(const String &p_source, const GraphScriptFunction &p_function, int p_from_node, int p_from_port, int p_to_node, int p_to_port, GraphScriptChange &r_change, String &r_error) {
	const int from_index = p_function.find_node(p_from_node);
	const int to_index = p_function.find_node(p_to_node);
	if (from_index < 0 || to_index < 0) {
		r_error = "The graph is out of date.";
		return false;
	}
	const GraphScriptNode &from = p_function.nodes[from_index];
	const GraphScriptNode &to = p_function.nodes[to_index];
	if (p_from_port < 0 || p_from_port >= from.outputs.size() || p_to_port < 0 || p_to_port >= to.inputs.size()) {
		r_error = "The graph is out of date.";
		return false;
	}
	if (from.outputs[p_from_port].exec || to.inputs[p_to_port].exec) {
		r_error = "The order of statements is changed in the code for now. Only values can be connected.";
		return false;
	}
	if (from_index == to_index) {
		r_error = "A node cannot use its own value.";
		return false;
	}

	String text;
	if (from.outputs[p_from_port].is_variable) {
		text = from.outputs[p_from_port].name;
	} else if (from.kind == GraphScriptNode::KIND_VALUE && from.range.is_valid()) {
		const Vector<String> lines = split_lines(p_source);
		text = wrap_if_needed(GraphScriptReader::get_range_text(lines, from.range));
	} else {
		r_error = "The result of a statement can only be used through a variable. Store it in a variable in the code first.";
		return false;
	}
	if (text.is_empty()) {
		r_error = "The graph is out of date.";
		return false;
	}
	const GraphScriptRange &target = to.inputs[p_to_port].range;
	if (!target.is_valid()) {
		r_error = "This input has no value in the code yet. Write it in the code first.";
		return false;
	}
	return plan_replace(p_source, target, text, r_change, r_error);
}

bool GraphScriptEdit::check_change(const String &p_source, const GraphScriptChange &p_change, String &r_new_source, String &r_error) {
	String first_error;
	if (count_parse_errors(p_source, &first_error) > 0) {
		r_error = "The script has errors (" + first_error + "). Fix them in the code first.";
		return false;
	}

	const Vector<String> old_lines = split_lines(p_source);
	if (p_change.start_line < 0 || p_change.end_line >= old_lines.size() + 1 || p_change.end_line < p_change.start_line) {
		r_error = "The change does not fit the script.";
		return false;
	}
	const int from = offset_of(old_lines, p_change.start_line, p_change.start_column);
	const int to = offset_of(old_lines, p_change.end_line, p_change.end_column);
	if (from < 0 || to < from || to > p_source.length()) {
		r_error = "The change does not fit the script.";
		return false;
	}
	const String new_source = p_source.substr(0, from) + p_change.text + p_source.substr(to);

	// Nothing outside the planned range may differ.
	if (!new_source.begins_with(p_source.substr(0, from)) || !new_source.ends_with(p_source.substr(to)) || new_source.length() != p_source.length() - (to - from) + p_change.text.length()) {
		r_error = "Internal check failed: the change reaches outside its range.";
		return false;
	}

	if (count_parse_errors(new_source, &first_error) > 0) {
		r_error = "The edit would make the script invalid (" + first_error + "). Nothing was changed.";
		return false;
	}

	// Functions and members outside the change must be exactly as before.
	GraphScriptResult before;
	GraphScriptResult after;
	GraphScriptReader::read(p_source, "res://graph_script_check.gd", before);
	GraphScriptReader::read(new_source, "res://graph_script_check.gd", after);
	const Vector<String> new_lines = split_lines(new_source);

	if (before.functions.size() != after.functions.size() || before.members.size() != after.members.size()) {
		r_error = "The edit would add or remove a function or member. Nothing was changed.";
		return false;
	}
	// A change right at the end or start of a function belongs to that function, so the
	// functions that touch the changed lines count as edited.
	const int change_first_line = p_change.start_line;
	const int change_last_line = p_change.end_line + 2;
	for (int i = 0; i < before.functions.size(); i++) {
		const GraphScriptFunction &b = before.functions[i];
		const GraphScriptFunction &a = after.functions[i];
		if (a.name != b.name) {
			r_error = "The edit would rename or reorder a function. Nothing was changed.";
			return false;
		}
		const bool touched = b.range.start_line <= change_last_line && b.range.end_line >= change_first_line;
		if (!touched && GraphScriptReader::get_range_text(old_lines, b.range) != GraphScriptReader::get_range_text(new_lines, a.range)) {
			r_error = "Internal check failed: function " + b.name + " would change. Nothing was changed.";
			return false;
		}
	}
	for (int i = 0; i < before.members.size(); i++) {
		const GraphScriptMember &b = before.members[i];
		const GraphScriptMember &a = after.members[i];
		const bool touched = b.range.start_line <= change_last_line && b.range.end_line >= change_first_line;
		if (a.name != b.name || (!touched && b.text != a.text)) {
			r_error = "Internal check failed: member " + b.name + " would change. Nothing was changed.";
			return false;
		}
	}

	if (count_analyzer_errors(new_source) > count_analyzer_errors(p_source)) {
		r_error = "The edit would add an error, for example a name that is not known at this place. Nothing was changed.";
		return false;
	}

	r_new_source = new_source;
	return true;
}
