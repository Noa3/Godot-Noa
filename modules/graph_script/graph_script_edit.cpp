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

#include "graph_script_nodes.h"
#include "graph_script_reader.h"

#include "core/string/translation_server.h"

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

// The one change that turns p_old into p_new: everything in front and behind that is equal
// stays out of it.
bool diff_change(const String &p_old, const String &p_new, GraphScriptChange &r_change) {
	const int max_common = MIN(p_old.length(), p_new.length());
	int prefix = 0;
	while (prefix < max_common && p_old[prefix] == p_new[prefix]) {
		prefix++;
	}
	int suffix = 0;
	while (suffix < max_common - prefix && p_old[p_old.length() - 1 - suffix] == p_new[p_new.length() - 1 - suffix]) {
		suffix++;
	}
	if (prefix == p_old.length() && prefix == p_new.length()) {
		return false;
	}
	auto position = [&](int p_offset, int &r_line, int &r_column) {
		r_line = 0;
		int line_start = 0;
		for (int i = 0; i < p_offset; i++) {
			if (p_old[i] == '\n') {
				r_line++;
				line_start = i + 1;
			}
		}
		r_column = p_offset - line_start;
	};
	r_change = GraphScriptChange();
	position(prefix, r_change.start_line, r_change.start_column);
	position(p_old.length() - suffix, r_change.end_line, r_change.end_column);
	r_change.text = p_new.substr(prefix, p_new.length() - suffix - prefix);
	return true;
}

// The text that stands for the output of a node when it is used as an input elsewhere.
bool source_text_of_output(const String &p_source, const GraphScriptNode &p_from, int p_from_port, String &r_text, String &r_error) {
	if (p_from.outputs[p_from_port].is_variable) {
		r_text = p_from.outputs[p_from_port].name;
	} else if (p_from.kind == GraphScriptNode::KIND_VALUE && p_from.range.is_valid()) {
		r_text = GraphScriptEdit::wrap_if_needed(GraphScriptReader::get_range_text(split_lines(p_source), p_from.range));
	} else {
		r_error = TTR("The result of a statement can only be used through a variable. Store it in a variable in the code first.");
		return false;
	}
	if (r_text.is_empty()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	return true;
}

bool ranges_overlap(const GraphScriptRange &p_a, const GraphScriptRange &p_b) {
	auto before = [](int p_line_a, int p_col_a, int p_line_b, int p_col_b) {
		return p_line_a < p_line_b || (p_line_a == p_line_b && p_col_a <= p_col_b);
	};
	return !(before(p_a.end_line, p_a.end_column, p_b.start_line, p_b.start_column) || before(p_b.end_line, p_b.end_column, p_a.start_line, p_a.start_column));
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
		r_error = TTR("This node has no place in the source text.");
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	if (p_range.end_line > lines.size()) {
		r_error = TTR("The graph is out of date.");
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
		r_error = TTR("Only statements can be deleted.");
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	const GraphScriptRange &r = p_node.range;
	if (r.end_line > lines.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (!leading_is_free(lines[r.start_line - 1], r.start_column - 1) || !trailing_is_free(lines[r.end_line - 1], r.end_column - 1)) {
		r_error = TTR("This statement shares its line with other code. Edit it in the code.");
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
		r_error = TTR("New statements can only be added after another statement.");
		return false;
	}
	if (is_blank(p_snippet)) {
		r_error = TTR("There is nothing to add.");
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	const GraphScriptRange &r = p_node.range;
	if (r.end_line > lines.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (!leading_is_free(lines[r.start_line - 1], r.start_column - 1) || !trailing_is_free(lines[r.end_line - 1], r.end_column - 1)) {
		r_error = TTR("This statement shares its line with other code. Edit it in the code.");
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
		r_error = TTR("New statements can only be added before another statement.");
		return false;
	}
	if (is_blank(p_snippet)) {
		r_error = TTR("There is nothing to add.");
		return false;
	}
	const Vector<String> lines = split_lines(p_source);
	const GraphScriptRange &r = p_node.range;
	if (r.start_line > lines.size() || !leading_is_free(lines[r.start_line - 1], r.start_column - 1)) {
		r_error = TTR("This statement shares its line with other code. Edit it in the code.");
		return false;
	}
	r_change = GraphScriptChange();
	r_change.start_line = r_change.end_line = r.start_line - 1;
	r_change.start_column = r_change.end_column = 0;
	r_change.text = build_block(p_source, leading_whitespace(lines[r.start_line - 1]), p_snippet) + "\n";
	return true;
}

bool GraphScriptEdit::plan_insert_at_output(const String &p_source, const GraphScriptFunction &p_function, int p_node, int p_port, const String &p_snippet, GraphScriptChange &r_change, String &r_error) {
	const int index = p_function.find_node(p_node);
	if (index < 0 || p_port < 0 || p_port >= p_function.nodes[index].outputs.size() || !p_function.nodes[index].outputs[p_port].exec) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (is_blank(p_snippet)) {
		r_error = TTR("There is nothing to add.");
		return false;
	}
	const GraphScriptNode &node = p_function.nodes[index];
	const String port_name = node.outputs[p_port].name;

	if (node.kind == GraphScriptNode::KIND_ENTRY) {
		for (const GraphScriptNode &n : p_function.nodes) {
			if (n.kind == GraphScriptNode::KIND_STATEMENT && n.range.is_valid()) {
				return plan_insert_before(p_source, n, p_snippet, r_change, r_error);
			}
		}
		r_error = TTR("There is no place to add code here.");
		return false;
	}
	if (node.kind != GraphScriptNode::KIND_STATEMENT || !node.range.is_valid()) {
		r_error = TTR("New statements can only be added after another statement.");
		return false;
	}
	int exec_outputs = 0;
	for (const GraphScriptPort &out : node.outputs) {
		if (out.exec) {
			exec_outputs++;
		}
	}
	if (port_name == "Next" || port_name == "Done" || exec_outputs == 1) {
		return plan_insert_after(p_source, node, p_snippet, r_change, r_error);
	}

	// A branch: in front of its first statement.
	const Vector<String> lines = split_lines(p_source);
	int first_id = -1;
	for (const GraphScriptEdge &e : p_function.edges) {
		if (e.exec && e.from_node == p_node && e.from_port == p_port) {
			first_id = e.to_node;
			break;
		}
	}
	const int first_index = first_id >= 0 ? p_function.find_node(first_id) : -1;
	if (first_index >= 0) {
		const GraphScriptNode &first = p_function.nodes[first_index];
		if (first.kind != GraphScriptNode::KIND_STATEMENT || !first.range.is_valid() || first.range.end_line > lines.size()) {
			r_error = TTR("There is no place to add code here.");
			return false;
		}
		const GraphScriptRange &fr = first.range;
		if (lines[fr.start_line - 1].substr(MIN(lines[fr.start_line - 1].length(), fr.start_column - 1)).begins_with("elif")) {
			r_error = TTR("This branch continues with an elif. Add the statement inside the True or False branch of that elif.");
			return false;
		}
		// A branch that only has `pass` gets the new statements instead of it.
		bool has_next = false;
		for (const GraphScriptEdge &e : p_function.edges) {
			has_next = has_next || (e.exec && e.from_node == first_id);
		}
		if (first.title == "Pass" && !has_next && fr.start_line == fr.end_line && leading_is_free(lines[fr.start_line - 1], fr.start_column - 1) && trailing_is_free(lines[fr.end_line - 1], fr.end_column - 1) && lines[fr.start_line - 1].substr(fr.start_column - 1, fr.end_column - fr.start_column) == "pass") {
			const String indent = leading_whitespace(lines[fr.start_line - 1]);
			const String block = build_block(p_source, indent, p_snippet);
			return plan_replace(p_source, fr, block.substr(indent.length()), r_change, r_error);
		}
		return plan_insert_before(p_source, first, p_snippet, r_change, r_error);
	}

	// An empty False branch: there is no else yet. It is created behind the if.
	if (port_name != "False" || node.title != "If") {
		r_error = TTR("There is no statement in that branch to put it in front of. Add one in the code first.");
		return false;
	}
	const GraphScriptRange &r = node.range;
	if (r.end_line > lines.size() || !leading_is_free(lines[r.start_line - 1], r.start_column - 1) || !trailing_is_free(lines[r.end_line - 1], r.end_column - 1)) {
		r_error = TTR("This statement shares its line with other code. Edit it in the code.");
		return false;
	}
	const String indent = leading_whitespace(lines[r.start_line - 1]);
	String text;
	if (p_snippet.strip_edges().begins_with("elif ")) {
		text = build_block(p_source, indent, p_snippet);
	} else {
		text = indent + "else:\n" + build_block(p_source, indent + get_indent_unit(p_source), p_snippet);
	}
	r_change = GraphScriptChange();
	if (r.end_line < lines.size()) {
		r_change.start_line = r_change.end_line = r.end_line;
		r_change.start_column = r_change.end_column = 0;
		r_change.text = text + "\n";
	} else {
		r_change.start_line = r_change.end_line = r.end_line - 1;
		r_change.start_column = r_change.end_column = lines[r.end_line - 1].length();
		r_change.text = "\n" + text;
	}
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
		r_error = TTR("The graph is out of date.");
		return false;
	}
	const GraphScriptNode &from = p_function.nodes[from_index];
	const GraphScriptNode &to = p_function.nodes[to_index];
	if (p_from_port < 0 || p_from_port >= from.outputs.size() || p_to_port < 0 || p_to_port >= to.inputs.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (from.outputs[p_from_port].exec || to.inputs[p_to_port].exec) {
		r_error = TTR("The order of statements is changed in the code for now. Only values can be connected.");
		return false;
	}
	if (from_index == to_index) {
		r_error = TTR("A node cannot use its own value.");
		return false;
	}

	String text;
	if (!source_text_of_output(p_source, from, p_from_port, text, r_error)) {
		return false;
	}
	const GraphScriptRange &target = to.inputs[p_to_port].range;
	if (!target.is_valid()) {
		r_error = TTR("This input has no value in the code yet. Write it in the code first.");
		return false;
	}
	return plan_replace(p_source, target, text, r_change, r_error);
}

bool GraphScriptEdit::get_value_text(const String &p_source, const GraphScriptFunction &p_function, int p_node, int p_port, String &r_text, String &r_error) {
	const int index = p_function.find_node(p_node);
	if (index < 0 || p_port < 0 || p_port >= p_function.nodes[index].outputs.size() || p_function.nodes[index].outputs[p_port].exec) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	return source_text_of_output(p_source, p_function.nodes[index], p_port, r_text, r_error);
}

bool GraphScriptEdit::plan_insert_for_value(const String &p_source, const GraphScriptFunction &p_function, int p_from_node, const String &p_snippet, GraphScriptChange &r_change, String &r_error) {
	const int index = p_function.find_node(p_from_node);
	if (index < 0) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	const GraphScriptNode &from = p_function.nodes[index];
	if (from.kind == GraphScriptNode::KIND_STATEMENT) {
		return plan_insert_after(p_source, from, p_snippet, r_change, r_error);
	}
	if (from.kind == GraphScriptNode::KIND_ENTRY) {
		for (const GraphScriptNode &n : p_function.nodes) {
			if (n.kind == GraphScriptNode::KIND_STATEMENT && n.range.is_valid()) {
				return plan_insert_before(p_source, n, p_snippet, r_change, r_error);
			}
		}
		r_error = TTR("There is no place to add code here.");
		return false;
	}
	r_error = TTR("This value is part of an expression. Store it in a variable in the code first, then use the variable.");
	return false;
}

namespace {

// Finds the declaration whose initializer starts at p_line/p_column, in a block and its
// nested blocks.
const GDScriptParser::AssignableNode *find_initializer(const GDScriptParser::SuiteNode *p_suite, int p_line, int p_column) {
	using GP = GDScriptParser;
	if (!p_suite) {
		return nullptr;
	}
	for (const GP::Node *statement : p_suite->statements) {
		if (!statement) {
			continue;
		}
		const GP::AssignableNode *found = nullptr;
		switch (statement->type) {
			case GP::Node::VARIABLE:
			case GP::Node::CONSTANT: {
				const GP::AssignableNode *declaration = static_cast<const GP::AssignableNode *>(statement);
				const GP::ExpressionNode *init = declaration->initializer;
				if (init && init->start_line == p_line && init->start_column == p_column) {
					found = declaration;
				}
			} break;
			case GP::Node::IF: {
				const GP::IfNode *node = static_cast<const GP::IfNode *>(statement);
				found = find_initializer(node->true_block, p_line, p_column);
				if (!found && node->false_block) {
					found = find_initializer(node->false_block, p_line, p_column);
				}
			} break;
			case GP::Node::FOR:
				found = find_initializer(static_cast<const GP::ForNode *>(statement)->loop, p_line, p_column);
				break;
			case GP::Node::WHILE:
				found = find_initializer(static_cast<const GP::WhileNode *>(statement)->loop, p_line, p_column);
				break;
			case GP::Node::MATCH: {
				for (const GP::MatchBranchNode *branch : static_cast<const GP::MatchNode *>(statement)->branches) {
					found = branch ? find_initializer(branch->block, p_line, p_column) : nullptr;
					if (found) {
						break;
					}
				}
			} break;
			default:
				break;
		}
		if (found) {
			return found;
		}
	}
	return nullptr;
}

const GDScriptParser::AssignableNode *find_initializer_in_class(const GDScriptParser::ClassNode *p_class, int p_line, int p_column) {
	using GP = GDScriptParser;
	if (!p_class) {
		return nullptr;
	}
	for (uint32_t i = 0; i < p_class->members.size(); i++) {
		const GP::ClassNode::Member &m = p_class->members[i];
		const GP::AssignableNode *found = nullptr;
		if (m.type == GP::ClassNode::Member::FUNCTION && m.function) {
			found = find_initializer(m.function->body, p_line, p_column);
		} else if (m.type == GP::ClassNode::Member::CLASS) {
			found = find_initializer_in_class(m.m_class, p_line, p_column);
		}
		if (found) {
			return found;
		}
	}
	return nullptr;
}

} // namespace

String GraphScriptEdit::get_expression_type(const String &p_source, const GraphScriptRange &p_expression) {
	using GP = GDScriptParser;
	if (!p_expression.is_valid()) {
		return String();
	}
	GP parser;
	if (parser.parse(p_source, "res://graph_script_check.gd", false) != OK) {
		return String();
	}
	GDScriptAnalyzer analyzer(&parser);
	analyzer.analyze();
	const GP::AssignableNode *declaration = find_initializer_in_class(parser.get_tree(), p_expression.start_line, p_expression.start_column);
	if (!declaration) {
		return String();
	}
	const GP::DataType type = declaration->type_constraint;
	if (!type.is_hard_type() || type.kind == GP::DataType::VARIANT || type.kind == GP::DataType::UNRESOLVED || type.kind == GP::DataType::RESOLVING) {
		return String();
	}
	const String text = type.to_string();
	// A script that is only known by its path, or an enum value, is no type name to compare.
	if (text.is_empty() || text == "null" || text.contains("/") || text.contains("::")) {
		return String();
	}
	return text;
}

int GraphScriptEdit::find_function_at_line(const GraphScriptResult &p_result, int p_line) {
	for (int i = 0; i < p_result.functions.size(); i++) {
		const GraphScriptRange &r = p_result.functions[i].range;
		if (r.is_valid() && p_line >= r.start_line && p_line <= r.end_line) {
			return i;
		}
	}
	return -1;
}

int GraphScriptEdit::find_statement_at_line(const GraphScriptFunction &p_function, int p_line) {
	int best = -1;
	int best_span = INT32_MAX;
	for (int i = 0; i < p_function.nodes.size(); i++) {
		const GraphScriptNode &n = p_function.nodes[i];
		if (n.kind == GraphScriptNode::KIND_VALUE || !n.range.is_valid() || p_line < n.range.start_line || p_line > n.range.end_line) {
			continue;
		}
		const int span = n.range.end_line - n.range.start_line;
		if (span < best_span) {
			best_span = span;
			best = i;
		}
	}
	return best;
}

bool GraphScriptEdit::plan_set_input(const String &p_source, const GraphScriptFunction &p_function, int p_node, int p_port, const String &p_expression, GraphScriptChange &r_change, String &r_error) {
	const int index = p_function.find_node(p_node);
	if (index < 0 || p_port < 0 || p_port >= p_function.nodes[index].inputs.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	const GraphScriptPort &port = p_function.nodes[index].inputs[p_port];
	if (port.exec) {
		r_error = TTR("Flow wires are changed by connecting the statement to its new place.");
		return false;
	}
	if (!port.range.is_valid()) {
		r_error = TTR("This input has no value in the code yet. Write it in the code first.");
		return false;
	}
	const String expression = wrap_if_needed(p_expression);
	if (expression.is_empty()) {
		r_error = TTR("There is nothing to put into this input.");
		return false;
	}
	return plan_replace(p_source, port.range, expression, r_change, r_error);
}

bool GraphScriptEdit::plan_disconnect(const String &p_source, const GraphScriptFunction &p_function, int p_to_node, int p_to_port, GraphScriptChange &r_change, String &r_error) {
	const int index = p_function.find_node(p_to_node);
	if (index < 0 || p_to_port < 0 || p_to_port >= p_function.nodes[index].inputs.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	const GraphScriptPort &port = p_function.nodes[index].inputs[p_to_port];
	if (port.exec) {
		r_error = TTR("Flow wires are changed by connecting the statement to its new place.");
		return false;
	}
	if (!port.range.is_valid()) {
		r_error = TTR("This input has no value in the code.");
		return false;
	}

	// What the input takes: the type written in the code, or the type of the value that was
	// wired in. The reader knows no parameter types of called functions, so the type analysis
	// decides: the first of these replacements that does not add an error is used.
	String type = port.type;
	if (type.is_empty()) {
		for (const GraphScriptEdge &e : p_function.edges) {
			if (!e.exec && e.to_node == p_to_node && e.to_port == p_to_port) {
				const int from = p_function.find_node(e.from_node);
				if (from >= 0 && e.from_port >= 0 && e.from_port < p_function.nodes[from].outputs.size()) {
					type = p_function.nodes[from].outputs[e.from_port].type;
				}
				break;
			}
		}
	}
	if (type.is_empty() && port.type_is_inferred) {
		// `var x := a * 2.0` has the type of what is written there; another type would change
		// the variable.
		type = get_expression_type(p_source, port.range);
	}
	Vector<String> candidates;
	const String typed = GraphScriptNodes::get_placeholder(type);
	if (!type.is_empty() && typed != "null") {
		candidates.push_back(typed);
	}
	for (const String &fallback : Vector<String>({ "null", "0", "0.0", "\"\"", "false", "Vector2.ZERO", "Vector3.ZERO", "Color.WHITE", "[]", "{}" })) {
		if (!candidates.has(fallback)) {
			candidates.push_back(fallback);
		}
	}
	GraphScriptChange first_change;
	String first_error;
	for (int i = 0; i < candidates.size(); i++) {
		GraphScriptChange change;
		String error;
		if (!plan_replace(p_source, port.range, candidates[i], change, error)) {
			r_error = error;
			return false;
		}
		String new_source;
		if (check_change(p_source, change, new_source, error)) {
			r_change = change;
			return true;
		}
		if (i == 0) {
			first_change = change;
			first_error = error;
		}
	}
	// None fits: give the first one back, the caller's check reports why.
	r_change = first_change;
	r_error = first_error;
	return true;
}

bool GraphScriptEdit::plan_reconnect(const String &p_source, const GraphScriptFunction &p_function, int p_from_node, int p_from_port, int p_old_to_node, int p_old_to_port, int p_new_to_node, int p_new_to_port, GraphScriptChange &r_change, String &r_error) {
	const int from_index = p_function.find_node(p_from_node);
	const int old_index = p_function.find_node(p_old_to_node);
	const int new_index = p_function.find_node(p_new_to_node);
	if (from_index < 0 || old_index < 0 || new_index < 0) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	const GraphScriptNode &from = p_function.nodes[from_index];
	const GraphScriptNode &old_to = p_function.nodes[old_index];
	const GraphScriptNode &new_to = p_function.nodes[new_index];
	if (p_from_port < 0 || p_from_port >= from.outputs.size() || p_old_to_port < 0 || p_old_to_port >= old_to.inputs.size() || p_new_to_port < 0 || p_new_to_port >= new_to.inputs.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (from.outputs[p_from_port].exec || old_to.inputs[p_old_to_port].exec || new_to.inputs[p_new_to_port].exec) {
		r_error = TTR("Only values can be moved to another input.");
		return false;
	}
	if (old_index == new_index && p_old_to_port == p_new_to_port) {
		r_error = TTR("That is where the value already goes.");
		return false;
	}
	if (from_index == new_index) {
		r_error = TTR("A node cannot use its own value.");
		return false;
	}
	const GraphScriptRange &old_range = old_to.inputs[p_old_to_port].range;
	const GraphScriptRange &new_range = new_to.inputs[p_new_to_port].range;
	if (!old_range.is_valid() || !new_range.is_valid()) {
		r_error = TTR("This input has no value in the code yet. Write it in the code first.");
		return false;
	}
	if (ranges_overlap(old_range, new_range)) {
		r_error = TTR("The two inputs are part of the same expression. Edit it in the code.");
		return false;
	}
	String text;
	if (!source_text_of_output(p_source, from, p_from_port, text, r_error)) {
		return false;
	}

	GraphScriptChange first;
	GraphScriptChange second;
	if (!plan_replace(p_source, old_range, GraphScriptNodes::get_placeholder(old_to.inputs[p_old_to_port].type), first, r_error) || !plan_replace(p_source, new_range, text, second, r_error)) {
		return false;
	}
	// Apply the one that is later in the text first, so the earlier range stays valid.
	const bool second_is_later = second.start_line > first.start_line || (second.start_line == first.start_line && second.start_column > first.start_column);
	const GraphScriptChange &later = second_is_later ? second : first;
	const GraphScriptChange &earlier = second_is_later ? first : second;
	const String result = apply_change(apply_change(p_source, later), earlier);
	if (!diff_change(p_source, result, r_change)) {
		r_error = TTR("That is where the value already goes.");
		return false;
	}
	return true;
}

bool GraphScriptEdit::move_statement(const String &p_source, const GraphScriptFunction &p_function, int p_move_node, int p_anchor_node, int p_anchor_port, GraphScriptChange &r_change, String &r_new_source, String &r_error) {
	const int move_index = p_function.find_node(p_move_node);
	const int anchor_index = p_function.find_node(p_anchor_node);
	if (move_index < 0 || anchor_index < 0) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	const GraphScriptNode &moved = p_function.nodes[move_index];
	const GraphScriptNode &anchor = p_function.nodes[anchor_index];
	if (moved.kind != GraphScriptNode::KIND_STATEMENT || !moved.range.is_valid()) {
		r_error = TTR("Only statements can be moved.");
		return false;
	}
	if (anchor.kind == GraphScriptNode::KIND_VALUE || !anchor.range.is_valid() || p_anchor_port < 0 || p_anchor_port >= anchor.outputs.size() || !anchor.outputs[p_anchor_port].exec) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (move_index == anchor_index) {
		r_error = TTR("A statement cannot follow itself.");
		return false;
	}
	const GraphScriptRange &mr = moved.range;
	const GraphScriptRange &ar = anchor.range;
	if (anchor.kind != GraphScriptNode::KIND_ENTRY && ar.start_line >= mr.start_line && ar.end_line <= mr.end_line) {
		r_error = TTR("A statement cannot be moved into its own block.");
		return false;
	}

	const Vector<String> lines = split_lines(p_source);
	if (mr.end_line > lines.size() || ar.end_line > lines.size()) {
		r_error = TTR("The graph is out of date.");
		return false;
	}
	if (!leading_is_free(lines[mr.start_line - 1], mr.start_column - 1) || !trailing_is_free(lines[mr.end_line - 1], mr.end_column - 1)) {
		r_error = TTR("This statement shares its line with other code. Edit it in the code.");
		return false;
	}

	// Where it goes: after the anchor's block (Next, Done) or in front of the first
	// statement that is already in the block the output leads to.
	const String port_name = anchor.outputs[p_anchor_port].name;
	int exec_outputs = 0;
	for (const GraphScriptPort &out : anchor.outputs) {
		if (out.exec) {
			exec_outputs++;
		}
	}
	const bool after_anchor = anchor.kind != GraphScriptNode::KIND_ENTRY && (port_name == "Next" || port_name == "Done" || exec_outputs == 1);
	int insert_at = 0; // Line index, the block goes in front of this line.
	String target_indent;
	if (after_anchor) {
		if (!leading_is_free(lines[ar.start_line - 1], ar.start_column - 1) || !trailing_is_free(lines[ar.end_line - 1], ar.end_column - 1)) {
			r_error = TTR("The statement before shares its line with other code. Edit it in the code.");
			return false;
		}
		insert_at = ar.end_line;
		target_indent = leading_whitespace(lines[ar.start_line - 1]);
	} else {
		int first_id = -1;
		for (const GraphScriptEdge &e : p_function.edges) {
			if (e.exec && e.from_node == p_anchor_node && e.from_port == p_anchor_port) {
				first_id = e.to_node;
				break;
			}
		}
		const int first_index = first_id >= 0 ? p_function.find_node(first_id) : -1;
		if (first_index < 0 || !p_function.nodes[first_index].range.is_valid()) {
			r_error = TTR("There is no statement in that branch to put it in front of. Add one in the code first.");
			return false;
		}
		const GraphScriptRange &fr = p_function.nodes[first_index].range;
		if (!leading_is_free(lines[fr.start_line - 1], fr.start_column - 1)) {
			r_error = TTR("The statement there shares its line with other code. Edit it in the code.");
			return false;
		}
		insert_at = fr.start_line - 1;
		target_indent = leading_whitespace(lines[fr.start_line - 1]);
	}
	if (insert_at >= mr.start_line - 1 && insert_at <= mr.end_line) {
		r_error = TTR("The statement is already there.");
		return false;
	}

	// The statement's lines with the indentation of the new place.
	const String base_indent = leading_whitespace(lines[mr.start_line - 1]);
	Vector<String> block;
	for (int i = mr.start_line - 1; i < mr.end_line; i++) {
		const String &line = lines[i];
		if (is_blank(line)) {
			block.push_back(String());
		} else if (line.begins_with(base_indent)) {
			block.push_back(target_indent + line.substr(base_indent.length()));
		} else {
			r_error = TTR("The indentation of this statement is not regular. Edit it in the code.");
			return false;
		}
	}

	for (int attempt = 0; attempt < 2; attempt++) {
		const bool use_pass = attempt == 1;
		Vector<String> out;
		for (int i = 0; i <= lines.size(); i++) {
			if (i == insert_at) {
				out.append_array(block);
			}
			if (i == lines.size()) {
				break;
			}
			if (i >= mr.start_line - 1 && i < mr.end_line) {
				if (use_pass && i == mr.start_line - 1) {
					out.push_back(base_indent + "pass");
				}
				continue;
			}
			out.push_back(lines[i]);
		}
		String result;
		for (int i = 0; i < out.size(); i++) {
			result += (i > 0 ? "\n" : "") + out[i];
		}
		GraphScriptChange change;
		if (!diff_change(p_source, result, change)) {
			r_error = TTR("The statement is already there.");
			return false;
		}
		String check_error;
		if (check_change(p_source, change, r_new_source, check_error)) {
			r_change = change;
			return true;
		}
		if (attempt == 0) {
			r_error = check_error; // The first reason is the one that is shown.
		}
	}
	return false;
}

bool GraphScriptEdit::check_change(const String &p_source, const GraphScriptChange &p_change, String &r_new_source, String &r_error, Addition p_addition, const String &p_added_name, int p_allowed_new_errors) {
	String first_error;
	if (count_parse_errors(p_source, &first_error) > 0) {
		r_error = vformat(TTR("The script has errors (%s). Fix them in the code first."), first_error);
		return false;
	}

	const Vector<String> old_lines = split_lines(p_source);
	if (p_change.start_line < 0 || p_change.end_line >= old_lines.size() + 1 || p_change.end_line < p_change.start_line) {
		r_error = TTR("The change does not fit the script.");
		return false;
	}
	const int from = offset_of(old_lines, p_change.start_line, p_change.start_column);
	const int to = offset_of(old_lines, p_change.end_line, p_change.end_column);
	if (from < 0 || to < from || to > p_source.length()) {
		r_error = TTR("The change does not fit the script.");
		return false;
	}
	const String new_source = p_source.substr(0, from) + p_change.text + p_source.substr(to);

	// Nothing outside the planned range may differ.
	if (!new_source.begins_with(p_source.substr(0, from)) || !new_source.ends_with(p_source.substr(to)) || new_source.length() != p_source.length() - (to - from) + p_change.text.length()) {
		r_error = TTR("Internal check failed: the change reaches outside its range.");
		return false;
	}

	if (count_parse_errors(new_source, &first_error) > 0) {
		r_error = vformat(TTR("The edit would make the script invalid (%s). Nothing was changed."), first_error);
		return false;
	}

	// Functions and members outside the change must be exactly as before.
	GraphScriptResult before;
	GraphScriptResult after;
	GraphScriptReader::read(p_source, "res://graph_script_check.gd", before);
	GraphScriptReader::read(new_source, "res://graph_script_check.gd", after);
	const Vector<String> new_lines = split_lines(new_source);

	const int added_functions = p_addition == ADDITION_FUNCTION ? 1 : 0;
	const int added_members = p_addition == ADDITION_MEMBER ? 1 : 0;
	if (before.functions.size() + added_functions != after.functions.size() || before.members.size() + added_members != after.members.size()) {
		r_error = TTR("The edit would add or remove a function or member. Nothing was changed.");
		return false;
	}
	// A change right at the end or start of a function belongs to that function, so the
	// functions that touch the changed lines count as edited.
	const int change_first_line = p_change.start_line;
	const int change_last_line = p_change.end_line + 2;
	int after_index = 0;
	for (int i = 0; i < before.functions.size(); i++) {
		if (added_functions && after.functions[after_index].name == p_added_name) {
			after_index++; // The new function, it has no counterpart before.
		}
		const GraphScriptFunction &b = before.functions[i];
		const GraphScriptFunction &a = after.functions[after_index++];
		if (a.name != b.name) {
			r_error = TTR("The edit would rename or reorder a function. Nothing was changed.");
			return false;
		}
		const bool touched = b.range.start_line <= change_last_line && b.range.end_line >= change_first_line;
		if (!touched && GraphScriptReader::get_range_text(old_lines, b.range) != GraphScriptReader::get_range_text(new_lines, a.range)) {
			r_error = vformat(TTR("Internal check failed: function %s would change. Nothing was changed."), b.name);
			return false;
		}
	}
	after_index = 0;
	for (int i = 0; i < before.members.size(); i++) {
		if (added_members && after.members[after_index].name == p_added_name) {
			after_index++;
		}
		const GraphScriptMember &b = before.members[i];
		const GraphScriptMember &a = after.members[after_index++];
		const bool touched = b.range.start_line <= change_last_line && b.range.end_line >= change_first_line;
		if (a.name != b.name || (!touched && b.text != a.text)) {
			r_error = vformat(TTR("Internal check failed: member %s would change. Nothing was changed."), b.name);
			return false;
		}
	}
	if (added_functions) {
		bool found = false;
		for (const GraphScriptFunction &f : after.functions) {
			found = found || f.name == p_added_name;
		}
		if (!found) {
			r_error = TTR("The new function was not found in the result. Nothing was changed.");
			return false;
		}
	}
	if (added_members) {
		bool found = false;
		for (const GraphScriptMember &m : after.members) {
			found = found || m.name == p_added_name;
		}
		if (!found) {
			r_error = TTR("The new variable was not found in the result. Nothing was changed.");
			return false;
		}
	}

	if (count_analyzer_errors(new_source) > count_analyzer_errors(p_source) + p_allowed_new_errors) {
		r_error = TTR("The edit would add an error, for example a name that is not known at this place. Nothing was changed.");
		return false;
	}

	r_new_source = new_source;
	return true;
}

namespace {

bool check_new_name(const String &p_source, const String &p_name, String &r_error) {
	if (!p_name.is_valid_identifier()) {
		r_error = TTR("The name must start with a letter or an underscore and may only contain letters, digits and underscores.");
		return false;
	}
	GraphScriptResult existing;
	GraphScriptReader::read(p_source, "res://graph_script_check.gd", existing);
	for (const GraphScriptFunction &f : existing.functions) {
		if (f.name == p_name) {
			r_error = vformat(TTR("The script already has a function named %s."), p_name);
			return false;
		}
	}
	for (const GraphScriptMember &m : existing.members) {
		if (m.name == p_name) {
			r_error = vformat(TTR("The script already has a member named %s."), p_name);
			return false;
		}
	}
	return true;
}

bool starts_top_level_member(const String &p_line) {
	static const char *words[] = { "func ", "static ", "class ", "var ", "const ", "signal ", "enum ", "@export", "@onready" };
	for (const char *word : words) {
		if (p_line.begins_with(word)) {
			return true;
		}
	}
	return false;
}

bool is_header_line(const String &p_line) {
	static const char *words[] = { "extends ", "extends\t", "class_name ", "@tool", "@icon", "@static_unload", "@abstract" };
	for (const char *word : words) {
		if (p_line.begins_with(word)) {
			return true;
		}
	}
	return false;
}

// Where a new declaration goes: after the last top-level member of the first kind list that
// has one (each pass is a list of member kinds, ending with nullptr), else after `extends`
// and the other header lines.
void place_declaration(const String &p_source, const String &p_declaration, const char *const *const *p_passes, GraphScriptChange &r_change) {
	const Vector<String> lines = split_lines(p_source);
	GraphScriptResult existing;
	GraphScriptReader::read(p_source, "res://graph_script_check.gd", existing);

	int last_line = -1; // 1-based line of the declaration's end.
	for (int pass = 0; p_passes[pass] && last_line < 0; pass++) {
		for (const GraphScriptMember &m : existing.members) {
			if (m.name.contains_char('.') || !m.range.is_valid()) {
				continue; // Inside an inner class.
			}
			bool wanted = false;
			for (int k = 0; p_passes[pass][k]; k++) {
				wanted = wanted || m.kind == p_passes[pass][k];
			}
			if (wanted) {
				last_line = MAX(last_line, m.range.end_line);
			}
		}
	}

	String text;
	int line = 0;
	int column = 0;
	if (last_line > 0) {
		if (last_line >= lines.size()) {
			line = lines.size() - 1;
			column = lines[line].length();
			text = "\n" + p_declaration;
		} else {
			line = last_line;
			text = p_declaration + "\n";
		}
	} else {
		int header = -1;
		for (int i = 0; i < lines.size(); i++) {
			if (starts_top_level_member(lines[i])) {
				break;
			}
			if (is_header_line(lines[i])) {
				header = i;
			}
		}
		if (header >= 0 && header == lines.size() - 1) {
			line = header;
			column = lines[header].length();
			text = "\n\n" + p_declaration + "\n";
		} else if (header >= 0) {
			line = header + 1;
			text = "\n" + p_declaration + "\n" + (is_blank(lines[line]) ? String() : String("\n"));
		} else {
			const bool next_is_empty = lines[0].is_empty() || is_blank(lines[0]);
			text = p_declaration + "\n" + (next_is_empty ? String() : String("\n"));
		}
	}
	r_change = GraphScriptChange();
	r_change.start_line = line;
	r_change.start_column = column;
	r_change.end_line = line;
	r_change.end_column = column;
	r_change.text = text;
}

// Offset of the bracket that closes the one at p_open, or -1. Skips strings.
int find_closing_bracket(const String &p_source, int p_open) {
	int depth = 0;
	char32_t quote = 0;
	for (int i = p_open; i < p_source.length(); i++) {
		const char32_t c = p_source[i];
		if (quote) {
			if (c == '\\') {
				i++;
			} else if (c == quote) {
				quote = 0;
			}
			continue;
		}
		if (c == '"' || c == '\'') {
			quote = c;
		} else if (c == '(' || c == '[' || c == '{') {
			depth++;
		} else if (c == ')' || c == ']' || c == '}') {
			depth--;
			if (depth == 0) {
				return i;
			}
		}
	}
	return -1;
}

void position_of(const String &p_source, int p_offset, int &r_line, int &r_column) {
	r_line = 0;
	int line_start = 0;
	for (int i = 0; i < p_offset && i < p_source.length(); i++) {
		if (p_source[i] == '\n') {
			r_line++;
			line_start = i + 1;
		}
	}
	r_column = p_offset - line_start;
}

// The line without comments, and with the inside of strings blanked, so names in them are not
// taken for code.
String mask_line(const String &p_line) {
	String out;
	char32_t quote = 0;
	for (int i = 0; i < p_line.length(); i++) {
		const char32_t c = p_line[i];
		if (quote) {
			if (c == '\\' && i + 1 < p_line.length()) {
				out += "  ";
				i++;
				continue;
			}
			if (c == quote) {
				quote = 0;
			}
			out += " ";
			continue;
		}
		if (c == '#') {
			break;
		}
		if (c == '"' || c == '\'') {
			quote = c;
			out += " ";
			continue;
		}
		out += c;
	}
	return out;
}

} // namespace

bool GraphScriptEdit::plan_add_function(const String &p_source, const String &p_name, const String &p_parameters, const String &p_return_type, GraphScriptChange &r_change, String &r_error) {
	const String name = p_name.strip_edges();
	const String parameters = p_parameters.strip_edges();
	String return_type = p_return_type.strip_edges();
	if (!check_new_name(p_source, name, r_error)) {
		return false;
	}
	if (parameters.contains("\n") || return_type.contains("\n")) {
		r_error = TTR("The parameters and the return type must be on one line.");
		return false;
	}
	if (return_type == "void") {
		return_type = String();
	}

	const String unit = get_indent_unit(p_source);
	String body = "pass";
	if (!return_type.is_empty()) {
		const String placeholder = GraphScriptNodes::get_placeholder(return_type);
		body = "return " + (placeholder.is_empty() ? String("null") : placeholder);
	}
	String text = "func " + name + "(" + parameters + ")" + (return_type.is_empty() ? String() : " -> " + return_type) + ":\n" + unit + body + "\n";

	// Two empty lines in front, like the rest of the script (counting what is already there).
	if (!p_source.strip_edges().is_empty()) {
		int newlines = 0;
		for (int i = p_source.length() - 1; i >= 0 && p_source[i] == '\n'; i--) {
			newlines++;
		}
		text = String("\n").repeat(MAX(0, 3 - newlines)) + text;
	}

	const Vector<String> lines = split_lines(p_source);
	r_change = GraphScriptChange();
	r_change.start_line = lines.size() - 1;
	r_change.start_column = lines[lines.size() - 1].length();
	r_change.end_line = r_change.start_line;
	r_change.end_column = r_change.start_column;
	r_change.text = text;
	return true;
}

bool GraphScriptEdit::plan_add_variable(const String &p_source, const String &p_name, const String &p_type, const String &p_value, bool p_exported, GraphScriptChange &r_change, String &r_error) {
	const String name = p_name.strip_edges();
	const String type = p_type.strip_edges();
	const String value = p_value.strip_edges();
	if (!check_new_name(p_source, name, r_error)) {
		return false;
	}
	if (type.contains("\n") || value.contains("\n")) {
		r_error = TTR("The type and the value must be on one line.");
		return false;
	}
	const String declaration = String(p_exported ? "@export " : "") + "var " + name + (type.is_empty() ? String() : ": " + type) + (value.is_empty() ? String() : " = " + value);

	static const char *const after_variable[] = { "variable", nullptr };
	static const char *const after_other[] = { "constant", "signal", "enum", nullptr };
	const char *const *passes[] = { after_variable, after_other, nullptr };
	place_declaration(p_source, declaration, passes, r_change);
	return true;
}

bool GraphScriptEdit::plan_add_signal(const String &p_source, const String &p_name, const String &p_parameters, GraphScriptChange &r_change, String &r_error) {
	const String name = p_name.strip_edges();
	const String parameters = p_parameters.strip_edges();
	if (!check_new_name(p_source, name, r_error)) {
		return false;
	}
	if (parameters.contains("\n")) {
		r_error = TTR("The parameters must be on one line.");
		return false;
	}
	static const char *const only_signals[] = { "signal", nullptr };
	const char *const *passes[] = { only_signals, nullptr };
	place_declaration(p_source, "signal " + name + (parameters.is_empty() ? String() : "(" + parameters + ")"), passes, r_change);
	return true;
}

bool GraphScriptEdit::plan_add_constant(const String &p_source, const String &p_name, const String &p_type, const String &p_value, GraphScriptChange &r_change, String &r_error) {
	const String name = p_name.strip_edges();
	const String type = p_type.strip_edges();
	const String value = p_value.strip_edges();
	if (!check_new_name(p_source, name, r_error)) {
		return false;
	}
	if (value.is_empty()) {
		r_error = TTR("A constant needs a value.");
		return false;
	}
	if (type.contains("\n") || value.contains("\n")) {
		r_error = TTR("The type and the value must be on one line.");
		return false;
	}
	static const char *const after_constant[] = { "constant", nullptr };
	static const char *const after_other[] = { "signal", "enum", nullptr };
	const char *const *passes[] = { after_constant, after_other, nullptr };
	place_declaration(p_source, "const " + name + (type.is_empty() ? String() : ": " + type) + " = " + value, passes, r_change);
	return true;
}

bool GraphScriptEdit::plan_add_parameter(const String &p_source, const GraphScriptFunction &p_function, const String &p_name, const String &p_type, const String &p_default, GraphScriptChange &r_change, int &r_broken_calls, Vector<int> &r_call_lines, String &r_error) {
	r_broken_calls = 0;
	r_call_lines.clear();
	const String name = p_name.strip_edges();
	const String type = p_type.strip_edges();
	const String default_value = p_default.strip_edges();
	if (!name.is_valid_identifier()) {
		r_error = TTR("The name must start with a letter or an underscore and may only contain letters, digits and underscores.");
		return false;
	}
	if (type.contains("\n") || default_value.contains("\n")) {
		r_error = TTR("The type and the value must be on one line.");
		return false;
	}
	for (const GraphScriptNode &n : p_function.nodes) {
		if (n.kind != GraphScriptNode::KIND_ENTRY) {
			continue;
		}
		for (int i = 1; i < n.outputs.size(); i++) {
			if (n.outputs[i].name == name) {
				r_error = vformat(TTR("The function already has a parameter named %s."), name);
				return false;
			}
		}
	}

	// Find the brackets of the parameter list.
	const String short_name = p_function.name.substr(p_function.name.rfind_char('.') + 1);
	const Vector<String> lines = split_lines(p_source);
	const int from = offset_of(lines, p_function.range.start_line - 1, MAX(0, p_function.range.start_column - 1));
	int pos = p_source.find("func", from);
	bool found = pos >= 0;
	int open = -1;
	if (found) {
		pos += 4;
		while (pos < p_source.length() && (p_source[pos] == ' ' || p_source[pos] == '\t')) {
			pos++;
		}
		found = p_source.substr(pos, short_name.length()) == short_name;
		pos += short_name.length();
		while (pos < p_source.length() && (p_source[pos] == ' ' || p_source[pos] == '\t')) {
			pos++;
		}
		found = found && pos < p_source.length() && p_source[pos] == '(';
		open = pos;
	}
	const int close = found ? find_closing_bracket(p_source, open) : -1;
	if (close < 0) {
		r_error = TTR("Could not find the parameter list of the function.");
		return false;
	}

	// Insert behind the last thing in the list.
	int at = close;
	while (at > open + 1 && (p_source[at - 1] == ' ' || p_source[at - 1] == '\t' || p_source[at - 1] == '\n' || p_source[at - 1] == '\r')) {
		at--;
	}
	const char32_t previous = p_source[at - 1];
	const String parameter = name + (type.is_empty() ? String() : ": " + type) + (default_value.is_empty() ? String() : (type.is_empty() ? " = " : " = ") + default_value);
	const String separator = previous == '(' ? String() : (previous == ',' ? String(" ") : String(", "));

	r_change = GraphScriptChange();
	position_of(p_source, at, r_change.start_line, r_change.start_column);
	r_change.end_line = r_change.start_line;
	r_change.end_column = r_change.start_column;
	r_change.text = separator + parameter;

	// A parameter without a default value makes every call in this script that passes fewer
	// arguments wrong. They are not changed, but reported.
	if (default_value.is_empty()) {
		int close_line = 0;
		int close_column = 0;
		position_of(p_source, close, close_line, close_column);
		for (int i = 0; i < lines.size(); i++) {
			if (i + 1 >= p_function.range.start_line && i <= close_line) {
				continue; // The declaration itself.
			}
			const String masked = mask_line(lines[i]);
			int search = 0;
			while (true) {
				const int idx = masked.find(short_name, search);
				if (idx < 0) {
					break;
				}
				search = idx + short_name.length();
				const bool word_before = idx > 0 && is_identifier_char(masked[idx - 1], false);
				const bool member_access = idx > 0 && masked[idx - 1] == '.' && !(idx >= 5 && masked.substr(idx - 5, 5) == "self.");
				int k = idx + short_name.length();
				if (k < masked.length() && is_identifier_char(masked[k], false)) {
					continue;
				}
				while (k < masked.length() && (masked[k] == ' ' || masked[k] == '\t')) {
					k++;
				}
				if (!word_before && !member_access && k < masked.length() && masked[k] == '(') {
					r_broken_calls++;
					r_call_lines.push_back(i + 1);
				}
			}
		}
	}
	return true;
}
